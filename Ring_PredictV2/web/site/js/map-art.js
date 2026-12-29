// The maps' pictures. The small one (1024 pixels) is enough for the whole map on a phone; the large one (2048) is fetched
// for a close look. Kept decoded: the small ones, and the two large ones used last. The Maps page has its own, 240 pixels.
const loading = new Map();
const large = [];

const base = new URL('../maps/', import.meta.url);
const NAMES = { small: 'small-', thumb: 'thumb-', large: 'map-' };
export const pictureOf = (map, size) => map.image ? new URL(map.image.replace(/^map-/, NAMES[size]), base).href : '';

async function decoded(address) {
    const response = await fetch(address);
    if (!response.ok) throw new Error(`${response.status} for ${address}`);
    return createImageBitmap(await response.blob());
}

// Answers with an ImageBitmap, or with null when there is no such picture
export function art(map, size) {
    const address = pictureOf(map, size);
    if (!address) return Promise.resolve(null);
    if (!loading.has(address)) loading.set(address, decoded(address).catch(() => { loading.delete(address); return null; }));
    if (size === 'large') {
        if (large.includes(address)) large.splice(large.indexOf(address), 1);
        large.push(address);
        while (large.length > 2) loading.delete(large.shift());
    }
    return loading.get(address);
}
