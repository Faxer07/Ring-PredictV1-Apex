// Small helpers for the page's elements

export const $ = (selector, root = document) => root.querySelector(selector);
export const $$ = (selector, root = document) => [...root.querySelectorAll(selector)];

// make('button', { class: 'soft', onclick: … }, 'TEXT', child): text is always text, never markup
export function make(name, about = {}, ...inside) {
    const element = document.createElement(name);
    for (const [key, value] of Object.entries(about)) {
        if (value === undefined || value === null || value === false) continue;
        if (key.startsWith('on')) element.addEventListener(key.slice(2), value);
        else if (key in element && typeof value !== 'string') element[key] = value;
        else element.setAttribute(key, value === true ? '' : value);
    }
    element.append(...inside.filter(child => child !== null && child !== undefined));
    return element;
}

export function icon(name, about = {}) {
    const svg = document.createElementNS('http://www.w3.org/2000/svg', 'svg');
    svg.setAttribute('class', `icon ${about.class ?? ''}`.trim());
    svg.setAttribute('aria-hidden', 'true');
    const use = document.createElementNS('http://www.w3.org/2000/svg', 'use');
    use.setAttribute('href', `#i-${name}`);
    svg.append(use);
    return svg;
}

// Text in place of what was there, an outline (.wait) included. Words with a hyphen stay in one piece: E-DISTRICT, NORTH-EAST.
export function write(element, text) {
    if (element.textContent === text && !element.querySelector('.wait')) return;
    element.replaceChildren(...text.split(/(\S*\w-\w\S*)/).map((part, i) => (i % 2 ? make('span', { class: 'whole' }, part) : part)));
}

// ---- Live pictures

export const pause = ms => new Promise(done => setTimeout(done, ms));

// Shows a camera or a captured screen in a video that is on the page, not hidden. Safari's engine hands pictures only to a
// video that was already on show when it got the stream, so that waits for the next time the window is drawn; a window nobody
// sees is not drawn, which is why it does not wait for long.
export async function live(video, stream) {
    await Promise.race([new Promise(done => requestAnimationFrame(() => setTimeout(done))), pause(200)]);
    video.srcObject = stream;
    video.play().catch(() => {});                                // no picture comes: whoever waits for one gives up in time
}

// Has the first picture come? Safari's engine can say it is ready before it knows how large the picture is.
export const shows = video => video.readyState > 1 && video.videoWidth > 0;

// ---- Motion

const html = document.documentElement, less = matchMedia('(prefers-reduced-motion: reduce)');
export const calm = () => less.matches;

// Changes what is on show, and resolves when that is done. What is new glides in (css/app.css, "Changes glide") and can be
// used from the first moment. With `carry` something moves to another place as well: the browser takes it there if it can,
// as a picture that no tap reaches on the way. `gliding` resolves when everything has come to rest.
export let gliding = Promise.resolve();
export async function change(work, kind, carry = false) {
    if (calm() || document.visibilityState !== 'visible') { work(); return; }
    const before = new Set(document.getAnimations());
    html.dataset.change = kind;
    const carried = carry && document.startViewTransition ? document.startViewTransition(work) : null;
    if (carried) {
        carried.ready.catch(() => {});                           // left out, because the next change came before this one was done
        carried.finished.catch(() => {});
        await carried.updateCallbackDone;
    } else work();
    const moving = document.getAnimations().filter(a => !before.has(a) && a.effect.getComputedTiming().iterations !== Infinity);
    const mine = gliding = Promise.allSettled([carried?.finished, ...moving.map(a => a.finished)]).then(() => { if (mine === gliding) delete html.dataset.change; });
}

// A figure that runs to its new value: "43%" to "50%". What takes the place of an outline stands at once.
const running = new WeakMap();
export function count(element, text) {
    const to = Number.parseFloat(text), from = element.classList.contains('wait') ? Number.NaN : Number.parseFloat(element.textContent);
    element.classList.remove('wait');
    cancelAnimationFrame(running.get(element));
    if (calm() || !Number.isFinite(to) || !Number.isFinite(from) || from === to || document.visibilityState !== 'visible') {
        write(element, text);
        return;
    }
    const sign = text.replace(/^[\d.]+/, ''), start = performance.now(), long = 380;
    const step = now => {
        const part = Math.min(1, (now - start) / long), eased = 1 - (1 - part) ** 3;
        write(element, part < 1 ? `${Math.round(from + (to - from) * eased)}${sign}` : text);
        if (part < 1) running.set(element, requestAnimationFrame(step));
    };
    running.set(element, requestAnimationFrame(step));
}
