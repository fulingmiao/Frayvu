"""Score the moving barriers and rails from an existing game.py run.
No labels or reference frames are provided to the video interpolator.
"""
import argparse
from pathlib import Path

import av
import numpy as np

import game


def masks(name, w, h, n):
    """Render the identical geometry at 60 Hz with object labels for scoring."""
    scene = game.Renderer(w, h, detailed=True, labels=True)
    for i in range(n * 2):
        im = scene.render(name, i * .5, False)
        game.draw_instruments(im, name, i, w, h)
        r, g, b = np.asarray(im).transpose(2, 0, 1)
        yield np.where((r > 124) & (g < 60) & (b < 10), 1,
                       np.where((g > 124) & (r < 60) & (b < 10), 2, 0)).astype('uint8')


def score(name, folder, video):
    w, h, n = game.detailed_cases[name]
    path = folder / 'reference' / (name + '.rgb')
    assert path.stat().st_size == n * 2 * w * h * 3
    gt = np.memmap(path, mode='r', dtype='uint8', shape=(n * 2, h, w, 3))
    if not video:
        directory = folder / 'test-clips' / 'converted' / name
        video = max(directory.glob('*.mp4'), key=lambda p: p.stat().st_mtime_ns)
    labels = iter(masks(name, w, h, n))
    before = next(labels)
    counts = np.zeros((4, 3), dtype='float64')
    with av.open(str(video)) as c:
        count = 0
        for i, f in enumerate(c.decode(video=0)):
            assert (f.width, f.height) == (w, h) and abs(f.time - i / 60.) < .001
            count += 1
            if i % 2 == 0 or i == 2 * n - 1:
                continue
            at, after = next(labels), next(labels)
            raw = np.abs(f.to_ndarray(format='rgb24').astype('int16') - gt[i])
            err = (raw[:, :, 0] + 2 * raw[:, :, 1] + raw[:, :, 2]) * .25
            body = at == 1
            vacated = ((before == 1) | (after == 1)) & ~body
            for j, area in enumerate((body | vacated, body, vacated, at == 2)):
                region = err[area]
                counts[j] += (region.size, region.sum(), (region > 35).sum())
            before = after
        assert count == 2 * n
    print(name, video)
    print('region         pixels     MAE   over35%')
    for label, (pixels, total, bad) in zip(('combined', 'body', 'vacated', 'rails'), counts):
        assert pixels > 0
        print(f'{label:10s} {int(pixels):10d} {total / pixels:7.3f} {bad * 100 / pixels:8.3f}')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('directory', type=Path, help='same directory as game.py')
    parser.add_argument('--scene', choices=('flyby', 'dash'), default='flyby')
    parser.add_argument('--video', type=Path, help='explicit 60 Hz output to grade')
    args = parser.parse_args()
    score(args.scene, args.directory.resolve(), args.video)
