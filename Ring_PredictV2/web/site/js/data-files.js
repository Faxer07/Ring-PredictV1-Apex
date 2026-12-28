// The three data files: the built-in ones, or the player's own, which are kept in this browser. They are the same files the
// Windows program uses.
import { dropFile, keepFile, keptFile } from './store.js';
import { session } from './session.js';

export const NAMES = ['maps.json', 'zoneStats.json', 'recordedGames.json'];
export let texts = ['', '', ''];

let settle;
// Settles when the data is in use, or did not arrive. A picture can be on its way before that.
export const loaded = new Promise((resolve, reject) => { settle = { resolve, reject }; });
loaded.catch(() => {});

const builtIn = name => fetch(new URL(`../data/${name}`, import.meta.url)).then(response => {
    if (!response.ok) throw new Error(`${name} did not arrive`);
    return response.text();
});

async function use(next) {
    await session.data(next);
    texts = next;
}

// Answers with a sentence when the player's own files could not be used
export async function load() {
    try {
        const trouble = await start();
        settle.resolve();
        return trouble;
    } catch (e) {
        settle.reject(e);
        throw e;
    }
}

async function start() {
    const own = await Promise.all(NAMES.map(keptFile));
    if (own.some(Boolean)) {
        try {
            await use(await Promise.all(NAMES.map((name, i) => own[i] ?? builtIn(name))));
            return '';
        } catch (e) {
            await use(await Promise.all(NAMES.map(builtIn)));
            return `Your data files could not be used. ${e.message}. The built-in data is in use.`;
        }
    }
    await use(await Promise.all(NAMES.map(builtIn)));
    return '';
}

// Takes one, two or three picked files, in any order. Answers with the names of what was replaced.
export async function take(files) {
    const picked = await Promise.all(files.map(async file => ({ name: file.name, text: await file.text() })));
    const { texts: next, isNew } = await session.sortFiles(picked, texts);
    await use(next);
    await Promise.all(NAMES.map((name, i) => isNew[i] && keepFile(name, next[i])));
    return picked.map(file => file.name);
}

export async function reset() {
    await use(await Promise.all(NAMES.map(builtIn)));
    await Promise.all(NAMES.map(dropFile));
}

// Hands a file to the player. Inside claude.ai a page may not start a download; there the site has its own way.
export const canSave = async () => !globalThis.claude?.use || Boolean(await globalThis.claude.use('downloads').catch(() => null));
export async function save(name) {
    const text = texts[NAMES.indexOf(name)];
    if (globalThis.claude?.use) {
        const downloads = await globalThis.claude.use('downloads');
        await downloads.save({ filename: name, data: text });
        return;
    }
    const address = URL.createObjectURL(new Blob([text], { type: 'application/json' })), link = document.createElement('a');
    link.href = address;
    link.download = name;
    link.click();
    setTimeout(() => URL.revokeObjectURL(address), 60000);
}
