// Where pictures come from, apart from the live camera (camera.js): the phone's own camera, its library, a paste, a file
// dropped on the page, and the screen of a computer. Each goes to the reader, and what it finds to the engine.
import { $ } from './dom.js';
import * as camera from './camera.js';
import * as check from './check.js';
import { loaded } from './data-files.js';
import * as home from './home.js';
import { buzz, can } from './phone.js';
import * as reader from './reader.js';
import { go } from './route.js';
import { session } from './session.js';
import { say } from './status.js';

const NO_READER = 'The part that reads pictures did not load. Check your connection, then try again.';
const SCREEN_FOR = 90000, SCREEN_EVERY = 700;                    // how long and how often a captured screen is searched

const board = $('#board'), scan = $('#scan'), screen = $('#screen');
let turn = 0;                                                    // a newer picture takes the place of one that is still being read
let last = null;                                                 // { look, source, name } of the picture the reader holds

export const warmUp = () => { if (!navigator.connection?.saveData) setTimeout(reader.warmUp, 600); };

// The map, all of it, whatever the player was looking at before
async function toTheMap() {
    await go('home');
    await home.play(() => home.map.zoom(false));
}

// What the reader found goes to the engine, which puts it on the map and says so
export async function take(result, about) {
    last = about;
    const { source, name } = about, { opened, map = -1, strength, hidden, rings } = result;
    if (map >= 0) await toTheMap();
    await session.read({ source, name, opened, map, strength, hidden, rings });
    if (map >= 0) check.show({ flat: result.laidFlat, shown: result.shown });
    buzz(map >= 0 ? [20, 60, 20] : 60);
}

function scanning(address) {
    board.classList.toggle('reading', Boolean(address));
    scan.hidden = !address;
    if (address) scan.src = address;
    else scan.removeAttribute('src');
}

// A name the player can tell the file by, and no longer than the line has room for: phones write date, time and app into it
const short = name => (name.length > 28 ? `${name.slice(0, 14)}…${name.slice(-10)}` : name);

async function bring(file, source, look) {
    const mine = ++turn, name = source === 'file' ? short(file.name || '') : '', address = URL.createObjectURL(file);
    await toTheMap();
    scrollTo({ top: 0, behavior: 'smooth' });
    scanning(address);
    try {
        await loaded;
        await session.reading(source, name);
        const result = await reader.read(file, look);
        if (mine === turn) await take(result, { source, name, look });
    } catch {
        if (mine === turn) say(NO_READER, 'bad');
    } finally {
        if (mine === turn) scanning(null);
        URL.revokeObjectURL(address);
    }
}

// ---- The screen of a computer. The browser asks which window or screen to show, and the game may still have to come to the
// front and open its map: so it is looked at until a map shows. The player sees it too, small, on the edge of the map; a video
// that is nowhere in the page is one that some browsers do not play.

async function captureScreen() {
    let stream;
    try {
        stream = await navigator.mediaDevices.getDisplayMedia({ video: true, audio: false });
    } catch {
        return;                                                  // the player has closed the chooser
    }
    const mine = ++turn, [track] = stream.getVideoTracks(), until = performance.now() + SCREEN_FOR;
    const going = () => mine === turn && track.readyState === 'live';
    let told = false, found = null;
    try {
        await toTheMap();
        await loaded;
        await session.reading('screen', '');
        screen.srcObject = stream;
        screen.hidden = false;
        await screen.play();
        while (going() && performance.now() < until) {
            const result = await reader.read(await createImageBitmap(screen), 'screen');
            if (result.map >= 0) { found = result; break; }
            if (!told) say('Open the map in the game. It is read as soon as it shows.', 'busy');
            told = true;
            await new Promise(done => setTimeout(done, SCREEN_EVERY));
        }
        if (mine === turn) await take(found ?? { opened: true, map: -1 }, { source: 'screen', name: '', look: 'screen' });
    } catch {
        if (mine === turn) say(NO_READER, 'bad');
    } finally {
        track.stop();
        if (screen.srcObject === stream) {                       // and not that of a second capture
            screen.hidden = true;
            screen.srcObject = null;
        }
    }
}

export function start() {
    const native = () => $('#from-camera').click(), library = () => $('#from-library').click();
    check.start();
    camera.start({ take, native, library });
    session.addEventListener('status', ({ detail }) => (camera.isOpen() ? camera.status(detail) : check.status(detail)));

    // The player says it is another map: the reader still holds the picture
    session.addEventListener('readAs', async ({ detail: asked }) => {
        const { source, name, look } = last;
        let result = { map: -1 };
        try { result = await reader.again(look, asked); } catch { /* the reader is gone: no match with that map */ }
        const { map, strength, hidden, rings } = result;
        await session.read({ source, name, asked, opened: true, map, strength, hidden, rings });
        check.show({ flat: result.laidFlat, shown: result.shown });
    });

    const picked = (input, source, look) => input.addEventListener('change', () => {
        const [file] = input.files;
        input.value = '';                                        // so that the same file can be picked again
        if (file) { camera.close(); bring(file, source, look); }
    });
    picked($('#from-camera'), 'camera', 'photo');
    picked($('#from-library'), 'file', 'either');
    for (const id of ['#upload', '#pick']) $(id).addEventListener('click', library);
    for (const id of ['#shoot', '#take']) $(id).addEventListener('click', { camera: camera.open, screen: captureScreen, file: library }[can.from]);

    addEventListener('paste', event => {
        const file = [...event.clipboardData?.files ?? []].find(f => f.type.startsWith('image/'));
        if (file) { event.preventDefault(); bring(file, 'file', 'either'); }
    });
    addEventListener('dragover', event => event.preventDefault());
    addEventListener('drop', event => {
        event.preventDefault();
        const [file] = event.dataTransfer?.files ?? [];
        if (file) bring(file, 'file', 'either');
    });
}
