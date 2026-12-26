#!/usr/bin/env node
// Writes tests/fixtures/engine_reference.json: what Ring Predictor V1's own math (rings.js in the repository
// root) answers for a set of ring placements, fed with the numbers in data/*.json. The C++ engine is tested
// against this file, so the port cannot drift from V1 unnoticed.
//
//   node tools/make_engine_reference.js
'use strict';
const fs = require('fs');
const path = require('path');

const here = path.join(__dirname, '..');
const rings = fs.readFileSync(path.join(here, '..', 'rings.js'), 'utf8');
const V1 = new Function(rings + '; return { predict, STAGE };')();
const maps = JSON.parse(fs.readFileSync(path.join(here, 'data', 'maps.json'), 'utf8'));
const recorded = JSON.parse(fs.readFileSync(path.join(here, 'data', 'recordedGames.json'), 'utf8'));

const cases = [];
for (const m of maps) {
  const games = recorded.find(r => r.map === m.name).games, n = games.length, col = k => Float32Array.from(games, g => g[k]);
  // the record V1's decode() would have built
  const g = {
    size: m.sizeMeters, n, r: m.ringRadiiMeters, inner: m.pull.innerMeters, outer: m.pull.outerMeters, angle: m.pull.angleDegrees,
    cx: m.pullCenter.x, cy: m.pullCenter.y, tables: {}, ex: col(0), ey: col(1), o3x: col(2), o3y: col(3), o4x: col(4), o4y: col(5),
  };
  const end = i => games[i % n];
  const places = [
    [2, m.exampleRing.x, m.exampleRing.y],
    [2, m.pullCenter.x + 200, m.pullCenter.y - 150],
    [2, end(10)[0] + 120, end(10)[1] + 60],
    [2, end(200)[0] - 150, end(200)[1] + 100],
    [3, end(5)[0] + end(5)[2], end(5)[1] + end(5)[3]],
    [3, end(300)[0] + end(300)[2] + 10, end(300)[1] + end(300)[3] - 8],
    [4, end(7)[0] + end(7)[4], end(7)[1] + end(7)[5]],
    [4, end(450)[0] + end(450)[4] + 3, end(450)[1] + end(450)[5] + 3],
    [2, 30, 30],                                   // a corner of the picture, where no game ended
  ];
  for (const [ring, x0, y0] of places) {
    const x = +x0.toFixed(1), y = +y0.toFixed(1), res = V1.predict(g, ring, x, y);
    const heatAt = [];
    if (res.heat) {
      const pick = [[res.half, res.half], ...res.spots.map(s => [s.i, s.j]), [res.half + 5, res.half - 3], [res.half - 7, res.half + 6]];
      for (const [i, j] of pick) heatAt.push([i, j, res.heat[j * res.n + i]]);
    }
    cases.push({
      map: m.name, ring, x, y, n: res.n, half: res.half, cell: res.cell, limit: res.limit, games: res.games, weight: res.weight,
      hasOdds: !!res.heat, level50: res.half50, level80: res.half80, out: res.out,
      spots: res.spots.map(s => ({ i: s.i, j: s.j, x: s.x, y: s.y, p: s.p })), heatAt,
    });
  }
}
const out = path.join(here, 'tests', 'fixtures', 'engine_reference.json');
fs.writeFileSync(out, '[\n' + cases.map(c => '  ' + JSON.stringify(c)).join(',\n') + '\n]\n');
console.log(`${cases.length} cases written to ${out}`);
