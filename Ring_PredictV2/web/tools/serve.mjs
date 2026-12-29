// Builds the web version and serves it on this computer, for trying it out and for the tests.
//
//   node web/tools/serve.mjs [port]
//
// A phone in the same network opens the second address. Browsers hand the live camera only to secure pages (https), so there
// TAKE PHOTO opens the phone's own camera instead.
import { createServer } from 'node:http';
import { readFile } from 'node:fs/promises';
import { networkInterfaces } from 'node:os';
import { extname, join, normalize, resolve, sep } from 'node:path';
import { fileURLToPath } from 'node:url';
import { build } from './build.mjs';

const TYPES = {
    '.html': 'text/html; charset=utf-8', '.css': 'text/css; charset=utf-8', '.js': 'text/javascript; charset=utf-8', '.json': 'application/json',
    '.wasm': 'application/wasm', '.webp': 'image/webp', '.png': 'image/png', '.svg': 'image/svg+xml', '.woff2': 'font/woff2', '.txt': 'text/plain; charset=utf-8',
};

export function serve(where, port = 0, host = '127.0.0.1') {
    const folder = resolve(where);
    const server = createServer(async (request, response) => {
        try {
            const path = normalize(decodeURIComponent(new URL(request.url, 'http://x').pathname));
            const file = join(folder, path.endsWith(sep) ? join(path, 'index.html') : path);
            if (!file.startsWith(folder + sep)) throw new Error('outside');
            const body = await readFile(file);
            response.writeHead(200, { 'Content-Type': TYPES[extname(file)] ?? 'application/octet-stream', 'Content-Length': body.length, 'Cache-Control': 'no-cache' });
            response.end(request.method === 'HEAD' ? undefined : body);
        } catch {
            response.writeHead(404, { 'Content-Type': 'text/plain' });
            response.end('Not found');
        }
    });
    return new Promise(done => server.listen(port, host, () => done({ server, port: server.address().port, address: `http://${host}:${server.address().port}/` })));
}

if (process.argv[1] === fileURLToPath(import.meta.url)) {
    const { port } = await serve(build(), Number(process.argv[2] ?? 8080), '0.0.0.0');
    console.log(`On this computer:            http://localhost:${port}/`);
    for (const { address, family, internal } of Object.values(networkInterfaces()).flat()) if (family === 'IPv4' && !internal) console.log(`On a phone in this network:  http://${address}:${port}/`);
}
