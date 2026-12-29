# The web page for the phone

How the page is put together and tested. What it does and how to open it is in
[the README of Ring_PredictV2](../README.md#on-a-phone); why it is built this way is in
[docs/WEB_VERSION_BRIEF.md](../docs/WEB_VERSION_BRIEF.md).

## Run it

Node.js 22 or newer is enough.

```sh
cd Ring_PredictV2/web
node tools/serve.mjs          # builds dist/ and serves it on port 8080
node tools/build.mjs          # only builds dist/
```

`dist/` is `site/` plus the data files (`../data`) and the map pictures (`../resources/images`) that the Windows program
uses too. There is no bundler: the files in `site/` are the ones the browser loads.

## Files

| Folder | What is in it |
| --- | --- |
| `site/` | The page: `index.html`, `css/app.css`, `js/`, the fonts, `sw.js`, which keeps the page for use without a connection, and `licenses.txt` for the open-source parts of the modules |
| `site/engine/` | The two built WebAssembly modules, and `built-from.json`, the digest of the sources they were built from |
| `engine/` | The C++ that only the page needs, and the build of the two modules |
| `tests/` | Tests of the modules and of the placing of names on the map, run by Node.js |
| `tests/browser/` | Tests of the built page in a real browser |
| `tools/` | Build, local server, build of the WebAssembly modules |

Each file in `site/js` starts with a comment that says what it is for. The way of a photo through them:

```
camera.js, pictures.js   a picture comes in: live camera, camera app, library, paste, drop, captured screen
reader.js                hands it to the reader's worker (reader-worker.js, engine/Reader.cpp)
session.js               hands what was found to the odds' worker (odds-worker.js, engine/Odds.cpp)
home.js, map-view.js     draw the view that comes back
check.js                 asks whether the reading is right
```

`engine/Odds.h` lists every request the page can make and what is answered. The rings, the odds and the sentences come from
there; the JavaScript works out none of them.

## Tests

```sh
npm test                      # the modules against V1's numbers, and the names on the map
npm ci                        # Playwright, needed for the tests in a browser
npx playwright install        # and its browsers
npm run test:browser          # in Chromium
RP_BROWSER=webkit npm run test:browser
RP_BROWSER=firefox npm run test:browser
```

`RP_PICTURES=<folder>` leaves a picture of the page there for each test that fails. A few tests are skipped in WebKit and
Firefox. They need something that only Chromium lets a test do, such as pinching with two fingers or sharing a tab.

With `RP_ADDRESS=<address>`, `camera.test.mjs` and `files.test.mjs` try a page that is online already. The workflow that
publishes the page does so after each update.

The tests count what they can in place of looking: contrast of every text, size of everything that can be tapped, and
whether anything sticks out, on every page at five sizes. They press every control to see that it shows it, and tap while
the pages change.

## The WebAssembly modules

They are in the repository, so a change to the page alone needs no C++ compiler. After a change to a C++ file they use,
build them again with Emscripten 4.0.9 on the path:

```sh
tools/build-engine.sh /tmp/ring-predictor-engine
```

The first run downloads and builds the three parts of OpenCV the reader needs. `npm test` fails when the modules are older
than the sources. If a part comes in another version, or a new one is added, change `site/licenses.txt` as well.

## Browsers

Safari 16.4 (iOS 16.4), Chrome 111, Firefox 114. `site/js/first.js` tries what the page needs before anything is drawn and
shows a page that says so in an older browser.
