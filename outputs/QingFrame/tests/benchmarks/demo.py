"""Create the public 30 fps camera-turn clip without capturing any desktop."""
import argparse
from math import tanh
from pathlib import Path
from game import Renderer, encode


def frames():
    renderer = Renderer(1280, 720)
    for i in range(240):
        t = i / 30
        # Smooth camera changes, with two short bursts of angular velocity.
        u = 4 * t + 2.5 * (1 + tanh((t - 4.45) / .27)) + 2 * (1 + tanh((t - 7.64) / .35))
        yield renderer.render("flick", u)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("output", type=Path, help="new .mp4 path")
    args = parser.parse_args()
    if args.output.exists() or args.output.suffix.lower() != ".mp4":
        parser.error("Choose an unused .mp4 path.")
    args.output.parent.mkdir(parents=True, exist_ok=True)
    encode(args.output, frames(), 30, crf=15, keyint=30)
