<div align="center">

<img src="assets/icon.svg" width="96" height="96" alt="Gitou icon" />

# 偽灯 — Gitou

A Japanese-voiced coastal lighthouse mystery visual novel for Linux and Windows, featuring live storm lighting, three endings, and toggleable English subtitles.

[![Download Linux](https://img.shields.io/badge/Linux-x86__64-FCC624?style=for-the-badge&logo=linux&logoColor=black)](https://github.com/Praveensenpai/gitou/releases/latest)
[![Download Windows](https://img.shields.io/badge/Windows-x86__64-0078D6?style=for-the-badge&logo=windows&logoColor=white)](https://github.com/Praveensenpai/gitou/releases/latest)
[![Controls](https://img.shields.io/badge/Controls-Quick_Guide-a6e3a1?style=for-the-badge&logo=keyboard&logoColor=1e1e2e)](#controls)
[![Report Issue](https://img.shields.io/badge/Support-Report_Bug-f38ba8?style=for-the-badge&logo=githubactions&logoColor=1e1e2e)](https://github.com/Praveensenpai/gitou/issues)

</div>

---

## Story

Three investigators wake up inside storm-locked Kiri-ga-Misaki Lighthouse after a midnight blackout with no shared memory of `02:00–03:40 AM`, a torn logbook page, and a generator door bolted from the inside. Question **Mio Shiraishi**, **Kenichi Fujimori**, and **Saki Aoi**, piece together three conflicting clues, and reach one of **three endings** before the relief boat arrives at `05:00 AM`.

## Features

| | Feature | What it does |
| :---: | :--- | :--- |
| <img src="https://api.iconify.design/lucide/mic.svg?color=%23f9e2af" width="16" height="16" /> | **Full Japanese Voice** | All four characters voiced offline with room and radio audio shaping. |
| <img src="https://api.iconify.design/lucide/languages.svg?color=%2389b4fa" width="16" height="16" /> | **Dual JP + EN Subtitles** | Starts in `JP+EN` mode; press `U` anytime to cycle `JP+EN` / `JP` / `EN`. |
| <img src="https://api.iconify.design/lucide/cloud-rain.svg?color=%2394e2d5" width="16" height="16" /> | **Live Storm Atmosphere** | Painted scenes layered with real-time rain, sweeping lantern light, flicker, dust, and ambient surf audio. |
| <img src="https://api.iconify.design/lucide/bookmark.svg?color=%23cba6f7" width="16" height="16" /> | **Complete Reader Tools** | Save-anywhere slots, quick save/load, voice-synced Auto-advance, read-only Skip, and Backlog with voice replay. |

## Showcase

| Title Screen | Bilingual Dialogue & HUD | Interactive Choices |
| :---: | :---: | :---: |
| <img src="docs/screenshots/title.png" width="320" alt="Title screen" /> | <img src="docs/screenshots/dialogue-bilingual.png" width="320" alt="Bilingual dialogue and HUD dock" /> | <img src="docs/screenshots/choices.png" width="320" alt="Choice ribbons" /> |

| Watch Room | 04:00 AM Confrontation | Settings & Toggles |
| :---: | :---: | :---: |
| <img src="docs/screenshots/watch-room.png" width="320" alt="Watch room" /> | <img src="docs/screenshots/confrontation.png" width="320" alt="Confrontation" /> | <img src="docs/screenshots/settings.png" width="320" alt="Settings panel" /> |

## Quick Start

<p>
  <a href="https://github.com/Praveensenpai/gitou/releases/latest/download/gitou-x86_64-windows.zip">
    <img src="docs/assets/download-windows.svg" width="300" alt="Download Gitou for Windows (x86_64)" />
  </a>
  &nbsp;&nbsp;
  <a href="https://github.com/Praveensenpai/gitou/releases/latest/download/gitou-x86_64-linux.tar.gz">
    <img src="docs/assets/download-linux.svg" width="300" alt="Download Gitou for Linux (x86_64)" />
  </a>
</p>

### <img src="https://api.iconify.design/lucide/terminal.svg?color=%23f2b85b" width="18" height="18" align="absmiddle" /> Linux One-Liner

Installs the app, icon, and **Gitou (偽灯)** app launcher / desktop entry (no terminal needed to launch).

```bash
curl -fsSL https://raw.githubusercontent.com/Praveensenpai/gitou/main/install.sh | bash
```

To uninstall (add `--purge` after `bash -s --` to also delete saves):

```bash
curl -fsSL https://raw.githubusercontent.com/Praveensenpai/gitou/main/uninstall.sh | bash
```

### <img src="https://api.iconify.design/lucide/monitor.svg?color=%2338bdf8" width="18" height="18" align="absmiddle" /> Windows Setup

Click **Download for Windows** above, extract the zip, and launch `gitou.exe`.

<details>
<summary>Build from source (developers)</summary>

Requires CMake, Ninja (Linux) or Visual Studio 2022 (Windows), a C++20 compiler, SDL3, OpenGL, and FreeType2.

```bash
git clone https://github.com/Praveensenpai/gitou.git
cd gitou
cmake -B build -G Ninja
cmake --build build
./build/gitou --check --strict-voices
./build/gitou
```

</details>

## Controls

| Key | Action |
| :--- | :--- |
| `Up` / `Down` / `W` / `S` / `Tab` | Navigate menus, choices, and backlog |
| `Left` / `Right` | Toggle switches & adjust volume/speed in Settings |
| `Space` / `Enter` / Click | Select item / reveal line / advance |
| `1`–`4` / Click | Pick dialogue choice directly |
| `U` | Cycle subtitles (`JP+EN` / `JP` / `EN`) |
| `R` | Replay current Japanese voice line |
| `A` / `Ctrl` | Auto-advance (waits for voice) / Skip read text |
| `L` / Scroll Up | Open backlog with voice replay |
| `S` / `F5` / `F9` | Save menu / Quick save / Quick load |
| `M` / `F11` / `Esc` | Mute audio / Fullscreen / Pause menu |

---

## Voice Credits

Character voices synthesized with **VOICEVOX**: `VOICEVOX:青山龍星` (Ren Kurosaki), `VOICEVOX:九州そら` (Mio Shiraishi), `VOICEVOX:麒ヶ島宗麟` (Kenichi Fujimori), `VOICEVOX:No.7` (Saki Aoi & `03:12` tape).

---

## License

Licensed under [MIT](LICENSE). Copyright Praveensenpai ([@Praveensenpai](https://github.com/Praveensenpai)).
