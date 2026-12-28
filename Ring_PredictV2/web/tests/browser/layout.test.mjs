// Every page and state at the sizes people hold: nothing sticks out, nothing is too small to read or to hit, nothing lies on
// top of what has to be tapped, and the text stands out from what is behind it
import assert from 'node:assert/strict';
import { chromiumOnly, maps, namesOf, pause, photo, rest, still, until, visit, withBrowser } from './page.mjs';

withBrowser();

const SIZES = [['small phone', 360, 640, true], ['phone', 390, 664, true], ['phone on its side', 750, 342, true], ['tablet', 820, 1180, true], ['computer', 1366, 768, false]];
const game = { map: 'STORM POINT', stage: 3, rings: { 'STORM POINT': { 2: [1300, 1200], 3: [1250, 1150] } } };
const clash = { map: 'STORM POINT', stage: 3, rings: { 'STORM POINT': { 2: [1300, 1200], 3: [2200, 1150] } } };

const STATES = {
    'the welcome': {},
    'a game': { rings: game },
    'rings that clash': { rings: clash },
    'the whole screen': { rings: game, act: async page => { await page.click('#full'); await until(page, () => 'full' in document.documentElement.dataset); } },
    'a photo to check': { rings: game, act: async page => { await page.setInputFiles('#from-camera', photo('by-hand')); await until(page, () => 'check' in document.documentElement.dataset); } },
    'a message': { rings: game, act: async page => { await page.setInputFiles('#from-camera', photo('no-map')); await until(page, () => document.querySelector('#status .bad')); } },
    'Maps, one of them open': { at: '#maps', act: page => page.click('#atlas .card:nth-child(4) .head') },
    'a location': { at: '#location-3-2' },
    'Settings, files to save': { at: '#options', act: page => page.click('text=Export Data...') },
    'Settings, before a reset': { at: '#options', act: page => page.click('text=Reset Data to Defaults') },
    'the camera refused': { act: async page => { await page.click('#take'); await until(page, () => !document.querySelector('#refused').hidden); }, phoneOnly: true },
};

// Runs in the page. Answers with a list of complaints.
function look({ hit, small }) {
    const complaints = [], width = document.documentElement.clientWidth, named = e => `${e.tagName.toLowerCase()}${e.id ? `#${e.id}` : ''}${e.classList.length ? `.${[...e.classList].join('.')}` : ''} "${(e.innerText ?? e.value ?? '').trim().replace(/\s+/g, ' ').slice(0, 30)}"`;
    if (document.documentElement.scrollWidth > width) complaints.push(`the page is ${document.documentElement.scrollWidth - width} px too wide`);
    const dialog = document.querySelector('dialog[open]'), within = dialog ?? document.body;
    const shown = e => e.checkVisibility({ checkOpacity: true, checkVisibilityCSS: true }) && e.getClientRects().length > 0;
    const scrolls = e => Boolean(e && e !== document.body && (/auto|scroll/.test(getComputedStyle(e).overflowX) || scrolls(e.parentElement)));     // a row that is meant to go on

    // What can be tapped
    for (const e of within.querySelectorAll('button, a[href], select, input:not([type="file"]), summary, [tabindex="0"]')) {
        if (!shown(e) || e.disabled) continue;
        const target = e.closest('label') ?? e, box = target.getBoundingClientRect();
        if (box.width < hit - .5 || box.height < hit - .5) complaints.push(`${named(e)} is ${Math.round(box.width)} x ${Math.round(box.height)}`);
        if ((box.left < -.5 || box.right > width + .5) && !scrolls(target)) complaints.push(`${named(e)} sticks out: ${Math.round(box.left)} to ${Math.round(box.right)} of ${width}`);
        if ('fontSize' in e.style && /SELECT|INPUT/.test(e.tagName) && parseFloat(getComputedStyle(e).fontSize) < 16) complaints.push(`${named(e)} makes an iPhone zoom in`);
    }

    // What a screen reader says: the page has one main heading, and every control a name with the words that are on it
    if (!dialog) {
        const titles = [...document.querySelectorAll('h1')].filter(h => h.checkVisibility());
        if (titles.length !== 1) complaints.push(`${titles.length} main headings`);
    }
    for (const e of within.querySelectorAll('button, a[href], select')) {
        if (!shown(e)) continue;
        const plain = text => (text ?? '').toLowerCase().replace(/\s+/g, ' ').trim(), told = plain(e.ariaLabel ?? e.labels?.[0]?.innerText ?? e.textContent);
        if (!told) complaints.push(`${named(e)} has no name`);
        else if (e.ariaLabel && !told.includes(plain(e.innerText))) complaints.push(`${named(e)} is called "${told}"`);
    }

    // What has to be read: its size, and that no word is cut off
    const lines = document.createTreeWalker(within, NodeFilter.SHOW_TEXT);
    for (let node = lines.nextNode(); node; node = lines.nextNode()) {
        const e = node.parentElement;
        if (!node.data.trim() || !shown(e) || /SCRIPT|STYLE|OPTION/.test(e.tagName)) continue;
        const style = getComputedStyle(e), size = parseFloat(style.fontSize);
        if (e.closest('.spoken')) continue;                      // words for screen readers alone
        if (size < small - .01) complaints.push(`${named(e)} has ${size} px letters`);
        const words = document.createRange();
        words.selectNodeContents(node);
        for (const { left, right } of words.getClientRects()) if ((right > width + 1 || left < -1) && !scrolls(e)) { complaints.push(`${named(e)} runs out of the window`); break; }
    }
    return complaints;
}

// Each control in turn: brought into view, it has to be what a finger finds there
function covered() {
    const complaints = [], dialog = document.querySelector('dialog[open]');
    for (const e of (dialog ?? document).querySelectorAll('button, a[href], select, input:not([type="file"])')) {
        const target = e.closest('label') ?? e;
        if (!target.checkVisibility({ checkOpacity: true, checkVisibilityCSS: true }) || e.disabled || !target.getClientRects().length) continue;
        target.scrollIntoView({ block: 'center', inline: 'center', behavior: 'instant' });
        const box = target.getBoundingClientRect(), there = document.elementFromPoint(box.left + box.width / 2, box.top + box.height / 2);
        if (!target.contains(there)) complaints.push(`${e.id || e.innerText || e.tagName} lies under ${there?.id || there?.className || there?.tagName}`);
    }
    return complaints;
}

for (const [device, width, height, touch] of SIZES) for (const [state, { at, rings, act, phoneOnly }] of Object.entries(STATES)) {
    if (phoneOnly && !touch) continue;
    visit(`${state}, ${device}`, { at, rings, width, height, touch }, async page => {
        await act?.(page);
        await still(page);
        await pause(250);
        assert.deepEqual(await page.evaluate(look, { hit: touch ? 44 : 32, small: 13 }), []);
        assert.deepEqual(await page.evaluate(covered), []);
    });
}

visit('a photo to check needs no scrolling on an iPhone SE', { rings: game, width: 375, height: 547 }, async page => {
    await STATES['a photo to check'].act(page);
    await still(page);
    const { hint, card, whole } = await page.evaluate(() => ({ hint: document.querySelector('#hint').getBoundingClientRect().bottom, card: document.querySelector('#check').getBoundingClientRect().top, whole: document.documentElement.scrollHeight }));
    assert.equal(whole, 547);
    assert.ok(card > hint - 1, `the card begins ${hint - card} px above the end of the line over it`);
});

// ---- On a computer: the whole map is in view next to the answer, at every shape of window

for (const [width, height] of [[900, 560], [1024, 640], [1185, 600], [1366, 657], [1920, 969]]) for (const rings of [undefined, game]) {
    visit(`the map and its buttons in a window of ${width} x ${height}, ${rings ? 'with a ring' : 'before the first ring'}`, { rings, width, height, touch: false }, async page => {
        const at = await page.evaluate(() => {
            const box = e => e.getBoundingClientRect().toJSON();
            return { board: box(document.querySelector('#board')), chips: [...document.querySelectorAll('.chip')].map(box), beside: box(document.querySelector(document.documentElement.dataset.mode === 'play' ? '.play' : '.welcome')) };
        });
        assert.ok(at.board.bottom <= height, `the map ends at ${at.board.bottom} of ${height}`);
        assert.ok(Math.abs(at.board.width - at.board.height) <= 1, `the map is ${at.board.width} x ${at.board.height}`);
        assert.equal(new Set(at.chips.map(({ top }) => top)).size, 1, 'the map buttons lie in one row');
        const gap = at.beside.left - at.board.right;
        assert.ok(gap >= 20 && gap <= 32, `${gap} px lie between the map and the answer`);
    });
}

// ---- The names on the map and its buttons

async function hidden(page) {
    await still(page);
    await rest(page);
    const names = await namesOf(page);
    if (names.length < 5) return [`only ${names.length} names`];
    return page.evaluate(names => {
        const map = document.querySelector('#map').getBoundingClientRect();
        return [...document.querySelectorAll('.board button, #shoot')].flatMap(button => {
            const { left, right, top, bottom, width } = button.getBoundingClientRect();
            return names.filter(({ at: [x, y, w, h] }) => width && map.left + x + 4 < right && map.left + x + w - 4 > left && map.top + y + 4 < bottom && map.top + y + h - 6 > top).map(({ text }) => `${text} under ${button.id}`);
        });
    }, names);
}
const middles = { map: 'BROKEN MOON', stage: 2, rings: Object.fromEntries(maps.map(({ name, pullCenter: { x, y } }) => [name, { 2: [x, y] }])) };

visit('no name on the map lies under a button', { rings: middles, names: true }, async page => {
    const found = { 'a game goes on': await hidden(page) };
    await page.selectOption('#which', { label: 'WORLD\'S EDGE' });
    found['another map'] = await hidden(page);
    await page.click('#full');
    found['the whole screen'] = await hidden(page);
    await page.click('#full');
    found['and back'] = await hidden(page);
    await page.setInputFiles('#from-camera', photo('by-hand'));
    await until(page, () => 'check' in document.documentElement.dataset);
    found['a photo to check'] = await hidden(page);
    await page.click('#confirm');
    found['confirmed'] = await hidden(page);
    for (const names of Object.keys(found)) if (!found[names].length) delete found[names];
    assert.deepEqual(found, {});
});

visit('nor under one that has just come', { rings: { ...middles, map: 'WORLD\'S EDGE' }, names: true, reducedMotion: 'reduce' }, async page => {
    await page.click('#stages button:nth-child(2)');
    const { x, y, width, height } = await page.locator('#map').boundingBox();
    await page.touchscreen.tap(x + width / 2 + 12, y + height / 2 + 14);
    await until(page, () => !document.querySelector('#undo').hidden);
    assert.deepEqual(await hidden(page), []);
});

// ---- Contrast, measured on the picture itself: each line of text against what is really behind it

visit('the text stands out from what is behind it', { skip: chromiumOnly, rings: game, height: 900 }, async page => {
    const weak = [];
    for (const [at, act] of [['#home', null], ['#maps', p => p.click('#atlas .card:nth-child(4) .head')], ['#location-3-2', null], ['#options', null]]) {
        await page.evaluate(hash => { location.hash = hash; }, at);
        await until(page, name => document.documentElement.dataset.page === name, at.slice(1).split('-')[0]);
        await act?.(page);
        await still(page);
        await pause(900);
        const lines = await page.evaluate(() => {
            const out = [], walker = document.createTreeWalker(document.querySelector('main'), NodeFilter.SHOW_TEXT);
            for (let node = walker.nextNode(); node; node = walker.nextNode()) {
                const e = node.parentElement;
                if (!node.data.trim() || !e.checkVisibility({ checkOpacity: true, checkVisibilityCSS: true }) || e.closest(':disabled, .spoken') || /OPTION/.test(e.tagName)) continue;
                const style = getComputedStyle(e), range = document.createRange();
                range.selectNodeContents(node);
                const box = range.getBoundingClientRect();
                if (box.width > 4) out.push({ x: box.x, y: box.y + scrollY, width: box.width, height: box.height, color: style.color, text: node.data.trim().slice(0, 40), large: parseFloat(style.fontSize) >= 24 || (parseFloat(style.fontSize) >= 18.6 && style.fontWeight >= 700) });
            }
            return out;
        });
        // The same page without its letters is what lies behind them
        await page.addStyleTag({ content: 'main * { color: transparent !important; -webkit-text-fill-color: transparent !important; text-shadow: none !important; } header, .dock, #status { visibility: hidden !important; }' });
        const behind = `data:image/png;base64,${(await page.screenshot({ fullPage: true, animations: 'disabled' })).toString('base64')}`;
        weak.push(...await page.evaluate(async ({ behind, lines }) => {
            const picture = await createImageBitmap(await (await fetch(behind)).blob()), canvas = new OffscreenCanvas(picture.width, picture.height), pen = canvas.getContext('2d', { willReadFrequently: true });
            pen.drawImage(picture, 0, 0);
            const k = picture.width / document.documentElement.clientWidth, light = v => { v /= 255; return v <= .04045 ? v / 12.92 : ((v + .055) / 1.055) ** 2.4; };
            const lum = (r, g, b) => .2126 * light(r) + .7152 * light(g) + .0722 * light(b);
            return lines.flatMap(({ x, y, width, height, color, text, large }) => {
                const [r, g, b, a = 1] = color.match(/[\d.]+/g).map(Number);
                const { data } = pen.getImageData(Math.max(0, x * k), Math.max(0, y * k), Math.max(1, width * k), Math.max(1, height * k)), all = [];
                for (let i = 0; i < data.length; i += 4) {
                    const [R, G, B] = [data[i], data[i + 1], data[i + 2]], front = lum(r * a + R * (1 - a), g * a + G * (1 - a), b * a + B * (1 - a)), back = lum(R, G, B);
                    all.push((Math.max(front, back) + .05) / (Math.min(front, back) + .05));
                }
                const worst = all.sort((p, q) => p - q)[Math.floor(all.length * .02)];       // a pixel or two of an edge do not count
                return worst < (large ? 3 : 4.5) ? [`"${text}" ${worst.toFixed(2)}`] : [];
            });
        }, { behind, lines }));
        await page.evaluate(() => document.querySelectorAll('style').forEach(s => s.remove()));
    }
    assert.deepEqual(weak, []);
});
