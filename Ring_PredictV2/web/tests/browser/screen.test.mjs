// The screen of a computer (site/js/pictures.js): the browser's own capture, looked at until a map shows
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { address, chromiumOnly, pause, screenshot, show, until, visit, withBrowser, withDevices } from './page.mjs';

withBrowser({ channel: 'chromium', args: ['--auto-select-tab-capture-source-by-title=The game'] });       // the headless shell captures nothing

const computer = { touch: false, width: 1366, height: 768 };
const checking = page => until(page, () => 'check' in document.documentElement.dataset);

visit('CAPTURE SCREEN waits until the map is open in the game', { ...computer, init: [withDevices] }, async page => {
    assert.equal(await page.innerText('#take'), 'CAPTURE SCREEN');
    await page.click('#take');
    await until(page, () => document.querySelector('#status .busy span')?.textContent === 'Open the map in the game. It is read as soon as it shows.');
    assert.ok(await until(page, () => { const video = document.querySelector('#screen'); return video.checkVisibility() && !video.paused && video.videoWidth; }), 'the player sees what is captured');
    await show(page, screenshot('storm-point-1-scanned'));
    await checking(page);
    assert.equal(await page.isVisible('#screen'), false);
    assert.equal(await page.innerText('#check-title'), 'Read off your screen');
    assert.equal(await page.innerText('#check-text'), 'Storm Point, Ring 2 read off your screen. Check it, then confirm.');
    assert.equal(await page.evaluate(() => devices.live()), 0, 'the capture has ended');
});

visit('the chooser closed: nothing happens', { ...computer, init: [withDevices, [() => { devices.refused = 'NotAllowedError'; }]] }, async page => {
    await page.click('#take');
    await pause(600);
    assert.equal(await page.evaluate(() => document.documentElement.dataset.mode), 'start');
    assert.equal(await page.locator('#status').innerText(), '');
});

visit('the player ends the capture: the page says that no map was seen', { ...computer, init: [withDevices] }, async page => {
    await page.click('#take');
    await until(page, () => document.querySelector('#status .busy'));
    await page.evaluate(() => devices.streams.at(-1).getTracks().forEach(track => track.stop()));
    await until(page, () => document.querySelector('#status .bad span')?.textContent === 'No map detected — open the map and try again.');
});

visit('the browser captures another tab for real', { ...computer, skip: chromiumOnly }, async page => {
    const game = await page.context().newPage(), picture = readFileSync(screenshot('storm-point-1-scanned')).toString('base64');
    await game.route('**/game.html', route => route.fulfill({ contentType: 'text/html', body: `<title>The game</title><body style="margin:0;background:#000"><img style="width:100vw;height:100vh" src="data:image/webp;base64,${picture}">` }));
    await game.goto(`${address}game.html`);
    await page.bringToFront();
    await page.click('#take');
    await checking(page);
    assert.equal(await page.$eval('#check-map', e => e.selectedOptions[0].text), 'STORM POINT');
    assert.equal(await page.inputValue('#check-ring'), '2');
});

visit('where the browser does not let the page see the screen, the button is for a file', { ...computer, init: [[() => Object.defineProperty(navigator, 'mediaDevices', { value: {} })]] }, async page => {
    assert.equal(await page.innerText('#take'), 'UPLOAD SCREENSHOT');
    assert.equal(await page.isVisible('#pick'), false, 'one button for it is enough');
    const [chooser] = await Promise.all([page.waitForEvent('filechooser'), page.click('#take')]);
    assert.equal(await chooser.element().getAttribute('id'), 'from-library');
});
