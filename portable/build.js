// npm run exe   makes dist/Ring_predict-portable.exe: the whole app in one file, which opens on its own after a download
const { execFileSync } = require('node:child_process'), fs = require('node:fs'), os = require('node:os'), path = require('node:path');

const root = path.dirname(__dirname), out = path.join(root, 'dist', 'Ring_predict-portable.exe'), windows = process.env.SystemRoot;
const run = (exe, ...args) => execFileSync(path.join(windows, exe), args, { stdio: 'inherit' });

(async () => {
  const temp = fs.mkdtempSync(path.join(os.tmpdir(), 'ring-predict-')), zip = path.join(temp, 'app.zip');
  try {
    const { packager } = await import('@electron/packager');
    const [app] = await packager({
      dir: root, out: temp, name: 'Ring_predict', platform: 'win32', arch: 'x64',
      ignore: [/^\/(dist|portable|launch|launch\.json)($|\/)/, /^\/\./, /\.(exe|zip)$/],
      download: { checksums: require('electron/checksums.json') },      // the list that came with Electron, instead of downloading it again
    });
    run('System32/tar.exe', '-a', '-c', '-f', zip, '-C', app, '.');
    fs.mkdirSync(path.dirname(out), { recursive: true });
    run('Microsoft.NET/Framework64/v4.0.30319/csc.exe', '/nologo', '/target:winexe', '/platform:x64', '/optimize', '/out:' + out, `/resource:${zip},app`, '/r:System.IO.Compression.dll', '/r:System.IO.Compression.FileSystem.dll', path.join(__dirname, 'launcher.cs'));
    console.log(`${out} (${Math.round(fs.statSync(out).size / 1e6)} MB)`);
  } finally { fs.rmSync(temp, { recursive: true, force: true, maxRetries: 5, retryDelay: 200 }); }
})().catch(e => { console.error(e); process.exitCode = 1; });
