// The switches on the Settings page. Each is on or off, and is remembered in this browser.
import { recall, remember } from './store.js';

const STARTS = {
    byItself: true,                    // the camera takes the picture when it has found the map
    awake: true,                       // the screen stays on while rings are in play
    buzz: true,                        // short vibration when a ring is placed or a map is found
    aloud: false,                      // the likeliest spot is read out
};

const state = { ...STARTS, ...recall('switches', {}) };
const listeners = new Set();

export const switches = {
    get: name => state[name],
    set(name, on) {
        state[name] = on;
        remember('switches', state);
        for (const heard of listeners) heard(name, on);
    },
    onChange: heard => listeners.add(heard),
};
