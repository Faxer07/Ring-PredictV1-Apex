"""Takes a "photo" of a screen with a phone: the picture a camera would give of a monitor or TV that shows a screenshot.

The monitor has red, green and blue strips and, if wanted, a curve. The phone stands at an angle. Its lens blurs and
bends a little, its sensor sees one color per point (Bayer pattern) and adds noise, and its software sets the
brightness and sharpens. Moire patterns come out of that by themselves. A lamp may be mirrored in the screen.

Needs numpy and opencv-python. tools/make_photos.py makes the pictures of tests/fixtures/photos with it.
"""
import math

import cv2
import numpy as np


def to_linear(v):
    return np.where(v <= .04045, v / 12.92, ((v + .055) / 1.055) ** 2.4)


def to_srgb(v):
    v = np.clip(v, 0, 1)
    return np.where(v <= .0031308, v * 12.92, 1.055 * v ** (1 / 2.4) - .055)


def rotation(yaw, pitch, roll):
    a, b, c = (math.radians(v) for v in (yaw, pitch, roll))
    ry = np.array([[math.cos(a), 0, math.sin(a)], [0, 1, 0], [-math.sin(a), 0, math.cos(a)]])
    rx = np.array([[1, 0, 0], [0, math.cos(b), -math.sin(b)], [0, math.sin(b), math.cos(b)]])
    rz = np.array([[math.cos(c), -math.sin(c), 0], [math.sin(c), math.cos(c), 0], [0, 0, 1]])
    return rz @ rx @ ry


def photograph(shot, seed=0, size=(4032, 3024), fill=.9, aim=(0, 0), yaw=0, pitch=0, roll=0, curve=0, barrel=0, screen=(1920, 1080),
               width_m=.6, exposure=1.0, white=(1, 1, 1), contrast=1.15, saturation=1.1, noise=.006, focus=.7, glare=0, glare_at=(.3, .3),
               room=.03, out=1600):
    """shot: 8-bit BGR, shown on a screen of `screen` pixels that is width_m wide and, if wanted, bent with a radius of `curve` meters.
    size: the camera's pixels. fill: share of the photo's width that the screen takes. aim: where on the screen the camera points, in
    screen widths from its middle. yaw, pitch, roll: degrees. barrel: how much the lens bends the picture. white: tint as red, green, blue.
    focus: blur in screen pixels. glare: strength of a lamp mirrored at `glare_at`, from 0 to 1 across the screen. room: how bright the
    room is. out: longer side of the photo in pixels.

    Returns the photo (8-bit BGR) and a function that gives the place in the photo for a pixel of `shot`."""
    dice = np.random.default_rng(seed)
    W, H = size
    sw, sh = screen
    # the screenshot on the screen, with black bars where its shape differs
    k = min(sw / shot.shape[1], sh / shot.shape[0])
    inner = (round(shot.shape[1] * k), round(shot.shape[0] * k))
    x0, y0 = (sw - inner[0]) // 2, (sh - inner[1]) // 2
    face = np.zeros((sh, sw, 3), np.uint8)
    face[y0:y0 + inner[1], x0:x0 + inner[0]] = cv2.resize(shot, inner, interpolation=cv2.INTER_AREA if k < 1 else cv2.INTER_CUBIC)
    light = to_linear(face.astype(np.float32) / 255).astype(np.float32) + .0012         # a screen's black is not quite black

    # three strips and a dark gap for each pixel, three rows, the last one partly dark
    lcd = np.repeat(np.repeat(light, 3, 0), 3, 1)
    mask = np.zeros((3, 3, 3), np.float32)
    for column, channel in enumerate((2, 1, 0)):
        mask[:, column, channel] = (3.0, 3.0, 2.1)
    lcd *= np.tile(mask / 2.7, (sh, sw, 1))
    # lens blur and the width of a photosite, in thirds of a screen pixel
    pitch_px = 3 * sw / (fill * W)
    lcd = cv2.GaussianBlur(lcd, (0, 0), math.hypot(focus, .29) * pitch_px)

    # the camera: a phone's main lens sees about 26 mm on 35 mm film, that is .75 focal lengths per picture's longer side
    f = .75 * max(W, H)
    half_w, height_m = width_m / 2, width_m * sh / sw
    r = rotation(yaw, pitch, roll)
    eye = np.array([aim[0] * width_m, aim[1] * width_m, 0]) - r.T @ np.array([0, 0, f * width_m / (fill * W)])
    xs, ys = np.meshgrid((np.arange(W, dtype=np.float32) - W / 2 + .5) / f, (np.arange(H, dtype=np.float32) - H / 2 + .5) / f)
    r2 = xs * xs + ys * ys
    xs, ys = xs * (1 + barrel * r2), ys * (1 + barrel * r2)
    d = np.stack([xs, ys, np.ones_like(xs)], -1) @ r.astype(np.float32)                 # rays in the screen's frame
    if curve:                                                                           # a cylinder seen from inside, its middle at z = 0
        cx, cz = eye[0], eye[2] + curve
        a = d[..., 0] ** 2 + d[..., 2] ** 2
        b = cx * d[..., 0] + cz * d[..., 2]
        c = cx * cx + cz * cz - curve * curve
        t = (-b + np.sqrt(np.maximum(b * b - a * c, 0))) / a
        u = curve * np.arctan2(eye[0] + t * d[..., 0], eye[2] + t * d[..., 2] + curve)
    else:
        t = -eye[2] / d[..., 2]
        u = eye[0] + t * d[..., 0]
    v = eye[1] + t * d[..., 1]
    mx = ((u / width_m + .5) * sw * 3 - .5).astype(np.float32)
    my = ((v / height_m + .5) * sh * 3 - .5).astype(np.float32)
    seen = cv2.remap(lcd, mx, my, cv2.INTER_LINEAR, borderMode=cv2.BORDER_CONSTANT, borderValue=(0, 0, 0))
    # the room behind, and the black frame around the screen
    margin = .018 * width_m
    beside = (np.abs(u) > half_w + margin) | (np.abs(v) > height_m / 2 + margin)
    inside = (np.abs(u) <= half_w) & (np.abs(v) <= height_m / 2)
    wall = room * (1 + .5 * np.sin(xs * 2.1 + seed) * np.cos(ys * 1.3))
    seen = np.where(beside[..., None], (wall[..., None] * np.array([.8, .95, 1.1])).astype(np.float32), seen)
    seen = np.where((~beside & ~inside)[..., None], np.float32(room * .15), seen)
    if glare:
        gx, gy = glare_at
        spot = np.exp(-(((u / width_m + .5) - gx) ** 2 + ((v / height_m + .5) - gy) ** 2 / 2.2) / (2 * .09 ** 2))
        seen = seen + np.where(beside, 0, glare * spot + .06 * glare)[..., None].astype(np.float32) * np.array([.75, .95, 1.1], np.float32)

    # the sensor: one color for each photosite, then noise. The phone sets the exposure by the brightness it sees, the
    # middle of the picture counting more.
    fall = 1 / (1 + .35 * r2) ** 2
    weigh = np.exp(-r2[::16, ::16] / .18)
    middle = float((seen[::16, ::16] @ np.array([.07, .72, .21], np.float32) * weigh).sum() / weigh.sum())
    exposure = exposure * min(.16 / max(middle, 1e-4), 6)
    signal = seen * (exposure * fall)[..., None].astype(np.float32) * np.array(white, np.float32)[::-1]
    bayer = np.empty((H, W), np.float32)
    bayer[0::2, 0::2], bayer[0::2, 1::2] = signal[0::2, 0::2, 2], signal[0::2, 1::2, 1]
    bayer[1::2, 0::2], bayer[1::2, 1::2] = signal[1::2, 0::2, 1], signal[1::2, 1::2, 0]
    bayer = np.minimum(bayer, 1.0)
    bayer += dice.normal(0, 1, bayer.shape).astype(np.float32) * np.sqrt(noise * noise * .3 + noise * noise * 6 * np.maximum(bayer, 0))
    raw = (np.clip(bayer, 0, 1) * 65535).astype(np.uint16)
    y = cv2.cvtColor(raw, cv2.COLOR_BayerRGGB2BGR).astype(np.float32) / 65535
    # the phone's software: less noise, the sRGB curve with more contrast, more color, sharper edges
    y = to_srgb(cv2.GaussianBlur(y, (0, 0), .6)).astype(np.float32)
    y = np.clip(.5 + (y - .5) * contrast, 0, 1)
    gray = y @ np.array([.114, .587, .299], np.float32)
    y = np.clip(gray[..., None] + (y - gray[..., None]) * saturation, 0, 1)
    y = np.clip(y + .5 * (y - cv2.GaussianBlur(y, (0, 0), 1.6)), 0, 1)
    k = out / max(W, H)
    photo = (cv2.resize(y, (round(W * k), round(H * k)), interpolation=cv2.INTER_AREA) * 255 + .5).astype(np.uint8)

    def place(x, y_):
        su = ((x * inner[0] / shot.shape[1] + x0) / sw - .5) * width_m
        sv = ((y_ * inner[1] / shot.shape[0] + y0) / sh - .5) * height_m
        p = np.array([curve * math.sin(su / curve), sv, curve * math.cos(su / curve) - curve]) if curve else np.array([su, sv, 0])
        q = r @ (p - eye)
        a, b = q[0] / q[2], q[1] / q[2]
        for _ in range(8):                                                              # undo the bend of the lens
            rr = a * a + b * b
            a, b = q[0] / q[2] / (1 + barrel * rr), q[1] / q[2] / (1 + barrel * rr)
        return (a * f + W / 2) * k, (b * f + H / 2) * k

    return photo, place


def as_poor_video(photo, seed=0, side=1280):
    """The same as one frame of a live camera held by an unsteady hand: smaller, shaken, with the dark bands a camera
    sees on many screens, noisy and squeezed into a video."""
    dice = np.random.default_rng(seed)
    k = side / max(photo.shape[:2])
    im = cv2.resize(photo, None, fx=k, fy=k, interpolation=cv2.INTER_AREA).astype(np.float32)
    n, way = int(dice.uniform(3, 9)) * 2 + 1, dice.uniform(0, np.pi)
    shake, c = np.zeros((n, n), np.float32), (n - 1) / 2
    for t in np.linspace(-1, 1, 60):
        shake[int(round(c + t * c * np.sin(way) * .5)), int(round(c + t * c * np.cos(way) * .5))] = 1
    im = cv2.filter2D(im, -1, shake / shake.sum())
    y = np.arange(im.shape[0]) / im.shape[0]
    bands = .5 + .5 * np.tanh(3 * np.sin(2 * np.pi * (y * dice.uniform(1.5, 3.5) + dice.uniform())))
    im *= (1 - dice.uniform(.12, .35) * bands)[:, None, None]
    im = np.clip(im + dice.normal(0, dice.uniform(3, 7), im.shape), 0, 255).astype(np.uint8)
    return cv2.imdecode(cv2.imencode('.jpg', im, [cv2.IMWRITE_JPEG_QUALITY, 55])[1], 1)
