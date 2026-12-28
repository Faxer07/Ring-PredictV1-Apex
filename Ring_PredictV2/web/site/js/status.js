// One line about what has just happened, on the upper edge of the map. Good news goes away by itself; a problem stays until
// the next thing the player does, or until it is closed. A tap anywhere on the line closes it.
import { $, icon, make } from './dom.js';
import { signed } from './parts.js';

const SHOWN = { good: 4000, info: 5000 };
const place = $('#status');
let timer = 0;

export function say(text, kind = 'info') {
    clearTimeout(timer);
    const old = place.firstElementChild;
    if (!text) {
        if (old) { old.classList.add('going'); timer = setTimeout(() => old.remove(), 300); }
        return;
    }
    const line = make('div', { class: kind }, ...signed(kind, text));
    if (kind !== 'busy') line.addEventListener('click', () => say(''));
    if (!SHOWN[kind] && kind !== 'busy') line.append(make('button', { type: 'button', 'aria-label': 'Close' }, icon('close')));
    if (old) line.style.animation = 'none';                      // one line turns into the next, it does not jump up again
    place.replaceChildren(line);
    if (SHOWN[kind]) timer = setTimeout(() => say(''), SHOWN[kind]);
}

// The player has gone on: a problem that was still on show is old news
export function settle() {
    if (place.querySelector('.warn, .bad')) say('');
}
