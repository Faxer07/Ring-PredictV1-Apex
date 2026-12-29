// Which page is on show: #home, #maps, #options, or #location-1-5 (the map's number and the location's). The browser's own
// back button and a gesture from the edge work, and each page is found again where it was scrolled to.
import { $, $$, change } from './dom.js';

const PAGES = ['home', 'maps', 'location', 'options'], DEPTH = { home: 0, maps: 1, options: 1, location: 2 };
const HOLD = 160;                                                // how long the old page stays while the next one gets ready
const root = document.documentElement;
const enter = {}, prepare = {}, scrolled = {}, leaving = [];
let now = root.dataset.page;                                     // js/first.js has read it off the address
let latest = { hash: null, arrived: Promise.resolve() };         // the address shown last, or on its way

export const page = () => now;
// What an address asks for: "#location-1-5" is [ 'location', [1, 5] ]
function asks(hash) {
    const [name, ...rest] = hash.slice(1).split('-');
    return [PAGES.includes(name) ? name : 'home', rest.map(Number)];
}
// `work(numbers)` fills the page, at the latest when it comes on show. `onPrepare` comes before it: what takes a moment, so that the page is there when it glides in.
export const onEnter = (name, work) => { enter[name] = work; };
export const onPrepare = (name, work) => { prepare[name] = work; };
export const onLeave = work => { leaving.push(work); };
// Resolves when the page is on show
export function go(hash) {
    if ((location.hash.slice(1) || 'home') !== hash) location.hash = hash;
    return show();
}

// Called by go() and once more by the browser's own event: the same address twice is one change
function show() {
    const { hash } = location;
    if (latest.hash !== hash) latest = { hash, arrived: turn(hash) };
    return latest.arrived;
}

async function turn(hash) {
    const [next, numbers] = asks(hash);
    if (prepare[next]) {
        await Promise.race([prepare[next](numbers), new Promise(done => setTimeout(done, HOLD))]);
        if (location.hash !== hash) return;                      // the player has gone somewhere else meanwhile
    }
    const before = now;
    if (next === before && next !== 'location') return;          // from one location to another, though
    scrolled[before] = scrollY;
    leaving.forEach(work => work());
    const kind = DEPTH[next] > DEPTH[before] ? 'deeper' : DEPTH[next] < DEPTH[before] ? 'back' : 'beside';
    await change(() => {
        now = next;
        root.dataset.page = next;
        mark();
        enter[next]?.(numbers);
        scrollTo({ top: next === 'location' ? 0 : scrolled[next] ?? 0, behavior: 'instant' });
        if (before !== next) $(`#${next} h1[tabindex]`)?.focus({ preventScroll: true });
    }, kind);
}

function mark() {
    const under = now === 'location' ? 'maps' : now;
    for (const link of $$('.places a')) {
        if (link.hash === `#${under}`) link.setAttribute('aria-current', 'page');
        else link.removeAttribute('aria-current');
    }
}

export function start() {
    // The page takes care of the scroll position itself: the browser would set it before the page has its height
    if ('scrollRestoration' in history) history.scrollRestoration = 'manual';
    addEventListener('hashchange', show);
    // A tap on the page that is open already goes to its top
    for (const link of $$('.places a, .brand')) link.addEventListener('click', event => {
        if (link.hash.slice(1) !== now) return;
        event.preventDefault();
        scrollTo({ top: 0, behavior: 'smooth' });
    });
    mark();
    const [next, numbers] = asks(location.hash);
    if (next !== now) { show(); return; }                        // a link was tapped before this script had come
    latest.hash = location.hash;
    prepare[now]?.(numbers);
    enter[now]?.(numbers);
}
