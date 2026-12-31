# /// script
# requires-python = ">=3.11"
# dependencies = []
# ///
"""Pre-generate realistic Japanese voice WAV clips from data/story.vn via VOICEVOX."""

from __future__ import annotations

import json
import shutil
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request
from dataclasses import dataclass
from pathlib import Path

VOICEVOX_URL = "http://127.0.0.1:50021"


@dataclass(frozen=True)
class VoiceConfig:
    speaker_id: int
    speed: float
    intonation: float
    eq_filter: str


BASE_CAST: dict[str, VoiceConfig] = {
    "ren": VoiceConfig(13, 0.98, 1.02, "highpass=f=80"),
    "ren_narrate": VoiceConfig(84, 0.96, 1.04, "highpass=f=80"),
    "kenichi": VoiceConfig(53, 0.98, 1.05, "highpass=f=70,lowshelf=f=180:g=2.5"),
    "mio": VoiceConfig(16, 0.95, 1.04, "highpass=f=95"),
    "saki": VoiceConfig(29, 1.00, 1.04, "highpass=f=100"),
    "tape": VoiceConfig(30, 0.95, 1.02, "highpass=f=420,lowpass=f=2600,acrusher=bits=10:mix=0.22"),
}

LINE_OVERRIDES: dict[str, int] = {
    "w_009": 86,   # Ren whisper: "...What did I do?"
    "s1_open_007": 19,  # Mio hushed confession about spare key
    "cw_004": 19,  # Mio hushed admission about page 14
    "et_005": 19,  # Mio quiet closing line
}

SCENE_FILTERS: dict[str, str] = {
    "none": "",
    "lantern_room": ",aecho=0.8:0.35:45:0.12",
    "cellar": ",aecho=0.8:0.45:70|120:0.20|0.10",
    "radio": ",highpass=f=450,lowpass=f=2600,acompressor=threshold=-20dB:ratio=4",
}


@dataclass(frozen=True)
class LineItem:
    line_id: str
    speaker: str
    is_narrate: bool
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
                items.append(LineItem(pending_id, parts[0], False, parts[1], active_filter,
                                      root / "assets/voice" / f"{pending_id}.wav"))
            pending_id = ""
        elif t.startswith("narrate ") or t.startswith("narrate|"):
            parts = [p.strip() for p in t[7:].split("|")]
            if len(parts) >= 2 and pending_id:
                jp = parts[1] if len(parts) >= 3 else parts[0]
                items.append(LineItem(pending_id, "ren", True, jp, active_filter,
                                      root / "assets/voice" / f"{pending_id}.wav"))
            pending_id = ""
        elif t.startswith(("choice", "goto ", "jump_if ")):
            pending_id = ""
    return items


def voicevox_synth(item: LineItem, raw_wav: Path) -> None:
    key = "ren_narrate" if item.is_narrate else item.speaker
    cfg = BASE_CAST.get(key, BASE_CAST["ren"])
    speaker_id = LINE_OVERRIDES.get(item.line_id, cfg.speaker_id)
    text = item.jp_text.replace("……", "…").strip()

    q_url = f"{VOICEVOX_URL}/audio_query?text={urllib.parse.quote(text)}&speaker={speaker_id}"
    req = urllib.request.Request(q_url, method="POST")
    with urllib.request.urlopen(req, timeout=60) as resp:
        query = json.loads(resp.read())

    query["speedScale"] = cfg.speed
    query["intonationScale"] = cfg.intonation
    if speaker_id == 86:
        query["speedScale"] = 0.90

    s_url = f"{VOICEVOX_URL}/synthesis?speaker={speaker_id}"
    payload = json.dumps(query).encode("utf-8")
    req2 = urllib.request.Request(s_url, data=payload,
                                  headers={"Content-Type": "application/json"}, method="POST")
    with urllib.request.urlopen(req2, timeout=120) as resp2:
        raw_wav.write_bytes(resp2.read())


def postprocess_wav(raw_wav: Path, item: LineItem) -> str | None:
    key = "ren_narrate" if item.is_narrate else item.speaker
    cfg = BASE_CAST.get(key, BASE_CAST["ren"])
    filt = cfg.eq_filter + SCENE_FILTERS.get(item.filter_name, "")
    filt += ",loudnorm=I=-16:TP=-1.5:LRA=9"
    item.out_wav.parent.mkdir(parents=True, exist_ok=True)
    cmd = ["ffmpeg", "-y", "-loglevel", "error", "-i", str(raw_wav),
           "-af", filt, "-ar", "24000", "-ac", "1", "-c:a", "pcm_s16le", str(item.out_wav)]
    res = subprocess.run(cmd, capture_output=True, text=True, check=False)
    if res.returncode != 0:
        return f"ffmpeg failed for {item.line_id}: {res.stderr.strip()}"
    return None


def main(argv: list[str]) -> int:
    force = "--force" in argv
    if shutil.which("ffmpeg") is None:
        print("ffmpeg not found on PATH", file=sys.stderr)
        return 1
    root = Path(__file__).resolve().parent.parent
    items = parse_script_lines(root / "data/story.vn", root)
    if not items:
        print("No voiced lines found.", file=sys.stderr)
        return 1

    print(f"Generating {len(items)} VOICEVOX clips...")
    with tempfile.TemporaryDirectory(prefix="gitou_vv_") as td:
        tmp = Path(td)
        for idx, item in enumerate(items, 1):
            if not force and item.out_wav.exists() and item.out_wav.stat().st_size > 1000:
                continue
            raw_wav = tmp / f"{item.line_id}.raw.wav"
            voicevox_synth(item, raw_wav)
            err = postprocess_wav(raw_wav, item)
            if err:
                print(err, file=sys.stderr)
                return 1
            if idx % 10 == 0 or idx == len(items):
                print(f"  [{idx}/{len(items)}] {item.line_id}")
    print(f"Done: {len(items)} VOICEVOX WAV clips ready in {root / 'assets/voice'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
