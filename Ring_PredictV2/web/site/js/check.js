// The sheet that shows what was read off a picture and waits for a yes. The rings are on the map already; DISCARD takes them
// back. SHOW PHOTO lays the picture itself under the rings: when they lie on top of each other, the reading is right.
import { $, calm, make, write } from './dom.js';
import * as home from './home.js';
import { signed } from './parts.js';
import { buzz } from './phone.js';
import * as reader from './reader.js';
import { session } from './session.js';
import { say } from './status.js';

const root = document.documentElement, sheet = $('#check'), maps = $('#check-map'), rings = $('#check-ring'), photo = $('#photo'), confirm = $('#confirm');
const SIGNS = { high: 'good', medium: 'warn', low: 'bad' };

let picture = null;                                              // { flat, shown }: the map as it lay in the picture

export const isOpen = () => 'check' in root.dataset;

export function tell({ text, kind }) {
    const line = $('#check-text');
    line.className = kind;
    line.replaceChildren(text);
}

// The part of the map around the newest ring, or all of it, as a small picture
function thumbnail({ rings: found, ring }) {
    const pen = $('#thumb').getContext('2d'), { width, height } = pen.canvas, { flat, shown: [x, y, w, h] } = picture;
    const newest = found.find(r => r.n === ring), k = flat.width / w, side = Math.min(w, h, newest ? newest.r * 2.7 : 1);
    const u = Math.min(x + w - side, Math.max(x, (newest?.u ?? x + w / 2) - side / 2)), v = Math.min(y + h - side, Math.max(y, (newest?.v ?? y + h / 2) - side / 2));
    pen.drawImage(flat, (u - x) * k, (v - y) * (flat.height / h), side * k, side * (flat.height / h), 0, 0, width, height);
}

function compare(yes) {
    photo.setAttribute('aria-pressed', yes);
    write($('span', photo), yes ? 'SHOW MAP' : 'SHOW PHOTO');
    home.map.showPhoto(yes ? picture.flat : null, picture?.shown);
}

// The picture that belongs to the reading in the engine
export function show(next) {
    compare(false);
    picture = next?.flat ? next : null;
    render();
}

function note(element, kind, text) { element.className = kind; element.replaceChildren(...signed(kind, text)); }

function render() {
    const { card } = session.view;
    if (!card) { close(); return; }
    write($('#check-title'), card.title);
    const names = session.info.maps.map(m => m.name);
    if (maps.options.length !== names.length || names.some((name, i) => maps.options[i].text !== name)) maps.replaceChildren(...names.map((name, i) => make('option', { value: String(i) }, name)));
    maps.value = String(card.map);
    rings.replaceChildren(...(card.ring ? [2, 3, 4].map(n => make('option', { value: String(n) }, `RING ${n}`)) : [make('option', { value: '0' }, 'None')]));
    rings.value = String(card.ring);
    rings.disabled = !card.ring || card.busy;
    note($('#map-note'), SIGNS[card.mapSure] ?? 'bad', card.mapNote);
    note($('#ring-note'), SIGNS[card.ringSure] ?? 'info', card.ringNote);
    confirm.disabled = card.busy;
    photo.hidden = !picture;
    if (picture) thumbnail(card);
    if (!isOpen()) open(card);
}

function open({ ring }) {
    root.dataset.check = '';
    say('');                                                     // "Reading ..." is over: from here on the sheet does the talking
    home.check(true);
    sheet.getAnimations().forEach(motion => motion.cancel());
    sheet.hidden = false;
    scrollTo({ top: 0, behavior: calm() ? 'instant' : 'smooth' });
    home.map.zoom(ring > 0);
    $('#check-title').focus({ preventScroll: true });
}

function close() {
    if (!isOpen()) return;
    delete root.dataset.check;
    compare(false);
    picture = null;
    home.check(false);
    reader.rest();
    const gone = () => { if (!isOpen()) sheet.hidden = true; };
    if (calm()) gone();
    else sheet.animate([{ transform: 'none' }, { transform: 'translateY(108%)' }], { duration: 220, easing: 'cubic-bezier(.4, 0, 1, 1)', fill: 'forwards' }).finished.then(gone, gone);
}

export function start() {
    session.addEventListener('view', render);
    maps.addEventListener('change', () => session.chooseMap(Number(maps.value)));
    rings.addEventListener('change', () => session.renumber(Number(rings.value)));
    photo.addEventListener('click', () => compare(photo.getAttribute('aria-pressed') !== 'true'));
    confirm.addEventListener('click', () => { buzz(); session.confirm(); });
    $('#discard').addEventListener('click', () => { home.map.zoom(false); session.discard(); });
}

// Lines about the reading go where the player is looking: into the sheet while it is open
export const status = line => (isOpen() && line.text ? tell(line) : say(line.text, line.kind));
