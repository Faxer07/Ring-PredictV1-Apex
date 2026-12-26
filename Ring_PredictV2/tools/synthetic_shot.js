// Paints a made-up screenshot of the in-game map: a map picture placed in a frame, the storm outside one ring and the
// next ring inside it. tests/SyntheticShot.h paints the same picture in C++, pixel for pixel, so everything here is
// whole-number arithmetic. Positions and sizes are in half pixels where the name ends in 2.
'use strict';

const BG = [10, 12, 18];
const STORM = [255, 96, 24], STORM_SHARE = 90;      // of 256: how much of the storm color shows
const DIM = 64;                                     // of 256: how much darker the map is outside the next ring
const LINE2 = 2;                                    // half the width of the next ring's white line, in half pixels

function lcg(seed) {
  let s = seed >>> 0;
  return n => { s = (Math.imul(s, 1103515245) + 12345) & 0x7fffffff; return (s >> 8) % n; };
}

// c: { W, H, x0, y0, side, storm: { cx2, cy2, r2 } | null, next: { cx2, cy2, r2, style } | null, furniture, clutter }
//   x0, y0, side   the map square on the screen, in pixels; it may reach past the frame
//   style          'dim' darkens the map outside the next ring, 'line' draws the ring as a white line, 'both' does both
//   clutter        0, or a seed for names, icons and noise on the picture
// tile: { w, h, rgb } with rgb three bytes a pixel. Gives W * H * 3 bytes.
function paint(c, tile) {
  const { W, H } = c, out = new Uint8Array(W * H * 3);
  const box = (x, y, w, h, col, share) => {
    for (let j = Math.max(0, y); j < Math.min(H, y + h); j++) for (let i = Math.max(0, x); i < Math.min(W, x + w); i++)
      for (let k = 0; k < 3; k++) { const at = (j * W + i) * 3 + k; out[at] = (out[at] * (256 - share) + col[k] * share) >> 8; }
  };
  for (let i = 0; i < W * H; i++) { out[3 * i] = BG[0]; out[3 * i + 1] = BG[1]; out[3 * i + 2] = BG[2]; }
  if (c.furniture) {                                  // the squad list and legend beside the map
    box(8, 40, 112, 150, [70, 72, 80], 256); box(9, 41, 110, 148, [24, 26, 34], 256);
    for (let n = 0; n < 5; n++) box(18, 54 + n * 26, 60 + (n * 13) % 30, 5, [200, 200, 205], 256);
    box(W - 118, H - 70, 104, 54, [30, 32, 40], 256);
    for (let n = 0; n < 3; n++) box(W - 108, H - 60 + n * 14, 70 - n * 12, 4, [180, 180, 186], 256);
  }
  const { x0, y0, side, storm, next } = c, T = tile.rgb, tw = tile.w, th = tile.h;
  const scaleX = tw * 128, scaleY = th * 128;        // tile pixels, in 256ths, to one half pixel of a square one pixel wide
  for (let j = 0; j < H; j++) for (let i = 0; i < W; i++) {
    const X = 2 * i + 1 - 2 * x0, Y = 2 * j + 1 - 2 * y0;
    if (X < 0 || Y < 0 || X >= 2 * side || Y >= 2 * side) continue;
    const tx = Math.floor(X * scaleX / side) - 128, ty = Math.floor(Y * scaleY / side) - 128;
    const ax = tx >> 8, ay = ty >> 8, fx = tx & 255, fy = ty & 255;
    const a0 = Math.max(ax, 0), a1 = Math.min(ax + 1, tw - 1), b0 = Math.max(ay, 0), b1 = Math.min(ay + 1, th - 1);
    const at = (j * W + i) * 3;
    let far = false, burning = false, line = false;
    if (next) {
      const dx = 2 * i + 1 - next.cx2, dy = 2 * j + 1 - next.cy2, d = dx * dx + dy * dy, lo = Math.max(0, next.r2 - LINE2), hi = next.r2 + LINE2;
      far = d >= next.r2 * next.r2; line = next.style !== 'dim' && d >= lo * lo && d < hi * hi; if (next.style === 'line') far = false;
    }
    if (storm) { const dx = 2 * i + 1 - storm.cx2, dy = 2 * j + 1 - storm.cy2; burning = dx * dx + dy * dy >= storm.r2 * storm.r2; }
    for (let k = 0; k < 3; k++) {
      const top = T[(b0 * tw + a0) * 3 + k] * (256 - fx) + T[(b0 * tw + a1) * 3 + k] * fx, low = T[(b1 * tw + a0) * 3 + k] * (256 - fx) + T[(b1 * tw + a1) * 3 + k] * fx;
      let v = (top * (256 - fy) + low * fy + 32768) >> 16;
      if (far) v = (v * (256 - DIM)) >> 8;
      if (burning) v = (v * (256 - STORM_SHARE) + STORM[k] * STORM_SHARE) >> 8;
      if (line) v = (v * 51 + 255 * 205) >> 8;
      out[at + k] = v;
    }
  }
  if (c.clutter) {
    const rnd = lcg(c.clutter);
    for (let n = 0; n < 34; n++) { const w = 8 + rnd(21), x = x0 + rnd(Math.max(1, side - w)), y = y0 + rnd(Math.max(1, side - 4)); box(x, y, w, 3 + rnd(2), [232, 232, 232], 200); }   // names
    for (let n = 0; n < 12; n++) box(x0 + rnd(Math.max(1, side - 5)), y0 + rnd(Math.max(1, side - 5)), 5, 5, [250, 210, 80], 256);                                                 // icons
    for (let i = 0; i < out.length; i++) out[i] = Math.max(0, Math.min(255, out[i] + rnd(7) - 3));                                                                              // grain
  }
  return out;
}

// Pictures with no map in them. kind: 'noise', 'gradient', 'desktop'
function paintOther(kind, W, H, seed) {
  const out = new Uint8Array(W * H * 3), rnd = lcg(seed);
  if (kind === 'noise') { for (let i = 0; i < out.length; i++) out[i] = rnd(256); return out; }
  for (let j = 0; j < H; j++) for (let i = 0; i < W; i++) { const at = (j * W + i) * 3; out[at] = 20 + Math.floor(i * 200 / W); out[at + 1] = 30 + Math.floor(j * 160 / H); out[at + 2] = 90; }
  if (kind === 'gradient') return out;
  const box = (x, y, w, h, col) => { for (let j = Math.max(0, y); j < Math.min(H, y + h); j++) for (let i = Math.max(0, x); i < Math.min(W, x + w); i++) for (let k = 0; k < 3; k++) out[(j * W + i) * 3 + k] = col[k]; };
  for (let n = 0; n < 6; n++) {                        // windows with a title bar and lines of text
    const w = 120 + rnd(220), h = 80 + rnd(160), x = rnd(W - 60) - 30, y = rnd(H - 40) - 20, shade = 215 + rnd(36);
    box(x, y, w, h, [shade, shade, shade]); box(x, y, w, 12, [40 + rnd(60), 60 + rnd(80), 120 + rnd(100)]);
    for (let line = 0; line * 9 + 22 < h - 6; line++) box(x + 8, y + 20 + line * 9, 20 + rnd(Math.max(1, w - 40)), 3, [60, 60, 66]);
  }
  for (let n = 0; n < 40; n++) box(rnd(W), H - 22, 14, 14, [rnd(256), rnd(256), rnd(256)]);          // a taskbar of icons
  return out;
}

module.exports = { paint, paintOther, lcg };
