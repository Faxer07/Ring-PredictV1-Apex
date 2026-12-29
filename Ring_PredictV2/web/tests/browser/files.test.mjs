// The data files on the Settings page (site/js/data-files.js, settings.js), the page without a network (site/sw.js), and the way
// from http to https (site/js/first.js)
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { address, another, loaded, pause, photo, place, until, visit, withBrowser } from './page.mjs';

withBrowser();

const data = name => join(dirname(fileURLToPath(import.meta.url)), '..', '..', '..', 'data', name);
const said = (page, kind) => until(page, kind => document.querySelector(`#settings .notice.${kind} span`)?.textContent, kind);
const own = change => { const maps = JSON.parse(readFileSync(data('maps.json'), 'utf8')); change(maps); return [{ name: 'my maps.json', mimeType: 'application/json', buffer: Buffer.from(JSON.stringify(maps)) }]; };
const myCorner = maps => maps[0].pois.unshift({ name: 'My Corner', x: 500, y: 500 });
// The locations of the first map, as the Maps page lists them
async function locations(page) {
    await page.tap('.places a[href="#maps"]');
    await page.waitForSelector('#maps', { state: 'visible' });
    if (!await page.locator('#atlas .card:first-child .row').count()) await page.tap('#atlas .card:first-child .head');
    const names = await page.locator('#atlas .card:first-child .row span').allTextContents();
    await page.tap('.places a[href="#options"]');
    await page.waitForSelector('#options', { state: 'visible' });
    return names;
}

visit('data files of the player\'s own are used, kept, and given up again', { at: '#options' }, async page => {
    const before = await locations(page);
    await page.setInputFiles('#from-files', own(myCorner));
    assert.match(await said(page, 'good'), /maps\.json/);
    assert.ok((await locations(page)).includes('My Corner'));
    await page.reload();
    await loaded(page);
    assert.ok((await locations(page)).includes('My Corner'), 'they are still there when the page is opened again');
    await page.tap('text=Reset Data to Defaults');
    await page.tap('text=Yes, Reset');
    assert.match(await said(page, 'good'), /built-in data/);
    await page.reload();
    await loaded(page);
    assert.deepEqual(await locations(page), before);
});

visit('a file that does not fit changes nothing, and the reason is told', { at: '#options' }, async page => {
    const before = await locations(page);
    await page.setInputFiles('#from-files', [{ name: 'broken.json', mimeType: 'application/json', buffer: Buffer.from('[{"name": ') }]);
    assert.match(await said(page, 'bad'), /^Nothing was imported\. broken\.json: not valid JSON/);
    await page.setInputFiles('#from-files', own(maps => { maps[0].name = 'MOON'; }));
    await until(page, () => /there is no map "E-DISTRICT" in maps\.json/.test(document.querySelector('#settings .notice.bad span')?.textContent));
    assert.deepEqual(await locations(page), before);
});

visit('the three files can be saved, exactly as they are', { at: '#options', acceptDownloads: true }, async page => {
    await page.tap('text=Export Data...');
    for (const name of ['maps.json', 'zoneStats.json', 'recordedGames.json']) {
        const [download] = await Promise.all([page.waitForEvent('download'), page.tap(`.files button:has-text("${name}")`)]);
        assert.equal(download.suggestedFilename(), name);
        assert.ok(readFileSync(await download.path()).equals(readFileSync(data(name))), name);
    }
});

visit('after the first visit the page works without a network, photos included', { serviceWorkers: 'allow' }, async page => {
    const server = await another(page);
    await page.goto(server.address);
    // The visit is over once the service worker has every file, and the page its reader, which it loads last
    await until(page, async () => (await navigator.serviceWorker.getRegistration())?.active?.state === 'activated');
    assert.ok(await page.evaluate(async () => (await import(new URL('js/reader.js', document.baseURI))).warmUp()), 'the page has its reader');
    await server.stop();
    await page.reload();
    await loaded(page);
    await page.setInputFiles('#from-camera', photo('by-hand'));
    await until(page, () => 'check' in document.documentElement.dataset);
    assert.equal(await page.inputValue('#check-ring'), '2');
    await page.tap('#confirm');
    await page.tap('.places a[href="#maps"]');
    await until(page, () => [...document.querySelectorAll('.thumb img')].every(i => i.complete && i.naturalWidth > 0));
    await pause(200);
});

// For some minutes after an update GitHub Pages may still hand out a file of the version before. Kept beside the new ones it
// would stay for good, in a page that no longer fits together.
const web = join(dirname(fileURLToPath(import.meta.url)), '..', '..'), status = readFileSync(join(web, 'site', 'js', 'status.js'), 'utf8');
visit('a file of another version is not kept: the page waits until it gets its own', {
    serviceWorkers: 'allow', skip: process.env.RP_ADDRESS ? 'changes a file on the server' : false, before: () => place('js/status.js', `${status}// of the version before\n`),
}, async page => {
    const settled = () => page.evaluate(async () => {
        const { installing, waiting, active } = await navigator.serviceWorker.register('sw.js'), worker = installing ?? waiting ?? active;
        while (worker && !['activated', 'redundant'].includes(worker.state)) await new Promise(done => worker.addEventListener('statechange', done, { once: true }));
        return worker?.state ?? 'redundant';
    });
    assert.equal(await settled(), 'redundant');
    place('js/status.js', status);
    assert.equal(await settled(), 'activated');
});

// The large pictures of the maps are fetched, and kept, when somebody looks at them
visit('a new picture of a map takes the place of the one that was kept', {
    serviceWorkers: 'allow', skip: process.env.RP_ADDRESS ? 'changes files on the server' : false,
}, async page => {
    const name = 'maps/map-e-district.webp', picture = map => readFileSync(join(web, '..', 'resources', 'images', `map-${map}.webp`));
    const before = picture('e-district'), after = picture('broken-moon');
    const digest = bytes => createHash('sha256').update(bytes).digest('hex').slice(0, 16);
    const size = () => page.evaluate(async name => (await (await fetch(new URL(name, document.baseURI))).arrayBuffer()).byteLength, name);
    const waits = wanted => until(page, async ([page, wanted]) => Boolean((await navigator.serviceWorker.getRegistration(page)).waiting) === wanted, [address, wanted]);
    await until(page, async () => (await navigator.serviceWorker.getRegistration())?.active?.state === 'activated');
    await page.reload();
    assert.equal(await size(), before.length);

    place('sw.js', `${(await (await fetch(`${address}sw.js`)).text()).replace(digest(before), digest(after))}// the next version\n`);
    await page.evaluate(async () => (await navigator.serviceWorker.getRegistration()).update());
    await waits(true);
    // It takes over once nobody has the page open any more, and a browser needs a moment to notice. So go somewhere else first:
    // whoever is back sooner still gets the version before.
    place('../elsewhere.html', '<!DOCTYPE html><link rel="icon" href="data:,">');
    await page.goto(new URL('../elsewhere.html', address).href);
    await waits(false);
    await page.goto(address);
    assert.equal(await size(), before.length, 'the server still has the older picture');
    place(name, after);
    assert.equal(await size(), after.length);
});

// GitHub Pages can hand out a page over http as well, where browsers give it neither the camera nor a service worker. A page
// that is online is asked for over http as it is; otherwise the files of this version play the part of GitHub.
visit('on GitHub Pages http leads to https, to the same place', {}, async page => {
    const live = /^https:\/\/[^/]+\.github\.io\//.test(address), secure = live ? address : 'https://somebody.github.io/Ring-PredictV1-Apex/';
    if (!live) await page.route(/^https?:\/\/somebody\.github\.io\//, async route => {
        const response = await route.fetch({ url: route.request().url().replace(secure.replace('https', 'http'), address).replace(secure, address) });
        await route.fulfill({ response });
    });
    await page.goto(`${secure.replace('https', 'http')}?from=a-link#location-3-5`, { waitUntil: 'commit' });
    await page.waitForURL(`${secure}?from=a-link#location-3-5`);
    await loaded(page);
    assert.equal(await page.evaluate(() => isSecureContext && document.documentElement.dataset.page), 'location');
});
