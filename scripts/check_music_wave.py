"""Compare FMOD and SDL music envelopes and burst commands, without saving PCM."""
import argparse
import re
from pathlib import Path

import numpy as np


def load(path, native, layer):
    log = path.read_text(encoding="utf-8", errors="replace")
    if ("PvZ replay completed" not in log or f"AudioSeam Audit: native={int(native)} " not in log
            or re.search(r"timed out|Unhandled guest|\[critical\]|access violation", log, re.I)):
        raise ValueError(f"{path}: replay or backend check failed")
    samples = []
    for frame, values in re.findall(r"PvZ wave RMS (\d+):([^\r\n]+)", log):
        samples.extend(map(float, values.split()))
        if len(samples) * 240 != int(frame):
            raise ValueError(f"{path}: discontinuous RMS trace")
    signal = np.asarray(samples)
    if not len(signal) or not np.isfinite(signal).all():
        raise ValueError(f"{path}: invalid RMS trace")
    edges = re.findall(rf"PvZ wave layer {layer} active (true|false) step (\d+) frame (\d+)", log)
    if not edges or edges[0][0] != "true":
        raise ValueError(f"{path}: layer {layer} never started")
    start = int(edges[0][2]) // 240
    if layer == 3:
        request = re.findall(r"PvZ wave request step (\d+)", log)
        if (len(request) != 1 or len(edges) != 2 or edges[1][0] != "false"
                or int(edges[1][1]) - int(edges[0][1]) != 2000):
            raise ValueError(f"{path}: unexpected night burst or fade")
        delay = int(edges[0][1]) - int(request[0])
    else:
        delay = int(edges[0][1])
    return signal, start, delay


def compare(reference, candidate, layer):
    a, left, ref_delay = load(reference, False, layer)
    b, right, delay = load(candidate, True, layer)
    # 5 ms bins, smoothed over 25 ms. Search up to one second on each
    # side of the logged volume change, independent of game startup time.
    def window(signal, index, length):
        data = signal[index:index + length]
        if index < 0 or len(data) != length:
            raise ValueError("Incomplete burst recording")
        return np.sqrt(np.convolve(data ** 2, np.ones(5) / 5, mode="valid"))

    def match(seconds, duration):
        x = window(a, left + seconds * 200, duration * 200)
        y = window(b, right + seconds * 200 - 200, duration * 200 + 400)
        y = np.lib.stride_tricks.sliding_window_view(y, len(x))
        x -= x.mean()
        scores = (y * x).mean(axis=1) / (x.std() * y.std(axis=1) + 1e-14)
        peak = int(scores.argmax())
        return scores[peak], (peak - 200) * 5

    print(f"Layer {layer} activation (steps): FMOD {ref_delay}, native {delay}")
    windows = [(-7, 6), (0, 4), (4, 4), (8, 12)]
    if layer == 3:
        windows += [(20, 4), (0, 24)]
    else:
        windows += [(0, 20)]
    results = [match(*item) for item in windows]
    for (start, length), (score, lag) in zip(windows, results):
        print(f"{start:3}..{start+length:2} s: r={score:.4f}, lag={lag:+d} ms")
    # Relative lag cancels the backend's common output latency. A high
    # score in the middle alone can hide a shifted drum entrance.
    drift = abs(results[0][1] - results[3][1])
    if abs(delay - ref_delay) > 5 or drift > 50 or results[-1][0] < .90 or results[1][0] < .80:
        raise ValueError(f"Wave mismatch: activation delta {delay-ref_delay} steps, relative lag {drift} ms")
    print(f"PASS: relative lag {drift} ms")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("fmod", type=Path)
    parser.add_argument("native", type=Path)
    parser.add_argument("--last-stand", action="store_true")
    args = parser.parse_args()
    compare(args.fmod, args.native, 4 if args.last_stand else 3)
