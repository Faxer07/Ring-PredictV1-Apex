// The page's side of the odds. Everything the player does goes to the C++ engine in its worker, and the view that comes back
// is handed to whoever listens. Nothing on this side works out a ring or a sentence.
//
//   'view'     the rings, the odds and the words have changed (session.view)
//   'status'   a line to show: { text, kind }, kind is busy, good, info, warn or bad
//   'readAs'   the picture that was read has to be compared with this one map
import { Asking } from './asking.js';

class Session extends EventTarget {
    #engine = new Asking(new URL('./odds-worker.js', import.meta.url));
    #dragging = null;
    #next = null;
    #begin;
    #begun = new Promise(done => { this.#begin = done; });
    #ready = false;
    info = null;                       // the maps, as they are in the data files
    view = null;

    // The data is in, and the rings of last time: the page draws itself, and what the player did meanwhile happens now
    begin() {
        this.#ready = true;
        this.#tell('view');
        this.#begin();
    }
    async #do(request) {
        await this.#begun;
        return this.#ask(request);
    }
    async #ask(request) {
        const said = JSON.parse(await this.#engine.ask(JSON.stringify(request)));
        if (said.error) throw Object.assign(new Error(said.error), { file: said.file });
        if (said.info) this.info = said.info;
        if (said.view) this.view = said.view;
        if (said.view && this.#ready) this.#tell('view');
        if (said.status) this.#tell('status', said.status);
        if (said.readAs !== undefined) this.#tell('readAs', said.readAs);
        return said;
    }
    #tell(name, detail) { this.dispatchEvent(new CustomEvent(name, { detail })); }

    get map() { return this.info?.maps[this.view?.map] ?? null; }
    get hasRings() { return Boolean(this.view?.rings.length); }

    // These come before begin()
    data(texts) { return this.#ask({ do: 'data', texts }); }
    restore(saved) { return this.#ask({ do: 'restore', saved }); }

    chooseMap(index) { return this.#do({ do: 'map', index }); }
    chooseRing(ring) { return this.#do({ do: 'stage', ring }); }
    tap(x, y) { return this.#do({ do: 'tap', x, y }); }
    undo() { return this.#do({ do: 'undo' }); }
    newGame() { return this.#do({ do: 'newGame' }); }

    // A finger moves faster than the odds are worked out: while one position is on its way, only the newest one waits.
    // Resolves when the odds have caught up with the finger.
    drag(ring, x, y, first) {
        this.#next = { do: 'drag', ring, x, y, first: first || Boolean(this.#next?.first) };
        this.#dragging ??= (async () => {
            try {
                while (this.#next) {
                    const request = this.#next;
                    this.#next = null;
                    await this.#do(request);
                }
            } finally {
                this.#dragging = null;
            }
        })();
        return this.#dragging;
    }

    // A picture: it is about to be read, this came of it, and what the player says to it
    reading(source, name) { return this.#do({ do: 'reading', source, name }); }
    read(reading) { return this.#do({ do: 'read', ...reading }); }
    renumber(ring) { return this.#do({ do: 'ring', ring }); }
    confirm() { return this.#do({ do: 'confirm' }); }
    discard() { return this.#do({ do: 'discard' }); }

    async location(map, poi) { return (await this.#do({ do: 'page', map, poi })).page; }
    async sortFiles(files, inUse) { return this.#do({ do: 'import', files, inUse }); }
    async save() { return (await this.#do({ do: 'save' })).saved; }
}

export const session = new Session();
