// The live camera. It looks at the picture about once a second, and when it sees one of the maps it takes the photo by
// itself. The button takes one at any time. Without a camera for the page, the phone's own camera app is one tap further.
import { loaded } from './data-files.js';
import { $, live, pause, shows, write } from './dom.js';
import { signed } from './parts.js';
import { buzz, can } from './phone.js';
import * as reader from './reader.js';
import { session } from './session.js';
import { recall, remember } from './store.js';
import { switches } from './switches.js';

const AIM = 'Point the camera at the map on your screen.', PRESS = 'Point the camera at the map, then press the button.';
const WATCH_FOR = 90000;                                         // then it stops looking by itself: it warms the phone
const RINGLESS = 3;                                              // a map without a ring: look so many times more before believing it
const SHOW_FOUND = 450;
const AT_ONCE = 800;                                             // a refusal this quick is nobody's answer: there is no camera for this page
const AFTER_RELOAD = 60000;
const NO_READER = 'The part that reads pictures did not load. Check your connection, then try again.';

const dialog = $('#camera'), video = $('#live'), frozen = $('#frozen'), found = $('#found'), lens = $('#lens'), shutter = $('#shutter');
let to = null;                                                   // where a reading goes: { take, native, library }
let stream = null, watching = 0, taking = false;
const inFrame = top !== self;
let off = false;                                                 // no camera for this page: from then on the button leads to the camera app

export const isOpen = () => dialog.open;
const words = map => session.info.maps[map].words;

export function status({ text, kind }) {
    const line = $('#camera-says');
    if (line.dataset.kind === kind && $('span', line)?.textContent === text) return;
    line.dataset.kind = kind;
    line.className = `says ${kind}`;
    line.replaceChildren(...(text ? signed(kind, text) : []));
}

// ---- On and off

const APP = 'The camera app of your phone works too: take a photo of the map there and it is read here.';
const REFUSED = {
    NotAllowedError: `Your browser or its settings do not let this page use the camera. ${APP}`,
    NotFoundError: `Your browser found no camera. ${APP}`,
    NotReadableError: 'Another app is using the camera. Close it and try again, or take the photo with the camera app.',
};

function refuse(error, waited) {
    dialog.classList.add('off');
    off = error.name === 'NotAllowedError' || error.name === 'NotFoundError';
    write($('#refused-why'), REFUSED[error.name] ?? 'The camera did not start. Take the photo with the camera app of your phone, or upload a screenshot.');
    $('#refused').hidden = false;
    // The Claude app on a phone is such a place, and so are other apps that show pages without a camera of their own. The tap
    // still counts, so the camera app can open right away; the panel behind it is for browsers that do not let it.
    if (off && waited < AT_ONCE) {
        remember('camera', 0);
        to.native();
    }
}

async function turnOn() {
    const asked = performance.now();
    let mine;
    // claude.ai asks for the camera itself, and loads the page again after a yes: goOn() is what comes then
    if (inFrame) remember('camera', Date.now());
    try {
        const wanted = { facingMode: { ideal: 'environment' }, width: { ideal: 1920 }, height: { ideal: 1080 } };
        mine = await navigator.mediaDevices.getUserMedia({ video: wanted, audio: false });
        if (!isOpen()) { mine.getTracks().forEach(track => track.stop()); return; }
        stream = mine;
    } catch (error) {
        if (isOpen()) refuse(error, performance.now() - asked);
        return;
    }
    remember('camera', 0);
    await live(video, stream);
    while (stream === mine && !shows(video)) await pause(50);    // before the first picture there is nothing to take
    if (stream !== mine) return;                                 // closed again in the meantime
    const [track] = stream.getVideoTracks(), { zoom } = track.getCapabilities?.() ?? {};
    lens.hidden = !(zoom?.max >= 2);
    write(lens, '2×');
    shutter.disabled = false;
    watch();
}

function turnOff() {
    watching = 0;
    stream?.getTracks().forEach(track => track.stop());
    stream = null;
    video.srcObject = null;
    shutter.disabled = true;
}

export function open() {
    if (!can.camera || off) { to.native(); return; }
    dialog.classList.remove('off');
    $('#refused').hidden = true;
    found.classList.remove('on');
    frozen.hidden = true;
    taking = false;
    dialog.showModal();
    status({ text: switches.get('byItself') ? AIM : PRESS, kind: 'info' });
    reader.warmUp();
    turnOn();
}

export function close() {
    turnOff();
    remember('camera', 0);
    if (isOpen()) dialog.close();
}

// ---- Looking

// Lays the outline of the map over the live picture, which fills the screen and loses what sticks out
function outline(corners, { width, height }) {
    const w = dialog.clientWidth, h = dialog.clientHeight, k = Math.max(w / width, h / height), x = (w - width * k) / 2, y = (h - height * k) / 2;
    $('polygon', found).setAttribute('points', corners.map(([a, b]) => `${(a * k + x).toFixed(1)},${(b * k + y).toFixed(1)}`).join(' '));
    found.classList.add('on');
}

async function watch() {
    if (!switches.get('byItself')) return;
    const mine = watching = performance.now(), going = () => watching === mine && !taking && stream;
    let ringless = 0;
    while (going()) {
        if (performance.now() - mine > WATCH_FOR) { status({ text: PRESS, kind: 'info' }); return; }
        if (!shows(video)) { await pause(100); continue; }
        let seen, result;
        try {
            seen = await reader.read(await createImageBitmap(video), 'glance');
            if (!going()) return;
            if (seen.map < 0) { found.classList.remove('on'); status({ text: AIM, kind: 'info' }); await pause(120); continue; }
            outline(seen.corners, seen.size);
            status({ text: `Found ${words(seen.map)}. Hold still...`, kind: 'good' });
            result = await reader.closer();
            if (!going()) return;
        } catch {
            if (going()) status({ text: NO_READER, kind: 'bad' });
            return;
        }
        if (result.map < 0) continue;
        if (!result.rings.some(ring => ring.n > 1) && ringless++ < RINGLESS) continue;
        taking = true;
        freeze();
        await done(result);
        return;
    }
}

function freeze() {
    frozen.width = video.videoWidth;
    frozen.height = video.videoHeight;
    frozen.getContext('2d').drawImage(video, 0, 0);
    frozen.hidden = false;
}

async function done(result) {
    outline(result.corners, result.size);
    buzz([20, 60, 20]);
    const newest = Math.max(0, ...result.rings.map(ring => ring.n));
    status({ text: newest > 1 ? `Found ${words(result.map)}, Ring ${newest}.` : `Found ${words(result.map)}.`, kind: 'good' });
    await pause(SHOW_FOUND);
    if (!isOpen()) return;
    close();
    await to.take(result, { source: 'camera', name: '', look: 'photo' });
}

async function shoot() {
    if (!stream || taking) return;
    taking = true;
    shutter.disabled = true;
    buzz();
    freeze();
    found.classList.remove('on');
    dialog.classList.add('reading');
    try {
        await loaded;
        await session.reading('camera', '');                     // "Reading your photo..."
        const result = await reader.read(await createImageBitmap(frozen), 'photo');
        dialog.classList.remove('reading');
        if (!isOpen()) return;
        if (result.map >= 0) { await done(result); return; }
        buzz(60);
        await session.read({ source: 'camera', name: '', opened: true, map: -1 });     // "No map detected — ..."
    } catch {
        status({ text: NO_READER, kind: 'bad' });
    }
    dialog.classList.remove('reading');
    await pause(1600);
    if (!isOpen() || !stream) return;
    frozen.hidden = true;
    taking = false;
    shutter.disabled = false;
    watch();
}

async function zoom() {
    const [track] = stream?.getVideoTracks() ?? [], twice = lens.textContent === '2×';
    try {
        await track.applyConstraints({ advanced: [{ zoom: twice ? 2 : 1 }] });
        write(lens, twice ? '1×' : '2×');
        lens.setAttribute('aria-label', twice ? 'Zoom out' : 'Zoom in');
    } catch { lens.hidden = true; }
}

// The page was loaded again because the player let it use the camera: they are waiting for it
export function goOn() {
    const waiting = Date.now() - recall('camera', 0) < AFTER_RELOAD;
    remember('camera', 0);
    if (inFrame && waiting) open();
}

export function start(where) {
    to = where;
    $('#camera-close').addEventListener('click', close);
    dialog.addEventListener('close', close);
    shutter.addEventListener('click', shoot);
    lens.addEventListener('click', zoom);
    $('#library').addEventListener('click', () => to.library());
    $('#refused-pick').addEventListener('click', () => { close(); to.library(); });
    $('#native').addEventListener('click', () => { close(); to.native(); });
    // Out of sight the camera is off, and on again when the player comes back
    document.addEventListener('visibilitychange', () => {
        if (!isOpen() || dialog.classList.contains('off')) return;
        if (document.visibilityState === 'hidden') turnOff();
        else if (!taking) turnOn();
    });
}
