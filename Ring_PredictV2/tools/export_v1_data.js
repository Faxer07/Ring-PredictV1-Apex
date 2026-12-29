#!/usr/bin/env node
// Rebuilds Ring_PredictV2's default data from Ring Predictor V1 (maps.js in the repository root).
//
//   node tools/export_v1_data.js [path/to/maps.js] [output dir]
//
// Writes maps.json, zoneStats.json and recordedGames.json. Every length is in meters, every position is
// measured from the top-left corner of the map picture (x to the right, y down).
'use strict';
const fs = require('fs');
const path = require('path');

const root = path.resolve(__dirname, '..', '..');
const source = process.argv[2] || path.join(root, 'maps.js');
const outDir = process.argv[3] || path.join(__dirname, '..', 'data');

const UNIT = 0.0254;                        // one game unit is an inch
const B64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';
const MAPS = new Function(fs.readFileSync(source, 'utf8') + '; return MAPS;')();

// V1's measured accuracy (index.html, TESTED), from predicting every recorded game from all the others:
// [spot 1 %, any of the three spots %, guessing the ring's middle %, games tested, evidence below which a ring counts as rare]
const TESTED = {
  'E-District': { 2: [60, 92, 22, 4022, 2.82], 3: [51, 81, 8, 4022, 2.96], 4: [49, 80, 6, 4022, 4.91] },
  'Olympus': { 2: [48, 81, 23, 938, 1.04], 3: [46, 74, 5, 938, 2.29], 4: [44, 75, 4, 938, 2.97] },
  'Broken Moon': { 2: [59, 88, 24, 815, 0.445], 3: [44, 72, 8, 815, 1.6], 4: [43, 73, 5, 815, 2.38] },
  'Storm Point': { 2: [65, 93, 12, 3837, 0.704], 3: [58, 86, 7, 3837, 2.05], 4: [60, 86, 4, 3837, 3.1] },
  "World's Edge": { 2: [55, 87, 24, 1127, 0.671], 3: [43, 74, 9, 1127, 1.62], 4: [48, 79, 6, 1127, 2.74] },
};
// Ring sizes also seen in screenshots (game units), and notes shown under the accuracy figures
const ALSO = { 'Broken Moon': [[28500, 13000, 8000, 4000, 2000]] };
// More pictures to compare screenshots with, for maps the game has redrawn since V1's picture was made
const REDRAWN = { "World's Edge": ['match-worlds-edge-2.webp'] };
const NOTES = { 'Broken Moon': 'Those games used the older, bigger rings.' };

const round = (v, digits) => +v.toFixed(digits);
const fileId = name => name.toLowerCase().replace(/'/g, '').replace(/[^a-z]+/g, '-');

function inside(pts, x, y) {
  let hit = false;
  for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
    const [a, b] = pts[i], [p, q] = pts[j];
    if ((b > y) !== (q > y) && x < (p - a) * (y - b) / (q - b) + a) hit = !hit;
  }
  return hit;
}
function edge(pts, x, y) {
  let best = 1e9;
  for (let i = 0, j = pts.length - 1; i < pts.length; j = i++) {
    const [a, b] = pts[j], dx = pts[i][0] - a, dy = pts[i][1] - b;
    const t = Math.max(0, Math.min(1, ((x - a) * dx + (y - b) * dy) / (dx * dx + dy * dy || 1)));
    best = Math.min(best, Math.hypot(x - a - t * dx, y - b - t * dy));
  }
  return best;
}
const areaOf = pts => Math.abs(pts.reduce((s, p, i) => { const q = pts[(i + 1) % pts.length]; return s + (p[0] * q[1] - q[0] * p[1]) / 2; }, 0));
// The location a point belongs to: the smallest outline that holds it, else the outline nearest to it.
// DataModels.cpp (assignPoi) uses the same rule.
function assign(pois, x, y) {
  let best = -1, bestArea = Infinity;
  pois.forEach((p, i) => { if (inside(p.outline, x, y)) { const a = areaOf(p.outline); if (a < bestArea) { bestArea = a; best = i; } } });
  if (best >= 0) return best;
  let near = Infinity;
  pois.forEach((p, i) => { const d = edge(p.outline, x, y); if (d < near) { near = d; best = i; } });
  return best;
}

const maps = [], stats = [], recorded = [];
for (const m of MAPS) {
  const size = m.W * UNIT, name = m.name.toUpperCase(), r = m.R.map(u => round(u * UNIT, 1));
  const pois = m.zones.map(([poi, x, y, , line]) => {
    const n = line.split(' ').map(v => round(v / 1000 * size, 1)), outline = [];
    for (let i = 0; i < n.length; i += 2) outline.push([n[i], n[i + 1]]);
    return { name: poi, x: round(x / 1000 * size, 1), y: round(y / 1000 * size, 1), outline };
  });
  maps.push({
    name,
    image: `map-${fileId(m.name)}.webp`,
    matchImage: `match-${fileId(m.name)}.webp`,
    ...(REDRAWN[m.name] ? { otherMatchImages: REDRAWN[m.name] } : {}),
    background: m.look.sea,
    sizeMeters: round(size, 3),
    ringRadiiMeters: r,
    ...(ALSO[m.name] ? { otherRingRadiiMeters: ALSO[m.name].map(list => list.map(u => round(u * UNIT, 1))) } : {}),
    pullCenter: { x: round(m.C[0] * size, 2), y: round(m.C[1] * size, 2) },
    pull: { innerMeters: round(m.inner * UNIT, 1), outerMeters: round(m.outer * UNIT, 1), angleDegrees: m.A },
    view: { x: round(m.crop[0] * size, 1), y: round(m.crop[1] * size, 1), spanMeters: round(m.crop[2] * size, 1) },
    exampleRing: { x: round(m.example[0] * size, 1), y: round(m.example[1] * size, 1) },
    accuracy: [2, 3, 4].map(n => { const t = TESTED[m.name][n]; return { ring: n, top1: t[0] / 100, top3: t[1] / 100, ringCenter: t[2] / 100, gamesTested: t[3], rareEvidence: t[4] }; }),
    ...(NOTES[m.name] ? { note: NOTES[m.name] } : {}),
    pois,
  });

  // recorded games: 8 characters each (see maps.js)
  const n = m.paths.length / 8, far3 = (m.R[2] - m.R[4]) * UNIT, far4 = (m.R[3] - m.R[4]) * UNIT, v = i => B64.indexOf(m.paths[i]);
  const games = [], count = new Array(pois.length).fill(0);
  for (let i = 0, k = 0; i < n; i++, k += 8) {
    const g = [
      round((v(k) * 64 + v(k + 1)) / 4095 * size, 1), round((v(k + 2) * 64 + v(k + 3)) / 4095 * size, 1),
      round((v(k + 4) / 31.5 - 1) * far3, 1), round((v(k + 5) / 31.5 - 1) * far3, 1),
      round((v(k + 6) / 31.5 - 1) * far4, 1), round((v(k + 7) / 31.5 - 1) * far4, 1),
    ];
    games.push(g);
    count[assign(pois, g[0], g[1])]++;
  }
  recorded.push({ map: name, columns: ['endX', 'endY', 'ring3dX', 'ring3dY', 'ring4dX', 'ring4dY'], games });
  for (const ring of [2, 3, 4]) pois.forEach((p, i) => stats.push({ map: name, ring, poi: p.name, probability: round(count[i] / n, 5), sampleSize: n }));
  console.log(`${name}: ${pois.length} locations, ${n} games`);
}

// ---- Layout: one record per line where a record is short, so the files stay easy to read and edit by hand
const isNumbers = v => Array.isArray(v) && v.every(n => typeof n === 'number');
const flat = v => Array.isArray(v) ? '[' + v.map(flat).join(', ') + ']'
  : v && typeof v === 'object' ? '{ ' + Object.entries(v).map(([k, w]) => JSON.stringify(k) + ': ' + flat(w)).join(', ') + ' }'
  : JSON.stringify(v);
function layout(v, depth = 0) {
  const pad = '  '.repeat(depth + 1), end = '  '.repeat(depth);
  if (Array.isArray(v)) {
    if (!v.length) return '[]';
    if (isNumbers(v) || (v.every(isNumbers) && v.length <= 64) || v.every(e => typeof e === 'string')) return flat(v);
    return '[\n' + v.map(e => pad + layout(e, depth + 1)).join(',\n') + '\n' + end + ']';
  }
  if (v && typeof v === 'object') {
    const simple = Object.values(v).every(w => w === null || typeof w !== 'object' || isNumbers(w));
    if (simple && flat(v).length <= 150) return flat(v);
    return '{\n' + Object.entries(v).map(([k, w]) => pad + JSON.stringify(k) + ': ' + layout(w, depth + 1)).join(',\n') + '\n' + end + '}';
  }
  return JSON.stringify(v);
}

fs.mkdirSync(outDir, { recursive: true });
fs.writeFileSync(path.join(outDir, 'maps.json'), layout(maps) + '\n');
fs.writeFileSync(path.join(outDir, 'zoneStats.json'), layout(stats) + '\n');
fs.writeFileSync(path.join(outDir, 'recordedGames.json'), layout(recorded) + '\n');
console.log(`wrote maps.json, zoneStats.json, recordedGames.json to ${outDir}`);
