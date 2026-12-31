#!/bin/bash
# Puts the web page together with the two engines written in Blood:
#
#   web/build.sh <folder>            <folder>/web/dist is the page, for any web server that serves plain files
#
# The page around the engines (HTML, styles, camera, buttons) is the one of Ring_PredictV2/web. Its two C++ engines are
# taken out, and what is in web/page here is laid over it.
set -euo pipefail
here=$(cd "$(dirname "$0")/.." && pwd)
v2="$here/../Ring_PredictV2"
mkdir -p "$1"
to=$(cd "$1" && pwd)
mkdir -p "$to/web" "$to/resources" "$to/tests" "$here/target"
for folder in web/site web/tools web/tests data resources/images tests/fixtures; do
    rm -rf "${to:?}/$folder"
    cp -r "$v2/$folder" "$to/$folder"
done
cp "$v2/web/package.json" "$to/web/"
rm -rf "$to/web/site/engine"
cp -r "$here/web/page/." "$to/web/site/"
cp "$here/web/tests/engine.test.mjs" "$to/web/tests/"
mkdir -p "$to/web/site/engine"

# The page names its scripts at its start, and its licenses name what is in the engines
python3 - "$to/web" <<'PY'
import sys
def change(file, old, new):
    text = open(file, encoding='utf-8').read()
    assert text.count(old) == 1, f'{file} has changed: {old}'
    open(file, 'w', encoding='utf-8').write(text.replace(old, new))
web = sys.argv[1]
change(web + '/tools/build.mjs', "    follow('main.js');\n", "    follow('main.js');\n    follow('blood.js');\n")
change(web + '/tests/browser/pages.test.mjs', "['OpenCV', 'Rob Hess', 'SoftFloat', 'zlib', 'Niels Lohmann', 'Emscripten', 'musl', 'OFL.txt']", "['Anomaly', 'Unicode', 'FDLIBM', 'Victor Zverovich', 'Dragonbox', 'musl', 'OFL.txt']")
PY
cd "$here"
for module in odds reader; do
    blood build "rp.${module}_module.open" --emit cdylib --target wasm32-unknown-unknown --opt 3 -o "$to/web/site/engine/$module.wasm"
    chmod 644 "$to/web/site/engine/$module.wasm"
done
node "$to/web/tools/build.mjs"
