// The page's side of the map reader. The worker is started before it is needed, and again when it could not load or when the
// data files bring other maps.
import { Asking } from './asking.js';
import { loaded, texts } from './data-files.js';

const HEAVY = 256e6;                                             // bytes: a hard picture can take 400 MB

let worker = null, ready = null, learned = '', heavy = false;

function sleep() {
    worker?.stop();
    worker = ready = null;
    heavy = false;
}

async function awake() {
    await loaded;
    if (worker && learned !== texts[0]) sleep();
    if (!worker) {
        const mine = worker = new Asking(new URL('./reader-worker.js', import.meta.url));
        learned = texts[0];
        ready = mine.ask({ what: 'start', maps: learned, folder: new URL('../match/', import.meta.url).href });
        ready.catch(() => { if (worker === mine) sleep(); });
    }
    return ready;
}

async function ask(question, transfer) {
    await awake();
    const result = await worker.ask(question, transfer);
    heavy ||= result.memory > HEAVY;
    return result;
}

export const warmUp = () => awake().then(() => true, () => false);

// picture: a file, or a frame as an ImageBitmap (which is handed over: it is gone here afterwards)
// look: 'photo' of a screen, a quick 'glance' at a camera frame, the 'screen' itself, or 'either'
export const read = (picture, look) => ask({ what: 'read', picture, look }, picture instanceof ImageBitmap ? [picture] : []);
export const closer = () => ask({ what: 'closer' });             // the frame of the last glance, in full
export const again = (look, onlyMap) => ask({ what: 'again', look, onlyMap });

// Memory a WebAssembly module has taken it never gives back, and a phone closes pages that hold too much. When the reading is
// done, a fresh worker takes over.
export function rest() {
    if (!heavy) return;
    sleep();
    warmUp();
}
