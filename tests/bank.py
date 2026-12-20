"""Render project states captured from the factory menu by editor_test."""

from pathlib import Path
import subprocess
import sys

import numpy as np
import soundfile as sf
from music import piece

plugin = str(Path(sys.argv[1]).resolve())
folder = Path(sys.argv[2])
events, duration = piece()
score = sorted(events + [(duration, 0, 0, 0)], key=lambda e: e[0])
midi = "".join(f"{round(t * 48000)} {c} {k} {v:.5f}\n" for t, c, k, v in score)
presets = {}
for path in Path("presets").glob("*.bppreset"):
    header, *rows = path.read_text().splitlines()
    end = {"BP Piano 1": 92, "BP Piano 2": 93, "BP Piano 3": 94, "BP Piano 4": 95}[header]
    values = {int(i): float(v) for i, v in (row.split() for row in rows)}
    assert len(rows) == len(values) == end - 3 and set(values) == set(range(end)) - {13, 14, 15}
    for i in range(end, 95):
        values[i] = 1.0 if i == 94 else 0.0
    key = np.array([values[i] for i in sorted(values)], dtype="<f4").tobytes()
    presets[key] = path.stem

levels = []
for i in range(len(presets)):
    state = folder / f"{i}.state"
    name = presets.pop(state.read_bytes()[4:-4])
    cmd = ["build-bp/host", plugin, "48000", "128", "float"]
    buf = subprocess.check_output(cmd + [str(state)], input=midi.encode())
    if name == "Concert Grand":
        assert buf == subprocess.check_output(cmd, input=midi.encode())
    audio = np.frombuffer(buf, dtype="f").reshape(-1, 2)
    peak = np.max(abs(audio))
    assert np.isfinite(audio).all() and 0 < peak < 1
    rms = 10 * np.log10(np.mean(audio**2))
    print(f"{name:20s} RMS {rms:.2f} dBFS   Peak {20 * np.log10(peak):.2f} dBFS", flush=True)
    levels.append(rms)
    sf.write(folder / (name + ".wav"), audio, 48000, subtype="PCM_24")
assert not presets and np.ptp(levels) < 1.5
