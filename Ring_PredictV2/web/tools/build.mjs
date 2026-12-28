// Puts the web version together in web/dist, ready for any web server that serves plain files: the page from site/, and
// what it shares with the Windows program, the data files and the pictures of the maps.
//
//   node web/tools/build.mjs [folder]
import { createHash } from 'node:crypto';
import { cpSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, writeFileSync } from 'node:fs';
import { dirname, join, relative, sep } from 'node:path';
import { fileURLToPath } from 'node:url';

const web = join(dirname(fileURLToPath(import.meta.url)), '..');
const shared = join(web, '..');

function filesIn(folder) {
    return readdirSync(folder, { withFileTypes: true }).flatMap(entry => entry.isDirectory() ? filesIn(join(folder, entry.name)) : [join(folder, entry.name)]);
}

export function build(to = join(web, 'dist')) {
    rmSync(to, { recursive: true, force: true });
    cpSync(join(web, 'site'), to, { recursive: true });
    mkdirSync(join(to, 'data'), { recursive: true });
    for (const name of ['maps.json', 'zoneStats.json', 'recordedGames.json']) cpSync(join(shared, 'data', name), join(to, 'data', name));
    mkdirSync(join(to, 'match'), { recursive: true });
    for (const name of readdirSync(join(shared, 'resources', 'images'))) {
        if (name.startsWith('map-')) cpSync(join(shared, 'resources', 'images', name), join(to, 'maps', name));
        if (name.startsWith('match-')) cpSync(join(shared, 'resources', 'images', name), join(to, 'match', name));
    }
    rmSync(join(to, 'engine', 'built-from.json'), { force: true });

    // The scripts import each other. On a slow connection the browser would find them one after the other, so the page names them
    // all at its start, and listens to the first tap.
    const scripts = new Set(), follow = name => {
        if (scripts.has(name)) return;
        scripts.add(name);
        for (const [, next] of readFileSync(join(to, 'js', name), 'utf8').matchAll(/^import\s[^;]*?from '\.\/([\w-]+\.js)';/gm)) follow(next);
    };
    follow('main.js');
    const start = '<script type="module" src="js/main.js"></script>', page = readFileSync(join(to, 'index.html'), 'utf8');
    if (!page.includes(start)) throw new Error('site/index.html does not start js/main.js');
    writeFileSync(join(to, 'index.html'), page.replace(start, [...scripts].slice(1).map(name => `<link rel="modulepreload" href="js/${name}">\n`).join('') + start));

    // The service worker keeps the page for use without a network. It is told every file with a digest of what is in it, so a
    // later version fetches only what has changed. The large map pictures are kept once they have been looked at.
    const files = {};
    for (const path of filesIn(to).sort()) {
        const name = relative(to, path).split(sep).join('/');
        if (name === 'sw.js' || name.endsWith('.txt') || name.startsWith('maps/map-')) continue;
        files[name] = createHash('sha256').update(readFileSync(path)).digest('hex').slice(0, 16);
    }
    const worker = readFileSync(join(to, 'sw.js'), 'utf8');
    if (!worker.includes('const FILES = {};')) throw new Error('site/sw.js has no place for the list of files');
    writeFileSync(join(to, 'sw.js'), worker.replace('const FILES = {};', `const FILES = ${JSON.stringify(files, null, 1)};`));
    return to;
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
    const to = build(process.argv[2]);
    const all = filesIn(to);
    console.log(`${to}: ${all.length} files, ${(all.reduce((sum, path) => sum + statSync(path).size, 0) / 1e6).toFixed(1)} MB`);
}
