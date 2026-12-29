// Lets the page open without a network. Built with a list of the page's files and a digest of each (web/tools/build.mjs), so a
// new version fetches only what has changed. The large map pictures are kept once they have been looked at.
const FILES = {};
const CACHE = 'ring-predictor', PICTURES = 'ring-predictor-pictures';
const here = new URL('./', self.location), tagged = name => new URL(`${name}?${FILES[name]}`, here).href;

const digest = async response => [...new Uint8Array(await crypto.subtle.digest('SHA-256', await response.arrayBuffer()), 0, 8)].map(byte => byte.toString(16).padStart(2, '0')).join('');

self.addEventListener('install', event => event.waitUntil((async () => {
    const cache = await caches.open(CACHE);
    const missing = [];
    for (const name of Object.keys(FILES)) if (!await cache.match(tagged(name))) missing.push(name);
    await Promise.all(missing.map(async name => {
        const response = await fetch(new URL(name, here), { cache: 'no-cache' });
        if (!response.ok) throw new Error(`${response.status} for ${name}`);
        // Right after an update a server may still hand out the older file. Then nothing changes yet, and the next visit asks again.
        if (await digest(response.clone()) !== FILES[name]) throw new Error(`${name} is of another version`);
        await cache.put(tagged(name), response);
    }));
})()));

// Runs once no page uses the version before it any more: only then may its files go
self.addEventListener('activate', event => event.waitUntil((async () => {
    const cache = await caches.open(CACHE), wanted = new Set(Object.keys(FILES).map(tagged));
    await Promise.all((await cache.keys()).filter(request => !wanted.has(request.url)).map(request => cache.delete(request)));
})()));

self.addEventListener('fetch', event => {
    const { request } = event, url = new URL(request.url);
    if (request.method !== 'GET' || !url.href.startsWith(here.href)) return;
    const name = url.pathname.slice(here.pathname.length) || 'index.html';
    if (FILES[name]) event.respondWith(caches.open(CACHE).then(cache => cache.match(tagged(name))).then(kept => kept ?? fetch(request)));
    else if (name.startsWith('maps/map-')) event.respondWith((async () => {
        const cache = await caches.open(PICTURES), kept = await cache.match(url.href);
        if (kept) return kept;
        const response = await fetch(request);
        if (response.ok) await cache.put(url.href, response.clone());
        return response;
    })());
});
