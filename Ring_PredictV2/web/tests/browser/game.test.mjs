// The map in the player's hand (site/js/map-view.js, home.js), and what a phone adds to it (phone.js)
import assert from 'node:assert/strict';
import { chromiumOnly, namesOf, near, onMap, pause, rest, rings, still, until, visit, withBrowser } from './page.mjs';

withBrowser();

const placed = { map: 'E-DISTRICT', stage: 2, rings: { 'E-DISTRICT': { 2: [1000, 900] } } };
const mode = page => page.evaluate(() => document.documentElement.dataset.mode);
const ring = async (page, n = 2, map = 'E-DISTRICT') => (await rings(page)).rings[map]?.[n];
const tapMap = async (page, x, y, map = 'E-DISTRICT') => { const at = await onMap(page, map, x, y); await page.touchscreen.tap(at.x, at.y); };
const says = (page, text) => until(page, wanted => document.querySelector('#zoom').textContent === wanted, text);

// Real fingers, as many as wanted. They go through the browser's own handling, which decides whether the page scrolls.
async function fingers(page) {
    const wire = await page.context().newCDPSession(page);
    const send = (type, points) => wire.send('Input.dispatchTouchEvent', { type, touchPoints: points.map(([x, y], id) => ({ x, y, id })) });
    return async (from, to, steps = 12) => {
        await send('touchStart', from);
        for (let i = 1; i <= steps; i++) {
            await send('touchMove', from.map(([x, y], f) => [x + (to[f][0] - x) * i / steps, y + (to[f][1] - y) * i / steps]));
            await pause(16);
        }
        await send('touchEnd', []);
        await pause(500);
    };
}

// ---- Placing

visit('the first tap wakes the map, the second one places the ring', {}, async page => {
    assert.equal(await mode(page), 'start');
    await page.tap('#map');
    await until(page, () => document.documentElement.dataset.mode === 'play');
    await rest(page);
    assert.equal(await page.innerText('#hint'), 'TAP TO MOVE RING 2, OR ZOOM IN TO ADJUST.');
    await tapMap(page, 1000, 900);
    near(await ring(page), [1000, 900], 6, 'Ring 2');
    await says(page, 'ZOOM OUT');
    assert.match(await page.innerText('#gauge'), /^\d+%$/);
    assert.ok(await page.isEnabled('#new-game'));
});

// The page's clock says 200 ms when the finger lifts, as on a phone that has the page open in no time
const early = () => addEventListener('pointerup', () => { performance.now = () => 200; setTimeout(() => { delete performance.now; }); }, true);
visit('the first tap counts, however soon it comes', { rings: placed, init: [[early]] }, async page => {
    await tapMap(page, 1100, 1000);
    await says(page, 'ZOOM OUT');
    near(await ring(page), [1100, 1000], 10, 'Ring 2');              // a pixel of the whole map is 6 m, and some browsers round
});

visit('the rings are back when the page is opened again, and go with NEW GAME', { rings: placed }, async page => {
    assert.equal(await mode(page), 'play');
    await rest(page);
    const call = await page.innerText('#answer .call');
    await page.reload();
    await page.waitForSelector('.answers[aria-busy="false"]');
    await until(page, call => document.querySelector('#answer .call').innerText === call, call);
    await page.tap('#new-game');
    await until(page, () => document.querySelector('#new-game').disabled);
    assert.deepEqual((await rings(page)).rings, {});
    await page.tap('#undo');
    near(await ring(page), [1000, 900], .1, 'Ring 2 after UNDO');
});

// A phone may stop a page the moment another app comes to the front: no timer of the page runs after that
const frozen = () => { const later = setTimeout; globalThis.setTimeout = (work, ms, ...about) => (globalThis.stopped ? 0 : later(() => { if (!globalThis.stopped) work(...about); }, ms)); };
visit('a ring placed right before the phone shows another app is kept', { rings: placed, init: [[frozen]] }, async page => {
    await page.evaluate(async () => {
        const { session } = await import(new URL('js/session.js', document.baseURI));
        await session.tap(1200, 1100);
        globalThis.stopped = true;
        Object.defineProperty(document, 'visibilityState', { value: 'hidden' });
        document.dispatchEvent(new Event('visibilitychange'));
    });
    await until(page, () => JSON.parse(localStorage.getItem('ring-predictor.rings')).rings['E-DISTRICT'][2][0] === 1200);
});

visit('each ring gets its number, and a ring that sticks out is a problem', { rings: placed }, async page => {
    await page.tap('#stages button:nth-child(2)');
    await until(page, () => document.querySelector('#stages button:nth-child(2)').getAttribute('aria-pressed') === 'true');
    await rest(page);
    // far from Ring 2, as seen on the map around it
    const box = await page.locator('#map').boundingBox();
    await page.touchscreen.tap(box.x + 12, box.y + box.height / 2 + 40);
    await page.waitForSelector('#warning.bad', { state: 'visible' });
    assert.match(await page.innerText('#warning'), /^RING 3 STICKS OUT OF YOUR RING 2 BY ABOUT \d+ M/);
    assert.equal(await page.isVisible('#answer'), false, 'rings that contradict each other have no odds');
    await page.tap('#undo');
    await page.waitForSelector('#answer', { state: 'visible' });
    assert.equal(await page.isVisible('#warning'), false);
});

visit('every map keeps its own rings', { rings: placed }, async page => {
    await page.selectOption('#which', { label: 'OLYMPUS' });
    await until(page, () => document.querySelector('#new-game').disabled);
    await rest(page);
    await tapMap(page, 900, 1100, 'OLYMPUS');
    near(await ring(page, 2, 'OLYMPUS'), [900, 1100], 6, 'Ring 2 on Olympus');
    await page.selectOption('#which', { label: 'E-DISTRICT' });
    await until(page, () => /E-DISTRICT/.test(document.querySelector('#basis').textContent));
    near(await ring(page), [1000, 900], .1, 'Ring 2 on E-District');
});

// ---- Fingers

visit('a finger on the ring moves it, beside the ring it scrolls the page', { rings: placed, skip: chromiumOnly }, async page => {
    const move = await fingers(page), at = await onMap(page, 'E-DISTRICT', 1000, 900), box = await page.locator('#map').boundingBox();
    await move([[at.x, at.y]], [[at.x + 60, at.y - 40]]);
    const [x, y] = await ring(page), k = Math.hypot(x - 1000, y - 900) / Math.hypot(60, 40);
    assert.ok(x > 1000 && y < 900, `moved to ${x}, ${y}`);
    assert.ok(k > 3 && k < 8, `${k.toFixed(1)} m per pixel`);
    assert.equal(await page.evaluate(() => scrollY), 0, 'the page stayed where it was');
    await page.tap('#undo');
    near(await ring(page), [1000, 900], .1, 'one drag is one step for UNDO: Ring 2');
    await move([[box.x + 20, box.y + box.height - 90]], [[box.x + 20, box.y + 60]]);
    assert.ok(await page.evaluate(() => scrollY) > 40, 'the page has scrolled');
    near(await ring(page), [1000, 900], .1, 'Ring 2');
});

visit('close up the map slides under the ring', { rings: placed, skip: chromiumOnly }, async page => {
    const move = await fingers(page);
    await page.tap('#zoom');
    await says(page, 'ZOOM OUT');
    await rest(page);
    const box = await page.locator('#map').boundingBox(), middle = [box.x + box.width / 2, box.y + box.height / 2];
    await move([middle], [[middle[0] + 60, middle[1]]]);
    const [x, y] = await ring(page);
    assert.ok(x < 995, `the map went right, so the ring lies further left on it: ${x}`);
    assert.ok(Math.abs(y - 900) < 3);
});

visit('two fingers zoom on what is between them, and WHOLE MAP goes back', { rings: placed, skip: chromiumOnly }, async page => {
    const move = await fingers(page), box = await page.locator('#map').boundingBox(), x = box.x + box.width / 2, y = box.y + box.height / 2;
    await move([[x - 30, y], [x + 30, y]], [[x - 120, y], [x + 120, y]]);
    await says(page, 'WHOLE MAP');
    near(await ring(page), [1000, 900], .1, 'Ring 2');
    assert.equal(await page.evaluate(() => visualViewport.scale), 1, 'the page itself is not zoomed');
    await page.tap('#zoom');
    await says(page, 'ZOOM IN');
});

// ---- Keys

// Zooms for longer than a name takes to fade, and answers with the names that are on the map at the end of it
const zoomed = (page, by) => page.evaluate(async by => {
    const map = document.querySelector('#map'), { left, top, width, height } = map.getBoundingClientRect(), x = left + width / 2, y = top + height / 2;
    const send = (Kind, type, about) => map.dispatchEvent(new Kind(type, { bubbles: true, cancelable: true, clientX: x, clientY: y, ...about }));
    const both = (type, apart) => [-apart, apart].forEach((off, i) => send(PointerEvent, type, { pointerId: 71 + i, pointerType: 'touch', clientX: x + off }));
    if (by === 'two fingers') both('pointerdown', 30);
    for (const begin = performance.now(); performance.now() - begin < 700; await new Promise(requestAnimationFrame)) {
        if (by === 'two fingers') both('pointermove', 30 + (performance.now() - begin) / 12);
        else send(WheelEvent, 'wheel', { ctrlKey: true, deltaY: -3 });
    }
    const names = globalThis.written.map(({ text }) => text).filter(text => /[A-Z]{3}/.test(text));
    if (by === 'two fingers') both('pointerup', 90);
    return names;
}, by);
for (const [by, touch] of [['two fingers', true], ['a trackpad', false]]) visit(`the names are off the map while ${by} zoom${touch ? '' : 's'}, and come back`, { rings: placed, names: true, touch }, async page => {
    await rest(page);
    assert.ok((await namesOf(page)).length > 4, 'no names before it');
    assert.deepEqual(await zoomed(page, by), []);
    await says(page, 'WHOLE MAP');
    await until(page, () => globalThis.written.some(({ text }) => /[A-Z]{3}/.test(text)));
});

visit('it works with the keys alone', { touch: false, width: 1366, height: 768 }, async page => {
    const to = async wanted => { for (let i = 0; i < 30; i++) { await page.keyboard.press('Tab'); if (await page.evaluate(id => document.activeElement.matches(id), wanted)) return; } assert.fail(`Tab never reaches ${wanted}`); };
    await to('#map');
    await page.keyboard.press('Enter');
    await until(page, () => document.documentElement.dataset.mode === 'play');
    await page.focus('#map');
    await page.keyboard.press('Enter');                          // close to the example ring
    await says(page, 'ZOOM OUT');
    await page.keyboard.press('ArrowRight');                     // which is the player's own from here on
    const [x, y] = await ring(page);
    await pause(700);                                            // long enough to be a new run of keys
    await page.keyboard.press('ArrowRight');
    await page.keyboard.press('ArrowRight');
    await page.keyboard.press('Shift+ArrowDown');
    near(await ring(page), [x + 20, y + 50], .1, 'Ring 2 after three arrow keys');
    await page.keyboard.press('Control+z');
    near(await ring(page), [x, y], .1, 'a run of keys is one step back: Ring 2');
});

// ---- What a phone adds

const phone = () => {
    const did = globalThis.did = { buzzed: [], said: [], shared: [], copied: [], awake: 0 };
    const put = (name, value) => Object.defineProperty(navigator, name, { value, configurable: true });
    put('vibrate', pattern => { did.buzzed.push(pattern); return true; });
    put('share', async what => { if (did.noShare) throw new DOMException('changed their mind', did.noShare); did.shared.push(what); });
    put('clipboard', { writeText: async text => { did.copied.push(text); } });
    put('wakeLock', { request: async () => { did.awake++; return { addEventListener() {}, release: async () => { did.awake--; } }; } });
    Object.defineProperty(window, 'speechSynthesis', { value: { cancel() {}, speak: words => did.said.push(words.text) } });
    window.SpeechSynthesisUtterance = class { constructor(text) { this.text = text; } };
    if (document.featurePolicy) Object.defineProperty(document, 'featurePolicy', { value: { allowsFeature: () => true } });      // Linux has no share sheet
};

visit('the screen stays on while a ring is placed, and the switch is obeyed', { rings: placed, init: [[phone]] }, async page => {
    await until(page, () => did.awake === 1);
    await page.tap('#new-game');
    await until(page, () => did.awake === 0);
    await page.tap('#undo');
    await until(page, () => did.awake === 1);
    await page.tap('.places a[href="#options"]');
    await page.tap('#settings label:has-text("Keep the screen on")');
    await until(page, () => did.awake === 0);
});

visit('it vibrates when a ring is placed, unless that is switched off', { init: [[phone]] }, async page => {
    await page.tap('#tap');
    await until(page, () => document.documentElement.dataset.mode === 'play');
    await rest(page);
    await tapMap(page, 1000, 900);
    await until(page, () => did.buzzed.length === 1);
    await page.tap('.places a[href="#options"]');
    await page.tap('#settings label:has-text("Vibrate")');
    const before = await page.evaluate(() => did.buzzed.length);
    await page.tap('.places a[href="#home"]');
    await page.tap('#undo');
    await pause(300);
    assert.equal(await page.evaluate(() => did.buzzed.length), before);
});

visit('it says the call out loud once the ring rests, and the same call only once', { switches: { aloud: true }, init: [[phone]] }, async page => {
    await page.tap('#tap');
    await until(page, () => document.documentElement.dataset.mode === 'play');
    await rest(page);
    await tapMap(page, 1000, 900);
    await until(page, () => did.said.length === 1);
    assert.match(await page.evaluate(() => did.said[0]), /^Ring 2, E-District\. .+, \d+ percent, \d+ meters .+ of center\. Then .+, \d+ percent, and .+, \d+ percent\.$/);
    await page.tap('#zoom');
    await pause(1300);
    assert.equal(await page.evaluate(() => did.said.length), 1);
});

visit('SHARE hands the call to the phone, and copies it where that does not work', { rings: placed, init: [[phone]] }, async page => {
    assert.equal(await page.innerText('#share'), 'SHARE');
    await page.tap('#share');
    const [shared] = await page.evaluate(() => did.shared);
    assert.match(shared.text, /^Ring 2 on E-District: \d+% .+ \(\d+ m .+ of center\), \d+% .+, \d+% .+$/);
    await page.evaluate(() => { did.noShare = 'AbortError'; });
    await page.tap('#share');
    assert.deepEqual(await page.evaluate(() => did.copied), [], 'the player closed the sheet: nothing is copied behind their back');
    await page.evaluate(() => { did.noShare = 'NotAllowedError'; });
    await page.tap('#share');
    assert.deepEqual(await page.evaluate(() => did.copied), [shared.text]);
    assert.equal(await until(page, () => document.querySelector('#status .good span')?.textContent), 'Copied. Paste it into your team chat.');
});

visit('without a share sheet the button says COPY', { rings: placed, init: [[phone], [() => { delete Navigator.prototype.share; delete navigator.share; }]] }, async page => {
    assert.equal(await page.innerText('#share'), 'COPY');
    await page.tap('#share');
    assert.equal(await page.evaluate(() => did.copied.length), 1);
});

visit('the whole screen shows the map and the call, and lets go again', { rings: placed }, async page => {
    await page.tap('#full');
    await until(page, () => 'full' in document.documentElement.dataset);
    await still(page);
    assert.ok(await page.isVisible('#answer .call'));
    for (const gone of ['.places', '#stages', '#where-card', '#which']) assert.equal(await page.isVisible(gone), false, gone);
    assert.ok(await page.isVisible('#shoot'), 'the next photo is still one tap away');
    const { bottom } = await page.$eval('#answer', e => e.getBoundingClientRect().toJSON());
    assert.ok(bottom <= 664, `the call ends at ${bottom} of 664`);
    await page.tap('#full');
    await until(page, () => !('full' in document.documentElement.dataset));
    assert.ok(await page.isVisible('.places'));
});

// An iPhone has no full screen for a page, which then fills the window. Here it also keeps the phone's size: the full screen of
// a browser that has one is the whole monitor of the machine that runs the test.
const iphone = () => { delete Element.prototype.requestFullscreen; };
visit('a phone that leans on the monitor: a tap on the map brings the buttons back, and moves no ring', { rings: placed, init: [[iphone]] }, async page => {
    const was = await rings(page);
    await page.tap('#full');
    await until(page, () => 'full' in document.documentElement.dataset);
    await still(page);
    for (const gone of ['#zoom', '#undo', '#hint']) assert.equal(await page.isVisible(gone), false, gone);
    await page.tap('#map', { position: { x: 60, y: 300 } });
    await until(page, () => !('full' in document.documentElement.dataset));
    await pause(400);
    assert.deepEqual(await rings(page), was);
    assert.equal(await page.innerText('#zoom'), 'ZOOM IN', 'the whole map is on show, as before');
});

visit('with less motion nothing glides', { rings: placed, reducedMotion: 'reduce' }, async page => {
    await page.evaluate(() => { globalThis.moved = []; const start = document.startViewTransition?.bind(document); if (start) document.startViewTransition = work => { moved.push('page'); return start(work); }; });
    await page.tap('.places a[href="#maps"]');
    await page.waitForSelector('#maps', { state: 'visible' });
    await page.tap('.places a[href="#home"]');
    await page.waitForSelector('#home', { state: 'visible' });
    await page.tap('#zoom');
    await pause(60);
    const long = await page.evaluate(() => document.getAnimations().filter(a => a.effect.getComputedTiming().endTime > 5).length);
    assert.equal(long, 0);
    assert.deepEqual(await page.evaluate(() => moved), []);
});
