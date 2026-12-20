import subprocess

import numpy as np

rng = np.random.default_rng(1284)


def render(events, length, rate=48000, exe="build-bp/render"):
    ev = sorted(events + [(length, 0, 0, 0)], key=lambda e: e[0])
    midi = "".join(f"{round(t * rate)} {c} {k} {v:.5f}\n" for t, c, k, v in ev)
    p = subprocess.run(
        [exe, str(rate)], input=midi.encode(), stdout=subprocess.PIPE, check=True
    )
    y = np.frombuffer(p.stdout, dtype="f").reshape(-1, 2)
    return y


def note(e, t, k, v, d):
    e.extend([(t, 1, k, v), (t + d, 2, k, 57)])


def piece():
    e = []
    # Original 12/8 miniature, rubato and small hand offsets.
    bars = [
        ([38, 45, 52, 54, 57, 64], [69, 0, 0, 73, 71, 0, 69, 66, 0, 64, 0, 0], 64),
        ([35, 42, 49, 54, 57, 62], [66, 0, 0, 0, 64, 66, 69, 0, 0, 62, 0, 0], 62),
        ([31, 38, 47, 50, 54, 59], [62, 0, 66, 71, 0, 0, 73, 74, 0, 76, 0, 0], 72),
        ([33, 40, 47, 50, 52, 57], [73, 0, 0, 71, 0, 69, 64, 0, 0, 0, 0, 0], 64),
        ([30, 37, 45, 50, 54, 61], [69, 0, 73, 76, 0, 78, 81, 0, 0, 78, 76, 0], 82),
        ([31, 38, 45, 47, 54, 59], [74, 0, 0, 71, 0, 74, 78, 0, 0, 76, 74, 0], 83),
        ([28, 35, 42, 47, 50, 55], [71, 0, 0, 69, 67, 0, 66, 64, 0, 62, 0, 0], 73),
        ([33, 40, 47, 49, 52, 57], [64, 0, 0, 0, 0, 61, 62, 0, 64, 69, 0, 0], 65),
        ([26, 33, 45, 50, 54, 61], [66, 0, 0, 0, 64, 0, 62, 0, 0, 0, 0, 0], 54),
    ]
    time = 0.12
    for b, (arp, mel, dyn) in enumerate(bars):
        step = [0.212, 0.204, 0.195, 0.214, 0.189, 0.19, 0.201, 0.226, 0.275][b]
        e.extend([(time - 0.016, 3, 13, 0), (time + 0.093, 3, 13, 100)])
        for i, k in enumerate(arp + arp[-2:1:-1] + arp[1:4]):
            if b == 8 and i >= 6:
                break
            note(
                e,
                time + step * i + rng.uniform(-0.01, 0.01),
                k,
                dyn * (0.92 if i == 0 else 0.7) + rng.normal(0, 3),
                step * 1.78,
            )
        for i, k in enumerate(mel):
            if k:
                d = next((j - i for j in range(i + 1, 12) if mel[j]), 12 - i)
                t = time + i * step + 0.021 + rng.uniform(-0.014, 0.014)
                note(e, t, k, dyn + 7 + rng.normal(0, 3), step * (d - 0.09))
                if i % 3 == 0 and 4 <= b <= 7:
                    note(e, t - 0.014, k - 12, dyn - 9, step * (d - 0.12))
        time += 12 * step
    e.append((time + 0.6, 3, 13, 0))
    return e, time + 3
