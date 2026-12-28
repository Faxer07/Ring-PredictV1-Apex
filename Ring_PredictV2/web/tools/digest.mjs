// A digest of everything the two WebAssembly modules are made of. build-engine.sh keeps it in site/engine/built-from.json,
// and a test compares it with the sources: a change in the C++ that nobody built for the browser is noticed.
//
//   node web/tools/digest.mjs            prints the digest of the sources as they are
//   node web/tools/digest.mjs --write    writes it to site/engine/built-from.json
import { createHash } from 'node:crypto';
import { readFileSync, readdirSync, writeFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';

const web = join(dirname(fileURLToPath(import.meta.url)), '..');
const src = join(web, '..', 'src');
export const builtFrom = join(web, 'site', 'engine', 'built-from.json');

// The sources that CMakeLists.txt names, with every header they include from this repository
export function sources() {
    const cmake = readFileSync(join(web, 'engine', 'CMakeLists.txt'), 'utf8');
    const found = new Map();
    const add = (folder, name) => {
        const path = [join(web, 'engine', name), join(folder, name), join(src, name)].find(p => { try { return readFileSync(p); } catch { return false; } });
        if (!path || found.has(name)) return;
        const text = readFileSync(path, 'utf8').replaceAll('\r\n', '\n');
        found.set(name, text);
        for (const [, header] of text.matchAll(/^#include "([^"]+)"/gm)) add(dirname(path), header);
    };
    for (const [, name] of cmake.matchAll(/\$\{SRC\}\/(\w+\.cpp)/g)) add(src, name);
    for (const name of readdirSync(join(web, 'engine')).filter(n => n.endsWith('.cpp'))) add(join(web, 'engine'), name);
    for (const name of ['CMakeLists.txt', 'opencv.sh']) found.set(name, readFileSync(join(web, 'engine', name), 'utf8').replaceAll('\r\n', '\n'));
    return found;
}

export function digest() {
    const hash = createHash('sha256');
    for (const [name, text] of [...sources()].sort(([a], [b]) => (a < b ? -1 : 1))) hash.update(`${name}\0${text}\0`);
    return hash.digest('hex');
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
    if (process.argv.includes('--write')) writeFileSync(builtFrom, JSON.stringify({ sources: digest() }) + '\n');
    console.log(digest());
}
