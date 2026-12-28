// The live camera (site/js/camera.js)
import assert from 'node:assert/strict';
import { inMeters, near, pause, photo, photos, rings, show, until, visit, withBrowser, withDevices } from './page.mjs';

withBrowser();

const frame = photos.find(p => p.name === 'by-hand');            // Storm Point, Rings 1 and 2
const says = page => page.locator('#camera-says').innerText();
const open = page => page.evaluate(() => document.querySelector('#camera').open);

visit('takes the photo by itself as soon as the map is in view', { init: [withDevices] }, async page => {
    await page.tap('#take');
    await until(page, () => document.querySelector('#camera-says').textContent === 'Point the camera at the map on your screen.');
    await pause(1500);
    assert.ok(await open(page), 'nothing to see, nothing taken');
    await show(page, photo('by-hand'));
    await until(page, () => document.querySelector('#found').classList.contains('on'));
    assert.match(await says(page), /^Found Storm Point/);
    await until(page, () => 'check' in document.documentElement.dataset);
    assert.equal(await open(page), false);
    assert.equal(await page.evaluate(() => devices.live()), 0, 'the camera is off again');
    assert.equal(await page.innerText('#check-text'), 'Storm Point, Ring 2 read off your photo. Check it, then confirm.');
    assert.equal(await page.inputValue('#check-ring'), '2');
    await page.tap('#confirm');
    const { map, rings: kept } = await rings(page);
    assert.equal(map, 'STORM POINT');
    near(kept['STORM POINT'][2], inMeters('STORM POINT', frame.rings.find(r => r.n === 2)), 25, 'Ring 2');
});

visit('the button takes a photo of what is there, and says when that is no map', { init: [withDevices], switches: { byItself: false } }, async page => {
    await page.tap('#take');
    await until(page, () => document.querySelector('#camera-says').textContent.startsWith('Point the camera at the map, then press the button.'));
    await page.tap('#shutter');
    await until(page, () => document.querySelector('#camera-says').textContent === 'No map detected — open the map and try again.');
    assert.equal(await page.locator('#camera-says').getAttribute('class'), 'says bad');
    assert.ok(await open(page), 'the camera stays open for another try');
    await show(page, photo('by-hand'));
    await page.waitForSelector('#shutter:enabled');
    await page.tap('#shutter');
    await until(page, () => 'check' in document.documentElement.dataset);
    assert.equal(await page.inputValue('#check-ring'), '2');
});

visit('the button waits for the first picture', { init: [withDevices, [() => { devices.slow = true; }]], switches: { byItself: false } }, async page => {
    await page.tap('#take');
    await until(page, () => devices.live() === 1);
    await pause(500);
    assert.ok(await page.isDisabled('#shutter'), 'there is nothing to take yet');
    await page.evaluate(() => { devices.slow = false; });
    await page.tap('#shutter');                                  // as soon as it lets itself be pressed
    await until(page, () => document.querySelector('#camera-says').textContent === 'No map detected — open the map and try again.');
});

visit('off by itself is off: the map in view is not taken until the button is pressed', { init: [withDevices], switches: { byItself: false } }, async page => {
    await page.tap('#take');
    await show(page, photo('by-hand'));
    await pause(3000);
    assert.ok(await open(page));
    assert.equal(await page.evaluate(() => 'check' in document.documentElement.dataset), false);
});

visit('closing the camera turns it off and leaves everything as it was', { init: [withDevices] }, async page => {
    await page.tap('#take');
    await until(page, () => devices.live() === 1);
    await page.tap('#camera-close');
    assert.equal(await page.evaluate(() => devices.live()), 0);
    assert.equal(await open(page), false);
    assert.equal(await page.evaluate(() => document.documentElement.dataset.mode), 'start');
});

// The first is what the Claude app says, the second a browser inside another app that has no camera of its own
for (const refused of ['NotAllowedError', 'NotFoundError'])
    visit(`refused at once (${refused}): the camera app of the phone opens instead`, { init: [withDevices, [name => { devices.refused = name; }, refused]] }, async page => {
        const [chooser] = await Promise.all([page.waitForEvent('filechooser'), page.tap('#take')]);
        assert.equal(await chooser.element().getAttribute('id'), 'from-camera');
        await chooser.setFiles(photo('by-hand'));
        await until(page, () => 'check' in document.documentElement.dataset);
        assert.equal(await open(page), false, 'the panel that explains it is gone');
        await page.tap('#confirm');
        // and from then on it opens right away
        const [again] = await Promise.all([page.waitForEvent('filechooser'), page.tap('#shoot')]);
        assert.equal(await again.element().getAttribute('id'), 'from-camera');
        assert.equal(await open(page), false);
    });

visit('refused by the player: the panel says why and offers both other ways', {
    init: [withDevices, [() => { navigator.mediaDevices.getUserMedia = () => new Promise((_, no) => setTimeout(() => no(new DOMException('no', 'NotAllowedError')), 1200)); }]],
}, async page => {
    await page.tap('#take');
    await page.waitForSelector('#refused', { state: 'visible' });
    assert.match(await page.innerText('#refused-why'), /do not let this page use the camera/);
    const [app] = await Promise.all([page.waitForEvent('filechooser'), page.tap('#native')]);
    assert.equal(await app.element().getAttribute('id'), 'from-camera');
    assert.equal(await open(page), false);
});

visit('no camera found: the panel says so and offers both other ways', { init: [withDevices, [() => { devices.refused = 'NotFoundError'; }]] }, async page => {
    await page.tap('#take');
    await page.waitForSelector('#refused', { state: 'visible' });
    assert.match(await page.innerText('#refused-why'), /found no camera/);
    assert.ok(await page.isVisible('#native'));
    const [library] = await Promise.all([page.waitForEvent('filechooser'), page.tap('#refused-pick')]);
    assert.equal(await library.element().getAttribute('id'), 'from-library');
});

visit('a page without a live camera (http in the home network) goes straight to the camera app', { init: [[() => Object.defineProperty(navigator, 'mediaDevices', { value: undefined })]] }, async page => {
    const [chooser] = await Promise.all([page.waitForEvent('filechooser'), page.tap('#take')]);
    assert.equal(await chooser.element().getAttribute('id'), 'from-camera');
});
