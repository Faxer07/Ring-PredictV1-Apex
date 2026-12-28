// The Home page: the map with your rings, and what follows from them
import { $, $$, change, count, gliding, icon, make, write } from './dom.js';
import { MapView } from './map-view.js';
import { bars, meters, notice, spots } from './parts.js';
import { buzz, can, share, stayAwake, talk } from './phone.js';
import { session } from './session.js';
import { say, settle } from './status.js';
import { switches } from './switches.js';

const root = document.documentElement;
const wide = matchMedia('(min-width: 900px) and (min-height: 541px)');         // as in the style sheet
const board = $('#board'), zoom = $('#zoom'), undo = $('#undo'), full = $('#full'), stages = $$('#stages button'), answers = $('#answers');
const TALK_AFTER = 900;

let checking = false;                                            // a reading waits for a yes
let talking = 0, told = '';
let before = 'far';                                              // how the map was shown when it took the whole screen
let listed = null;                                               // the data the choice of maps was made from

export const mode = () => root.dataset.mode;

export const map = new MapView($('#map'), {
    covering: [zoom, undo, full, $('#shoot')],                   // the camera's button lies on the map when that fills the screen
    on: {
        place: async (x, y) => { settle(); buzz(); await session.tap(x, y); },
        drag: (ring, x, y, first) => { if (first) settle(); return session.drag(ring, x, y, first); },
        undo: () => session.undo(),
        mode: name => { write(zoom, name === 'near' ? 'ZOOM OUT' : name === 'free' ? 'WHOLE MAP' : 'ZOOM IN'); hint(); },
        loading: yes => board.classList.toggle('wait', yes),
        wake: () => ('full' in root.dataset ? fill(false) : begin()),
    },
});

// ---- From the welcome to the game

export function play(work = () => {}) {
    if (mode() === 'play') { work(); return Promise.resolve(); }
    return change(() => { root.dataset.mode = 'play'; work(); render(); }, 'play', true);
}

function begin() {
    play(() => map.zoom(false));
    scrollTo({ top: 0, behavior: 'smooth' });
    board.classList.remove('pulse');
    requestAnimationFrame(() => board.classList.add('pulse'));
}

// ---- What the engine says

function choose(index) { settle(); session.chooseMap(index); }

// The same choice twice: one control for a narrow screen, all maps side by side for a wide one. The style sheet shows one.
function choice() {
    const place = $('.chips'), which = $('#which'), { info, view } = session;
    if (listed !== info) {
        listed = info;
        place.replaceChildren(...info.maps.map((m, i) => make('button', { class: 'chip', type: 'button', onclick: () => choose(i) }, m.name)));
        place.setAttribute('aria-busy', 'false');
        which.replaceChildren(...info.maps.map((m, i) => make('option', { value: String(i) }, m.name)));
        which.parentElement.classList.remove('wait');
    }
    which.value = String(view.map);
    [...place.children].forEach((chip, i) => {
        const chosen = i === view.map;
        if (chosen && chip.getAttribute('aria-pressed') !== 'true') {
            // into sight, without moving the page
            const { offsetLeft: left, offsetWidth: wide } = chip;
            requestAnimationFrame(() => place.scrollTo({ left: left - (place.clientWidth - wide) / 2, behavior: 'smooth' }));
        }
        chip.setAttribute('aria-pressed', chosen);
    });
}

function hint() {
    const { view } = session;
    if (view) write($('#hint'), map.mode === 'near' ? view.near : view.far);
}

function answer({ odds, focus }) {
    answers.setAttribute('aria-busy', 'false');
    const { spots: [best, ...others] } = odds;
    notice($('#warning'), { clash: 'bad', rare: 'warn', none: 'info' }[odds.warningKind] ?? 'info', odds.warning);
    for (const card of answers.children) card.hidden = !odds.has;
    if (!odds.has) return;
    $('#where-card').hidden = odds.where.length < 2;             // one bar of 100% compares nothing
    count($('#gauge'), best.percent);
    $('.gauge .value').style.setProperty('--value', (best.p * 100).toFixed(1));
    write($('#place'), best.place);
    $('#place').classList.toggle('long', best.place.length > 18);
    write($('#offset'), best.offset);
    spots($('#spots'), others, 2);
    $('#spots').hidden = !others.length;
    write($('#why'), odds.why);
    write($('#basis'), odds.basis);
    bars($('#where'), odds.where);
    write($('#accuracy-heading'), odds.accuracyHeading);
    meters($('#accuracy'), odds.accuracy, i => i === odds.accuracy.length - 1);
    write($('#accuracy-note'), odds.accuracyNote);
    $('#share').hidden = focus.example;
}

// On the welcome, and on a phone that shows the whole screen, the map is there to be looked at: close to the ring, and a tap
// brings the controls back instead of moving the ring
function look() {
    map.asleep = mode() === 'start' || ('full' in root.dataset && !checking && !wide.matches);
    if (map.asleep) map.zoom(true);
}

export function render() {
    const { view, info } = session;
    if (!view) return;
    const placed = new Set(view.rings.map(r => r.n)), playing = mode() === 'play';
    zoom.hidden = full.hidden = !playing;                        // before the map, which keeps its names clear of them
    undo.hidden = !playing || !view.canUndo;
    choice();
    map.show(session.map, view, { spots: info.spots, slack: info.slack });
    look();
    hint();
    stages.forEach((button, i) => {
        const n = i + 2;
        button.setAttribute('aria-pressed', n === view.stage);
        button.setAttribute('aria-label', `RING ${n}. ${view.captions[i]}`);
        button.classList.toggle('placed', placed.has(n));
    });
    $('#stages').style.setProperty('--at', view.stage - 2);
    $('#new-game').disabled = !placed.size;
    answer(view);
    stayAwake(playing && placed.size > 0);
    outLoud(view);
}

// ---- Reading out: once the finger rests, and not the same call twice

function outLoud({ spoken, focus }) {
    clearTimeout(talking);
    if (!switches.get('aloud') || focus.example || checking || !spoken || spoken === told) return;
    talking = setTimeout(() => { told = spoken; talk(spoken); }, TALK_AFTER);
}

// While a picture is being checked the sheet asks the questions, and nothing is read out
export function check(yes) {
    checking = yes;
    look();
    if (!yes && session.view) outLoud(session.view);
}

// ---- The whole screen

export async function fill(yes) {
    if (yes === 'full' in root.dataset) return;
    await change(() => {
        if (yes) { root.dataset.full = ''; before = map.mode; } else delete root.dataset.full;
        look();
        if (!yes && before === 'far') map.zoom(false);
        full.setAttribute('aria-label', yes ? 'LEAVE FULL SCREEN' : 'FULL SCREEN');
        full.replaceChildren(icon(yes ? 'small' : 'full'));
        scrollTo({ top: 0, behavior: 'instant' });
    }, 'full', true);
    await gliding;
    // Where the browser hands over the whole screen, its own bars go away as well
    try {
        if (yes) await root.requestFullscreen?.({ navigationUI: 'hide' });
        else if (document.fullscreenElement) await document.exitFullscreen();
    } catch { /* the page fills its window, that will do */ }
}

export function start() {
    $('#which').addEventListener('change', event => choose(Number(event.target.value)));
    zoom.addEventListener('click', () => map.zoom(map.mode === 'far'));
    undo.addEventListener('click', () => { settle(); buzz(8); session.undo(); });
    full.addEventListener('click', () => fill(!('full' in root.dataset)));
    document.addEventListener('fullscreenchange', () => { if (!document.fullscreenElement) fill(false); });
    document.addEventListener('keydown', event => { if (event.key === 'Escape') fill(false); });
    stages.forEach((button, i) => button.addEventListener('click', () => { settle(); session.chooseRing(i + 2); }));
    $('#new-game').addEventListener('click', () => { settle(); told = ''; map.zoom(false); session.newGame(); });
    $('#tap').addEventListener('click', () => { begin(); $('#map').focus({ preventScroll: true }); });
    const button = $('#share');
    button.append(icon(can.share ? 'share' : 'copy'), can.share ? 'SHARE' : 'COPY');
    button.addEventListener('click', async () => {
        const how = await share(session.view.shared);
        if (how === 'copied') say('Copied. Paste it into your team chat.', 'good');
        if (how === 'no' && !can.share) say('This browser did not let the page copy the text.', 'warn');
    });
    session.addEventListener('view', render);
    wide.addEventListener('change', look);
}
