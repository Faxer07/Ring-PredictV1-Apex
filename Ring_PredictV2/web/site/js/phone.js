// What a phone can do and a window on a PC cannot: vibrate, stay awake, talk, and hand text to other apps. Each is tried
// where the browser has it. What this browser cannot do is not offered (`can`).
import { switches } from './switches.js';

const touch = matchMedia('(pointer: coarse)').matches;
// Inside another page (claude.ai shows this one in a frame) the frame's rules decide
const allowed = name => !document.featurePolicy || document.featurePolicy.allowsFeature(name);

export const can = {
    buzz: touch && 'vibrate' in navigator,
    awake: 'wakeLock' in navigator && allowed('screen-wake-lock'),
    talk: 'speechSynthesis' in window,
    share: 'share' in navigator && allowed('web-share'),
    camera: Boolean(navigator.mediaDevices?.getUserMedia),
    // Phones have no such thing. Computers have, and there the game may run on this very screen.
    captureScreen: Boolean(navigator.mediaDevices?.getDisplayMedia) && allowed('display-capture'),
    touch,
};

export function buzz(pattern = 12) {
    if (can.buzz && switches.get('buzz')) navigator.vibrate(pattern);
}

// ---- Awake. The browser drops the lock whenever the page is out of sight, so it is asked for again on return.

let lock = null;
let wanted = false;

export async function stayAwake(on) {
    wanted = on;
    if (!can.awake) return;
    if (!on || !switches.get('awake')) {
        await lock?.release();
        lock = null;
    } else if (!lock && document.visibilityState === 'visible') {
        try {
            lock = await navigator.wakeLock.request('screen');
            lock.addEventListener('release', () => { lock = null; });
        } catch { /* a low battery, for one, refuses it */ }
    }
}
document.addEventListener('visibilitychange', () => { if (wanted) stayAwake(true); });
switches.onChange(name => { if (name === 'awake') stayAwake(wanted); });

// ---- Reading out. A phone speaks only after a touch on the page, so the switch itself says something first.

export function talk(text) {
    if (!can.talk || !text) return;
    speechSynthesis.cancel();
    const words = new SpeechSynthesisUtterance(text);
    words.lang = 'en-US';
    words.rate = 1.05;
    speechSynthesis.speak(words);
}

// ---- Sharing. Answers 'shared', 'copied', or 'no' when neither worked or the player changed their mind.

export async function share(text) {
    if (can.share) {
        try {
            await navigator.share({ text });
            return 'shared';
        } catch (e) {
            if (e.name === 'AbortError') return 'no';
        }
    }
    try {
        await navigator.clipboard.writeText(text);
        return 'copied';
    } catch {
        return 'no';
    }
}
