// The other pages, their addresses, and what shows while something is still on its way (site/js/route.js, maps.js, location.js)
import assert from 'node:assert/strict';
import { address, chromiumOnly, loaded, maps, pause, place, still, until, visit, withBrowser } from './page.mjs';

withBrowser({ channel: 'chromium', args: ['--use-fake-device-for-media-stream'] });     // a device with a camera, as a phone is

const on = (page, name) => until(page, name => document.documentElement.dataset.page === name, name);
const titled = (page, title) => until(page, title => document.querySelector('#location-title').innerText === title, title);

visit('five maps, their locations, one location, and back', {}, async page => {
    await page.tap('.places a[href="#maps"]');
    await on(page, 'maps');
    assert.deepEqual(await page.$$eval('#atlas .head strong', all => all.map(e => e.innerText)), maps.map(m => m.name));
    await page.tap('#atlas .card:nth-child(2) .head');
    await still(page);
    const rows = page.locator('#atlas .card:nth-child(2) .row');
    assert.equal(await rows.count(), maps[1].pois.length);
    const name = await rows.nth(3).locator('span').first().innerText();
    await rows.nth(3).scrollIntoViewIfNeeded();
    const at = await page.evaluate(() => scrollY);
    await rows.nth(3).tap();
    await on(page, 'location');
    await titled(page, `${name} (on OLYMPUS)`);
    assert.equal(await page.evaluate(() => scrollY), 0);
    await page.tap('#back');
    await on(page, 'maps');
    assert.equal(await page.evaluate(() => scrollY), at, 'the list is where it was left');
    await page.goBack();
    await on(page, 'location');
    await page.goBack();
    await on(page, 'maps');
    await page.goBack();
    await on(page, 'home');
});

visit('an address opens its page', { at: '#location-3-5' }, async page => {
    await titled(page, `${maps[3].pois[5].name} (on STORM POINT)`);
    assert.ok(await page.isVisible('#location-body canvas'));
    await until(page, () => !document.querySelector('#location-body .wait'));          // the picture of the map comes last
});

for (const at of ['#location-9-99', '#location-1', '#location', '#location-a-b']) visit(`an address without a location says so: ${at}`, { at }, async page => {
    await titled(page, 'LOCATION NOT FOUND');
    assert.equal(await page.innerText('#location-body'), 'This location is not in the data files. Go back to Maps for the ones that are.');
    await page.tap('#back');
    await on(page, 'maps');
});

visit('any other address opens Home', { at: '#nowhere' }, async page => {
    assert.ok(await page.isVisible('#map'));
});

// ---- Outlines: the page has its places before the data is there

const boxes = (page, parts) => page.evaluate(parts => parts.map(selector => { const { x, y, width, height } = document.querySelector(selector).getBoundingClientRect(); return [x, y, width, height].map(Math.round); }), parts);
const played = { map: 'E-DISTRICT', stage: 2, rings: { 'E-DISTRICT': { 2: [1000, 900] } } };
for (const [name, at, rings, parts, about] of [
    ['the welcome', '', undefined, ['#board', '.welcome', '#take', '#pick', '#tap'], 0],
    ['Home with a ring', '', played, ['#board', '#stages', '#new-game', '#answer', '#answer .call'], 26],
    ['Maps', '#maps', undefined, ['#atlas .card:nth-child(1)', '#atlas .card:nth-child(5)'], 0],
    ['Settings', '#options', undefined, ['#settings .card:nth-child(1)', '#settings .card:nth-child(2)'], 0],
    ['a location', '#location-0-3', undefined, ['#back', '#location-title', '#location-body .board'], 26],
]) {
    let go;
    const held = new Promise(done => { go = done; });
    const late = page => page.route('**/data/*.json', async route => { await held; await route.continue(); });
    visit(`the outline of ${name} has the places of the page itself`, { at, rings, ready: false, before: late }, async page => {
        await page.waitForSelector(parts.at(-1), { state: 'attached' });
        await pause(400);
        if (name !== 'Settings') assert.ok(await page.locator(`${name === 'Maps' ? '#maps' : name === 'a location' ? '#location' : '#home'} .wait`).count() > 0, 'something is waiting');
        const before = await boxes(page, parts);
        go();
        await loaded(page);
        await pause(700);
        const after = await boxes(page, parts);
        for (const [i, part] of parts.entries()) for (let side = 0; side < 4; side++) {
            assert.ok(Math.abs(after[i][side] - before[i][side]) <= (side === 3 ? about : 1), `${part}: ${before[i]} became ${after[i]}`);
        }
    });
}

const lost = page => page.route('**/data/zoneStats.json', route => route.fulfill({ status: 404, body: '' }));
visit('the data does not arrive: the page says so', { ready: false, before: lost, expect: [/Failed to load resource|404|did not arrive/] }, async page => {
    assert.equal(await until(page, () => document.querySelector('#status .bad span')?.textContent), 'The page did not load completely. zoneStats.json did not arrive. Load it again.');
});

// ---- Other places the page may find itself in

visit('a browser that cannot run it says so', { ready: false, init: [[() => { delete globalThis.OffscreenCanvas; }]] }, async page => {
    assert.ok(await page.isVisible('#old'));
    assert.match(await page.innerText('#old'), /THIS BROWSER IS TOO OLD/);
    assert.equal(await page.isVisible('.dock'), false);
});

visit('inside another page that allows it nothing', { ready: false, skip: chromiumOnly, expect: [/camera is not allowed in this document/, /404/] }, async page => {
    place('frame.html', `<!DOCTYPE html><meta name="viewport" content="width=device-width"><body style="margin:0"><iframe src="${address.replace('127.0.0.1', 'localhost')}" sandbox="allow-scripts allow-same-origin allow-downloads" style="width:100vw;height:100vh;border:0"></iframe>`);
    await page.goto(`${address}frame.html`);
    const frame = await (await page.waitForSelector('iframe')).contentFrame();
    await loaded(frame);
    const [chooser] = await Promise.all([page.waitForEvent('filechooser'), frame.tap('#take')]);
    assert.equal(await chooser.element().getAttribute('id'), 'from-camera', 'the frame has no camera, the phone has');
});
