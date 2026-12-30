# /// script
# requires-python = ">=3.11"
# dependencies = ["edge-tts"]
# ///
"""Pre-generate Japanese neural voice WAV clips from data/story.vn."""

from __future__ import annotations

import asyncio
import shutil
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from pathlib import Path

import edge_tts


@dataclass(frozen=True)
class VoiceProfile:
    voice: str
    rate: str
    pitch: str
    eq_filter: str


PROFILES: dict[str, VoiceProfile] = {
    "ren": VoiceProfile(
        voice="ja-JP-KeitaNeural",
        rate="-4%",
        pitch="-6Hz",
        eq_filter="highpass=f=85,equalizer=f=220:width_type=o:width=1.2:g=2",
    ),
    "kenichi": VoiceProfile(
        voice="ja-JP-KeitaNeural",
        rate="-10%",
        pitch="-22Hz",
        eq_filter="highpass=f=70,lowshelf=f=180:g=4,equalizer=f=3200:width_type=o:width=1.5:g=-2",
    ),
    "mio": VoiceProfile(
        voice="ja-JP-NanamiNeural",
        rate="-5%",
        pitch="-6Hz",
        eq_filter="highpass=f=100,equalizer=f=2800:width_type=o:width=1.2:g=1.5",
    ),
    "saki": VoiceProfile(
        voice="ja-JP-NanamiNeural",
        rate="+5%",
        pitch="+12Hz",
        eq_filter="highpass=f=120,treble=g=2",
    ),
    "tape": VoiceProfile(
        voice="ja-JP-NanamiNeural",
        rate="-2%",
        pitch="+4Hz",
        eq_filter="highpass=f=420,lowpass=f=2700,acrusher=bits=10:mix=0.25",
    ),
}

SCENE_FILTERS: dict[str, str] = {
    "none": "",
    "lantern_room": ",aecho=0.8:0.35:45:0.14",
    "cellar": ",aecho=0.8:0.45:70|120:0.22|0.12",
    "radio": ",highpass=f=450,lowpass=f=2600,acompressor=threshold=-20dB:ratio=4",
}


@dataclass(frozen=True)
class LineItem:
    line_id: str
    speaker: str
    jp_text: str
    filter_name: str
    out_wav: Path


def parse_script_lines(script_path: Path, root: Path) -> list[LineItem]:
    items: list[LineItem] = []
    pending_id = ""
    active_filter = "none"
    for raw in script_path.read_text(encoding="utf-8").splitlines():
        t = raw.strip()
        if not t or t.startswith("//"):
            continue
        if t.startswith("# "):
            pending_id = t[2:].strip()
            continue
        if t.startswith("@filter "):
            active_filter = t[8:].strip() or "none"
            continue
        if t.startswith("say "):
            parts = [p.strip() for p in t[4:].split("|")]
            if len(parts) >= 3 and pending_id:
                items.append(
                    LineItem(
                        line_id=pending_id,
                        speaker=parts[0],
                        jp_text=parts[1],
                        filter_name=active_filter,
                        out_wav=root / "assets/voice" / f"{pending_id}.wav",
                    )
                )
            pending_id = ""
        elif t.startswith("narrate ") or t.startswith("narrate|"):
            rest = t[7:]
            parts = [p.strip() for p in rest.split("|")]
            if len(parts) >= 2 and pending_id:
                jp = parts[1] if len(parts) >= 3 else parts[0]
                items.append(
                    LineItem(
                        line_id=pending_id,
                        speaker="ren",
                        jp_text=jp,
                        filter_name=active_filter,
                        out_wav=root / "assets/voice" / f"{pending_id}.wav",
                    )
                )
            pending_id = ""
        elif t.startswith("choice") or t.startswith("goto ") or t.startswith("jump_if "):
            pending_id = ""
    return items


async def synth_one(item: LineItem, tmp_dir: Path, sem: asyncio.Semaphore, force: bool) -> str | None:
    if not force and item.out_wav.exists() and item.out_wav.stat().st_size > 1000:
        return None
    profile = PROFILES.get(item.speaker, PROFILES["ren"])
    mp3_path = tmp_dir / f"{item.line_id}.mp3"
    async with sem:
        comm = edge_tts.Communicate(
            item.jp_text,
            voice=profile.voice,
            rate=profile.rate,
            pitch=profile.pitch,
        )
        await comm.save(str(mp3_path))

    filt = profile.eq_filter + SCENE_FILTERS.get(item.filter_name, "")
    filt += ",loudnorm=I=-16:TP=-1.5:LRA=9"
    item.out_wav.parent.mkdir(parents=True, exist_ok=True)
    cmd = [
        "ffmpeg",
        "-y",
        "-loglevel",
        "error",
        "-i",
        str(mp3_path),
        "-af",
        filt,
        "-ar",
        "24000",
        "-ac",
        "1",
        "-c:a",
        "pcm_s16le",
        str(item.out_wav),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        return f"ffmpeg failed for {item.line_id}: {res.stderr.strip()}"
    return None


async def run(root: Path, force: bool) -> int:
    if shutil.which("ffmpeg") is None:
        print("ffmpeg not found on PATH", file=sys.stderr)
        return 1
    script_path = root / "data/story.vn"
    items = parse_script_lines(script_path, root)
    if not items:
        print("No voiced lines found.", file=sys.stderr)
        return 1

    print(f"Generating/checking {len(items)} Japanese voice clips...")
    sem = asyncio.Semaphore(4)
    with tempfile.TemporaryDirectory(prefix="fb_voices_") as td:
        tmp_dir = Path(td)
        results = await asyncio.gather(*(synth_one(it, tmp_dir, sem, force) for it in items))
    errors = [r for r in results if r is not None]
    if errors:
        for e in errors:
            print(e, file=sys.stderr)
        return 1
    print(f"Done: {len(items)} WAV clips ready in {root / 'assets/voice'}")
    return 0


def main(argv: list[str]) -> int:
    force = "--force" in argv
    root = Path(__file__).resolve().parent.parent
    return asyncio.run(run(root, force))


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
