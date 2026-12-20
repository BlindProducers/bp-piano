import subprocess
import sys
from pathlib import Path

import numpy as np
import soundfile as sf
from music import note, piece, render

plugin = Path(
    sys.argv[1] if len(sys.argv) > 1 else "build-bp/VST3/Release/BP Piano.vst3"
).resolve()


def run(e, seconds, rate=48000, block=128, double=False, check_state=False):
    ev = sorted(e + [(seconds, 0, 0, 0)], key=lambda e: e[0])
    midi = "".join(f"{round(t * rate)} {c} {k} {v:.5f}\n" for t, c, k, v in ev)
    cmd = ["build-bp/host", str(plugin), str(rate), str(block)] + (
        ["double"] if double else []
    )
    if check_state:
        cmd.append("legacy")
    buf = subprocess.check_output(cmd, input=midi.encode())
    y = np.frombuffer(buf, dtype="f").reshape(-1, 2)
    assert (
        len(y) == round(rate * seconds) and np.isfinite(y).all() and np.max(abs(y)) < 1
    )
    return y


def level(x):
    return np.sqrt(np.mean(x * x))


def test():
    dry = [(0, 3, i, 0) for i in [5, 7, 8]]
    notes = [(0.01, 1, 60, 90), (0.21, 2, 60, 55)]

    def held(cc=13, v=0, t=0.1):
        a = run(dry + notes + [(t, 3, cc, v)], 1.2)
        return level(a[24000:36000])

    a, b, c = held(), held(v=32), held(v=100)
    print("Release level, half pedal, sustain", a, b, c)
    assert a < b < c and c > 20 * a
    assert held(14, 100) > a * 20 and held(14, 100, 0.001) < a * 1.1
    # A quiet repeat must leave the louder vibration audible. Lift the
    # pedal while the second key is held, then release the key.
    loud_c = dry + [(0.01, 3, 13, 100), (0.1, 1, 60, 127), (0.3, 2, 60, 64)]
    reference = run(loud_c, 2.6)
    repeated = run(loud_c + [(0.8, 1, 60, 16), (1.4, 3, 13, 0), (2.0, 2, 60, 64)], 2.6)
    assert level((repeated - reference)[38400:43200]) > 0.001
    for t in (1.2, 1.8):
        window = slice(round(48000 * t), round(48000 * (t + 0.1)))
        assert 0.8 < level(repeated[window]) / level(reference[window]) < 1.25
    assert level(repeated[-4800:]) < 0.01 * level(reference[-4800:])
    print("Sustained repeat and shared damper OK")
    assert level(run(dry + [(0, 3, 15, 100)] + notes, 0.25)) < level(
        run(dry + notes, 0.25)
    )
    silent = run(dry + [(0.1, 1, 20, 127), (0.1, 1, 109, 127)], 1)
    assert not silent.any()
    plain = run(dry + notes, 1)
    tonal = run(dry + [(0, 3, 6, 0)] + notes, 1)
    print(
        "Attack difference RMS and post-attack peak error",
        level((plain - tonal)[500:2800]),
        abs(plain[7800:] - tonal[7800:]).max(),
    )
    assert (
        level((plain - tonal)[500:2800]) > 0.001
        and abs(plain[7800:] - tonal[7800:]).max() < 1.0e-6
    )
    # Measure the balanced dry fortissimo C4 onset at 0 dB. Second differences expose a
    # loss of treble even if the total energy of the strike stays the same.
    onset_events = dry + [(0, 1, 60, 127)]
    strike = run([(0, 3, 0, 0)] + onset_events, 0.01)
    np.testing.assert_allclose(
        run(onset_events, 0.01), strike * 10 ** (2 / 20), atol=1e-6
    )
    edge = np.diff(strike[96:240], n=2, axis=0)
    onset = 20 * np.log10([level(strike[:96]), level(edge)])
    np.testing.assert_allclose(onset, [-55.39, -52.90], atol=1)
    print("C4 onset and treble check", onset)
    print("Sostenuto latch, soft pedal, keyboard boundaries and attack modes OK")
    pedal = [(0.01, 3, 13, 100), (0.32, 3, 13, 0)]
    assert level(run(pedal, 1)) > 1e-6
    assert not run([(0, 3, 7, 0)] + pedal, 1).any()
    # Damper contact waits for both the key and the pedal. The top octave
    # has no dampers, even with the mechanical level turned up.
    for k in (48, 96):
        events = pedal + [(0.04, 1, k, 95), (0.12, 2, k, 60)]
        damper = run([(0, 3, 38, 150)] + events, 0.8) - run(events, 0.8)
        assert not damper[:15360].any()
        assert bool(level(damper) > 1e-6) == (k == 48)
    # Check the four direct signals and their common stereo axis before FX.
    assert not run([(0, 3, 43, 0)] + notes, 1).any()
    for mic in range(43, 47):
        pickup = dry + [(0, 3, 43, 0), (0, 3, mic, 100)] + notes
        stereo = run(pickup, 0.6)
        mono = run([(0, 3, 48, 90)] + pickup, 0.6)
        reverse = run([(0, 3, 48, 180)] + pickup, 0.6)
        assert level(mono) > 0.4 * level(plain)
        np.testing.assert_array_equal(mono[:, 0], mono[:, 1])
        np.testing.assert_allclose(reverse, stereo[:, ::-1], atol=1e-6)
    print("Damper timing, mic levels and orientation OK")
    # Voicing uses parameter IDs on both sides of the 32-bit boundary.
    strike = dry + [(0, 1, 60, 100)]
    clean = run(strike, 0.8)

    def brightness(y):
        return level(np.diff(y, n=2, axis=0)) / level(y)

    for control, value in [(30, 200), (31, 0), (32, 100), (33, 100), (34, 100)]:
        voiced = run([(0, 3, control, value)] + strike, 0.8)
        assert level(voiced - clean) > 0.01 * level(clean)
        if control in (31, 32):
            assert brightness(voiced) < brightness(clean)
        if control == 33:
            assert brightness(voiced) > brightness(clean)
    print("Unison, lid, felt, wear and soundboard OK")
    # Compare identical short strikes across the last damper. Check both
    # the level drop and the stereo position at the start of each note.
    def tap(key):
        x = run([(0, 1, key, 95), (0.08, 2, key, 64)], 1.6)
        start = x[:3840]
        balance = 20 * np.log10(level(start[:, 1]) / level(start[:, 0]))
        frames = np.sqrt(np.mean(x.reshape(-1, 960, 2) ** 2, axis=(1, 2)))
        decay = (np.flatnonzero(frames > frames.max() * 0.01)[-1] + 1) * 0.02
        return balance, decay

    e, f = tap(88), tap(89)
    assert abs(e[0] - f[0]) < 2 and abs(e[1] - f[1]) < 0.35
    assert 0.5 < min(e[1], f[1]) and max(e[1], f[1]) < 1.3
    # A full chord at velocity 100 should stay linear. At maximum velocity,
    # check that peak protection only catches short peaks.
    keys = (36, 43, 48, 52, 55, 60, 64, 67, 72, 76)
    assert np.max(abs(run([(0, 1, k, 100) for k in keys], 0.3))) < 0.84
    hard = run([(0, 1, k, 127) for k in keys], 0.3)
    assert np.max(abs(hard)) <= 0.991
    assert np.mean(np.max(abs(hard), axis=1) > 0.84) < 0.04
    bass = dry + [(0, 1, 24, 100)]
    assert level(run(bass, 1) - run([(0, 3, 30, 200)] + bass, 1)) > 0.001
    wide = [(0, 3, 92, 1)]
    np.testing.assert_array_equal(run(bass, 1), run(wide + bass, 1))
    for control, maximum in [(11, 150), (30, 200)]:
        played = [(0, 3, control, maximum)] + bass
        assert level(run(played, 1) - run(wide + played, 1)) > 0.001
    print("Treble release, stereo position, chord headroom and wide tuning OK")
    # Isolate key returns. Slow lifts should be silent and identical MIDI
    # releases should sometimes be quiet even with the sustain pedal down.
    def returns(speed):
        e = [(0, 3, 5, 0), (0, 3, 8, 0), (0, 3, 93, 1), (0, 3, 39, 0), (0.05, 3, 13, 100)]
        for i in range(12):
            e += [(i * 0.5, 1, 60, 79), (i * 0.5 + 0.35, 2, 60, speed)]
        x = run(e, 6) - run([(0, 3, 7, 0)] + e, 6)
        return np.max(abs(x.reshape(12, -1)), axis=1)

    assert not returns(18).any()
    peaks = returns(64)
    assert 1 < np.count_nonzero(peaks) < len(peaks)
    assert np.ptp(peaks[peaks > 0]) > 1e-5
    # Changing the model under sustain must not retrigger or silence the note.
    held_note = dry + [(0, 3, 13, 100)] + notes
    sounds = [run(held_note + [(0, 3, 84, i)], 0.65) for i in range(3)]
    for i, sound in enumerate(sounds):
        assert all(level(sound - other) > 0.001 for other in sounds[:i])
        changed = run(held_note + [(0, 3, 84, i), (0.32, 3, 84, (i + 1) % 3)], 0.65)
        assert np.array_equal(sound[:15360], changed[:15360])
        assert level(changed[20000:]) > 0.001
    # Compare the action alone at two strike velocities, including key return.
    def felt_action(v):
        events = [(0, 3, 84, 2), (0, 3, 8, 0), (0, 1, 60, v), (0.25, 2, 60, 60)]
        return run(events, 0.6) - run([(0, 3, 7, 0)] + events, 0.6)

    soft, loud = felt_action(16), felt_action(100)
    for window in (slice(0, 2400), slice(12000, 20000)):
        assert 0 < level(soft[window]) < 0.05 * level(loud[window])
    print("Three piano models, felt action and held notes across model changes OK")
    # The first dotted eighth should follow the host tempo. A dry render
    # isolates the echo without relying on the sound of the piano attack.
    for tempo in (90, 150):
        echo = run(dry + notes + [(0, 4, 0, tempo), (0, 3, 70, 60)], 1) - plain
        start = np.flatnonzero(abs(echo[:, 0]) > 1e-6)[0]
        assert abs(start / 48000 - (0.01 + 45 / tempo)) < 0.001
    # Feedback repeats the whole pair. Width reverses the order without
    # changing the echo times or the dry signal.
    hit = [(0, 3, 7, 0), (0, 3, 8, 0), (0.01, 1, 69, 84), (0.05, 2, 69, 50)]
    original = run(hit, 1.4)
    pair = hit + [(0, 3, i, v) for i, v in [(70, 80), (85, 0), (72, 400), (73, 0), (75, 1)]]
    left = run(pair, 1.4) - original
    right = run(pair + [(0, 3, 86, -100)], 1.4) - original
    np.testing.assert_allclose(left, right[:, ::-1], atol=1e-6)
    assert level(left[19500:22000, 0]) > 0.001 and level(left[:38000, 1]) < 1e-6
    assert level(left[39000:42000, 1]) > 0.001 and level(left[58200:, 0]) < 1e-6
    # At 180 BPM a 3/4 bar lasts one second. Exclude the short crossfade.
    bar = hit + [(0, 4, 0, 180), (0, 5, 3, 4), (0, 3, 88, 100), (0, 3, 89, 0)]
    reverse = run(bar, 2, block=257)
    assert not reverse[:48000].any()
    forward = run(hit, 1, block=257)
    np.testing.assert_allclose(reverse[48200:], forward[::-1][200:], atol=1e-6)
    # A long return must survive the old five-second tail limit.
    ambient = run(dry + [(0, 3, 8, 80), (0, 3, 60, 7)] + notes, 8)
    assert level(ambient[-48000:]) > 1e-6
    print("Delay sync, reverse bar and extended reverb tail OK")
    # Exercise continuous parameters at the midpoint of their range.
    effects = [(0, 3, i, {20: 1.3, 21: 9.5, 26: 410}.get(i, 50)) for i in range(16, 30)]
    # Surface noise can run without MIDI, including after the piano goes idle.
    for source in (18, 19, 23):
        noise = [(0, 3, source, 60)]
        assert level(run(noise, 1)[12000:]) > 1e-5
    noise = [(0, 3, 18, 50)]
    continuous = run(noise, 1)
    assert np.array_equal(run(noise + [(0, 3, 94, 50)], 1), continuous * 0.5)
    assert not run(noise + [(0, 3, 94, 100)], 1).any()
    assert not run([(0, 3, 23, 80), (0, 3, 59, 0)], 1).any()
    bed = run(noise + dry + notes + [(8, 3, 94, 100)], 9)
    assert level(bed[7 * 48000:8 * 48000]) > 1e-4 and not bed[-12000:].any()
    effects.append((0, 3, 94, 100))
    assert not run(effects, 0.25).any()
    voicing = [(0, 3, i, 100 if i == 30 else 50) for i in range(30, 35)]
    voicing += [
        (0, 3, i, 100 if i < 42 else 90 if i == 48 else 50) for i in range(35, 50)
    ]
    deck = [(0, 3, i, {50: 1, 53: 0}.get(i, 50)) for i in range(50, 60)]
    # Tape bypass includes pitch motion and tape hiss. Vinyl stays independent.
    bypass = [(0, 3, 59, 0)] + [(0, 3, i, 75) for i in [16, 17, 23, 51, 52, 55, 58]]
    vinyl = [(0, 3, 18, 30)] + notes
    assert np.array_equal(run(bypass + vinyl, 1), run(vinyl, 1))
    original = run(notes, 1)
    driven = run([(0, 3, 51, 100)] + notes, 1)
    assert level(driven - original) > 0.001
    assert np.max(abs(driven)) < np.max(abs(original))
    print("Tape bypass, independent vinyl and saturation OK")
    voicing += deck
    wet = run(effects + voicing + notes, 2.5, double=True, check_state=True)
    assert np.array_equal(wet, run(effects + voicing + notes, 2.5))
    assert level(wet[-4800:]) < 1e-5
    for setting in effects[:4] + [effects[7]]:
        assert level(run(dry + [setting] + notes, 1) - plain) > 1e-5
    print("FX, idle silence, tail fade and older project recall OK")
    spatial = [
        (0, 3, i, v)
        for i, v in [
            (60, 8),
            (62, 18),
            (66, 35),
            (70, 34),
            (75, 1),
            (86, -90),
            (87, 120),
            (76, 44),
            (79, 35),
            (81, 40),
            (83, 87),
        ]
    ]
    for rate, block in [
        (44100, 32),
        (48000, 128),
        (88200, 257),
        (96000, 512),
        (192000, 1024),
    ]:
        e = effects + voicing + spatial + [(0.012, 3, 13, 100), (1.2, 3, 13, 0)]
        for i, k in enumerate(range(21, 109)):
            note(e, 0.02 + i * 0.01, k, 35 + i, 0.12)
        x = run(e, 2, rate, block)
        assert not x[: round(0.012 * rate)].any()
        assert np.array_equal(x, run(e, 2, rate, block, True))
        assert level(x) > 0.01
        print(rate, block, "all keys, both bus precisions, peak", abs(x).max())
    loud = [
        (0, 3, i, x)
        for i, x in [
            (0, 12),
            (1, 50),
            (2, 100),
            (3, 180),
            (5, 200),
            (8, 100),
            (9, 150),
            (12, 135),
            (13, 100),
        ]
    ]
    for i in range(270):
        note(loud, i * 0.004, 21 + i % 88, 127, 0.23)
    y = run(loud, 2.8)
    print("Voice stealing stress peak", abs(y).max())
    e, length = piece()
    x = run(e, length)
    y = render(e, length)
    print("Host and engine peak difference", abs(x - y).max())
    assert abs(x - y).max() < 0.0001
    Path("previews").mkdir(exist_ok=True)
    for name, y in [
        ("Evening", x),
        ("Strings", run([(0, 3, 6, 0), (0, 3, 7, 0)] + e, length)),
    ]:
        sf.write("previews/" + name + ".wav", y, 48000, subtype="PCM_24")
    keys = []
    for i, k in enumerate([33, 48, 60, 69, 78, 89, 101, 108]):
        note(keys, i * 2, k, 90, 1.56)
    for i, v in enumerate([22, 38, 54, 70, 86, 102, 118, 127]):
        note(keys, 16 + i * 0.7, 60, v, 0.43)
    sf.write("previews/Keys.wav", run(keys, 23), 48000, subtype="PCM_24")
    print("Passed")


if __name__ == "__main__":
    test()
