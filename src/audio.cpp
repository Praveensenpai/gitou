#include "audio.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace vn {

namespace {

constexpr float kTwoPi = 6.28318530718f;

void SDLCALL audio_callback(void* userdata, SDL_AudioStream* stream, int additional_amount, int total_amount) {
    (void)total_amount;
    if (additional_amount <= 0) {
        return;
    }
    auto* engine = static_cast<AudioEngine*>(userdata);
    int samples = additional_amount / static_cast<int>(sizeof(float));
    int frames = samples / 2;
    if (frames <= 0) {
        return;
    }
    constexpr int kChunkFrames = 512;
    float buf[kChunkFrames * 2];
    while (frames > 0) {
        int n = std::min(frames, kChunkFrames);
        engine->mix_samples(buf, n);
        SDL_PutAudioStreamData(stream, buf, n * 2 * static_cast<int>(sizeof(float)));
        frames -= n;
    }
}

float next_noise(uint32_t& s) {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return (static_cast<float>(s & 0xFFFFFFu) / static_cast<float>(0x800000u)) - 1.0f;
}

} // namespace

AudioEngine::~AudioEngine() {
    shutdown();
}

bool AudioEngine::init(std::string& err_out) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        err_out = std::string("SDL_InitSubSystem(AUDIO) failed: ") + SDL_GetError();
        return false;
    }
    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_F32;
    spec.channels = 2;
    spec.freq = sample_rate_;

    stream_ = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audio_callback, this);
    if (!stream_) {
        err_out = std::string("SDL_OpenAudioDeviceStream failed: ") + SDL_GetError();
        return false;
    }
    SDL_ResumeAudioStreamDevice(stream_);
    return true;
}

void AudioEngine::shutdown() {
    if (stream_) {
        SDL_DestroyAudioStream(stream_);
        stream_ = nullptr;
    }
}

void AudioEngine::set_volumes(float voice, float ambient, float sfx, bool muted) {
    std::lock_guard<std::mutex> lock(mtx_);
    vol_voice_ = std::clamp(voice, 0.0f, 1.0f);
    vol_ambient_ = std::clamp(ambient, 0.0f, 1.0f);
    vol_sfx_ = std::clamp(sfx, 0.0f, 1.0f);
    muted_ = muted;
}

void AudioEngine::set_ambient(const std::string& preset) {
    std::lock_guard<std::mutex> lock(mtx_);
    ambient_target_ = preset;
}

bool AudioEngine::play_voice(const std::string& wav_path) {
    SDL_AudioSpec src_spec{};
    Uint8* src_buf = nullptr;
    Uint32 src_len = 0;
    if (!SDL_LoadWAV(wav_path.c_str(), &src_spec, &src_buf, &src_len)) {
        return false;
    }

    SDL_AudioSpec dst_spec{};
    dst_spec.format = SDL_AUDIO_F32;
    dst_spec.channels = 1;
    dst_spec.freq = sample_rate_;

    Uint8* dst_buf = nullptr;
    int dst_len = 0;
    bool ok = SDL_ConvertAudioSamples(&src_spec, src_buf, static_cast<int>(src_len),
                                        &dst_spec, &dst_buf, &dst_len);
    SDL_free(src_buf);
    if (!ok || !dst_buf || dst_len <= 0) {
        if (dst_buf) SDL_free(dst_buf);
        return false;
    }

    std::size_t count = static_cast<std::size_t>(dst_len) / sizeof(float);
    std::vector<float> pcm(count);
    std::memcpy(pcm.data(), dst_buf, count * sizeof(float));
    SDL_free(dst_buf);

    std::lock_guard<std::mutex> lock(mtx_);
    voice_buf_ = std::move(pcm);
    voice_pos_ = 0;
    voice_dur_sec_ = static_cast<float>(voice_buf_.size()) / static_cast<float>(sample_rate_);
    return true;
}

void AudioEngine::stop_voice() {
    std::lock_guard<std::mutex> lock(mtx_);
    voice_buf_.clear();
    voice_pos_ = 0;
    voice_dur_sec_ = 0.0f;
}

bool AudioEngine::is_voice_playing() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return voice_pos_ < voice_buf_.size();
}

float AudioEngine::voice_duration_sec() const {
    std::lock_guard<std::mutex> lock(mtx_);
    return voice_dur_sec_;
}

void AudioEngine::play_sfx(const std::string& kind) {
    std::lock_guard<std::mutex> lock(mtx_);
    float len = 0.2f;
    if (kind == "tick") len = 0.04f;
    else if (kind == "select") len = 0.18f;
    else if (kind == "reveal") len = 1.6f;
    else if (kind == "latch") len = 0.28f;
    else if (kind == "radio") len = 0.55f;
    else if (kind == "flash") len = 0.9f;
    sfx_list_.push_back({kind, 0.0f, len, next_noise(rng_state_)});
    if (sfx_list_.size() > 16) {
        sfx_list_.erase(sfx_list_.begin());
    }
}

void AudioEngine::mix_samples(float* out, int frames) {
    std::lock_guard<std::mutex> lock(mtx_);
    if (muted_) {
        std::memset(out, 0, static_cast<std::size_t>(frames) * 2 * sizeof(float));
        if (voice_pos_ < voice_buf_.size()) {
            voice_pos_ = std::min(voice_buf_.size(), voice_pos_ + static_cast<std::size_t>(frames));
        }
        return;
    }

    float t_rain = 0.35f, t_cellar = 0.0f, t_wind = 0.18f;
    if (ambient_target_ == "storm_exterior") {
        t_rain = 0.72f;
        t_wind = 0.55f;
        t_cellar = 0.0f;
    } else if (ambient_target_ == "cellar") {
        t_rain = 0.12f;
        t_wind = 0.05f;
        t_cellar = 0.55f;
    } else if (ambient_target_ == "watch_room") {
        t_rain = 0.26f;
        t_wind = 0.15f;
        t_cellar = 0.12f;
    } else if (ambient_target_ == "silence") {
        t_rain = 0.08f;
        t_wind = 0.05f;
        t_cellar = 0.0f;
    } else if (ambient_target_ == "title") {
        t_rain = 0.52f;
        t_wind = 0.40f;
        t_cellar = 0.05f;
    }

    const float dt = 1.0f / static_cast<float>(sample_rate_);
    const float smooth = 0.0005f;

    for (int i = 0; i < frames; ++i) {
        amb_rain_gain_ += (t_rain - amb_rain_gain_) * smooth;
        amb_cellar_gain_ += (t_cellar - amb_cellar_gain_) * smooth;
        amb_wind_gain_ += (t_wind - amb_wind_gain_) * smooth;
        time_sec_ += static_cast<double>(dt);

        float n = next_noise(rng_state_);

        // Rain (band-shaped pink-ish noise)
        lp_rain_ += (n - lp_rain_) * 0.18f;
        float hp = lp_rain_ - hp_prev_;
        hp_prev_ = lp_rain_ * 0.96f;
        float rain = hp * 0.16f * amb_rain_gain_;

        // Ocean surf swell
        float swell = 0.5f + 0.5f * std::sin(static_cast<float>(time_sec_) * 0.42f);
        lp_surf_ += (n - lp_surf_) * 0.014f;
        lp_surf2_ += (lp_surf_ - lp_surf2_) * 0.014f;
        float wind_surf = lp_surf2_ * (0.28f + 0.55f * swell) * amb_wind_gain_;

        // Cellar diesel/transformer low hum
        float hum = (std::sin(static_cast<float>(time_sec_) * 60.0f * kTwoPi) * 0.035f +
                     std::sin(static_cast<float>(time_sec_) * 120.0f * kTwoPi) * 0.014f) *
                    amb_cellar_gain_;

        // Distant foghorn pulse every ~22 seconds in storm scenes
        float fog = 0.0f;
        float cycle = std::fmod(static_cast<float>(time_sec_), 22.0f);
        if (cycle > 4.0f && cycle < 8.0f && (amb_wind_gain_ > 0.14f)) {
            float env = std::sin(((cycle - 4.0f) / 4.0f) * 3.14159265f);
            float f_t = static_cast<float>(time_sec_);
            fog = (std::sin(f_t * 92.5f * kTwoPi) * 0.55f +
                   std::sin(f_t * 138.7f * kTwoPi) * 0.25f) *
                  env * env * 0.045f * amb_wind_gain_;
        }

        // Subtle room tension drone
        float drone = std::sin(static_cast<float>(time_sec_) * 55.0f * kTwoPi) * 0.012f;

        float amb = (rain + wind_surf + hum + fog + drone) * vol_ambient_;

        // Active Japanese voice sample
        float v = 0.0f;
        if (voice_pos_ < voice_buf_.size()) {
            v = voice_buf_[voice_pos_++] * vol_voice_;
        }

        // Procedural SFX
        float sfx_sum = 0.0f;
        for (auto it = sfx_list_.begin(); it != sfx_list_.end();) {
            float p = it->pos / it->len;
            if (p >= 1.0f) {
                it = sfx_list_.erase(it);
                continue;
            }
            float env = 1.0f - p;
            if (it->kind == "tick") {
                sfx_sum += std::sin(it->pos * 680.0f * kTwoPi) * env * env * 0.09f;
            } else if (it->kind == "select") {
                sfx_sum += (std::sin(it->pos * 520.0f * kTwoPi) * 0.6f +
                            std::sin(it->pos * 780.0f * kTwoPi) * 0.4f) *
                           env * env * 0.13f;
            } else if (it->kind == "reveal") {
                float freq = 95.0f - 42.0f * p;
                sfx_sum += (std::sin(it->pos * freq * kTwoPi) * 0.65f +
                            std::sin(it->pos * (freq * 1.5f) * kTwoPi) * 0.2f) *
                           std::sin(std::min(1.0f, p * 8.0f) * 1.57f) * env * 0.34f;
            } else if (it->kind == "latch") {
                float sn = next_noise(rng_state_);
                sfx_sum += sn * env * env * env * 0.28f +
                           std::sin(it->pos * 180.0f * kTwoPi) * env * env * 0.18f;
            } else if (it->kind == "radio") {
                float sn = next_noise(rng_state_);
                lp_prev_ += (sn - lp_prev_) * 0.3f;
                sfx_sum += (sn - lp_prev_) * env * 0.20f;
            } else if (it->kind == "flash") {
                float sn = next_noise(rng_state_);
                sfx_sum += sn * env * env * 0.22f + std::sin(it->pos * 72.0f * kTwoPi) * env * 0.22f;
            }
            it->pos += dt;
            ++it;
        }
        float sfx = sfx_sum * vol_sfx_;

        float mix_l = std::clamp(amb * 1.02f + v + sfx, -0.95f, 0.95f);
        float mix_r = std::clamp(amb * 0.98f + v + sfx, -0.95f, 0.95f);
        out[i * 2] = mix_l;
        out[i * 2 + 1] = mix_r;
    }
}

} // namespace vn
