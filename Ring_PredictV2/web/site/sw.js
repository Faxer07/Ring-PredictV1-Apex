// Lets the page open without a network. Built with a list of the page's files and a digest of each (web/tools/build.mjs), so a
// new version fetches only what has changed. The large map pictures are kept once they have been looked at.
const FILES = {};
const here = new URL('./', self.location), tagged = name => new URL(`${name}?${FILES[name]}`, here).href;
const large = name => name.startsWith('maps/map-'), kept = () => caches.open('ring-predictor');

// Right after an update a server may still hand out the file of the version before. That one is not kept.
async function keep(cache, name, response) {
    const sum = new Uint8Array(await crypto.subtle.digest('SHA-256', await response.clone().arrayBuffer()), 0, 8);
    if (!response.ok || [...sum].map(byte => byte.toString(16).padStart(2, '0')).join('') !== FILES[name]) throw new Error(`${name} is not of this version`);
    await cache.put(tagged(name), response);
}

// A file that is not of this version ends the installation. The version before stays in use, and the next visit tries again.
self.addEventListener('install', event => event.waitUntil((async () => {
    const cache = await kept(), missing = [];
    for (const name of Object.keys(FILES)) if (!large(name) && !await cache.match(tagged(name))) missing.push(name);
    await Promise.all(missing.map(async name => keep(cache, name, await fetch(new URL(name, here), { cache: 'no-cache' }))));
})()));

// Runs once no page uses the version before it any more: only then may its files go
self.addEventListener('activate', event => event.waitUntil((async () => {
    const cache = await kept(), wanted = new Set(Object.keys(FILES).map(tagged));
    await Promise.all((await cache.keys()).filter(request => !wanted.has(request.url)).map(request => cache.delete(request)));
})()));

self.addEventListener('fetch', event => {
    const { request } = event, url = new URL(request.url);
    if (request.method !== 'GET' || !url.href.startsWith(here.href)) return;
    const name = url.pathname.slice(here.pathname.length) || 'index.html';
    if (FILES[name]) event.respondWith((async () => {
        const cache = await kept(), copy = await cache.match(tagged(name));
        if (copy) return copy;
        const response = await fetch(request);
        if (large(name)) await keep(cache, name, response.clone()).catch(() => {});
        return response;
    })());
});
