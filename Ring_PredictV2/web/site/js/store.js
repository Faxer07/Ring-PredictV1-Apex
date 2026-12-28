// What the page remembers in this browser: the rings and the switches (localStorage), and data files of the player's own
// (IndexedDB, as they can be large). A browser that keeps nothing, as in a private window, is no reason to stop.
const PREFIX = 'ring-predictor.';

export function recall(name, otherwise = null) {
    try {
        const text = localStorage.getItem(PREFIX + name);
        return text === null ? otherwise : JSON.parse(text);
    } catch {
        return otherwise;
    }
}

export function remember(name, value) {
    try {
        localStorage.setItem(PREFIX + name, JSON.stringify(value));
    } catch { /* it is forgotten when the page closes */ }
}

function files(mode, work) {
    return new Promise((resolve, reject) => {
        const opening = indexedDB.open('ring-predictor', 1);
        opening.onupgradeneeded = () => opening.result.createObjectStore('files');
        opening.onerror = () => reject(opening.error);
        opening.onsuccess = () => {
            const db = opening.result, change = db.transaction('files', mode), asked = work(change.objectStore('files'));
            change.oncomplete = () => { db.close(); resolve(asked.result); };
            change.onerror = change.onabort = () => { db.close(); reject(change.error); };
        };
    });
}

export const keepFile = (name, value) => files('readwrite', store => store.put(value, name));
export const dropFile = name => files('readwrite', store => store.delete(name));
export const keptFile = name => files('readonly', store => store.get(name)).catch(() => undefined);
