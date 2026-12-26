// Reads the rings off a screenshot of the in-game map. Nothing leaves the browser.
//   1. locate(): slides the screenshot over each map picture at many sizes, comparing texture only, so tints, names and
//      icons on the screenshot matter little. The best fit says which map it is and where every pixel sits on it.
//   2. findRings(): takes the map away from the screenshot, which leaves the tints. The closed ring and the next ring are
//      circles where that tint steps, with sizes that are known once the scale is.

const PHOTO = (() => {
// ---- Small image tools: a plane is { w, h, v: Float32Array }
const plane = (w, h) => ({ w, h, v: new Float32Array(w * h) });
function shrink(p, w, h) {                                     // area average, by rows and then by columns
  const pass = (src, a, b, n) => {                             // b rows of a values -> b rows of n values, turned on its side
    const out = new Float32Array(n * b), k = a / n;
    for (let i = 0; i < n; i++) {
      const from = i * k, to = Math.min(a, from + k), lo = Math.floor(from), hi = Math.min(a - 1, Math.ceil(to) - 1), all = to - from;
      if (k <= 1) { const c = from + k / 2 - .5, l = Math.max(0, Math.floor(c)), r = Math.min(a - 1, l + 1), t = Math.max(0, c - l); for (let j = 0; j < b; j++) out[i * b + j] = src[j * a + l] * (1 - t) + src[j * a + r] * t; continue; }
      for (let x = lo; x <= hi; x++) { const share = (Math.min(to, x + 1) - Math.max(from, x)) / all; for (let j = 0; j < b; j++) out[i * b + j] += src[j * a + x] * share; }
    }
    return out;
  };
  return { w, h, v: pass(pass(p.v, p.w, p.h, w), p.h, w, h) };
}
function blur(p, sigma) {
  const n = Math.ceil(sigma * 3), g = Float32Array.from({ length: 2 * n + 1 }, (_, i) => Math.exp(-((i - n) ** 2) / (2 * sigma * sigma))), sum = g.reduce((a, b) => a + b);
  const pass = (src, a, b) => {
    const out = new Float32Array(a * b);
    for (let j = 0; j < b; j++) for (let i = 0; i < a; i++) {
      let s = 0; const row = j * a;
      if (i >= n && i < a - n) for (let k = -n; k <= n; k++) s += src[row + i + k] * g[k + n];
      else for (let k = -n; k <= n; k++) s += src[row + Math.max(0, Math.min(a - 1, i + k))] * g[k + n];
      out[i * b + j] = s / sum;
    }
    return out;
  };
  return { w: p.w, h: p.h, v: pass(pass(p.v, p.w, p.h), p.h, p.w) };
}
const channel = (img, f) => { const p = plane(img.w, img.h), d = img.data; for (let i = 0; i < p.v.length; i++) p.v[i] = f(d[4 * i], d[4 * i + 1], d[4 * i + 2]); return p; };
const gray = img => channel(img, (r, g, b) => .299 * r + .587 * g + .114 * b);
// Fine texture, evened out so bright and dark areas count the same
function texture(p) {
  const a = blur(p, 1), b = blur(p, 4), h = plane(p.w, p.h), s = plane(p.w, p.h);
  for (let i = 0; i < h.v.length; i++) { h.v[i] = a.v[i] - b.v[i]; s.v[i] = h.v[i] ** 2; }
  const e = blur(s, 6);
  for (let i = 0; i < h.v.length; i++) h.v[i] = Math.max(-2, Math.min(2, h.v[i] / Math.sqrt(e.v[i] + 4)));
  return h;
}

// ---- Fast Fourier transform of an n by n square, n a power of two.
function fourier(n) {
  const cos = new Float64Array(n / 2), sin = new Float64Array(n / 2), swap = new Uint32Array(n), bits = Math.log2(n);
  for (let i = 0; i < n / 2; i++) { cos[i] = Math.cos(2 * Math.PI * i / n); sin[i] = -Math.sin(2 * Math.PI * i / n); }
  for (let i = 0; i < n; i++) { let r = 0; for (let b = 0; b < bits; b++) r |= ((i >> b) & 1) << (bits - 1 - b); swap[i] = r; }
  const a = new Float64Array(n), b = new Float64Array(n), re2 = new Float32Array(n * n), im2 = new Float32Array(n * n);
  const rows = (re, im, outRe, outIm) => {
    for (let y = 0; y < n; y++) {
      const at = y * n;
      for (let i = 0; i < n; i++) { const k = swap[i]; a[k] = re[at + i]; b[k] = im[at + i]; }
      for (let i = 0; i < n; i += 2) { const x = a[i + 1], z = b[i + 1]; a[i + 1] = a[i] - x; b[i + 1] = b[i] - z; a[i] += x; b[i] += z; }
      for (let half = 2; half < n; half *= 2) {
        const jump = n / (2 * half);
        for (let k = 0, t = 0; k < half; k++, t += jump) {
          const c = cos[t], d = sin[t];
          for (let p = k; p < n; p += 2 * half) { const q = p + half, x = a[q] * c - b[q] * d, z = a[q] * d + b[q] * c; a[q] = a[p] - x; b[q] = b[p] - z; a[p] += x; b[p] += z; }
        }
      }
      for (let i = 0, k = y; i < n; i++, k += n) { outRe[k] = a[i]; outIm[k] = b[i]; }
    }
  };
  return (re, im) => { rows(re, im, re2, im2); rows(re2, im2, re, im); };
}
const FFT = {};
const pack = (n, ...p) => { const re = new Float32Array(n * n), im = new Float32Array(n * n); p.forEach((q, k) => { if (q) for (let y = 0; y < Math.min(n, q.h); y++) for (let x = 0; x < Math.min(n, q.w); x++) (k ? im : re)[y * n + x] = q.v[y * q.w + x]; }); return [re, im]; };
const squares = p => { const s = new Float64Array((p.w + 1) * (p.h + 1)); for (let y = 0; y < p.h; y++) { let r = 0; for (let x = 0; x < p.w; x++) { r += p.v[y * p.w + x] ** 2; s[(y + 1) * (p.w + 1) + x + 1] = s[y * (p.w + 1) + x + 1] + r; } } return { s, n: p.w + 1 }; };
const boxOf = ({ s, n }, x0, y0, x1, y1) => s[y1 * n + x1] - s[y0 * n + x1] - s[y1 * n + x0] + s[y0 * n + x0];

// ---- 1. Which map, how big, where. Sizes are "map widths across the screenshot".
// The whole map on a 16:9 screen is 1.78 wide, so the search has to go a little past that.
const SIZES = { from: .22, middle: .54, to: 1.9, step: 1.055 }, CLEAR = 26;    // CLEAR: a fit this strong ends the search
// the map pictures' texture at two sizes, once: pics = [{ data, w, h }]
function mapTextures(pics) {
  const out = {}, tones = pics.map(gray);
  for (const [G, n] of [[256, 512], [128, 256]]) {
    const f = tones.map(p => texture(shrink(p, G, G))), pairs = [], go = FFT[n] ??= fourier(n);
    for (let i = 0; i < f.length; i += 2) { const q = pack(n, f[i], f[i + 1]); go(...q); pairs.push(q); }
    out[G] = { G, n, f, pairs, sq: f.map(squares) };
  }
  out.fine = tones.map(p => texture(p)); out.side = pics[0].w;
  return out;
}
function slide(tone, size, T) {
  const { G, n, f, pairs, sq } = T, w = Math.round(size * G), h = Math.max(8, Math.round(size * G * tone.h / tone.w)), found = [];
  if (w > n || h > n) return found;
  const t = texture(shrink(tone, w, h)), ts = squares(t), [tr, ti] = pack(n, t), go = FFT[n]; go(tr, ti);
  const least = .5 * w * h, fits = Math.min(w, G) * Math.min(h, G) < least ? .8 * Math.min(w, G) * Math.min(h, G) : least;
  pairs.forEach(([fr, fi], k) => {
    const re = new Float32Array(n * n), im = new Float32Array(n * n);
    for (let i = 0; i < re.length; i++) { re[i] = fr[i] * tr[i] + fi[i] * ti[i]; im[i] = -(fi[i] * tr[i] - fr[i] * ti[i]); }   // conjugate, so the forward transform runs backward
    go(re, im);
    for (const part of [0, 1]) {
      const map = 2 * k + part; if (map >= f.length) continue;
      let best = null; const v = part ? im : re, sign = part ? -1 : 1, area = n * n;
      for (let y = 1 - h; y < G; y++) {
        const y0 = Math.max(0, y), y1 = Math.min(G, y + h); if ((y1 - y0) * Math.min(w, G) < fits) continue;
        for (let x = 1 - w; x < G; x++) {
          const x0 = Math.max(0, x), x1 = Math.min(G, x + w), seen = (x1 - x0) * (y1 - y0); if (seen < fits) continue;
          const c = sign * v[((y + n) % n) * n + (x + n) % n] / area; if (c <= 0) continue;
          const r = c / Math.sqrt(boxOf(sq[map], x0, y0, x1, y1) * boxOf(ts, x0 - x, y0 - y, x1 - x, y1 - y) + 1), z = r * Math.sqrt(seen);
          if (!best || z > best.z) best = { map, size, x: x / G, y: y / G, r, z };
        }
      }
      if (best) found.push(best);
    }
  });
  return found;
}
// Settle one fit at full detail: nearby sizes and shifts, straight comparison on a sample of pixels
function settle(tone, fit, T) {
  const S = T.side, f = T.fine[fit.map], grids = {};
  const score = (size, x, y) => {
    const w = Math.round(size * S), g = grids[w] ??= texture(shrink(tone, w, Math.max(8, Math.round(w * tone.h / tone.w))));
    let ab = 0, aa = 0, bb = 0, n = 0; const ox = Math.round(x * S), oy = Math.round(y * S), step = w * g.h > 30000 ? 3 : 2;
    for (let j = Math.max(0, -oy); j < Math.min(g.h, S - oy); j += step) for (let i = Math.max(0, -ox); i < Math.min(g.w, S - ox); i += step) { const a = g.v[j * g.w + i], b = f.v[(j + oy) * S + i + ox]; ab += a * b; aa += a * a; bb += b * b; n++; }
    return n ? ab / Math.sqrt(aa * bb + 1) : -1;
  };
  let best = { ...fit, r: -1 };
  const cx = fit.x + fit.size / 2, cy = fit.y + fit.size * tone.h / tone.w / 2;
  for (const [span, by, shifts, unit] of [[.05, .01, 12, 2], [.01, .0025, 2, 1]]) {
    const mid = { ...best, cx: best.r < 0 ? cx : best.x + best.size / 2, cy: best.r < 0 ? cy : best.y + best.size * tone.h / tone.w / 2 };
    for (let d = -span; d <= span + 1e-9; d += by) {
      const size = mid.size * (1 + d), x0 = mid.cx - size / 2, y0 = mid.cy - size * tone.h / tone.w / 2;
      for (let j = -shifts; j <= shifts; j += unit) for (let i = -shifts; i <= shifts; i += unit) { const x = x0 + i / S, y = y0 + j / S, r = score(size, x, y); if (r > best.r) best = { ...fit, size, x, y, r }; }
    }
  }
  return best;
}
async function locate(img, T, rest) {
  const tone = gray(img), sizes = []; let all = [];
  for (let size = SIZES.middle; size < SIZES.to; size *= SIZES.step) sizes.push(size);
  const wide = sizes.length;
  for (let size = SIZES.middle / SIZES.step; size > SIZES.from; size /= SIZES.step) sizes.push(size);      // zoomed-in screenshots take longer, so they come second
  const top = list => list.reduce((m, a) => Math.max(m, a.z), 0);
  for (let i = 0; i < sizes.length; i++) {
    if (i === wide && top(all) > CLEAR) break;
    all.push(...slide(tone, sizes[i], T[i < wide ? 128 : 256])); if (rest) await rest(i / sizes.length);
  }
  all.sort((a, b) => b.z - a.z);
  const picks = [];
  for (const a of all) if (picks.length < 4 && a.z > all[0].z * .8 && !picks.some(b => b.map === a.map && Math.abs(Math.log(a.size / b.size)) < .12 && Math.hypot(a.x + a.size / 2 - b.x - b.size / 2, a.y - b.y) < .08)) picks.push(a);
  const out = []; for (const a of picks) { out.push({ ...settle(tone, a, T), coarse: a.z }); if (rest) await rest(1); }
  for (const a of out) a.sure = a.r * Math.sqrt(Math.min(1, a.size));
  return out.sort((a, b) => b.sure - a.sure);
}

// ---- 2. The rings. All in pixels of the screenshot, which is `per` pixels to the meter.
function bend(map, fit, w, h) {                                // a map plane as the screenshot would show it; NaN off the map
  const out = plane(w, h), k = fit.size * map.w / w, ox = fit.x * map.w, oy = fit.y * map.h;
  for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
    const x = ox + (i + .5) * k - .5, y = oy + (j + .5) * k - .5, a = Math.floor(x), b = Math.floor(y);
    if (a < 0 || b < 0 || a >= map.w - 1 || b >= map.h - 1) { out.v[j * w + i] = NaN; continue; }
    const s = x - a, t = y - b, n = b * map.w + a, v = map.v;
    out.v[j * w + i] = (v[n] * (1 - s) + v[n + 1] * s) * (1 - t) + (v[n + map.w] * (1 - s) + v[n + map.w + 1] * s) * t;
  }
  return out;
}
// The screenshot minus the map: three planes that hold only what the game painted on top
function tints(img, pic, fit) {
  const { w, h } = img;
  return [0, 1, 2].map(k => {
    const pick = (...c) => c[k], shot = blur(channel(img, pick), 1.6), map = bend(blur(channel(pic, pick), Math.max(.4, 1.2 * fit.size * pic.w / w)), fit, w, h), out = plane(w, h);
    const side = map.v.map(v => Number.isNaN(v) ? 45 : v);
    // how strongly the map shows through, from fine detail only
    const a = blur({ w, h, v: side }, 5), b = blur(shot, 5); let ab = 0, aa = 1;
    for (let i = 0; i < side.length; i++) { const p = side[i] - a.v[i], q = shot.v[i] - b.v[i]; if (Math.abs(q) < 40) { ab += p * q; aa += p * p; } }
    const gain = Math.max(.3, Math.min(1.3, ab / aa));
    for (let i = 0; i < side.length; i++) out.v[i] = shot.v[i] - gain * side[i];
    return out;
  });
}
// How cleanly the tint steps across a circle: 0 for nothing, 1 and up for a painted edge
function stepAt(D, w, h, x, y, r) {
  const n = Math.max(40, Math.min(120, Math.round(r * 1.2))), v = [], sum = [0, 0, 0]; let seen = 0;
  const gap = Math.max(2.2, Math.min(4, r * .09));
  for (let i = 0; i < n; i++) {
    const c = Math.cos(2 * Math.PI * i / n), s = Math.sin(2 * Math.PI * i / n), d = [0, 0, 0]; let fine = true;
    for (const [sign, by] of [[1, gap], [1, gap * 2], [-1, gap], [-1, gap * 2]]) {
      const a = Math.round(x + c * (r - sign * by)), b = Math.round(y + s * (r - sign * by));
      if (a < 1 || b < 1 || a >= w - 1 || b >= h - 1) { fine = false; break; }
      for (let k = 0; k < 3; k++) d[k] += sign * D[k].v[b * w + a] / 2;
    }
    if (!fine) continue;
    seen++; v.push(d); for (let k = 0; k < 3; k++) sum[k] += d[k];
  }
  if (seen < n * .22 || seen < 12) return { score: 0, seen: seen / n, tone: [0, 0, 0] };
  // the middle value of each colour resists names and icons on the line
  const tone = [0, 1, 2].map(k => v.map(d => d[k]).sort((a, b) => a - b)[seen >> 1]), size = Math.hypot(...tone) || 1;
  let same = 0; const along = v.map(d => (d[0] * tone[0] + d[1] * tone[1] + d[2] * tone[2]) / size);
  for (const a of along) if (a > size * .4) same++;
  const off = along.map(a => Math.abs(a - size)).sort((a, b) => a - b)[seen >> 1];
  return { score: (same / seen) * size / (off + 5) * Math.min(1, Math.sqrt(seen / n / .5)), same: same / seen, size, seen: seen / n, tone };
}
function centers(D, w, h, r, most) {                          // likely centers of circles of about this radius, by letting every edge vote
  const cell = Math.max(2, r / 22), gw = Math.ceil((w + 2 * r) / cell) + 1, gh = Math.ceil((h + 2 * r) / cell) + 1, votes = new Float32Array(gw * gh), step = r > 60 ? 2 : 1;
  for (const p of D) for (let y = 2; y < h - 2; y += step) for (let x = 2; x < w - 2; x += step) {
    const i = y * w + x, gx = p.v[i + 2] - p.v[i - 2], gy = p.v[i + 2 * w] - p.v[i - 2 * w], g = Math.hypot(gx, gy); if (g < 3) continue;
    const by = Math.min(g, 25) / g;
    for (const sign of [r, -r]) {
      const a = (x + gx / g * sign + r) / cell, b = (y + gy / g * sign + r) / cell, c = Math.floor(a), d = Math.floor(b);
      if (c >= 0 && d >= 0 && c < gw - 1 && d < gh - 1) { const s = a - c, t = b - d, u = g * by; votes[d * gw + c] += u * (1 - s) * (1 - t); votes[d * gw + c + 1] += u * s * (1 - t); votes[(d + 1) * gw + c] += u * (1 - s) * t; votes[(d + 1) * gw + c + 1] += u * s * t; }
    }
  }
  const soft = blur({ w: gw, h: gh, v: votes }, 1), out = [];
  // fewer edge pixels can vote for a center whose circle is partly cut off, so weigh by how much of it shows
  const part = new Float32Array(gw * gh);
  for (let j = 0; j < gh; j++) for (let i = 0; i < gw; i++) { let n = 0; for (let k = 0; k < 24; k++) { const x = i * cell - r + r * Math.cos(k * Math.PI / 12), y = j * cell - r + r * Math.sin(k * Math.PI / 12); n += x > 0 && y > 0 && x < w && y < h; } part[j * gw + i] = n / 24; soft.v[j * gw + i] *= n < 5 ? 0 : 1 / Math.sqrt(n / 24); }
  const top = soft.v.reduce((a, b) => Math.max(a, b), 0), order = [...soft.v.keys()].filter(i => soft.v[i] > top * .3).sort((a, b) => soft.v[b] - soft.v[a]);
  for (const i of order) { const x = (i % gw) * cell - r, y = Math.floor(i / gw) * cell - r; if (!out.some(p => Math.hypot(p.x - x, p.y - y) < r * .2)) { out.push({ x, y }); if (out.length >= most) break; } }
  return out;
}
function polish(D, w, h, c, r0, loose) {
  let best = { ...c, r: r0, ...stepAt(D, w, h, c.x, c.y, r0) };
  for (const by of [Math.max(3, r0 * .06), Math.max(1.5, r0 * .025), 1, .5]) for (let again = true, turns = 0; again && turns < 8; turns++) {
    again = false; const p = best;
    for (const [i, j, k] of [[1, 0, 0], [-1, 0, 0], [0, 1, 0], [0, -1, 0], [0, 0, 1], [0, 0, -1], [1, 1, 0], [-1, -1, 0], [1, -1, 0], [-1, 1, 0], [1, 0, 1], [-1, 0, 1], [0, 1, 1], [0, -1, 1], [1, 0, -1], [-1, 0, -1], [0, 1, -1], [0, -1, -1]]) {
      const x = p.x + i * by, y = p.y + j * by, r = p.r + k * by; if (Math.abs(r / r0 - 1) > loose) continue;
      const s = stepAt(D, w, h, x, y, r); if (s.score > best.score + 1e-6) { best = { x, y, r, ...s }; again = true; }
    }
  }
  return best;
}
// Best circles for each ring. radii = [[Ring 1, ...], other sizes seen in the game], as fractions of the map
async function candidates(img, pic, fit, radii, rest) {
  const { w, h } = img, per = w / fit.size, D = tints(img, pic, fit), list = {};
  for (let n = 1; n <= 4; n++) {
    const seen = [], sizes = [...new Set(radii.map(r => r[n - 1] * per))].filter(r => r >= 9);
    for (const r of sizes) for (const c of centers(D, w, h, r, 14)) {
      const b = polish(D, w, h, c, r, sizes.length > 1 ? .045 : .07), old = seen.findIndex(p => Math.hypot(p.x - b.x, p.y - b.y) < r * .12);
      b.closed = b.tone[0] < -8 && b.tone[0] < Math.min(b.tone[1], b.tone[2]) - 8;                     // red only outside: the storm starts here
      b.n = n; b.r0 = r;
      if (b.score > .5) { if (old < 0) seen.push(b); else if (b.score > seen[old].score) seen[old] = b; }
    }
    list[n] = seen.sort((a, b) => b.score - a.score).slice(0, 6); if (rest) await rest(1);
  }
  // share of the screenshot that lies in the storm
  let red = 0; for (let i = 0; i < D[0].v.length; i++) red += D[0].v[i] - (D[1].v[i] + D[2].v[i]) / 2 > 22;
  return { list, per, storm: red / D[0].v.length };
}
// Which circles to believe. The game draws the closed ring with the next one inside it, or only the next one; a survey scan can add one more.
function choose({ list, storm }) {
  const all = [1, 2, 3, 4].flatMap(n => list[n]), fits = (a, b) => Math.hypot(a.x - b.x, a.y - b.y) < (a.r0 - b.r0) * 1.05 + 4, sets = [];
  for (const a of all) for (const b of list[a.n + 1] || []) {
    if (!fits(a, b) || b.closed) continue;
    if (a.closed && a.score > .9 && b.score > .9 && a.score + b.score > 3) sets.push({ worth: a.score + b.score, rings: [a, b] });
    if (!a.closed && a.n === 1 && storm < .25 && a.score > 2 && b.score > 1.1) sets.push({ worth: a.score * 1.6 + b.score, rings: [a, b] });
  }
  for (const a of all) {
    if (a.closed) { if (a.score > 2.4) sets.push({ worth: a.score * .8, rings: [a] }); }
    else if (a.n === 1) { if (a.score > 1.9 && storm < .25) sets.push({ worth: a.score * 1.6, rings: [a] }); }
    else if (a.score > (a.r < 45 ? 4 : 3.2) && storm > .04) sets.push({ worth: a.score * .8, rings: [a] });
  }
  return sets.sort((a, b) => b.worth - a.worth)[0]?.rings || [];
}

// The whole reading. shot and pics are image data (long side about 640 for the shot, 512 for the map pictures); radii per map as in candidates().
// Gives { map, sure, rings: [{ n, u, v, x, y, r }] } with u, v as fractions of the map and x, y, r in screenshot pixels; map is -1 when none fits.
const SURE = .17;
async function readShot(shot, pics, textures, radii, rest) {
  const [fit] = await locate(shot, textures, rest);
  if (!fit || fit.sure < SURE) return { map: -1, sure: fit ? fit.sure : 0, rings: [] };
  const found = await candidates(shot, pics[fit.map], fit, radii[fit.map], rest);
  // circles are found in pixel numbers, and the middle of pixel 0 is at .5
  return { map: fit.map, sure: fit.sure, fit, rings: choose(found).map(b => ({ n: b.n, u: fit.x + (b.x + .5) / found.per, v: fit.y + (b.y + .5) / found.per, x: b.x + .5, y: b.y + .5, r: b.r, bigger: b.r / (radii[fit.map][0][b.n - 1] * found.per) })) };
}

return { mapTextures, readShot, locate, candidates, choose, SURE };
})();
