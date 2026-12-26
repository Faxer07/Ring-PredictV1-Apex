// The math of the ring predictor (index.html): unpacks the recorded games in maps.js and works out the odds.
const UNIT = 0.0254;                       // one game unit is an inch
const B64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_';

// Turn a map record into meters and unpack its recorded games (see maps.js for the format)
function decode(m) {
  const size = m.W * UNIT, n = m.paths.length / 8, r = m.R.map(u => u * UNIT), far3 = r[2] - r[4], far4 = r[3] - r[4];
  const g = { size, n, r, inner: m.inner * UNIT, outer: m.outer * UNIT, angle: m.A, cx: m.C[0] * size, cy: m.C[1] * size, tables: {} };
  for (const k of ['ex', 'ey', 'o3x', 'o3y', 'o4x', 'o4y']) g[k] = new Float32Array(n);
  const v = i => B64.indexOf(m.paths[i]);
  for (let i = 0, k = 0; i < n; i++, k += 8) {
    g.ex[i] = (v(k) * 64 + v(k + 1)) / 4095 * size; g.ey[i] = (v(k + 2) * 64 + v(k + 3)) / 4095 * size;      // last ring
    g.o3x[i] = (v(k + 4) / 31.5 - 1) * far3; g.o3y[i] = (v(k + 5) / 31.5 - 1) * far3;                          // Ring 3, seen from the last ring
    g.o4x[i] = (v(k + 6) / 31.5 - 1) * far4; g.o4y[i] = (v(k + 7) / 31.5 - 1) * far4;                          // Ring 4, seen from the last ring
  }
  return g;
}

// ---- Prediction core. Distances are in meters, positions in meters from the map's top-left corner.
// For each ring you can place:
//   cell    grid size                                    tap     blur that forgives a slightly misplaced ring
//   spread  blur around a recorded ending                near    how close an ending must be for its ring path to count
//   rules   how many past games the plain rules weigh    gaps    the same for the wide blur that fills empty areas
//   spot    radius of a numbered spot                    apart   least distance between two spots
const STAGE = {
  2: { cell: 8, tap: 30, spread: 14, near: 25, rules: 3, gaps: 15, spot: 100, apart: 150 },
  3: { cell: 4, tap: 16, spread: 10, near: 25, rules: 3, gaps: 35, spot: 50, apart: 75 },
  4: { cell: 1.5, tap: 13, spread: 6, near: 25, rules: 3, gaps: 10, spot: 20, apart: 30 },
};
const WIDE = 100;                          // the wide blur
const GAMES = 3000;                        // simulated games per table

// Low-discrepancy sequence, so a few thousand simulated games cover every case evenly
function halton(i, base) { let f = 1, r = 0; while (i > 0) { f /= base; r += f * (i % base); i = Math.floor(i / base); } return r; }

// Gaussian blur of a w*h grid, reflected at row 0 (the tables hold one half of a symmetric picture)
function blur(src, w, h, sigma) {
  const n = Math.ceil(sigma * 3), k = new Float32Array(n + 1);
  let sum = 0;
  for (let i = 0; i <= n; i++) { k[i] = Math.exp(-(i * i) / (2 * sigma * sigma)); sum += i ? 2 * k[i] : k[i]; }
  for (let i = 0; i <= n; i++) k[i] /= sum;
  const mid = new Float32Array(w * h), out = new Float32Array(w * h);
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const v = src[y * w + x];
    if (v) for (let i = Math.max(-n, -x); i <= Math.min(n, w - 1 - x); i++) mid[y * w + x + i] += v * k[Math.abs(i)];
  }
  for (let x = 0; x < w; x++) for (let y = 0; y < h; y++) {
    const v = mid[y * w + x];
    if (v) for (let i = -n; i <= n; i++) { const t = y + i < 0 ? -1 - y - i : y + i; if (t < h) out[t * w + x] += v * k[Math.abs(i)]; }
  }
  return out;
}

// Since Season 24 the game favors paths whose Ring 3 lands far from the straight line between the ending and the
// pull center. This curve was measured on past games: u is how far off the line a path is, ranked from 0 to 1.
const favor = u => .511 + 1.077 * u ** 2.065 + 3.504 * u ** 24.54;

const pull = (g, d, R) => Math.min(1, Math.max(0, (d + R - g.inner) / (g.outer - g.inner)));      // 0 = free, 1 = fully pulled

// Play the game's ring rules backwards, thousands of times: from Ring `from` out to Ring `to`. The result only depends on
// how far the start is from the pull center, so one table per distance is enough: how likely the bigger ring's
// center is to land (along, across) meters from the start, measured toward the pull center (chance per square meter).
const BINS = 28, HALF = 48, draws = [];
function buildTables(g, from, to) {
  const { cell, tap } = STAGE[to], w = HALF * 2, h = HALF, r = n => g.r[n - 1], steps = [];
  for (let n = from - 1; n >= Math.min(to, from === 5 ? 3 : to); n--) steps.push(n);
  const last = steps[steps.length - 1], near = Math.max(0, g.inner - r(last) - (r(last + 1) - r(from))), step = (g.outer - r(from - 1) - near) / (BINS - 1), list = [];
  if (!draws.length) for (let s = 1; s <= GAMES; s++) draws.push([2, 3, 5, 7, 11, 13].map(b => halton(s + 20, b)));
  for (let b = 0; b < BINS; b++) {
    const d0 = near + b * step || 1e-3, grid = new Float32Array(w * h), at = [], line = (r(3) - r(5)) * pull(g, d0, r(3));
    for (const u of draws) {
      let x = 0, y = 0, prev = r(from), px = 0, py = 0, off = 0;           // start at the origin, pull center at (d0, 0)
      steps.forEach((n, k) => {
        const R = r(n), dx = d0 - x, dy = -y, d = Math.hypot(dx, dy) || 1e-3, e = pull(g, d, R);
        const turn = (2 * u[k * 2] - 1) * (180 + (g.angle - 180) * e) * Math.PI / 180;
        const shift = (R - prev) * Math.sqrt(e + (1 - e) * u[k * 2 + 1]);
        const c = Math.cos(turn) * shift / d, s = Math.sin(turn) * shift / d;
        x += dx * c - dy * s; y += dx * s + dy * c; prev = R;
        if (n === to) { px = x; py = y; }
        if (n === 3) off = Math.hypot(x - line, y);
      });
      at.push([px, py, off]);
    }
    if (from === 5) at.sort((p, q) => p[2] - q[2]);
    let sum = 0;
    at.forEach(([x, y], i) => {
      const v = from === 5 ? favor((i + .5) / GAMES) : 1, gx = x / cell + HALF - .5, gy = Math.abs(y) / cell - .5;
      const ix = Math.floor(gx), iy = Math.floor(gy), fx = gx - ix, fy = gy - iy, y0 = iy < 0 ? 0 : iy;
      sum += v;
      if (ix < 0 || ix >= w - 1 || iy >= h - 1) return;
      grid[y0 * w + ix] += v * (1 - fx) * (1 - fy); grid[y0 * w + ix + 1] += v * fx * (1 - fy);
      grid[(iy + 1) * w + ix] += v * (1 - fx) * fy; grid[(iy + 1) * w + ix + 1] += v * fx * fy;
    });
    const t = blur(grid, w, h, tap / cell);
    for (let i = 0; i < t.length; i++) t[i] /= sum * cell * cell * 2;       // both halves are folded together
    list.push(t);
  }
  return { list, near, step, cell, w };
}
const table = (g, from, to) => g.tables[from + '>' + to] ??= buildTables(g, from, to);
// Chance (per square meter) that the bigger ring is centered at (qx, qy) when the smaller one is at (px, py)
function look(g, T, px, py, qx, qy) {
  let ux = g.cx - px, uy = g.cy - py; const d = Math.hypot(ux, uy) || 1; ux /= d; uy /= d; qx -= px; qy -= py;
  const w = T.w, gx = (qx * ux + qy * uy) / T.cell + HALF - .5, gy = Math.max(0, Math.abs(qx * uy - qy * ux) / T.cell - .5), ix = Math.floor(gx), iy = Math.floor(gy);
  if (ix < 0 || ix >= w - 1 || iy >= HALF - 1) return 0;
  const fx = gx - ix, fy = gy - iy, q = iy * w + ix, b = Math.min(BINS - 1.001, Math.max(0, (d - T.near) / T.step)), ib = Math.floor(b), m = T.list[ib], n = T.list[ib + 1], fb = b - ib;
  const at = t => (t[q] * (1 - fx) + t[q + 1] * fx) * (1 - fy) + (t[q + w] * (1 - fx) + t[q + w + 1] * fx) * fy;
  return at(m) * (1 - fb) + at(n) * fb;
}

// Odds for where the last ring is centered, given one placed ring. Every point the ring can still close on scores
//   (how often past games ended around there) x (how likely an ending there leads to this ring).
// The second part comes from the ring paths of past games that ended nearby, topped up with the plain rules.
// Only the newest ring counts: tests showed that adding the older ones doesn't help. (skip leaves one game out, for testing)
function predict(g, ring, x, y, skip = -1) {
  const { cell, tap, spread, near, rules, gaps, spot, apart } = STAGE[ring], T = table(g, 5, ring), T32 = ring === 2 && table(g, 3, 2);
  const limit = g.r[ring - 1] - g.r[4], reach = limit + tap * .8, half = Math.ceil(reach / cell) + 1, n = half * 2 + 1, every = 4, m = Math.ceil((n - 1) / every) + 1;
  const res = { ring, x, y, cell, n, half, limit, games: 0, weight: 0, heat: null, spots: [], half50: 0, half80: 0, out: 0 };
  const fine = new Float32Array(n * n), wide = new Float32Array(n * n), past = new Float32Array(n * n), seen = new Float32Array(n * n), nodes = new Float32Array(m * m);
  const X = i => x + (i - half) * cell, Y = j => y + (j - half) * cell, ox = ring === 3 ? g.o3x : g.o4x, oy = ring === 3 ? g.o3y : g.o4y;
  // values of a bell curve along one axis of the grid, for cells a0 to a1
  const bell = (out, a0, a1, at, s, scale = cell) => { for (let a = a0; a <= a1; a++) { const d = ((a - half) * scale - at) / s; out[a] = Math.exp(-d * d / 2); } };
  const from = (at, s) => Math.max(0, Math.ceil(at / cell + half - s / cell)), upto = (at, s) => Math.min(n - 1, Math.floor(at / cell + half + s / cell));
  const kx = new Float32Array(n), ky = new Float32Array(n), lx = new Float32Array(n), ly = new Float32Array(n);
  let around = 0;
  for (let i = 0; i < g.n; i++) {
    const dx = g.ex[i] - x, dy = g.ey[i] - y, d = Math.hypot(dx, dy);
    if (i === skip || d > reach + 2.5 * WIDE) continue;
    if (d <= limit + 1) res.games++;
    if (d <= reach + WIDE) around++;
    for (let a = 0; a < m; a++) { const p = ((a * every - half) * cell - dx) / WIDE, q = ((a * every - half) * cell - dy) / WIDE; kx[a] = Math.exp(-p * p / 2); ky[a] = Math.exp(-q * q / 2); }
    for (let b = 0; b < m; b++) for (let a = 0; a < m; a++) nodes[b * m + a] += kx[a] * ky[b];
    if (d > reach + 3 * near) continue;
    // endings around here
    let a0 = from(dx, 3 * spread), a1 = upto(dx, 3 * spread), b0 = from(dy, 3 * spread), b1 = upto(dy, 3 * spread);
    bell(kx, a0, a1, dx, spread); bell(ky, b0, b1, dy, spread);
    for (let b = b0; b <= b1; b++) for (let a = a0; a <= a1; a++) fine[b * n + a] += kx[a] * ky[b] / (2 * Math.PI * spread * spread);
    // this game's ring path, moved to every point near its ending: how well does it lead to the ring you placed?
    a0 = from(dx, 2.5 * near); a1 = upto(dx, 2.5 * near); b0 = from(dy, 2.5 * near); b1 = upto(dy, 2.5 * near);
    bell(kx, a0, a1, dx, near); bell(ky, b0, b1, dy, near);
    if (ring > 2) { bell(lx, a0, a1, -ox[i], tap); bell(ly, b0, b1, -oy[i], tap); }
    for (let b = b0; b <= b1; b++) for (let a = a0; a <= a1; a++) {
      const k = kx[a] * ky[b], q = b * n + a;
      seen[q] += k;
      past[q] += k * (ring > 2 ? lx[a] * ly[b] / (2 * Math.PI * tap * tap) : look(g, T32, X(a) + g.o3x[i], Y(b) + g.o3y[i], x, y));
    }
  }
  if (!around) return res;
  let sum = 0;
  for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) {
    if (Math.hypot(i - half, j - half) * cell > reach) continue;
    const a = Math.min(m - 2, Math.floor(i / every)), b = Math.min(m - 2, Math.floor(j / every)), fa = i / every - a, fb = j / every - b, q = b * m + a;
    sum += wide[j * n + i] = (nodes[q] * (1 - fa) + nodes[q + 1] * fa) * (1 - fb) + (nodes[q + m] * (1 - fa) + nodes[q + m + 1] * fa) * fb + 1e-9;
  }
  const heat = new Float32Array(n * n);
  let total = 0;
  for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) {
    const k = j * n + i; if (!wide[k]) continue;
    total += heat[k] = (fine[k] + gaps * wide[k] / (sum * cell * cell)) * (rules * look(g, T, X(i), Y(j), x, y) + past[k]) / (rules + seen[k]);
  }
  if (!(total > 0)) return res;
  for (let k = 0; k < heat.length; k++) heat[k] /= total;
  res.heat = heat; res.weight = total * cell * cell * 1e4;
  // spots: the best circle, then the best of what is left, twice
  const left = heat.slice(), rc = spot / cell, ri = Math.floor(rc), span = [];
  for (let j = -ri; j <= ri; j++) span.push(Math.floor(Math.sqrt(rc * rc - j * j)));
  for (let s = 0; s < 3; s++) {
    const row = new Float64Array((n + 1) * n);
    for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) row[j * (n + 1) + i + 1] = row[j * (n + 1) + i] + left[j * n + i];
    let best = 0, bi = 0, bj = 0;
    for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) {
      if (!heat[j * n + i] || res.spots.some(p => Math.hypot(p.i - i, p.j - j) * cell < apart)) continue;
      let v = 0;
      for (let q = Math.max(-ri, -j); q <= Math.min(ri, n - 1 - j); q++) {
        const at = (j + q) * (n + 1), a = Math.max(0, i - span[q + ri]), b = Math.min(n - 1, i + span[q + ri]);
        v += row[at + b + 1] - row[at + a];
      }
      if (v > best) { best = v; bi = i; bj = j; }
    }
    if (!best) break;
    res.spots.push({ i: bi, j: bj, x: X(bi), y: Y(bj), p: best });
    for (let q = -ri; q <= ri; q++) for (let i = bi - span[q + ri]; i <= bi + span[q + ri]; i++) if (bj + q >= 0 && bj + q < n && i >= 0 && i < n) left[(bj + q) * n + i] = 0;
  }
  // smallest areas holding half and 80% of the odds, and the share on the side away from the pull center
  const order = Array.from(heat).filter(v => v > 0).sort((a, b) => b - a); let run = 0;
  for (const v of order) { run += v; if (!res.half50 && run >= .5) res.half50 = v; if (run >= .8) { res.half80 = v; break; } }
  const vx = x - g.cx, vy = y - g.cy;
  for (let j = 0; j < n; j++) for (let i = 0; i < n; i++) if ((i - half) * vx + (j - half) * vy > 0) res.out += heat[j * n + i];
  return res;
}
