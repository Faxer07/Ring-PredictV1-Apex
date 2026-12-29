"""Makes the photos of tests/fixtures/photos, and photos.json, which says what is to be found on them.

    python tools/make_photos.py

They are no real photos: tools/photograph.py works out what a phone's camera would see of a screen that shows one of the
screenshots in tests/fixtures/screens or docs/samples. So it is known to a hair where the map lies on each of them.
"""
import json
from pathlib import Path

import cv2

from photograph import as_poor_video, photograph

ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / 'tests/fixtures/photos'
NEXT, REVEALED, CLOSED = 'next', 'revealed', 'closed'

# the screenshots: file, map, where the whole map lies on it (x, y, width, height), rings (number, kind, middle on the map)
SHOTS = {
    'storm-point-1': ('tests/fixtures/screens/storm-point-1.webp', 'STORM POINT', (363.6, 53.7, 712.5, 534.3), [(1, NEXT, .6181, .5405)]),
    'storm-point-1-scanned': ('tests/fixtures/screens/storm-point-1-scanned.webp', 'STORM POINT', (363.6, 54.7, 712.5, 534.3),
                              [(1, NEXT, .6180, .5405), (2, REVEALED, .5720, .4560)]),
    'worlds-edge': ('tests/fixtures/screens/worlds-edge.webp', "WORLD'S EDGE", (363.9, 51.0, 712.3, 534.2), [(1, NEXT, .4155, .4356)]),
    'storm-point-2': ('tests/fixtures/screens/storm-point-2.webp', 'STORM POINT', (363.6, 50.7, 712.5, 534.3), [(1, NEXT, .5252, .3546)]),
    'storm-point-2-closing': ('tests/fixtures/screens/storm-point-2-closing.webp', 'STORM POINT', (363.6, 50.7, 712.4, 534.3),
                              [(1, NEXT, .5251, .3547), (2, REVEALED, .5811, .2091)]),
    'storm-point-2-zoomed': ('tests/fixtures/screens/storm-point-2-zoomed.webp', 'STORM POINT', (229.8, 16.7, 1068.4, 801.4),
                             [(1, NEXT, .5242, .3552), (2, REVEALED, .5811, .2089)]),
    'e-district-ring-2': ('docs/samples/e-district-ring-2.jpg', 'E-DISTRICT', (301.6, 0, 676.8, 676.8), [(1, CLOSED, .50, .52), (2, NEXT, .53, .49)]),
    'storm-point-rings-2-and-3': ('docs/samples/storm-point-rings-2-and-3.jpg', 'STORM POINT', (301.6, 0, 676.8, 676.8),
                                  [(2, CLOSED, .47, .50), (3, NEXT, .50, .47)]),
    'no-map': ('docs/samples/no-map.jpg', None, None, []),
}

# the photos: name, what it is, the screenshot, and how it is taken
PHOTOS = [
    ('from-the-front', 'a monitor from as straight ahead as one can by hand', 'worlds-edge', dict(yaw=2.5, pitch=-2, roll=1, exposure=1.2)),
    ('from-the-side', 'a monitor from 25 degrees to the side', 'storm-point-2-closing',
     dict(yaw=25, pitch=6, roll=3, fill=.8, aim=(-.08, 0), white=(1.08, 1, .92), glare=.03, glare_at=(.8, .3))),
    ('by-hand', 'tilted, a little out of focus', 'storm-point-1-scanned', dict(yaw=-9, pitch=13, roll=10, fill=.85, focus=1.4, noise=.012, exposure=1.5)),
    ('across-the-room', 'a TV that takes up half of the photo', 'storm-point-2',
     dict(width_m=1.21, yaw=11, pitch=-5, roll=-3, fill=.5, aim=(.06, 0), exposure=1.3, noise=.012, room=.08)),
    ('curved-monitor', 'a curved monitor, the phone held upright', 'storm-point-2-zoomed',
     dict(size=(3024, 4032), yaw=6, pitch=5, roll=-2, fill=.92, curve=1.8, exposure=1.4, white=(.92, 1, 1.12), aim=(0, .05))),
    ('too-close', 'not all of the map is in the photo', 'storm-point-rings-2-and-3', dict(yaw=8, pitch=-6, roll=3, fill=2.1, aim=(.02, -.06), exposure=1.2)),
    ('lamp', 'a lamp mirrored beside the rings, colors too strong', 'e-district-ring-2',
     dict(yaw=-10, pitch=-8, roll=4, fill=.95, exposure=2.2, white=(1.15, 1, .85), contrast=1.35, saturation=1.35, glare=.14, glare_at=(.64, .72))),
    ('lamp-on-the-ring', 'a lamp hides the middle of the ring, its rim shows', 'storm-point-2',
     dict(yaw=6, pitch=9, roll=-4, fill=.95, exposure=2.6, contrast=1.35, saturation=1.35, glare=.3, glare_at=(.51, .33))),
    ('window-on-the-ring', 'daylight mirrored over the whole ring: the map can be told, the ring cannot', 'storm-point-2',
     dict(yaw=6, pitch=9, roll=-4, fill=.95, exposure=2.6, contrast=1.35, saturation=1.35, glare=3, glare_at=(.51, .33))),
    ('live-frame', 'a poor frame of a running camera', 'storm-point-1', dict(yaw=-14, pitch=8, roll=-5, fill=.9, exposure=1.2)),
    ('no-map', 'a screen that shows something else', 'no-map', dict(yaw=12, pitch=6, roll=-4, fill=.9, exposure=1.1)),
]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    truth = []
    for seed, (name, says, shot, how) in enumerate(PHOTOS):
        file, map_name, at, rings = SHOTS[shot]
        photo, place = photograph(cv2.imread(str(ROOT / file)), seed=seed, out=1440, **how)
        size = photo.shape[1], photo.shape[0]
        if name == 'live-frame':
            photo = as_poor_video(photo, seed)
        k = photo.shape[1] / size[0]
        cv2.imwrite(str(OUT / f'{name}.jpg'), photo, [cv2.IMWRITE_JPEG_QUALITY, 80])
        corners = [[round(c * k, 1) for c in place(at[0] + a * at[2], at[1] + b * at[3])] for a, b in ((0, 0), (1, 0), (1, 1), (0, 1))] if at else []
        rings = [] if name == 'window-on-the-ring' else [dict(n=n, kind=kind, u=u, v=v) for n, kind, u, v in rings]
        truth.append(dict(file=f'{name}.jpg', what=says, map=map_name, corners=corners, rings=rings))
    rows = ',\n'.join('  ' + json.dumps(t) for t in truth)
    (OUT / 'photos.json').write_text('[\n' + rows + '\n]\n', encoding='utf-8')


if __name__ == '__main__':
    main()
