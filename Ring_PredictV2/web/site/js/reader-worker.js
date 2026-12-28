// Runs the C++ that finds the map and the rings in a picture (web/engine/Reader.h).
import create from '../engine/reader.js';
import { answering } from './asking.js';

// As Reader::Look in Reader.h
const LOOKS = { screen: 0, photo: 1, glance: 2, either: 3 };
// Longer pictures are made smaller first. More pixels do not help: the pictures to compare with have 512.
const LONGEST = { screen: 2560, photo: 1920, glance: 1280, either: 2560 };

let engine;

function call(name, ...values) {
    const texts = [];
    const passed = values.map(v => {
        if (typeof v !== 'string') return v;
        texts.push(engine.stringToNewUTF8(v));
        return texts.at(-1);
    });
    const said = engine[name](...passed);
    texts.forEach(t => engine._free(t));
    return said;
}

function answer(name, ...values) {
    const said = JSON.parse(engine.UTF8ToString(call(name, ...values)));
    if (said?.error) throw new Error(said.error);
    return said;
}

// ---- Pictures

const sheets = [];
function sheet(number, width, height) {
    sheets[number] ??= new OffscreenCanvas(1, 1).getContext('2d', { willReadFrequently: number === 0 });
    const pen = sheets[number];
    pen.canvas.width = width;
    pen.canvas.height = height;
    return pen;
}

// Puts a picture into the engine's memory, no longer than `longest`. Halved step by step: the pattern of a screen's own
// pixels must not turn into a coarser one.
function hand(picture, longest) {
    let from = picture, w = picture.displayWidth ?? picture.width, h = picture.displayHeight ?? picture.height;
    const k = Math.min(1, longest / Math.max(w, h)), width = Math.max(1, Math.round(w * k)), height = Math.max(1, Math.round(h * k));
    for (let turn = 1; w >= width * 2; turn = 3 - turn) {
        const pen = sheet(turn, Math.round(w / 2), Math.round(h / 2));
        pen.drawImage(from, 0, 0, pen.canvas.width, pen.canvas.height);
        [from, w, h] = [pen.canvas, pen.canvas.width, pen.canvas.height];
    }
    const pen = sheet(0, width, height);
    pen.imageSmoothingQuality = 'high';
    pen.drawImage(from, 0, 0, width, height);
    const { data } = pen.getImageData(0, 0, width, height);
    const room = engine._rp_room(width, height);
    engine.HEAPU8.set(data, room);
    return { width, height };
}

let kept = null;                                                 // the last frame of the camera, for a closer look at it

async function opened(blob) {
    // as it was meant to be seen: turned the way the phone was held, and without a change of its colors where that can be had
    try {
        return await createImageBitmap(blob, { imageOrientation: 'from-image', colorSpaceConversion: 'none' });
    } catch {
        return await createImageBitmap(blob);
    }
}

// ---- Questions

const answers = {
    async start({ maps, folder }) {
        engine ??= await create();
        const files = answer('_rp_maps', maps);
        await Promise.all(files.map(async file => {
            const response = await fetch(new URL(file, folder));
            if (!response.ok) return;                            // a map of the user's own, without a picture to know it by
            const picture = await opened(await response.blob());
            hand(picture, 512);
            picture.close();
            call('_rp_keep', file);
        }));
        answer('_rp_learn');
        return { result: true };
    },

    // `picture`: a file (Blob) or a frame (ImageBitmap, VideoFrame). Answers with what was read, and with the map as it lies
    // in the picture, laid flat.
    async read({ picture, look, onlyMap = -1 }) {
        let frame = picture;
        if (picture instanceof Blob) {
            try {
                frame = await opened(picture);
            } catch {
                return { result: { opened: false } };
            }
        }
        const size = hand(frame, LONGEST[look]);
        kept?.close();
        kept = null;
        if (look === 'glance') kept = frame;
        else frame.close();
        return withFlat({ opened: true, size, ...answer('_rp_read', LOOKS[look], onlyMap) }, look !== 'glance');
    },

    // The frame of the last glance once more, in full
    async closer() {
        const size = hand(kept, LONGEST.photo);
        kept.close();
        kept = null;
        return withFlat({ opened: true, size, ...answer('_rp_read', LOOKS.photo, -1) }, true);
    },

    // The same picture again, compared with one map alone
    async again({ look, onlyMap }) {
        return withFlat({ opened: true, ...answer('_rp_read', LOOKS[look], onlyMap) }, true);
    },
};

async function withFlat(result, wanted) {
    result.memory = engine.HEAPU8.length;
    if (!wanted || result.map < 0 || !result.flat?.[0]) return { result };
    const [width, height] = result.flat, at = engine._rp_flat();
    const pixels = new ImageData(new Uint8ClampedArray(engine.HEAPU8.slice(at, at + width * height * 4)), width, height);
    result.laidFlat = await createImageBitmap(pixels);
    return { result, transfer: [result.laidFlat] };
}

answering(({ what, ...rest }) => answers[what](rest));
