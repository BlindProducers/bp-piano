"""Compare two actual VST3 bundles with the same offline host."""

from pathlib import Path
from statistics import median
import subprocess
import sys
import numpy as np
from music import note

plugins = [str(Path(p).resolve()) for p in sys.argv[1:]]
if len(plugins) != 2:
    raise SystemExit("Pass the reference and candidate VST3 paths.")


def render(events, duration, rate=48000, block=128, double=False, bench=False):
    score = sorted(events + [(duration, 0, 0, 0)], key=lambda e: e[0])
    midi = "".join(f"{round(t * rate)} {c} {k} {v}\n" for t, c, k, v in score)

    def run(i):
        cmd = [
            "build-bp/host",
            plugins[i],
            str(rate),
            str(block),
            "double" if double else "float",
        ]
        if bench:
            cmd.append("bench")
        return subprocess.check_output(cmd, input=midi.encode())

    if bench:
        results = [[], []]
        for trial in range(5):
            for i in [trial % 2, 1 - trial % 2]:
                results[i].append(float(run(i)))
        print("median CPU % of one core", *(round(median(r), 4) for r in results))
        return
    a, b = [np.frombuffer(run(i), dtype="f") for i in range(2)]
    assert a.size == b.size == 2 * round(rate * duration) and np.any(a)
    err = a.astype(float) - b
    print(
        rate,
        block,
        "double" if double else "float",
        "peak",
        abs(err).max(),
        "RMS",
        np.sqrt(np.mean(err**2)),
        "different samples",
        np.count_nonzero(err),
    )
    assert np.array_equal(a, b)


def params(**values):
    return [(0, 3, int(k[1:]), v) for k, v in values.items()]


fx = params(
    p8=44,
    p16=30,
    p17=23,
    p18=4,
    p19=9,
    p23=6,
    p35=32,
    p37=26,
    p38=40,
    p44=30,
    p45=50,
    p46=20,
    p47=38,
    p48=54,
    p50=1,
    p51=48,
    p52=31,
    p53=-12,
    p54=23,
    p55=17,
    p56=30,
    p57=65,
    p58=55,
    p60=8,
    p66=26,
    p70=34,
    p73=0,
    p75=1,
    p76=32,
    p79=26,
    p81=44,
    p86=-80,
    p87=240,
    p88=31,
    p89=3,
    p90=190,
    p91=6000,
)
pedals = [
    (0.113, 3, 13, 100),
    (0.423, 3, 14, 100),
    (0.751, 3, 15, 73),
    (0.937, 3, 13, 32),
    (1.123, 3, 13, 0),
    (1.302, 3, 14, 0),
    (1.546, 3, 15, 0),
]
for j, v in enumerate([99, 7, 24, 46, 74, 108, 127]):
    note(pedals, 0.013 + j * 0.23, 60, v, 0.164)
automation = [
    (0, 4, 0, 131),
    (0, 5, 7, 8),
    (0.263, 3, 85, 0),
    (0.267, 3, 72, 194),
    (0.368, 3, 86, 80),
    (0.511, 3, 73, 53),
    (0.512, 3, 73, 24),
    (0.611, 3, 85, 1),
    (0.765, 3, 71, 5),
    (0.859, 3, 89, 0),
    (0.93, 4, 0, 83),
    (1.15, 3, 9, 65),
    (1.322, 3, 0, -8),
    (1.3225, 3, 0, -4),
    (1.71, 3, 60, 4),
    (2.035, 3, 84, 1),
]
for model in range(3):
    score = params(p84=model) + pedals
    print("model", model, "pedals, repeated strikes")
    render(score, 3)
    print("model", model, "mic mix, FX and automation")
    render(fx + score + automation, 5, 48000, 257)
    render(fx + score + automation, 4, 96000, 512, True)
print("44.1 kHz, small blocks")
render(fx + pedals + automation, 4, 44100, 32)
dense = params(p13=100, p84=1)
for j in range(48):
    note(dense, 0.011 + j * 0.018, 30 + j, 56 + j % 26, 0.21)
print("48 sustained notes, all reverb algorithms and model changes")
spaces = [(index * 0.6087, 3, 60, index) for index in range(9)]
render(dense + fx + spaces + [(2.221, 3, 84, 2), (3.611, 3, 84, 0)], 6)
print("Idle transport, pedal action and restart after tail")
wake = [
    (0, 4, 0, 123),
    (0, 5, 4, 4),
    (0, 3, 88, 58),
    (0, 3, 89, 2),
    (1.543, 3, 13, 35),
    (1.557, 3, 13, 90),
    (1.599, 3, 13, 0),
    (1.613, 1, 69, 80),
    (1.701, 2, 69, 48),
    (10.893, 1, 45, 103),
    (11.271, 2, 45, 63),
]
render(wake, 13, 48000, 257)
for title, score in [
    ("Idle", []),
    ("48 sustained notes", dense),
    ("48 sustained notes with FX", dense + fx),
]:
    print(title, "48 kHz, 128 frames")
    render(score, 6, bench=True)
