#pragma once

#include <mutex>
#include <string>
#include <vector>

struct SDL_AudioStream;

namespace vn {

class AudioEngine {
public:
    AudioEngine() = default;
    ~AudioEngine();

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    bool init(std::string& err_out);
    void shutdown();

    void set_volumes(float voice, float ambient, float sfx, bool muted);
    void set_ambient(const std::string& preset);

    bool play_voice(const std::string& wav_path);
    void stop_voice();
    bool is_voice_playing() const;
    float voice_duration_sec() const;

    void play_sfx(const std::string& kind);

    // Called from SDL3 audio callback thread
    void mix_samples(float* out, int frames);

private:
    struct SfxVoice {
        std::string kind;
        float pos = 0.0f;
        float len = 0.0f;
        float seed = 0.0f;
    };

    SDL_AudioStream* stream_ = nullptr;
    int sample_rate_ = 24000;

    mutable std::mutex mtx_;
    std::vector<float> voice_buf_;
    std::size_t voice_pos_ = 0;
    float voice_dur_sec_ = 0.0f;

    std::string ambient_target_ = "storm_interior";
    float amb_rain_gain_ = 0.4f;
    float amb_cellar_gain_ = 0.0f;
    float amb_wind_gain_ = 0.2f;
    double time_sec_ = 0.0;
    uint32_t rng_state_ = 0x12345678u;
    float lp_rain_ = 0.0f;
    float lp_surf_ = 0.0f;
    float lp_surf2_ = 0.0f;
    float hp_prev_ = 0.0f;
    float lp_prev_ = 0.0f;

    float vol_voice_ = 0.90f;
    float vol_ambient_ = 0.45f;
    float vol_sfx_ = 0.65f;
    bool muted_ = false;

    std::vector<SfxVoice> sfx_list_;
};

} // namespace vn
