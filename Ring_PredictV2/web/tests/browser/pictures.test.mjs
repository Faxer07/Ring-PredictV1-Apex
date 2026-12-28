// Pictures from the phone's camera app, its library, a paste or a drop, and the sheet that asks whether the reading is right
// (site/js/pictures.js, check.js)
import assert from 'node:assert/strict';
import { readFileSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { asked, inMeters, loaded, near, photo, photos, rings, screenshot, until, visit, withBrowser } from './page.mjs';

withBrowser();

const checking = page => until(page, () => 'check' in document.documentElement.dataset);
const closed = page => until(page, () => !('check' in document.documentElement.dataset));
const said = page => until(page, () => document.querySelector('#status span')?.textContent);

// ---- What is read off them

async function readsAll(page, input, pictures) {
    for (const { file, map, found, what } of pictures) {
        await page.setInputFiles(input, file);
        if (!map) {
            await until(page, () => document.querySelector('#status .bad'));
            assert.equal(await page.evaluate(() => 'check' in document.documentElement.dataset), false, what);
            continue;
        }
        await checking(page);
        const newest = Math.max(0, ...found.filter(r => r.n > 1).map(r => r.n));
        assert.equal(await page.$eval('#check-map', e => e.selectedOptions[0].text), map, what);
        assert.equal(await page.inputValue('#check-ring'), String(newest), what);
        const { rings: kept } = await rings(page);
        for (const ring of found) if (ring.n > 1) near(kept[map][ring.n], inMeters(map, ring), 15, `Ring ${ring.n} of ${what}`);
        await page.tap('#discard');
        await closed(page);
    }
}

visit('photos of a screen: the map and its rings', {}, page => readsAll(page, '#from-camera',
    photos.map(p => ({ file: photo(p.name), map: p.map, found: p.rings, what: p.name }))));

// A phone held upright saves its photo lying on its side, with a note how to turn it: 6 in the field "orientation" of its
// EXIF data. Some apps lose that note when they send the photo on (1), and the map is found then too.
// `quarters`: how far the picture itself is turned to the right.
async function lying(page, file, note, quarters) {
    const picture = await page.evaluate(async ({ address, quarters }) => {
        const seen = await createImageBitmap(await (await fetch(address)).blob()), { width, height } = seen, pen = document.createElement('canvas').getContext('2d');
        [pen.canvas.width, pen.canvas.height] = quarters % 2 ? [height, width] : [width, height];
        pen.translate(pen.canvas.width / 2, pen.canvas.height / 2);
        pen.rotate(quarters * Math.PI / 2);
        pen.drawImage(seen, -width / 2, -height / 2);
        return pen.canvas.toDataURL('image/jpeg', .92).split(',')[1];
    }, { address: `data:image/jpeg;base64,${readFileSync(file, 'base64')}`, quarters });
    const jpeg = Buffer.from(picture, 'base64'), exif = `ffe100224578696600004d4d002a0000000800010112000300000001000${note}000000000000`;
    return Buffer.concat([jpeg.subarray(0, 2), Buffer.from(exif, 'hex'), jpeg.subarray(2)]);
}
visit('a photo that lies on its side is read, with the note how to turn it and without', {}, async page => {
    const { map, rings: found } = photos.find(p => p.name === 'by-hand'), pictures = [];
    for (const [note, quarters] of [[6, 3], [1, 1]]) {
        pictures.push({ file: { name: 'IMG_0001.jpg', mimeType: 'image/jpeg', buffer: await lying(page, photo('by-hand'), note, quarters) }, map, found, what: `note ${note}` });
    }
    await readsAll(page, '#from-camera', pictures);
});

// The same positions as in tests/RealScreens.h
visit('screenshots, too: the map and its rings', {}, page => readsAll(page, '#from-library', [
    ['storm-point-1', 'STORM POINT', []],
    ['storm-point-1-scanned', 'STORM POINT', [{ n: 2, u: .5720, v: .4560 }]],
    ['worlds-edge', 'WORLD\'S EDGE', []],
    ['storm-point-2', 'STORM POINT', []],
    ['storm-point-2-closing', 'STORM POINT', [{ n: 2, u: .5811, v: .2091 }]],
    ['storm-point-2-zoomed', 'STORM POINT', [{ n: 2, u: .5811, v: .2089 }]],
    ['storm-point-2-zoomed-left', 'STORM POINT', [{ n: 2, u: .5811, v: .2089 }]],
].map(([name, map, found]) => ({ file: screenshot(name), map, found, what: name }))));

// ---- The sheet

visit('a photo is read, checked and confirmed', {}, async page => {
    await page.setInputFiles('#from-camera', photo('by-hand'));
    await page.waitForSelector('#scan', { state: 'visible' });   // meanwhile it lies where the map will be
    await checking(page);
    assert.equal(await page.isVisible('#scan'), false);
    assert.equal(await page.innerText('#check-title'), 'Read off your photo');
    assert.equal(await page.innerText('#check-text'), 'Storm Point, Ring 2 read off your photo. Check it, then confirm.');
    assert.match(await page.innerText('#map-note'), /^Match \d+% \(high\)$/);
    assert.match(await page.innerText('#ring-note'), /^Confidence: (high|medium)$/);
    assert.equal(await page.isVisible('.dock'), false, 'the sheet lies where the dock was');
    await page.tap('#photo');
    assert.equal(await page.innerText('#photo'), 'SHOW MAP');
    await page.tap('#photo');
    assert.equal(await page.innerText('#photo'), 'SHOW PHOTO');
    await page.tap('#confirm');
    await closed(page);
    assert.equal(await said(page), 'Confirmed: Ring 2 on Storm Point.');
    await page.waitForSelector('.dock', { state: 'visible' });
    assert.ok(await page.isVisible('#answer'));
});

visit('DISCARD brings back the rings that were there', { rings: { map: 'OLYMPUS', stage: 2, rings: { OLYMPUS: { 2: [900, 1000] } } } }, async page => {
    await page.setInputFiles('#from-library', screenshot('storm-point-1-scanned'));
    await checking(page);
    assert.equal(await page.inputValue('#which'), '3');
    await page.tap('#discard');
    await closed(page);
    assert.equal(await said(page), 'Discarded. Your rings are as they were.');
    assert.deepEqual(await rings(page), { map: 'OLYMPUS', stage: 2, rings: { OLYMPUS: { 2: [900, 1000] } } });
});

visit('another ring number, and another map, can be named', {}, async page => {
    await page.setInputFiles('#from-library', screenshot('storm-point-1-scanned'));
    await checking(page);
    await page.selectOption('#check-ring', '3');
    await until(page, () => document.querySelector('#check-text').textContent === 'Taken as Ring 3. Check it, then confirm.');
    assert.deepEqual(Object.keys((await rings(page)).rings['STORM POINT']), ['2', '3'], 'Ring 1 of the picture is Ring 2 now');
    await page.selectOption('#check-map', { label: 'OLYMPUS' });
    await until(page, () => document.querySelector('#check-text').textContent === 'The picture does not match Olympus. Pick another map, or tap the map to place your ring.');
    assert.equal(await page.innerText('#map-note'), 'No match with Olympus');
    assert.equal(await page.isVisible('#photo'), false, 'there is no picture of Olympus to show');
    await page.selectOption('#check-map', { label: 'STORM POINT' });
    await until(page, () => document.querySelector('#check-text').textContent === 'Read again as Storm Point. Check it, then confirm.');
    assert.ok(await page.isVisible('#photo'));
    await page.tap('#confirm');
    await closed(page);
});

// ---- What goes wrong

visit('no map in the picture, and no picture in the file', { rings: { map: 'OLYMPUS', stage: 2, rings: { OLYMPUS: { 2: [900, 1000] } } } }, async page => {
    await page.setInputFiles('#from-camera', photo('no-map'));
    assert.equal(await until(page, () => document.querySelector('#status .bad span')?.textContent), 'No map detected — open the map and try again.');
    await page.setInputFiles('#from-library', photo('no-map'));
    await until(page, () => document.querySelector('#status .bad span')?.textContent === 'No map detected in no-map.jpg — use a screenshot of the in-game map and try again.');
    const broken = join(tmpdir(), 'broken.png');
    writeFileSync(broken, 'this is no picture');
    await page.setInputFiles('#from-library', broken);
    await until(page, () => document.querySelector('#status .bad span')?.textContent === 'broken.png did not open as a picture. Try a PNG or JPG screenshot.');
    assert.deepEqual((await rings(page)).rings, { OLYMPUS: { 2: [900, 1000] } });
    await page.tap('#status button');
    await until(page, () => !document.querySelector('#status').children.length);

    // Android names its screenshots at length, and without a space to break the line at
    await page.setInputFiles('#from-library', { name: 'Screenshot_20261228_140311_com.android.chrome.jpg', mimeType: 'image/jpeg', buffer: readFileSync(photo('no-map')) });
    await until(page, () => document.querySelector('#status .bad span')?.textContent === 'No map detected in Screenshot_202…chrome.jpg — use a screenshot of the in-game map and try again.');
    const [line, words] = await page.evaluate(() => ['#status .bad', '#status .bad span'].map(e => document.querySelector(e).getBoundingClientRect().right));
    assert.ok(words <= line, 'the words stay inside the line');
});

let learning;
visit('the page is left just when the reader opens its pictures of the maps, and comes back', { before: () => { learning = asked('/match/', 6); } }, async page => {
    await learning;
    await page.reload();
    await loaded(page);
    await page.setInputFiles('#from-camera', photo('by-hand'));
    await checking(page);
    assert.equal(await page.innerText('#check-text'), 'Storm Point, Ring 2 read off your photo. Check it, then confirm.');
});

visit('the picture picked last is the one that counts', {}, async page => {
    await page.setInputFiles('#from-library', screenshot('worlds-edge'));
    await page.setInputFiles('#from-library', screenshot('storm-point-1-scanned'));
    await checking(page);
    assert.equal(await page.innerText('#check-title'), 'Read from storm-point-1-scanned.webp');
    await page.waitForTimeout(1500);
    assert.equal(await page.innerText('#check-title'), 'Read from storm-point-1-scanned.webp');
    await page.tap('#discard');
    await closed(page);
    assert.deepEqual((await rings(page)).rings, {}, 'nothing of the first one was left behind');
});

// ---- Other ways in. Not every browser takes the clipboard a script hands to a new event, so it is put on it afterwards.

const handed = (page, kind, file) => page.evaluate(async ({ kind, address }) => {
    const data = new DataTransfer(), blob = await (await fetch(address)).blob();
    data.items.add(new File([blob], 'image.webp', { type: 'image/webp' }));
    const event = kind === 'paste' ? new ClipboardEvent('paste', { bubbles: true, cancelable: true }) : new DragEvent('drop', { bubbles: true, cancelable: true });
    Object.defineProperty(event, kind === 'paste' ? 'clipboardData' : 'dataTransfer', { value: data });
    document.body.dispatchEvent(event);
}, { kind, address: `data:image/webp;base64,${readFileSync(file).toString('base64')}` });

for (const kind of ['paste', 'drop']) visit(`a picture comes in by ${kind}, whatever page is on show`, { at: '#options' }, async page => {
    await handed(page, kind, screenshot('storm-point-1-scanned'));
    await checking(page);
    assert.equal(await page.evaluate(() => document.documentElement.dataset.page), 'home');
    assert.equal(await page.inputValue('#check-ring'), '2');
});

visit('UPLOAD SCREENSHOT and UPLOAD open the library', {}, async page => {
    for (const button of ['#pick', '#upload']) {
        const [chooser] = await Promise.all([page.waitForEvent('filechooser'), page.tap(button)]);
        assert.equal(await chooser.element().getAttribute('id'), 'from-library');
        if (button === '#pick') await page.tap('#tap');          // from the welcome to the game
    }
});
