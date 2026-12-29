// The built page in a real browser, the way a phone holds it.
//
//   RP_BROWSER    chromium (the default), webkit or firefox
//   RP_PICTURES   a folder: each test that fails leaves a picture of the page there
//   RP_ADDRESS    a page that is online already: camera.test.mjs and files.test.mjs try that one in place of a new build
import assert from 'node:assert/strict';
import { mkdirSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { createRequire } from 'node:module';
import { tmpdir } from 'node:os';
import { dirname, join } from 'node:path';
import { after, before, test } from 'node:test';
import { fileURLToPath } from 'node:url';
import { build } from '../../tools/build.mjs';
import { serve } from '../../tools/serve.mjs';

const playwright = createRequire(import.meta.url)('playwright');
export const browserName = process.env.RP_BROWSER ?? 'chromium';
export const chromiumOnly = browserName === 'chromium' ? false : 'only Chromium lets a test do this';

const fixtures = join(dirname(fileURLToPath(import.meta.url)), '..', '..', '..', 'tests', 'fixtures');
export const photo = name => join(fixtures, 'photos', `${name}.jpg`);
export const screenshot = name => join(fixtures, 'screens', `${name}.webp`);
export const photos = JSON.parse(readFileSync(join(fixtures, 'photos', 'photos.json'), 'utf8')).map(p => ({ ...p, name: p.file.replace('.jpg', '') }));
export const maps = JSON.parse(readFileSync(join(fixtures, '..', '..', 'data', 'maps.json'), 'utf8'));

// GitHub Pages serves the page from a folder with the name of the repository, so the tests do as well
const PLACE = 'Ring-PredictV1-Apex/', online = process.env.RP_ADDRESS?.replace(/\/*$/, '/');
let folder, server, options;
const browsers = {};
export let address = online ?? '';
export const withBrowser = (forChromium = {}) => {
    options = forChromium;
    before(async () => {
        if (online) return;
        folder = mkdtempSync(join(tmpdir(), 'ring-predictor-'));
        build(join(folder, PLACE));
        ({ server, address } = await serve(folder));
        address += PLACE;
    });
    after(async () => {
        await Promise.all(Object.values(browsers).map(async browser => (await browser).close()));
        server?.close();
        if (folder) rmSync(folder, { recursive: true, force: true });
    });
};

// A finger or a mouse: Firefox takes it from its settings when it starts, the others from `hasTouch` page by page
function browserFor(touch) {
    const pointer = touch ? 1 : 6, name = browserName === 'firefox' ? `firefox ${pointer}` : browserName;
    return browsers[name] ??= playwright[browserName].launch({
        chromium: options, firefox: { firefoxUserPrefs: { 'ui.primaryPointerCapabilities': pointer, 'ui.allPointerCapabilities': pointer } },
    }[browserName]);
}

// The same page from a server of its own, for a test that takes the network away. A page that is online stays there: the
// browser is told that it has no network.
export async function another(page) {
    if (online) return { address, stop: () => page.context().setOffline(true) };
    const own = await serve(folder);
    return { address: own.address + PLACE, stop: () => new Promise(done => { own.server.close(done); own.server.closeAllConnections(); }) };
}

// Resolves when browsers have asked for `count` more files with `part` in their address
export const asked = (part, count) => new Promise(done => server.on('request', function seen({ url }) {
    if (!url.includes(part) || --count) return;
    server.off('request', seen);
    done();
}));

// One more file on the server, beside those of the page, or in place of one of them
export const place = (name, text) => writeFileSync(join(folder, PLACE, name), text);

// The map is a canvas, so what is written on it, and where, has to be listened to: each text is painted once on a canvas of its
// own, which the map then uses as a picture
const listen = () => {
    const { fillText, drawImage, setTransform } = CanvasRenderingContext2D.prototype, texts = new WeakMap();
    globalThis.written = [];                                     // on the latest picture of the map
    Object.assign(CanvasRenderingContext2D.prototype, {
        fillText(text, ...more) { texts.set(this.canvas, text); fillText.call(this, text, ...more); },
        setTransform(...to) { if (this.canvas.id === 'map') globalThis.written = []; setTransform.apply(this, to); },     // a new picture begins with it
        drawImage(picture, ...at) {
            if (this.canvas.id === 'map' && texts.has(picture)) globalThis.written.push({ text: texts.get(picture), at });
            drawImage.call(this, picture, ...at);
        },
    });
};
export const namesOf = page => page.evaluate(() => globalThis.written.filter(({ text }) => /[A-Z]{3}/.test(text)));

// A test on a page of its own. Fails as well when the page has reported an error, unless the test expects it.
//   at          what comes after the address: '#maps'
//   rings       a game that is going on: { map, stage, rings }
//   switches    of the Settings page
//   init        [function, argument] pairs that run in the page before anything of its own does
//   names       true for a test that asks which names are on the map: namesOf(page)
//   before      work on the page before it is opened: before(page)
//   expect      errors that belong to the test, as regular expressions
//   opened      when the page counts as opened: 'load', or 'commit' for one that does not get all its files
export function visit(name, { at = '', width = 390, height = 664, touch = true, rings, switches, init = [], names = false, before: prepare, expect = [], skip = false, ready = true, opened = 'load', ...more }, work) {
    test(name, { skip, timeout: 120000 }, async t => {
        const context = await (await browserFor(touch)).newContext({ viewport: { width, height }, hasTouch: touch, isMobile: touch && browserName !== 'firefox', serviceWorkers: 'block', ...more });
        const page = await context.newPage(), errors = [];
        let leaving = false;
        const report = text => { if (!leaving) errors.push(text); };
        page.setDefaultTimeout(30000);
        page.on('console', m => { if (m.type() === 'error') report(m.text()); });
        page.on('pageerror', e => report(e.stack ?? e.message));
        // Whatever a page was still loading when it is left, Safari's engine reports as an error until the next page is there. The
        // reader, for one, loads a moment after all the rest. The other engines keep quiet, so with them every error counts.
        if (browserName === 'webkit') {
            page.on('request', r => { if (r.isNavigationRequest() && r.frame() === page.mainFrame()) leaving = true; });
            page.on('framenavigated', frame => { if (frame === page.mainFrame()) leaving = false; });
        }
        await page.addInitScript(({ rings, switches }) => {
            if (origin === 'null' || sessionStorage.getItem('begun')) return;     // only the first time: a reload finds what the page has kept
            sessionStorage.setItem('begun', 'yes');
            if (rings) localStorage.setItem('ring-predictor.rings', JSON.stringify(rings));
            if (switches) localStorage.setItem('ring-predictor.switches', JSON.stringify(switches));
        }, { rings, switches });
        for (const [script, about] of names ? [[listen], ...init] : init) await page.addInitScript(script, about);
        try {
            await prepare?.(page);
            await page.goto(address + at, { waitUntil: opened });
            if (ready) await loaded(page);
            await work(page, t);
            assert.deepEqual(errors.filter(e => !expect.some(known => known.test(e))), [], 'the page reported errors');
        } catch (e) {
            // What the page looked like, in words: on a machine far away there may be nothing else to go by
            const state = await page.evaluate(() => ({ ...document.documentElement.dataset, status: document.querySelector('#status')?.innerText, sheet: document.querySelector('#check')?.hidden ? '' : document.querySelector('#check-text')?.innerText })).catch(() => 'the page does not answer');
            t.diagnostic(`${browserName} was at ${JSON.stringify(state)}${errors.length ? ` and had reported ${JSON.stringify(errors)}` : ''}`);
            if (process.env.RP_PICTURES) {
                mkdirSync(process.env.RP_PICTURES, { recursive: true });
                await page.screenshot({ path: join(process.env.RP_PICTURES, `${browserName} ${name.replace(/[^\w ]+/g, ' ').trim()}.png`) }).catch(() => {});
            }
            throw e;
        } finally {
            await context.close();
        }
    });
}

export const loaded = page => page.waitForSelector('.chips[aria-busy="false"]', { state: 'attached' });
export const pause = ms => new Promise(done => setTimeout(done, ms));

// Waits until `look()` in the page answers with something true, and answers with it. `look` may be asynchronous, which the
// browser driver's own waitForFunction() takes for true at once.
export async function until(page, look, about) {
    for (const end = Date.now() + 30000; ; await pause(40)) {
        const seen = await page.evaluate(look, about);
        if (seen) return seen;
        assert.ok(Date.now() < end, `this never came true in the page: ${look}${about === undefined ? '' : `, with ${JSON.stringify(about)}`}`);
    }
}

// The rings as the page keeps them. They are written a moment after the last change: once they are those the engine has.
export const rings = page => until(page, async () => {
    const { session } = await import(new URL('js/session.js', document.baseURI)), kept = JSON.parse(localStorage.getItem('ring-predictor.rings'));
    const plain = value => JSON.stringify(value, (_, v) => (v && typeof v === 'object' && !Array.isArray(v) ? Object.fromEntries(Object.entries(v).sort()) : v));
    return plain(kept) === plain(await session.save()) && kept;
});

export function near(actual, wanted, meters, what) {
    assert.ok(actual, `${what} is missing`);
    const off = Math.hypot(actual[0] - wanted[0], actual[1] - wanted[1]);
    assert.ok(off <= meters, `${what} is ${off.toFixed(1)} m from where it should be`);
}

// Where a ring of a test picture lies, in meters: { u, v } says it in parts of the map
export const inMeters = (map, { u, v }) => { const { sizeMeters } = maps.find(m => m.name === map); return [u * sizeMeters, v * sizeMeters]; };

// A place on the map in pixels of the window, while the whole map is on show
export async function onMap(page, map, x, y) {
    const box = await page.locator('#map').boundingBox(), { view } = maps.find(m => m.name === map);
    const k = Math.min(box.width, box.height) / view.spanMeters;
    return { x: box.x + box.width / 2 + (x - view.x) * k, y: box.y + box.height / 2 + (y - view.y) * k };
}

// The map has come to rest and the figure has counted to its end, on a machine of any speed: three pictures in a row are the
// same, and the call says what the engine says
export const rest = page => until(page, async () => {
    const { session } = await import(new URL('js/session.js', document.baseURI)), map = document.querySelector('#map'), seen = map.toDataURL();
    for (let i = 0; i < 3; i++) await new Promise(requestAnimationFrame);
    const { odds } = session.view;
    return map.toDataURL() === seen && (!odds.has || document.querySelector('#gauge').textContent === odds.spots[0].percent);
});

export const still = page => page.waitForFunction(() => document.getAnimations().every(a => a.playState !== 'running' || a.effect.getComputedTiming().iterations === Infinity));

// ---- A camera and a screen that show what the test puts in front of them

function devices() {
    const canvas = document.createElement('canvas'), pen = canvas.getContext('2d');
    let picture = null;
    canvas.width = 1280;
    canvas.height = 720;
    setInterval(() => {
        if (picture) pen.drawImage(picture, 0, 0);
        else { pen.fillStyle = '#202020'; pen.fillRect(0, 0, canvas.width, canvas.height); }
        pen.fillStyle = `rgb(${performance.now() % 3 | 0},0,0)`;     // so that each frame is a new one
        pen.fillRect(0, 0, 1, 1);
    }, 60);
    const streams = [];
    const stream = async () => {
        if (devices.refused) throw new DOMException('refused by the test', devices.refused);
        streams.push(canvas.captureStream(15));
        return streams.at(-1);
    };
    const devices = {
        refused: '', slow: false, streams,                       // slow: on, but no picture has come yet
        show: async address => {
            const next = await createImageBitmap(await (await fetch(address)).blob());
            [canvas.width, canvas.height, picture] = [next.width, next.height, next];
        },
        live: () => streams.filter(s => s.getTracks().some(t => t.readyState === 'live')).length,
    };
    const { get } = Object.getOwnPropertyDescriptor(HTMLVideoElement.prototype, 'videoWidth');
    Object.defineProperty(HTMLVideoElement.prototype, 'videoWidth', { configurable: true, get() { return devices.slow ? 0 : get.call(this); } });
    const media = { getUserMedia: stream, getDisplayMedia: stream };
    Object.defineProperty(navigator, 'mediaDevices', { value: media, configurable: true });
    globalThis.devices = devices;
}
export const withDevices = [devices];
export const show = (page, file) => page.evaluate(address => devices.show(address), `data:image/${file.endsWith('webp') ? 'webp' : 'jpeg'};base64,${readFileSync(file).toString('base64')}`);
