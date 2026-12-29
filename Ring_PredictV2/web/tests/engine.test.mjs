// The two WebAssembly modules as they are in the repository (site/engine, made by tools/build-engine.sh)
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { test } from 'node:test';
import { fileURLToPath, pathToFileURL } from 'node:url';
import { builtFrom, digest } from '../tools/digest.mjs';

const here = dirname(fileURLToPath(import.meta.url)), engine = join(here, '..', 'site', 'engine'), project = join(here, '..', '..');
const read = file => readFileSync(join(project, file), 'utf8');

test('the modules are those of the C++ sources beside them', () => {
    assert.equal(JSON.parse(readFileSync(builtFrom, 'utf8')).sources, digest(), 'the sources have changed: run web/tools/build-engine.sh and commit web/site/engine');
});

// tests/fixtures/engine_reference.json holds what Ring Predictor V1 answered. The native engine is held to it as well
// (tests/tst_engine.cpp). On top of that come two rules of src/Session.cpp: a ring that recorded games all but never had
// gets no odds, and spots below 1% are left out.
test('the odds module answers what Ring Predictor V1 answered', async () => {
    const { default: create } = await import(pathToFileURL(join(engine, 'odds.js')));
    const module = await create();
    const ask = request => {
        const text = module.stringToNewUTF8(JSON.stringify(request)), answer = module._rp_answer(text);
        module._free(text);
        return JSON.parse(module.UTF8ToString(answer));
    };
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
        const { odds } = ask({ do: 'tap', x, y }).view;
        assert.equal(odds.has, hasOdds, what);
        if (!hasOdds) continue;
        assert.equal(odds.spots.length, spots.length, what);
        for (const [i, spot] of spots.entries()) {
            assert.ok(Math.hypot(odds.spots[i].x - spot.x, odds.spots[i].y - spot.y) <= 1.5 * cell, `${what}: spot ${i + 1} is at ${odds.spots[i].x}, ${odds.spots[i].y}, and was at ${spot.x}, ${spot.y}`);
            assert.ok(Math.abs(parseFloat(odds.spots[i].percent) - 100 * spot.p) < 1.7, `${what}: spot ${i + 1} has ${odds.spots[i].percent}, and had ${(100 * spot.p).toFixed(1)}%`);
        }
    }
});
