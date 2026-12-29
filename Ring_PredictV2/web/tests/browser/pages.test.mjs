// The other pages, their addresses, and what shows while something is still on its way (site/js/route.js, maps.js, location.js)
import assert from 'node:assert/strict';
import { address, chromiumOnly, loaded, maps, pause, place, rest, still, until, visit, withBrowser } from './page.mjs';

// A device with a camera, as a phone is, and with the scroll bars of a PC, which the test browser hides unless it is told not to
withBrowser({ channel: 'chromium', args: ['--use-fake-device-for-media-stream'], ignoreDefaultArgs: ['--hide-scrollbars'] });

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

// The second sentence is the one EA's content policy asks for on a page that shows pictures from a game. The licenses of
// OpenCV and the other parts in the modules ask for their text beside every copy.
visit('Settings ends with what happens to the pictures, whose maps these are, and the licenses', {
    at: '#options', expect: [/404/],                             // a text file names no icon: Chromium looks for favicon.ico at the root
}, async page => {
    assert.deepEqual((await page.locator('#settings > .lead').allInnerTexts()).slice(-3), [
        'Your pictures are read on this device. They are not sent anywhere.',
        'The map pictures are from Apex Legends. This website is not endorsed by or affiliated with EA or its licensors.',
        'Open-source licenses',
    ]);
    await Promise.all([page.waitForURL('**/licenses.txt'), page.tap('#settings .lead a')]);
    const text = await page.locator('body').innerText();
    for (const part of ['OpenCV', 'Rob Hess', 'SoftFloat', 'zlib', 'Niels Lohmann', 'Emscripten', 'musl', 'OFL.txt']) assert.ok(text.includes(part), part);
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

// ---- The first moments on a slow connection

let begin;
const slow = page => {
    const held = new Promise(done => { begin = done; });
    return page.route('**/data/*.json', async route => { await held; await route.continue(); });
};
const late = page => {
    const held = new Promise(done => { begin = done; });
    return page.route('**/js/main.js', async route => { await held; await route.continue(); });
};
visit('a link tapped before the scripts have come leads to its page', { ready: false, opened: 'commit', before: late }, async page => {
    await page.tap('.places a[href="#maps"]');
    begin();
    await on(page, 'maps');
    assert.equal(await page.locator('.places [aria-current="page"]').innerText(), 'Maps');
    await until(page, () => document.querySelectorAll('#atlas .head').length === 5);
});

visit('every script of the page is named at its start, so that the browser asks for all of them at once', {}, async page => {
    const { named, used } = await page.evaluate(() => {
        const short = list => [...new Set(list.map(address => new URL(address).pathname.split('/').at(-1)))].filter(name => !/^(first|main|.*-worker)\.js$/.test(name)).sort();
        return { named: short([...document.querySelectorAll('link[rel="modulepreload"]')].map(link => link.href)),
            used: short(performance.getEntriesByType('resource').map(entry => entry.name).filter(name => name.includes('/js/'))) };
    });
    assert.ok(used.length > 15, used.join(' '));
    assert.deepEqual(named, used);
});

visit('the pages can be opened while the data is still on its way', { ready: false, before: slow }, async page => {
    await page.tap('.places a[href="#options"]');
    await on(page, 'options');
    assert.ok(await page.isVisible('#settings [role="switch"]'), 'what needs no data is there');
    await page.tap('.places a[href="#maps"]');
    await on(page, 'maps');
    assert.equal(await page.locator('.places [aria-current="page"]').innerText(), 'Maps');
    assert.ok(await page.locator('#atlas .wait').count() > 0, 'outlines stand for the maps');
    begin();
    await loaded(page);
    await until(page, () => document.querySelectorAll('#atlas .head').length === 5);
    await page.tap('.places a[href="#home"]');
    await on(page, 'home');
    await page.tap('.places a[href="#maps"]');
    await on(page, 'maps');
});

visit('a ring chosen while the data is still on its way is the chosen one', { ready: false, before: slow, rings: played }, async page => {
    await page.tap('#stages button:nth-child(2)');
    begin();
    await loaded(page);
    await until(page, () => document.querySelector('#stages [aria-pressed="true"]')?.innerText === 'RING 3');
});

const figures = () => {
    globalThis.seen = [];
    addEventListener('DOMContentLoaded', () => new MutationObserver(() => {
        const all = ['#gauge', '#where b', '#accuracy b'].map(name => document.querySelector(name)).filter(e => e && !e.className).map(e => e.textContent).join(' ');
        if (all && seen.at(-1) !== all) seen.push(all);
    }).observe(document.body, { subtree: true, childList: true, characterData: true }));
};
visit('the first figures are the right ones: nothing counts up or down from an outline', { ready: false, rings: { map: 'STORM POINT', stage: 3, rings: { 'STORM POINT': { 2: [1000, 900], 3: [1100, 950] } } }, init: [[figures]] }, async page => {
    await loaded(page);
    await rest(page);
    assert.equal((await page.evaluate(() => seen)).length, 1, `one after the other: ${await page.evaluate(() => seen.join(', '))}`);
});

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

const around = () => {
    place('frame.html', `<!DOCTYPE html><meta name="viewport" content="width=device-width"><body style="margin:0"><iframe src="${address.replace('127.0.0.1', 'localhost')}" sandbox="allow-scripts allow-same-origin allow-downloads" style="display:block;width:100vw;height:100vh;border:0"></iframe>`);
    return `${address}frame.html`;
};
const inside = async page => (await page.waitForSelector('iframe')).contentFrame();

visit('inside another page that allows it nothing', { ready: false, skip: chromiumOnly, expect: [/camera is not allowed in this document/, /404/] }, async page => {
    await page.goto(around());
    const frame = await inside(page);
    await loaded(frame);
    const [chooser] = await Promise.all([page.waitForEvent('filechooser'), frame.tap('#take')]);
    assert.equal(await chooser.element().getAttribute('id'), 'from-camera', 'the frame has no camera, the phone has');
});

visit('the place of the scroll bar has the color of the page when nothing scrolls, inside another page too', { touch: false, width: 900, height: 1600, skip: chromiumOnly, expect: [/404/] }, async page => {
    const colors = async () => page.evaluate(async png => {
        const picture = await createImageBitmap(await (await fetch(`data:image/png;base64,${png}`)).blob()), pen = new OffscreenCanvas(picture.width, picture.height).getContext('2d');
        pen.drawImage(picture, 0, 0);
        const { data } = pen.getImageData(0, 0, picture.width, picture.height), seen = new Set();
        for (let i = 0; i < data.length; i += 4) seen.add(data.slice(i, i + 3).join(' '));
        return [...seen];
    }, (await page.screenshot({ clip: { x: 888, y: 100, width: 12, height: 1400 } })).toString('base64'));
    assert.deepEqual(await colors(), ['11 11 11']);
    await page.goto(around());
    await loaded(await inside(page));
    assert.deepEqual(await colors(), ['11 11 11'], 'in a frame');
});
