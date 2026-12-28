// The places of the names on the map (site/js/map-labels.js)
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { test } from 'node:test';
import { areaOf, holds, middleOf, placeNames, splitName, visiblePart } from '../site/js/map-labels.js';

const maps = JSON.parse(readFileSync(new URL('../../data/maps.json', import.meta.url), 'utf8'));
const square = [{ x: 0, y: 0 }, { x: 10, y: 0 }, { x: 10, y: 10 }, { x: 0, y: 10 }];

test('long names take two lines of about the same length', () => {
    assert.deepEqual(splitName('HEIGHTS'), ['HEIGHTS']);
    assert.deepEqual(splitName('OLD TOWN'), ['OLD TOWN']);
    assert.deepEqual(splitName('SHIPYARD ARCADE'), ['SHIPYARD', 'ARCADE']);
    assert.deepEqual(splitName('THE EPICENTER SOUTH'), ['THE EPICENTER', 'SOUTH']);
});

test('shapes: area, middle, inside, and the part that shows', () => {
    assert.equal(areaOf(square), 100);
    assert.deepEqual(middleOf(square), { x: 5, y: 5 });
    assert.ok(holds(square, 5, 5) && !holds(square, 15, 5));
    const shown = visiblePart([{ x: -50, y: 20 }, { x: 60, y: 20 }, { x: 60, y: 60 }, { x: -50, y: 60 }], 300, 300, 300);
    assert.ok(Math.abs(Math.min(...shown.map(p => p.x)) - 8) < 1e-9);
    assert.deepEqual(visiblePart([{ x: -50, y: 20 }, { x: 9, y: 20 }, { x: 9, y: 60 }, { x: -50, y: 60 }], 300, 300, 300), []);
});

// Every map as a phone shows it, at two sizes
for (const map of maps) for (const side of [300, 366]) test(`${map.name} at ${side} pixels: names stand apart, inside the panel, off the ring`, () => {
    const scale = side / map.view.spanMeters;
    const to = p => ({ x: (p.x - map.view.x) * scale + side / 2, y: (p.y - map.view.y) * scale + side / 2 });
    const pois = map.pois.map(z => ({ ...z, area: Math.abs(areaOf((z.outline ?? []).map(([x, y]) => ({ x, y })))), outline: (z.outline ?? []).flat(), placeholder: !z.x && !z.y }));
    const size = 12, advance = text => text.length * 6.2, ring = { ...to(map.exampleRing), r: map.ringRadiiMeters[1] * scale };
    const button = { left: 0, top: side - 60, right: 100, bottom: side };
    const names = placeNames({ pois, to, scale, w: side, h: side, ring, taken: [button], size, zoomed: false, advance, pull: to(map.pullCenter) });
    const boxes = names.map(n => {
        const wide = Math.max(...n.lines.map(advance)), tall = n.lines.length * size;
        return { left: n.x - wide / 2, right: n.x + wide / 2, top: n.y - tall / 2, bottom: n.y + tall / 2, name: n.lines.join(' ') };
    });
    for (const [i, a] of boxes.entries()) {
        assert.ok(a.left > 0 && a.top > 0 && a.right < side && a.bottom < side, `${a.name} sticks out`);
        for (const b of [button, ...boxes.slice(i + 1)]) assert.ok(a.left >= b.right || a.right <= b.left || a.top >= b.bottom || a.bottom <= b.top, `${a.name} covers ${b.name ?? 'the button'}`);
    }
    assert.ok(names.some(n => n.lines[0] === 'PULL CENTER'));
    assert.ok(names.length > map.pois.length * .6, `only ${names.length - 1} of ${map.pois.length} locations have a name`);
});

test('names beyond the panel are there only when asked for', () => {
    const pois = [{ name: 'Here', x: 100, y: 100, area: 1e4, outline: [50, 50, 150, 50, 150, 150, 50, 150] }, { name: 'There', x: 400, y: 100, area: 1e4, outline: [350, 50, 450, 50, 450, 150, 350, 150] }];
    const about = { pois, to: p => ({ x: p.x, y: p.y }), scale: 1, w: 300, h: 300, ring: { x: 150, y: 150, r: 500 }, taken: [], size: 14, zoomed: true, advance: t => t.length * 7 };
    assert.deepEqual(placeNames(about).map(n => n.lines[0]), ['HERE']);
    assert.deepEqual(placeNames({ ...about, beyond: 200 }).map(n => n.lines[0]), ['HERE', 'THERE']);
});
