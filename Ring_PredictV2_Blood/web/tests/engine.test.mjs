// The two WebAssembly modules written in Blood, as web/build.sh put them into the page
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { test } from 'node:test';
import { fileURLToPath } from 'node:url';
import { start } from '../site/js/blood.js';

const here = dirname(fileURLToPath(import.meta.url)), engine = join(here, '..', 'site', 'engine'), project = join(here, '..', '..');
const read = file => readFileSync(join(project, file), 'utf8');
const engineOf = name => start(new WebAssembly.Module(readFileSync(join(engine, `${name}.wasm`))), name);

// tests/fixtures/engine_reference.json holds what Ring Predictor V1 answered. The native engine is held to it as well
// (tests/tst_engine.cpp). On top of that come two rules of src/Session.cpp: a ring that recorded games all but never had
// gets no odds, and spots below 1% are left out.
test('the odds module answers what Ring Predictor V1 answered', async () => {
    const odds = engineOf('odds'), ask = request => JSON.parse(odds.asked('ask', JSON.stringify(request)));
    const texts = ['maps', 'zoneStats', 'recordedGames'].map(name => read(`data/${name}.json`)), maps = JSON.parse(texts[0]);
    const { info } = ask({ do: 'data', texts });
    const cases = JSON.parse(read('tests/fixtures/engine_reference.json'));
    assert.ok(cases.length >= 40);
    for (const { map, ring, x, y, cell, weight, ...then } of cases) {
        const what = `${map}, Ring ${ring} at ${x}, ${y}`, index = info.maps.findIndex(m => m.name === map);
        const measured = maps[index].accuracy.find(a => a.ring === ring);
        const hasOdds = then.hasOdds && !(measured && weight < measured.rareEvidence / 10), spots = then.spots.filter(spot => spot.p >= .01);
        ask({ do: 'map', index });
        ask({ do: 'newGame' });
        ask({ do: 'stage', ring });
        const answer = ask({ do: 'tap', x, y }).view.odds;
        assert.equal(answer.has, hasOdds, what);
        if (!hasOdds) continue;
        assert.equal(answer.spots.length, spots.length, what);
        for (const [i, spot] of spots.entries()) {
            assert.ok(Math.hypot(answer.spots[i].x - spot.x, answer.spots[i].y - spot.y) <= 1.5 * cell, `${what}: spot ${i + 1} is at ${answer.spots[i].x}, ${answer.spots[i].y}, and was at ${spot.x}, ${spot.y}`);
            assert.ok(Math.abs(parseFloat(answer.spots[i].percent) - 100 * spot.p) < 1.7, `${what}: spot ${i + 1} has ${answer.spots[i].percent}, and had ${(100 * spot.p).toFixed(1)}%`);
        }
    }
});

test('a request that is no JSON, or asks for nothing known, is answered with an error', () => {
    const odds = engineOf('odds');
    assert.equal(JSON.parse(odds.asked('ask', '{"do":')).error, 'The request is no JSON');
    assert.equal(JSON.parse(odds.asked('ask', '{"do":"view"}')).error, 'There is no data yet');
});

test('the reader names the pictures it wants, and finds no map in an empty picture', () => {
    const reader = engineOf('reader'), files = JSON.parse(reader.asked('maps', read('data/maps.json')));
    assert.equal(new Set(files).size, files.length);
    assert.ok(files.length >= 5);
    reader.call('learn');
    const { map, rings } = JSON.parse(reader.asked('read', 64, 48, new Uint8Array(64 * 48 * 4), 0, -1));
    assert.deepEqual([map, rings], [-1, []]);
});
