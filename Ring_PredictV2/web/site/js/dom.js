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
// sees is not drawn, which is why it does not wait for long. The first picture has come when readyState is 2 or more.
export async function live(video, stream) {
    await Promise.race([new Promise(done => requestAnimationFrame(() => setTimeout(done))), pause(200)]);
    video.srcObject = stream;
    video.play().catch(() => {});                                // no picture comes: whoever waits for one gives up in time
}

// ---- Motion

const less = matchMedia('(prefers-reduced-motion: reduce)');
export const calm = () => less.matches;

// Changes the page with a soft change-over where the browser has one
export function change(work, kind = '') {
    if (calm() || !document.startViewTransition || document.visibilityState !== 'visible') {
        work();
        return Promise.resolve();
    }
    document.documentElement.dataset.change = kind;
    const running = document.startViewTransition(work);
    running.ready.catch(() => {});                               // skipped: a second change came before the first was done
    return running.finished.catch(() => {}).finally(() => { if (document.documentElement.dataset.change === kind) delete document.documentElement.dataset.change; });
}

// A figure that runs to its new value: "43%" to "50%"
const running = new WeakMap();
export function count(element, text, at_once = false) {
    const to = Number.parseFloat(text), from = Number.parseFloat(element.textContent);
    cancelAnimationFrame(running.get(element));
    if (at_once || calm() || !Number.isFinite(to) || !Number.isFinite(from) || from === to || document.visibilityState !== 'visible') {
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
