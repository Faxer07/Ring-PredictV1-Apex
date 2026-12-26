#!/usr/bin/env node
// Writes tests/fixtures/detector_reference.json: what Ring Predictor V1's own screenshot reader (photo.js in the
// repository root) finds on a set of made-up screenshots. The C++ detector is tested against this file, so the
// port cannot drift from V1 unnoticed. The screenshots themselves are not stored: tools/synthetic_shot.js and
// tests/SyntheticShot.h both paint them from the numbers in the file.
//
//   node tools/make_detector_reference.js [--dump <folder>]     needs dwebp (libwebp tools) on the PATH
//   --dump also writes each screenshot as a .ppm picture, to look at
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');
const { paint, paintOther } = require('./synthetic_shot.js');

const here = path.join(__dirname, '..');
const PHOTO = new Function(fs.readFileSync(path.join(here, '..', 'photo.js'), 'utf8') + '; return PHOTO;')();
const maps = JSON.parse(fs.readFileSync(path.join(here, 'data', 'maps.json'), 'utf8'));
const dumpAt = process.argv.indexOf('--dump'), dump = dumpAt > 0 ? process.argv[dumpAt + 1] : null;

// ---- The map pictures, decoded with dwebp
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'rp-detector-'));
function readPicture(file) {
  const ppm = path.join(tmp, path.basename(file) + '.ppm');
  execFileSync('dwebp', ['-quiet', file, '-ppm', '-o', ppm]);
  const b = fs.readFileSync(ppm), head = /^P6\s+(\d+)\s+(\d+)\s+255\s/.exec(b.subarray(0, 40).toString('latin1'));
  if (!head) throw new Error('not a PPM: ' + ppm);
  const w = +head[1], h = +head[2];
  return { w, h, rgb: new Uint8Array(b.subarray(b.length - w * h * 3)) };
}
const tiles = maps.map(m => readPicture(path.join(here, 'resources', 'images', m.matchImage)));
const rgba = (rgb, w, h) => { const d = new Uint8ClampedArray(w * h * 4); for (let i = 0; i < w * h; i++) { d[4 * i] = rgb[3 * i]; d[4 * i + 1] = rgb[3 * i + 1]; d[4 * i + 2] = rgb[3 * i + 2]; d[4 * i + 3] = 255; } return { data: d, w, h }; };
const pics = tiles.map(t => rgba(t.rgb, t.w, t.h));
const textures = PHOTO.mapTextures(pics);
const radii = maps.map(m => [m.ringRadiiMeters.map(v => v / m.sizeMeters), ...(m.otherRingRadiiMeters || []).map(set => set.map(v => v / m.sizeMeters))]);

// ---- The screenshots. A ring is given by its number and where its middle is on the map (0 to 1 across the picture).
const mapId = name => maps.findIndex(m => m.name === name);
function shot(name, map, W, H, x0, y0, side, closed, next, more = {}) {
  const ring = (q, set = 0) => q && { n: q[0], cx2: Math.round(2 * (x0 + q[1] * side)), cy2: Math.round(2 * (y0 + q[2] * side)), r2: Math.round(2 * radii[mapId(map)][set][q[0] - 1] * side) };
  return { name, kind: 'map', map: mapId(map), W, H, x0, y0, side, storm: ring(closed, more.set), next: next && { ...ring(next, more.set), style: more.style || 'both' }, furniture: !!more.furniture, clutter: more.clutter || 0, rotate: !!more.rotate };
}
const cases = [
  // the whole map on a 16:9 screen, as the game shows it
  shot('e-district rings 1 and 2', 'E-DISTRICT', 640, 360, 140, 0, 360, [1, .52, .50], [2, .60, .44], { furniture: true }),
  shot('olympus rings 2 and 3', 'OLYMPUS', 640, 360, 140, 0, 360, [2, .48, .55], [3, .51, .52], { furniture: true }),
  shot('broken moon rings 3 and 4', 'BROKEN MOON', 640, 360, 140, 0, 360, [3, .42, .47], [4, .44, .45], { furniture: true }),
  shot('broken moon rings 2 and 3, older sizes', 'BROKEN MOON', 640, 360, 140, 0, 360, [2, .55, .52], [3, .57, .50], { furniture: true, set: 1 }),
  shot('storm point ring 1 only, before the storm', 'STORM POINT', 640, 360, 140, 0, 360, null, [1, .50, .47], { furniture: true }),
  shot("world's edge rings 2 and 3 with names and icons", "WORLD'S EDGE", 640, 360, 140, 0, 360, [2, .50, .56], [3, .47, .58], { furniture: true, clutter: 7 }),
  shot('e-district rings 1 and 2, next ring as a line only', 'E-DISTRICT', 640, 360, 140, 0, 360, [1, .47, .52], [2, .52, .56], { furniture: true, style: 'line' }),
  shot('storm point rings 1 and 2, next ring as a shade only', 'STORM POINT', 640, 360, 140, 0, 360, [1, .47, .50], [2, .40, .55], { style: 'dim' }),
  // other screen shapes and zoom
  shot('e-district on a 16:10 screen', 'E-DISTRICT', 640, 400, 120, 0, 400, [2, .45, .50], [3, .47, .47]),
  shot('olympus zoomed in', 'OLYMPUS', 640, 360, -180, -330, 900, [2, .52, .56], [3, .55, .58]),
  shot("world's edge zoomed in on ring 4", "WORLD'S EDGE", 640, 360, -420, -520, 1400, [3, .52, .50], [4, .53, .51], { clutter: 3 }),
  shot('storm point small, in a window', 'STORM POINT', 640, 360, 210, 60, 240, [1, .50, .50], [2, .52, .46]),
  shot('e-district without rings', 'E-DISTRICT', 640, 360, 140, 0, 360, null, null, { furniture: true }),
  // nothing the reader should accept
  shot('a map turned upside down', 'OLYMPUS', 640, 360, 140, 0, 360, null, null, { rotate: true }),
  { name: 'noise', kind: 'noise', W: 640, H: 360, seed: 5 },
  { name: 'a smooth gradient', kind: 'gradient', W: 640, H: 360, seed: 1 },
  { name: 'a desktop with windows', kind: 'desktop', W: 640, H: 360, seed: 11 },
];

(async () => {
  const out = [];
  for (const c of cases) {
    let rgb;
    if (c.kind === 'map') {
      let tile = tiles[c.map];
      if (c.rotate) { const t = new Uint8Array(tile.rgb.length), n = tile.w * tile.h; for (let i = 0; i < n; i++) for (let k = 0; k < 3; k++) t[3 * i + k] = tile.rgb[3 * (n - 1 - i) + k]; tile = { ...tile, rgb: t }; }
      rgb = paint(c, tile);
    } else rgb = paintOther(c.kind, c.W, c.H, c.seed);
    if (dump) { fs.mkdirSync(dump, { recursive: true }); fs.writeFileSync(path.join(dump, c.name.replace(/[^a-z0-9]+/gi, '-') + '.ppm'), Buffer.concat([Buffer.from(`P6\n${c.W} ${c.H}\n255\n`), Buffer.from(rgb)])); }
    const img = rgba(rgb, c.W, c.H), t0 = Date.now();
    const [fit] = await PHOTO.locate(img, textures);
    const v1 = { map: -1, sure: fit ? fit.sure : 0, fit: fit ? { map: fit.map, size: fit.size, x: fit.x, y: fit.y, r: fit.r, coarse: fit.coarse } : null, rings: [], storm: null, best: [] };
    if (fit && fit.sure >= PHOTO.SURE) {
      const found = await PHOTO.candidates(img, pics[fit.map], fit, radii[fit.map]);
      v1.map = fit.map; v1.storm = found.storm;
      for (const n of [1, 2, 3, 4]) { const b = found.list[n][0]; if (b) v1.best.push({ n, x: b.x, y: b.y, r: b.r, score: b.score, closed: b.closed }); }
      v1.rings = PHOTO.choose(found).map(b => ({ n: b.n, u: fit.x + (b.x + .5) / found.per, v: fit.y + (b.y + .5) / found.per, x: b.x + .5, y: b.y + .5, r: b.r, score: b.score, closed: b.closed }));
    }
    out.push({ ...c, v1 });
    console.log(`${c.name}: ${v1.map < 0 ? 'no map' : maps[v1.map].name}, sure ${v1.sure.toFixed(3)}, rings ${v1.rings.map(r => `${r.n}${r.closed ? ' (storm edge)' : ''} score ${r.score.toFixed(2)}`).join(', ') || 'none'}  [${Date.now() - t0} ms]`);
  }
  fs.rmSync(tmp, { recursive: true, force: true });
  const file = path.join(here, 'tests', 'fixtures', 'detector_reference.json');
  fs.writeFileSync(file, '[\n' + out.map(c => '  ' + JSON.stringify(c)).join(',\n') + '\n]\n');
  console.log(`${out.length} cases written to ${file}`);
})();
