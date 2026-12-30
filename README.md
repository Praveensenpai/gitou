<div align="center">

# 第四の灯台 — The Fourth Beacon

A Japanese-voiced coastal lighthouse mystery visual novel for desktop, featuring live storm lighting, three endings, and toggleable English subtitles.

[![Download Latest](https://img.shields.io/badge/Download-Latest_Release-89b4fa?style=for-the-badge&logo=github&logoColor=1e1e2e)](https://github.com/Praveensenpai/fourth-beacon/releases/latest)
[![Linux Binary](https://img.shields.io/badge/Linux-x86__64-FCC624?style=for-the-badge&logo=linux&logoColor=black)](https://github.com/Praveensenpai/fourth-beacon/releases/latest)
[![Controls](https://img.shields.io/badge/Controls-Quick_Guide-a6e3a1?style=for-the-badge&logo=keyboard&logoColor=1e1e2e)](#controls)
[![Report Issue](https://img.shields.io/badge/Support-Report_Bug-f38ba8?style=for-the-badge&logo=githubactions&logoColor=1e1e2e)](https://github.com/Praveensenpai/fourth-beacon/issues)

</div>

---

## Story

Three investigators wake up inside storm-locked Kiri-ga-Misaki Lighthouse after a midnight blackout with no shared memory of `02:00–03:40 AM`, a torn logbook page, and a generator door bolted from the inside. Question **Mio Shiraishi**, **Kenichi Fujimori**, and **Saki Aoi**, piece together three conflicting clues, and reach one of **three endings** before the relief boat arrives at `05:00 AM`.

## Features

| | Feature | What it does |
| :---: | :--- | :--- |
| <img src="https://api.iconify.design/lucide/mic.svg?color=%23f9e2af" width="16" height="16" /> | **Full Japanese Voice** | All four characters voiced offline with room and radio audio shaping. |
| <img src="https://api.iconify.design/lucide/languages.svg?color=%2389b4fa" width="16" height="16" /> | **Toggleable English Subtitles** | Press `U` anytime to switch between English subtitles and Japanese-only text, or enable both in Settings. |
| <img src="https://api.iconify.design/lucide/cloud-rain.svg?color=%2394e2d5" width="16" height="16" /> | **Live Storm Atmosphere** | Painted scenes layered with real-time rain, sweeping lantern light, flicker, dust, and ambient surf audio. |
| <img src="https://api.iconify.design/lucide/bookmark.svg?color=%23cba6f7" width="16" height="16" /> | **Complete Reader Tools** | Save-anywhere slots, quick save/load, voice-synced Auto-advance, read-only Skip, and Backlog with voice replay. |

## Showcase

| Title Screen | Bilingual Subtitles (`EN:ON`) | Japanese Only (`EN:OFF`) |
| :---: | :---: | :---: |
| <img src="docs/screenshots/title.png" width="320" alt="Title screen" /> | <img src="docs/screenshots/dialogue-bilingual.png" width="320" alt="Bilingual dialogue" /> | <img src="docs/screenshots/dialogue-jp-only.png" width="320" alt="Japanese only dialogue" /> |

| Watch Room | 04:00 AM Confrontation | Backlog & Voice Replay |
| :---: | :---: | :---: |
| <img src="docs/screenshots/watch-room.png" width="320" alt="Watch room" /> | <img src="docs/screenshots/confrontation.png" width="320" alt="Confrontation" /> | <img src="docs/screenshots/backlog.png" width="320" alt="Backlog" /> |

## Quick Start

[![Download Latest](https://img.shields.io/badge/Download-Latest_Release-89b4fa?style=for-the-badge&logo=github&logoColor=1e1e2e)](https://github.com/Praveensenpai/fourth-beacon/releases/latest)

```bash
curl -fsSL https://raw.githubusercontent.com/Praveensenpai/fourth-beacon/main/install.sh | bash
fourth-beacon
```

<details>
<summary>Build from source (developers)</summary>

Requires CMake, Ninja, a C++20 compiler, SDL3, OpenGL, FreeType2, and `Noto Serif/Sans CJK JP` fonts.

```bash
git clone https://github.com/Praveensenpai/fourth-beacon.git
cd fourth-beacon
cmake -B build -G Ninja
cmake --build build
./build/fourth-beacon --check --strict-voices
./build/fourth-beacon
```

</details>

## Controls

| Key | Action |
| :--- | :--- |
| `Space` / `Enter` / Click | Reveal line / advance |
| `1`–`4` / Click | Choose dialogue option |
| `U` | Toggle English subtitles (`EN:ON` / `EN:OFF`) |
| `R` | Replay current Japanese voice line |
| `A` / `Ctrl` | Auto-advance (waits for voice) / Skip read text |
| `L` / Scroll Up | Open backlog with voice replay |
| `S` / `F5` / `F9` | Save menu / Quick save / Quick load |
| `M` / `F11` / `Esc` | Mute audio / Fullscreen / Pause menu |

---

## License

Licensed under [MIT](LICENSE). Copyright Praveensenpai ([@Praveensenpai](https://github.com/Praveensenpai)).
