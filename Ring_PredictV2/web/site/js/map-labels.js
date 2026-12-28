// Where the names of the locations go on the map: arithmetic only, the same rules as in the Windows program
// (src/MapRenderer.cpp). Lengths are pixels of the panel, places are { x, y }.

export function splitName(name) {
    const words = name.split(' ').filter(Boolean);
    if (name.length < 11 || words.length < 2) return [name];
    let best = 1, gap = 99;
    for (let i = 1; i < words.length; i++) {
        const d = Math.abs(words.slice(0, i).join(' ').length - words.slice(i).join(' ').length);
        if (d < gap) [gap, best] = [d, i];
    }
    return [words.slice(0, best).join(' '), words.slice(best).join(' ')];
}

export function areaOf(points) {
    let sum = 0;
    points.forEach((p, i) => { const q = points[(i + 1) % points.length]; sum += (p.x * q.y - q.x * p.y) / 2; });
    return sum;
}

export function middleOf(points) {
    const six = 6 * areaOf(points);
    let x = 0, y = 0;
    points.forEach((p, i) => {
        const q = points[(i + 1) % points.length], t = p.x * q.y - q.x * p.y;
        x += (p.x + q.x) * t;
        y += (p.y + q.y) * t;
    });
    return six ? { x: x / six, y: y / six } : points[0];
}

export function holds(points, x, y) {
    let hit = false;
    for (let i = 0, j = points.length - 1; i < points.length; j = i++) {
        const a = points[i], b = points[j];
        if ((a.y > y) !== (b.y > y) && x < (b.x - a.x) * (y - a.y) / (b.y - a.y) + a.x) hit = !hit;
    }
    return hit;
}

// The part of a location that is inside the panel, or nothing if only a sliver is
export function visiblePart(points, w, h, least) {
    for (const [axis, limit, sign] of [['x', 8, 1], ['x', w - 8, -1], ['y', 8, 1], ['y', h - 8, -1]]) {
        const out = [];
        points.forEach((p, i) => {
            const q = points[(i + 1) % points.length], a = (p[axis] - limit) * sign, b = (q[axis] - limit) * sign;
            if (a >= 0) out.push(p);
            if (a * b < 0) { const t = a / (a - b); out.push({ x: p.x + (q.x - p.x) * t, y: p.y + (q.y - p.y) * t }); }
        });
        points = out;
        if (points.length < 3) return [];
    }
    return Math.abs(areaOf(points)) < least ? [] : points;
}

// Names for the panel as it stands, biggest locations first, wherever one fits.
//
//   pois      [{ name, x, y, area, placeholder, outline: [x, y, x, y, ...] }], in meters
//   to        a place in meters -> a place in the panel
//   ring      { x, y, r } in the panel: no name crosses its line while there is another place
//   taken     [{ left, top, right, bottom }]: buttons, badges, the scale
//   advance   (text) -> how wide it is written
//   beyond    also names up to this far outside the panel, for a map that is about to slide
//
// Answers with [{ lines, x, y, outside }]; outside: beyond the ring's line.
export function placeNames({ pois, to, scale, w, h, ring, taken, size, zoomed, advance, pull = null, beyond = 0 }) {
    const used = [...taken], placed = [];
    const isFree = (b, hidden) => {
        if (hidden ? !(b.right < 0 || b.bottom < 0 || b.left > w || b.top > h) : !(b.left > 3 && b.top > 3 && b.right < w - 3 && b.bottom < h - 3)) return false;
        return !used.some(q => b.left < q.right && b.right > q.left && b.top < q.bottom && b.bottom > q.top);
    };
    const fits = (lines, at, overLine = false, hidden = false) => {
        const wide = Math.max(...lines.map(advance)), tall = lines.length * size;
        const b = { left: at.x - wide / 2 - 2, top: at.y - tall / 2 - 1, right: at.x + wide / 2 + 2, bottom: at.y + tall / 2 + 1 };
        const nearest = Math.hypot(Math.max(b.left - ring.x, 0, ring.x - b.right), Math.max(b.top - ring.y, 0, ring.y - b.bottom));
        const farthest = Math.hypot(Math.max(ring.x - b.left, b.right - ring.x), Math.max(ring.y - b.top, b.bottom - ring.y));
        if (!isFree(b, hidden) || (!overLine && nearest < ring.r + 5 && farthest > ring.r - 5)) return false;
        placed.push({ lines, x: at.x, y: at.y, outside: nearest > ring.r });
        used.push({ ...b, left: b.left - size * .6, right: b.right + size * .6 });       // names side by side must not read as one
        return true;
    };

    if (pull) for (const off of [23, -23, 34]) if (fits(['PULL CENTER'], { x: pull.x, y: pull.y + off })) break;

    const order = pois.filter(z => !z.placeholder).sort((a, b) => b.area - a.area);
    let names = [];
    const outOfSight = [];
    for (const z of order) {
        const at = to(z), shape = [];
        if (z.outline.length >= 6) for (let i = 0; i < z.outline.length; i += 2) shape.push(to({ x: z.outline[i], y: z.outline[i + 1] }));
        else for (let i = 0; i < 16; i++) shape.push({ x: at.x + Math.cos(i * Math.PI / 8) * 110 * scale, y: at.y + Math.sin(i * Math.PI / 8) * 110 * scale });
        const lines = splitName(z.name.toUpperCase()), ground = visiblePart(shape, w, h, zoomed ? 1800 : 300);
        if (!ground.length) { outOfSight.push({ lines, at }); continue; }
        names.push({ lines, ground, at: holds(ground, at.x, at.y) ? at : middleOf(ground) });
    }

    // at the location's own point, or else at the nearest free place inside it, or up to so many pixels beside it
    const gap = zoomed ? 14 : 8;
    const written = (n, overLine, beside) => {
        if (fits(n.lines, n.at, overLine)) return true;
        const xs = n.ground.map(p => p.x), ys = n.ground.map(p => p.y), places = [];
        for (let y = Math.min(...ys) - beside + gap; y < Math.max(...ys) + beside; y += gap)
            for (let x = Math.min(...xs) - beside + gap; x < Math.max(...xs) + beside; x += gap)
                if (beside > 0 || holds(n.ground, x, y)) places.push({ x, y, far: Math.hypot(x - n.at.x, y - n.at.y) });
        return places.sort((a, b) => a.far - b.far).some(p => fits(n.lines, p, overLine));
    };
    names = names.filter(n => !written(n, false, 0));
    // the whole map names every location: those still without a place may cross the ring's line, or stand beside their location
    if (!zoomed) {
        names = names.filter(n => !written(n, true, 0));
        names = names.filter(n => !written(n, true, 40));
    }
    if (beyond) for (const n of outOfSight) if (n.at.x > -beyond && n.at.y > -beyond && n.at.x < w + beyond && n.at.y < h + beyond) fits(n.lines, n.at, true, true);
    return placed;
}
