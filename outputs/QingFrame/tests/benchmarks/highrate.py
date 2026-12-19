"""Verify 30 fps interpolation against independently rendered, high-rate frames.

Uses the same optional, test-only packages as game.py. The program runs only
on the deterministic synthetic clips it generates in a fresh directory.
"""
import argparse
import csv
import os
from pathlib import Path
import subprocess

import av
import numpy as np
from game import Renderer, encode, draw_instruments


WIDTH, HEIGHT, COUNT = 960, 540, 30
CASES = ("flick", "pitch", "close", "whip", "dash", "lanes")


def render_one(renderer, case, time):
    image = renderer.render(case, time, not renderer.detailed)
    if renderer.detailed:
        draw_instruments(image, case, int(2 * time), WIDTH, HEIGHT)
    return image


def scene_set():
    for detailed in (False, True):
        renderer = Renderer(WIDTH, HEIGHT, detailed)
        cases = CASES[3:] if detailed else CASES[:3]
        for case in cases:
            yield renderer, case


def decoded(path):
    with av.open(str(path)) as c:
        c.streams.video[0].thread_count = 2
        for frame in c.decode(video=0):
            yield frame.time, frame.to_ndarray(format="rgb24")


def score(rgb, reference):
    diff = np.abs(rgb - reference)
    err = (diff[:, :, 0] + 2 * diff[:, :, 1] + diff[:, :, 2]) * .25
    return err.mean(), (err > 35).mean() * 100


def grade(folder, fps):
    scores = []
    with (folder / "phases.csv").open("x", newline="", encoding="utf8") as report:
        out = csv.writer(report)
        out.writerow(("case", "frame", "phase", "mae", "over35_percent", "nearest_mae", "nearest_over35_percent"))
        for renderer, case in scene_set():
            src = [p for _, p in decoded(folder / "test-clips" / "inputs" / (case + ".mp4"))]
            assert len(src) == COUNT
            path, = (folder / "test-clips" / "converted" / case).glob("*.mp4")
            local = []
            count = 0
            for index, (time, rgb) in enumerate(decoded(path)):
                count += 1
                assert abs(time - index / fps) < .0003 and rgb.shape == (HEIGHT, WIDTH, 3)
                left, part = divmod(index * COUNT, fps)
                if not part or left + 1 >= COUNT:
                    continue
                phase = part / fps
                reference = np.asarray(render_one(renderer, case, left + phase), dtype=np.int16)
                nearest = src[left + int(2 * part > fps)]
                values = (*score(rgb, reference), *score(nearest, reference))
                out.writerow((case, index, phase, *values))
                local.append(values)
            assert count == fps and local
            print(case, len(local), np.mean(local, axis=0).round(3), flush=True)
            scores.extend(local)
    print(fps, len(scores), "interpolation and nearest, error and % above 35", np.mean(scores, axis=0).round(3), flush=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path, help="new, empty benchmark directory")
    parser.add_argument("--tests", type=Path, required=True, help="built QingFrameTests.exe")
    parser.add_argument("--fps", type=int, default=120)
    args = parser.parse_args()
    if not 31 <= args.fps <= 240:
        parser.error("Choose a target between 31 and 240.")
    binary = args.tests.resolve(strict=True)
    folder = args.directory.resolve()
    if folder.exists() and any(folder.iterdir()):
        parser.error("Choose a new, empty directory.")
    inputs = folder / "test-clips" / "inputs"
    inputs.mkdir(parents=True)
    for renderer, case in scene_set():
        frames = (render_one(renderer, case, i) for i in range(COUNT))
        encode(inputs / (case + ".mp4"), frames, COUNT, crf=14, keyint=COUNT)
    env = dict(os.environ, QF_TEST_TARGET_FPS=str(args.fps))
    env.pop("QF_TEST_HIGH_QUALITY", None)
    env.pop("QF_TEST_FORCE_WARP", None)
    subprocess.run([str(binary), "offline"], env=env, cwd=folder, check=True)
    grade(folder, args.fps)


if __name__ == "__main__":
    main()
