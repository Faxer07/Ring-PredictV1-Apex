// How the page answers a hand: every control shows at once that it is pressed, a tap while something still glides is not lost,
// and what moves while the page is loading costs the phone next to nothing
import assert from 'node:assert/strict';
import { near, onMap, photo, rest, rings, still, until, visit, withBrowser, withDevices } from './page.mjs';

withBrowser();

const placed = { map: 'E-DISTRICT', stage: 2, rings: { 'E-DISTRICT': { 2: [1000, 900] } } };

// ---- Pressed

// What a control looks like when it has finished changing: itself, its ::before, and what lies inside it. And how long it
// takes for that, in seconds.
const looks = e => {
    const parts = [e, ...e.children].flatMap(part => [getComputedStyle(part), getComputedStyle(part, '::before')]);
    const seconds = Math.max(...parts.flatMap(style => style.transitionDuration.split(',').map(Number.parseFloat)));
    for (const a of document.getAnimations()) if (a instanceof CSSTransition) a.finish();
    const seen = parts.map(s => [s.transform, s.opacity, s.color, s.backgroundColor, s.backgroundImage, s.boxShadow].join(' ')).join('\n');
    return { seen, seconds };
};

// Presses each control in turn and lets go beside it, so that nothing happens
async function silent(page) {
    const complaints = [];
    await page.evaluate(() => addEventListener('dragstart', event => event.preventDefault()));
    for (const control of await page.$$('button, a[href], input[role="switch"]')) {
        const name = await control.evaluate(e => {
            if (!e.checkVisibility({ checkOpacity: true, checkVisibilityCSS: true }) || e.disabled || !e.getClientRects().length) return null;
            const above = document.querySelector('dialog[open]');          // the camera: what lies under it is out of reach
            if (above && !above.contains(e)) return null;
            e.scrollIntoView({ block: 'center', inline: 'center', behavior: 'instant' });
            return e.id || e.ariaLabel || (e.innerText || e.closest('label')?.innerText || e.tagName).trim().replace(/\s+/g, ' ').slice(0, 40);
        });
        if (name === null) continue;
        const { x, y, width, height } = await control.boundingBox();
        await page.mouse.move(x + width / 2, y + height / 2);
        const before = await control.evaluate(looks);            // a mouse over it is an answer of its own
        await page.mouse.down();
        const down = await control.evaluate(looks);
        await page.mouse.move(1, 1);
        await page.mouse.up();
        if (down.seen === before.seen) complaints.push(`${name} does not show it`);
        if (down.seconds > .1) complaints.push(`${name} takes ${down.seconds} s for it`);
    }
    return complaints;
}

for (const [state, { act = async () => {}, ...more }] of Object.entries({
    'the welcome': {},
    'a game': { rings: placed },
    'Maps, one of them open': { at: '#maps', act: page => page.click('#atlas .card:nth-child(2) .head') },
    'a location': { at: '#location-3-2', act: page => until(page, () => document.querySelector('#location-body').getAttribute('aria-busy') === 'false') },
    'Settings': { at: '#options', act: page => page.click('text=Export Data...') },
    'a photo to check': { act: async page => { await page.setInputFiles('#from-camera', photo('by-hand')); await until(page, () => 'check' in document.documentElement.dataset); } },
    'a message': { rings: placed, act: async page => { await page.setInputFiles('#from-camera', photo('no-map')); await until(page, () => document.querySelector('#status .bad')); } },
    'the camera': { init: [withDevices], switches: { byItself: false }, act: async page => { await page.click('#take'); await until(page, () => !document.querySelector('#shutter').disabled); } },
})) visit(`every control shows at once that it is pressed: ${state}`, more, async page => {
    await act(page);
    await still(page);
    assert.deepEqual(await silent(page), []);
});

// ---- Tapped while something glides

// Holds whatever starts to glide at its beginning, so that a tap in the middle of a change comes in the middle of it on a slow
// machine too
const hold = () => {
    const held = new Set(), look = () => {
        for (const a of document.getAnimations()) if (!held.has(a) && a.effect.getComputedTiming().iterations !== Infinity) { a.pause(); held.add(a); }
        requestAnimationFrame(look);
    };
    look();
};
const changing = page => page.evaluate(() => 'change' in document.documentElement.dataset);
const tap = async (page, selector) => { const { x, y, width, height } = await page.locator(selector).first().boundingBox(); await page.touchscreen.tap(x + width / 2, y + height / 2); };
const arrived = (page, name) => until(page, name => document.documentElement.dataset.page === name, name);

visit('a tap while one page gives way to another is not lost', { rings: placed }, async page => {
    await page.evaluate(hold);
    for (const name of ['maps', 'options', 'home']) {
        await tap(page, `.places a[href="#${name}"]`);
        await arrived(page, name);
        assert.ok(await changing(page), `${name} is still on its way`);
    }
});

visit('nor is one on the page that is just arriving', { rings: placed }, async page => {
    await page.evaluate(hold);
    await tap(page, '.places a[href="#maps"]');
    await arrived(page, 'maps');
    await tap(page, '#atlas .card:nth-child(2) .head');
    await until(page, () => document.querySelector('#atlas .card:nth-child(2) .head').getAttribute('aria-expanded') === 'true');
    assert.ok(await changing(page), 'the page is still on its way');
});

visit('nor one on the map while the welcome gives way to the game', {}, async page => {
    await page.evaluate(hold);
    await tap(page, '#tap');
    await until(page, () => document.documentElement.dataset.mode === 'play');
    await rest(page);
    const at = await onMap(page, 'E-DISTRICT', 1000, 900);
    await page.touchscreen.tap(at.x, at.y);
    near((await rings(page)).rings['E-DISTRICT'][2], [1000, 900], 6, 'Ring 2');
    assert.ok(await changing(page), 'the game is still on its way');
});

visit('the buttons at the lower edge stay where they are while a page glides in', { rings: placed }, async page => {
    const where = () => page.evaluate(() => [...['.places', '#shoot'].map(part => JSON.stringify(document.querySelector(part).getBoundingClientRect())), innerWidth, innerHeight, document.documentElement.scrollWidth]);
    const before = await where();
    await page.evaluate(hold);
    for (const name of ['maps', 'home', 'options']) {
        await tap(page, `.places a[href="#${name}"]`);
        await arrived(page, name);
        assert.deepEqual(await where(), before, `while ${name} comes`);
        assert.ok(await changing(page), `${name} is still on its way`);
    }
});

// ---- What moves without end

// Everything that goes on moving until something is there, and which properties change with it
const endless = page => page.evaluate(() => document.getAnimations().filter(a => a.effect.getComputedTiming().iterations === Infinity).map(a => {
    const { target, pseudoElement } = a.effect, keys = new Set(a.effect.getKeyframes().flatMap(Object.keys));
    for (const about of ['offset', 'computedOffset', 'easing', 'composite']) keys.delete(about);
    return { what: `${target.id || target.className || target.tagName}${pseudoElement ?? ''}`, keys: [...keys].sort().join(' ') };
}));
const costly = moving => moving.filter(({ keys }) => !['transform', 'opacity'].includes(keys));      // others are painted again for every frame

const held = page => page.route('**/recordedGames.json', () => {});          // the last thing the odds wait for
const outlined = page => until(page, () => document.querySelector('.board.wait'));
const reading = async page => { await page.setInputFiles('#from-camera', photo('by-hand')); await until(page, () => document.querySelector('#board').classList.contains('reading') && document.querySelector('#status .busy')); };

visit('the light over the outlines of what is still on its way costs the phone nothing', { ready: false, rings: placed, before: held }, async page => {
    await outlined(page);
    const moving = await endless(page);
    assert.ok(moving.length > 3, 'the outlines stand still');
    assert.deepEqual(costly(moving), []);
});

visit('the gauge shows no value before there is one', { ready: false, rings: placed, before: held }, async page => {
    await outlined(page);
    const gauge = (await page.locator('.gauge').screenshot()).toString('base64');
    const red = await page.evaluate(async gauge => {
        const picture = await createImageBitmap(await (await fetch(`data:image/png;base64,${gauge}`)).blob()), pen = new OffscreenCanvas(picture.width, picture.height).getContext('2d');
        pen.drawImage(picture, 0, 0);
        const { data } = pen.getImageData(0, 0, picture.width, picture.height);
        let red = 0;
        for (let i = 0; i < data.length; i += 4) if (data[i] > 150 && data[i + 1] < 60 && data[i + 2] < 60) red++;
        return red;
    }, gauge);
    assert.equal(red, 0, `${red} pixels of it are bright red`);
});

visit('nor does the one over a picture that is being read', {}, async page => {
    await reading(page);
    const moving = await endless(page);
    assert.ok(moving.some(({ what }) => what.startsWith('board')), 'no light runs over the picture');
    assert.deepEqual(costly(moving), []);
});

visit('with less motion the light comes and goes, and nothing travels', { ready: false, rings: placed, before: held, reducedMotion: 'reduce' }, async page => {
    await outlined(page);
    const moving = await endless(page);
    assert.ok(moving.length > 3, 'nothing shows that the page is still loading');
    assert.deepEqual(moving.filter(({ keys }) => keys !== 'opacity'), []);
});

visit('nor while a picture is being read', { reducedMotion: 'reduce' }, async page => {
    await reading(page);
    const moving = await endless(page);
    assert.ok(moving.length > 0, 'nothing shows that the picture is being read');
    assert.deepEqual(moving.filter(({ keys }) => keys !== 'opacity'), []);
});
