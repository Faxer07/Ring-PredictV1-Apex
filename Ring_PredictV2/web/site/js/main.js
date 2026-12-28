// Starts the page: the odds first, so that there is something to use, then the reader for pictures in the background
import * as camera from './camera.js';
import * as files from './data-files.js';
import * as home from './home.js';
import * as places from './location.js';
import * as maps from './maps.js';
import * as pictures from './pictures.js';
import * as route from './route.js';
import { session } from './session.js';
import * as settings from './settings.js';
import { say } from './status.js';
import { recall, remember } from './store.js';

const root = document.documentElement;

function tooOld() {
    root.dataset.mode = 'old';
}

// The rings are kept a moment after every change, and at once when the player goes to another app: a phone stops a page it
// does not show, and closes it after a while
let saving = 0;
async function save() {
    clearTimeout(saving);
    saving = 0;
    remember('rings', await session.save());
}
function keep() {
    clearTimeout(saving);
    saving = setTimeout(save, 250);
}
document.addEventListener('visibilitychange', () => { if (saving && document.visibilityState === 'hidden') save(); });

// An iPhone shows a pressed button (:active) only on a page that listens for touches
document.addEventListener('touchstart', () => {}, { passive: true });

async function start() {
    home.start();
    maps.start();
    places.start();
    settings.start();
    pictures.start();
    route.start();                                               // the pages can be opened before the data is there
    let trouble;
    try {
        trouble = await files.load();
    } catch (e) {
        say(navigator.onLine === false ? 'You are offline, and the page has not been loaded completely yet.' : `The page did not load completely. ${e.message}. Load it again.`, 'bad');
        return;
    }
    const kept = recall('rings');
    if (kept) await session.restore(kept);
    session.begin();
    session.addEventListener('view', keep);
    route.onLeave(() => say(''));                                // a line belongs to the page it was said on
    if (trouble) say(trouble, 'bad');
    camera.goOn();
    pictures.warmUp();

    // Without a network the page still opens. Not inside another page: claude.ai serves it in a frame, its own way.
    if ('serviceWorker' in navigator && top === self && !globalThis.claude) navigator.serviceWorker.register(new URL('../sw.js', import.meta.url)).catch(() => {});
}

if (root.dataset.mode === 'old') tooOld();
else start();
