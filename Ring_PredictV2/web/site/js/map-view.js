// The map on a canvas: the picture, your rings in white, the odds in red. Drawn as the Windows program draws it
// (src/MapRenderer.cpp), with the hand of a phone in mind:
//
//   far     the whole map, or the ring before this one. A tap places the ring; a finger on the ring moves it; anywhere else
//           the finger scrolls the page.
//   near    close to the ring. It stays in the middle and the map slides under it, so no finger covers the place that counts.
//   free    where two fingers have put it. One finger outside the ring moves the map.
import { art } from './map-art.js';
import { placeNames } from './map-labels.js';
import { calm } from './dom.js';

const GLIDE = 380, TAP_PAUSE = 450, KEY_RUN = 900, MOVED = 8;
const CLOSE = { 2: 2.26, 3: 2.7, 4: 3 };                         // width of the close view, in radii of the ring it shows
const NUDGE = { 2: 10, 3: 5, 4: 2 };                             // meters per arrow key
const MOST = .30, HALF = .52;                                    // how strong the red is where 8 in 10 games end, and half of them
const FONT = '"Barlow Semi Condensed", "Arial Narrow", sans-serif';
const NAMES_GO = 120, NAMES_COME = 180, SOFT = 220;

const clamp = (v, low, high) => Math.min(high, Math.max(low, v));
const black = a => `rgba(0,0,0,${a})`, white = a => `rgba(255,255,255,${a})`, red = a => `rgba(255,0,0,${a})`;

// The outline of an area, each corner rounded into a curve between the middles of its sides
function smooth(outlines) {
    const path = new Path2D();
    for (const flat of outlines) {
        const n = flat.length / 2;
        if (n < 3) continue;
        const at = i => [flat[i % n * 2], flat[i % n * 2 + 1]];
        const mid = i => { const [a, b] = at(i), [c, d] = at(i + 1); return [(a + c) / 2, (b + d) / 2]; };
        path.moveTo(...mid(0));
        for (let i = 1; i <= n; i++) path.quadraticCurveTo(...at(i), ...mid(i));
        path.closePath();
    }
    return path;
}

export class MapView {
    #canvas; #c; #on;
    #w = 0; #h = 0; #dpr = 1;
    #map = null; #view = null; #tuning = null;                   // the map's facts, the engine's view, sizes per ring
    #most = null; #half = null; #oddsSince = 0;
    #at = { x: 0, y: 0, span: 1 };                               // what the panel shows: its middle, and meters across its shorter side
    #glide = null;
    #mode = 'far'; #closeSpan = null; #wasExample = true;
    #held = null;                                                // a ring in the hand, ahead of the engine's answer
    #pictures = {}; #photo = null; #ghost = null;
    #names = null; #namesBefore = null; #sprites = new Map(); #widths = new Map();
    #fingers = new Map(); #grab = null; #pinch = null; #wheeling = 0; #lastTap = -Infinity; #lastKey = 0; #nudged = null;
    #frame = 0; #covering = [];
    #asleep = false;

    // on: { place(x, y), drag(ring, x, y, first), undo(), mode(name), loading(yes), wake() }
    constructor(canvas, { on = {}, interactive = true, covering = [] } = {}) {
        this.#canvas = canvas;
        this.#c = canvas.getContext('2d');
        this.#on = on;
        this.#covering = covering;
        new ResizeObserver(() => this.#resize()).observe(canvas);
        // the names make room for a button on the map that comes, goes or says something longer
        const buttons = new ResizeObserver(() => this.#letter());
        for (const element of covering) buttons.observe(element);
        document.addEventListener('visibilitychange', () => { if (document.visibilityState === 'visible') this.#wake(); });
        // the names are drawn with the page's own type, which may come after the map
        Promise.all([`600 14px ${FONT}`, `700 24px ${FONT}`].map(f => document.fonts?.load(f))).then(() => { this.#sprites.clear(); this.#widths.clear(); this.#letter(); this.#wake(); }).catch(() => {});
        if (interactive) this.#listen();
    }

    // ---- What to show

    show(map, view, tuning) {
        const other = map?.name !== this.#map?.name, first = !this.#map, before = this.#view;
        this.#map = map;
        this.#view = view;
        this.#tuning = tuning;
        if (!map) { this.#wake(); return; }
        if (other) {
            if (!first) this.#fadeOver();
            this.#mode = 'far';
            this.#held = this.#closeSpan = this.#nudged = this.#photo = null;
            this.#fetchPictures();
        }
        // back to the example ring (a new game, or the last ring undone): there is no ring of yours left to be close to
        const example = view.focus.example;
        if (example && !this.#wasExample && this.#mode === 'near') this.#mode = 'far';
        this.#wasExample = example;
        if (this.#mode === 'near' && !this.#adjustable()) this.#mode = 'far';

        const { odds } = view, had = before?.odds.has && !other && Math.hypot(before.focus.x - view.focus.x, before.focus.y - view.focus.y) < map.radii[view.focus.n - 1] / 2;
        this.#most = odds.has ? smooth(odds.most) : null;
        this.#half = odds.has ? smooth(odds.half) : null;
        if (odds.has && !had) this.#oddsSince = performance.now();

        if (other) { this.#glide = null; this.#at = this.#home(); this.#letter(); }
        else if (!this.#grab?.moved && !this.#pinch) this.#settle();
        this.#canvas.setAttribute('aria-label', view.described);
        this.#tellMode();
        this.#wake();
    }

    get mode() { return this.#mode; }
    // Asleep, the map is a picture to scroll past: all it knows is a tap (or Enter), which it passes on to `wake`
    get asleep() { return this.#asleep; }
    set asleep(yes) { this.#asleep = yes; this.#tellMode(); }
    get canZoom() { return Boolean(this.#map && this.#adjustable()); }

    // Close to the ring, or back to the whole map
    zoom(near) {
        this.#closeSpan = null;
        this.#mode = near && this.canZoom ? 'near' : 'far';
        this.#settle();
        this.#tellMode();
    }

    // The map as it lay in the picture that was read, in place of the drawn one. shown: [x, y, width, height], 0 to 1.
    showPhoto(picture, shown) {
        if ((picture ?? null) === (this.#photo?.picture ?? null)) return;
        this.#fadeOver();
        this.#photo = picture ? { picture, shown } : null;
        this.#wake();
    }

    // ---- Views

    #adjustable() { return this.#held ?? this.#view?.adjustable ?? null; }
    #focus() { return this.#held ? { ...this.#held, example: false } : this.#view.focus; }
    #whole() { const { x, y, span } = this.#map.view; return { x, y, span: Math.max(1, span) }; }
    #home() {
        if (!this.#map) return { x: 0, y: 0, span: 1 };
        const ring = this.#mode === 'near' ? this.#adjustable() : this.#view.parent;
        if (!ring) return this.#whole();
        const span = this.#mode === 'near' && this.#closeSpan ? this.#closeSpan : this.#map.radii[ring.n - 1] * CLOSE[ring.n];
        return { x: ring.x, y: ring.y, span: Math.max(1, span) };
    }

    #settle() { if (this.#mode !== 'free') this.#glideTo(this.#home()); }

    #glideTo(to) {
        const same = (a, b) => Math.hypot(a.x - b.x, a.y - b.y) < .01 && Math.abs(a.span - b.span) < .01;
        if (this.#glide ? same(this.#glide.to, to) : same(this.#at, to)) { if (!this.#glide) this.#letter(); return; }
        if (calm() || document.visibilityState !== 'visible') { this.#glide = null; this.#at = to; this.#letter(); return; }
        this.#glide = { from: { ...this.#at }, to, start: performance.now() };
        this.#hideNames();
        this.#wake();
    }

    #moveAlong(now) {
        const { from, to, start } = this.#glide, part = clamp((now - start) / GLIDE, 0, 1), e = 1 - (1 - part) ** 3;
        if (part >= 1) { this.#glide = null; this.#at = to; this.#letter(); return; }
        const ratio = to.span / from.span, span = from.span * ratio ** e;
        // the middle moves in step with the width, so the ring being zoomed on never swings out of the panel
        const way = Math.abs(ratio - 1) < .02 ? e : (from.span - span) / (from.span - to.span);
        this.#at = { x: from.x + (to.x - from.x) * way, y: from.y + (to.y - from.y) * way, span };
    }

    #scale(at = this.#at) { return Math.min(this.#w, this.#h) / at.span; }
    #toPanel(p) { const k = this.#scale(); return { x: (p.x - this.#at.x) * k + this.#w / 2, y: (p.y - this.#at.y) * k + this.#h / 2 }; }
    #toMap(p, at = this.#at) { const k = this.#scale(at); return { x: at.x + (p.x - this.#w / 2) / k, y: at.y + (p.y - this.#h / 2) / k }; }

    #tellMode() {
        this.#canvas.style.touchAction = this.#mode === 'far' || this.#asleep ? 'pan-y' : 'none';
        this.#on.mode?.(this.#mode);
    }

    #resize() {
        const { clientWidth: w, clientHeight: h } = this.#canvas, dpr = Math.min(3, devicePixelRatio || 1);
        if (!w || !h || (w === this.#w && h === this.#h && dpr === this.#dpr)) return;
        if (dpr !== this.#dpr) this.#sprites.clear();
        [this.#w, this.#h, this.#dpr] = [w, h, dpr];
        this.#canvas.width = Math.round(w * dpr);
        this.#canvas.height = Math.round(h * dpr);
        this.#ghost = null;
        if (this.#map) this.#letter();
        this.#draw(performance.now());                           // now: a resized canvas is empty until it is drawn
    }

    // ---- Pictures

    #fetchPictures() {
        const map = this.#map;
        this.#pictures = {};
        this.#on.loading?.(true);
        art(map, 'small').then(picture => {
            if (map.name !== this.#map?.name) return;
            this.#pictures.small = { picture, since: performance.now() };
            this.#on.loading?.(false);
            this.#wake();
        });
    }
    #fetchLarge() {
        if (this.#pictures.asked) return;
        this.#pictures.asked = true;
        const map = this.#map;
        art(map, 'large').then(picture => {
            if (!picture || map.name !== this.#map?.name) return;
            this.#pictures.large = { picture, since: performance.now() };
            this.#wake();
        });
    }

    // What is on the canvas now stays for a moment and fades over what comes next
    #fadeOver() {
        if (calm() || !this.#w || document.visibilityState !== 'visible') return;
        const copy = document.createElement('canvas');
        copy.width = this.#canvas.width;
        copy.height = this.#canvas.height;
        copy.getContext('2d').drawImage(this.#canvas, 0, 0);
        this.#ghost = { copy, since: performance.now() };
    }

    // ---- Hands

    #listen() {
        const canvas = this.#canvas;
        canvas.addEventListener('pointerdown', e => this.#down(e));
        canvas.addEventListener('pointermove', e => this.#move(e));
        canvas.addEventListener('pointerup', e => this.#up(e, true));
        canvas.addEventListener('pointercancel', e => this.#up(e, false));
        // On the whole map a finger scrolls the page, unless it is put on the ring
        canvas.addEventListener('touchstart', e => {
            if (!e.cancelable || this.#asleep) return;
            if (this.#mode !== 'far' || e.touches.length > 1 || this.#onRing(this.#place(e.touches[0]))) e.preventDefault();
        }, { passive: false });
        canvas.addEventListener('contextmenu', e => e.preventDefault());
        canvas.addEventListener('keydown', e => this.#key(e));
        canvas.addEventListener('wheel', e => this.#wheel(e), { passive: false });
    }

    #place(e) { const box = this.#canvas.getBoundingClientRect(); return { x: e.clientX - box.left, y: e.clientY - box.top }; }
    #onRing(at) {
        const ring = this.#map && this.#adjustable();
        if (!ring) return false;
        const p = this.#toMap(at);
        return Math.hypot(p.x - ring.x, p.y - ring.y) < this.#map.radii[ring.n - 1];
    }

    #down(e) {
        if (!this.#map || (e.pointerType === 'mouse' && e.button !== 0)) return;
        if (this.#asleep) { this.#grab = { press: this.#place(e), sleeping: true }; return; }
        try { this.#canvas.setPointerCapture(e.pointerId); } catch { /* it has left already */ }
        const at = this.#place(e);
        this.#fingers.set(e.pointerId, at);
        if (this.#fingers.size === 2) { this.#beginPinch(); return; }
        if (this.#fingers.size > 2) return;
        if (this.#glide) { this.#at = this.#glide.to; this.#glide = null; this.#letter(); this.#wake(); }       // a touch cuts a glide short: show where it ends
        const ring = this.#adjustable(), onRing = this.#onRing(at);
        this.#grab = {
            drags: Boolean(ring) && (this.#mode === 'near' || onRing), pans: this.#mode === 'free' && !onRing, moved: false,
            press: at, from: ring && { x: ring.x, y: ring.y }, ring: ring?.n ?? this.#view.stage, at: { ...this.#at },
        };
    }

    #move(e) {
        if (!this.#fingers.has(e.pointerId)) return;
        const at = this.#place(e);
        this.#fingers.set(e.pointerId, at);
        if (this.#pinch) { this.#pinchOn(); return; }
        const g = this.#grab;
        if (!g) return;
        let first = false;
        if (!g.moved) {
            if (Math.hypot(at.x - g.press.x, at.y - g.press.y) < MOVED) return;                                 // still a tap
            g.moved = first = true;
            g.press = at;                                        // from here on, so that nothing jumps
            if (g.drags) this.#canvas.classList.add('dragging');
        }
        const k = 1 / this.#scale(g.at), dx = (at.x - g.press.x) * k, dy = (at.y - g.press.y) * k;
        if (g.drags) {
            // close up, the ring stays put and the map slides under it, so the ring moves the other way on the map
            const sign = this.#mode === 'near' ? -1 : 1, { size } = this.#map;
            this.#held = { n: g.ring, x: clamp(g.from.x + dx * sign, 0, size), y: clamp(g.from.y + dy * sign, 0, size) };
            if (this.#mode === 'near') this.#at = this.#home();
            this.#on.drag?.(g.ring, this.#held.x, this.#held.y, first);
            this.#wake();
        } else if (g.pans) {
            this.#at = this.#kept({ ...g.at, x: g.at.x - dx, y: g.at.y - dy });
            this.#wake();
        }
    }

    async #up(e, meant) {
        if (this.#grab?.sleeping) {
            const { press } = this.#grab, at = this.#place(e);
            this.#grab = null;
            if (meant && Math.hypot(at.x - press.x, at.y - press.y) < MOVED) this.#on.wake?.();
            return;
        }
        if (!this.#fingers.delete(e.pointerId)) return;
        if (this.#pinch) { if (this.#fingers.size < 2) this.#endPinch(); return; }
        const g = this.#grab;
        this.#grab = null;
        this.#canvas.classList.remove('dragging');
        if (!g) return;
        if (g.moved) {
            if (!g.drags) { this.#letter(); return; }
            await this.#on.drag?.(g.ring, this.#held.x, this.#held.y, false);                                  // until the odds are those of this very place
            if (!this.#grab?.moved) { this.#held = null; this.#settle(); this.#letter(); this.#wake(); }
            return;
        }
        const now = performance.now();
        if (!meant || now - this.#lastTap < TAP_PAUSE) return;   // a second tap this soon is the same tap
        this.#lastTap = now;
        await this.#put(this.#toMap(this.#place(e)));
    }

    // Puts the ring down and goes close to it, ready to be adjusted
    async #put({ x, y }) {
        const { size } = this.#map;
        this.#mode = 'near';
        this.#closeSpan = null;
        this.#held = { n: this.#view.stage, x: clamp(x, 0, size), y: clamp(y, 0, size) };
        const mine = this.#held;
        this.#glideTo(this.#home());
        this.#tellMode();
        await this.#on.place?.(mine.x, mine.y);
        if (this.#held === mine) this.#held = null;
        this.#wake();
    }

    #beginPinch() {
        const [a, b] = [...this.#fingers.values()];
        if (this.#grab?.moved && this.#grab.drags) this.#held = null;
        this.#grab = null;
        this.#canvas.classList.remove('dragging');
        this.#glide = null;
        this.#hideNames();
        const middle = { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2 };
        this.#pinch = { apart: Math.max(20, Math.hypot(a.x - b.x, a.y - b.y)), on: this.#toMap(middle), span: this.#at.span, near: this.#mode === 'near' };
    }
    #pinchOn() {
        const [a, b] = [...this.#fingers.values()], p = this.#pinch;
        const span = clamp(p.span * p.apart / Math.max(20, Math.hypot(a.x - b.x, a.y - b.y)), this.#map.radii[3] * 2.2, this.#whole().span);
        this.#zoomTo(span, { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2 }, p.on, p.near);
    }
    // near: the ring keeps the middle. Else what was under the fingers stays under them.
    #zoomTo(span, middle, on, near) {
        if (near) {
            this.#closeSpan = span;
            this.#at = this.#home();
        } else {
            if (this.#mode !== 'free') { this.#mode = 'free'; this.#tellMode(); }
            const k = Math.min(this.#w, this.#h) / span;
            this.#at = this.#kept({ x: on.x - (middle.x - this.#w / 2) / k, y: on.y - (middle.y - this.#h / 2) / k, span });
        }
        this.#wake();
    }
    #endPinch() {
        const wide = this.#at.span >= this.#whole().span * .92;
        this.#pinch = null;
        this.#wheeling = 0;
        if (wide && (this.#mode === 'near' || !this.#view.parent)) { this.zoom(false); return; }
        this.#letter();
        this.#wake();
    }
    // Never so far to the side that the map is lost
    #kept(at) { const { size } = this.#map; return { ...at, x: clamp(at.x, 0, size), y: clamp(at.y, 0, size) }; }

    // A trackpad's pinch, or the wheel with Ctrl. The wheel alone scrolls the page.
    #wheel(e) {
        if (!e.ctrlKey || !this.#map || this.#asleep) return;
        e.preventDefault();
        this.#glide = null;
        this.#hideNames();
        const at = this.#place(e), span = clamp(this.#at.span * Math.exp(e.deltaY / 200), this.#map.radii[3] * 2.2, this.#whole().span);
        this.#zoomTo(span, at, this.#toMap(at), this.#mode === 'near');
        clearTimeout(this.#wheeling);
        this.#wheeling = setTimeout(() => this.#endPinch(), 200);
    }

    #key(e) {
        if (!this.#map) return;
        if (this.#asleep) {
            if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); this.#on.wake?.(); }
            return;
        }
        const ring = this.#adjustable(), dx = { ArrowLeft: -1, ArrowRight: 1 }[e.key] ?? 0, dy = { ArrowUp: -1, ArrowDown: 1 }[e.key] ?? 0;
        if ((dx || dy) && ring) {
            const now = performance.now(), by = NUDGE[ring.n] * (e.shiftKey ? 5 : 1), { size } = this.#map;
            const run = now - this.#lastKey <= KEY_RUN && this.#nudged?.n === ring.n && this.#nudged.x === ring.x && this.#nudged.y === ring.y;
            this.#lastKey = now;
            this.#nudged = { n: ring.n, x: clamp(ring.x + dx * by, 0, size), y: clamp(ring.y + dy * by, 0, size) };
            this.#held = this.#nudged;
            if (this.#mode === 'near') this.#glideTo(this.#home());
            const mine = this.#held;
            Promise.resolve(this.#on.drag?.(ring.n, mine.x, mine.y, !run)).then(() => { if (this.#held === mine) { this.#held = null; this.#settle(); this.#wake(); } });
            this.#wake();
        } else if (e.key === 'Enter' || e.key === ' ') {
            if (e.repeat) return;
            if (ring) this.zoom(this.#mode === 'far');
            else this.#put(this.#home());                        // no ring yet: start it in the middle of what is on show
        } else if (e.key === 'z' && (e.ctrlKey || e.metaKey)) this.#on.undo?.();
        else return;
        e.preventDefault();
    }

    // ---- Names

    #width(text, px) {
        const key = `${px} ${text}`;
        if (!this.#widths.has(key)) { this.#c.font = `600 ${px}px ${FONT}`; this.#widths.set(key, this.#c.measureText(text).width); }
        return this.#widths.get(key);
    }

    // Places the names for the view as it stands. They are kept in meters: under a drag they move with the map.
    #letter() {
        if (!this.#map || !this.#w || this.#glide || this.#pinch || this.#wheeling) return;       // once it has come to rest
        const { size, zoomed, big } = this.#sizes(), k = this.#scale(), f = this.#focus(), ring = { ...this.#toPanel(f), r: this.#map.radii[f.n - 1] * k };
        const taken = [], box = this.#canvas.getBoundingClientRect();
        for (const element of this.#covering) {
            const b = element.getBoundingClientRect();
            if (b.width) taken.push({ left: b.left - box.left - 4, top: b.top - box.top - 4, right: b.right - box.left + 4, bottom: b.bottom - box.top + 4 });
        }
        taken.push(this.#scaleBar().box);
        taken.push({ left: ring.x - 7, top: ring.y - 7, right: ring.x + 7, bottom: ring.y + 7 });
        const pull = this.#toPanel(this.#map.pull), seen = pull.x > 0 && pull.x < this.#w && pull.y > 0 && pull.y < this.#h;
        if (seen) taken.push({ left: pull.x - 13, top: pull.y - 13, right: pull.x + 13, bottom: pull.y + 13 });
        if (this.#oddsFit()) this.#view.odds.spots.forEach((s, i) => {
            const at = this.#toPanel(s), r = this.#badge(i, big, zoomed), low = zoomed ? 26 * big : 0;
            taken.push({ left: at.x - r - 5, top: at.y - r - 3 - low, right: at.x + r + 5, bottom: at.y + r + 3 + low });
        });
        const list = placeNames({
            pois: this.#map.pois, to: p => this.#toPanel(p), scale: k, w: this.#w, h: this.#h, ring, taken, size, zoomed,
            advance: text => this.#width(text, size), pull: seen ? pull : null, beyond: this.#mode === 'far' ? 0 : Math.max(this.#w, this.#h),
        }).map(n => ({ ...n, ...this.#toMap(n), px: size }));
        const now = performance.now();
        const key = n => `${n.lines.join(' ')} ${n.x.toFixed(1)} ${n.y.toFixed(1)} ${n.px} ${n.outside}`;
        const before = this.#names?.list ?? [], had = new Set(before.map(key)), have = new Set(list.map(key));
        // a name that stays where it is does not blink
        this.#namesBefore = this.#names && !this.#names.going ? { list: before.filter(n => !have.has(key(n))), since: now } : null;
        this.#names = { list, still: this.#names?.going ? new Set() : new Set(list.filter(n => had.has(key(n)))), since: now };
        this.#wake();
    }
    #hideNames() {
        if (this.#names && !this.#names.going) this.#names = { ...this.#names, going: true, since: performance.now() };
        this.#namesBefore = null;
    }

    #sizes() {
        const side = Math.min(this.#w, this.#h), big = side > 520 ? 1.2 : 1, zoomed = this.#at.span < this.#map.radii[this.#focus().n - 1] * 4;
        return { big, zoomed, size: Math.round((zoomed ? 14 : 12) * (side > 520 ? 1.12 : 1)) };
    }
    #badge(i, big, zoomed) { return (i ? 9 : 12) * big * (zoomed ? 1.15 : 1); }

    // The odds on the screen belong to the ring the engine was asked about. A ring that has just been put elsewhere has none yet.
    #oddsFit() {
        if (!this.#view?.odds.has) return false;
        const held = this.#held, f = this.#view.focus;
        return !held || (held.n === f.n && Math.hypot(held.x - f.x, held.y - f.y) < this.#map.radii[f.n - 1] / 2);
    }

    #scaleBar() {
        const { span } = this.#at, unit = span > 1500 ? 250 : span > 500 ? 100 : span > 250 ? 50 : 25, length = unit * this.#scale(), label = `${unit} M`;
        const wide = length + 24 + this.#width(label, 13);
        return { unit, length, label, wide, box: { left: 0, top: 0, right: wide + 20, bottom: 42 } };
    }

    // ---- Drawing

    #wake() { this.#frame ||= requestAnimationFrame(now => { this.#frame = 0; this.#draw(now); }); }

    // Lettering with a dark edge, painted once and then used as a picture: outlined text is slow to draw in every frame
    #sprite(text, px, color, edge) {
        const key = `${px}|${edge}|${color}|${text}`;
        let made = this.#sprites.get(key);
        if (!made) {
            if (this.#sprites.size > 500) this.#sprites.clear();
            const weight = px >= 24 ? 700 : 600, pad = edge + 1, canvas = document.createElement('canvas'), c = canvas.getContext('2d'), font = `${weight} ${px}px ${FONT}`;
            c.font = font;
            const wide = c.measureText(text).width;
            canvas.width = Math.ceil((wide + 2 * pad) * this.#dpr);
            canvas.height = Math.ceil((px * 1.35 + 2 * pad) * this.#dpr);
            c.scale(this.#dpr, this.#dpr);
            c.font = font;
            c.lineJoin = 'round';
            if (edge) { c.strokeStyle = black(.88); c.lineWidth = edge; c.strokeText(text, pad, pad + px); }
            c.fillStyle = color;
            c.fillText(text, pad, pad + px);
            made = { canvas, wide, pad, w: canvas.width / this.#dpr, h: canvas.height / this.#dpr };
            this.#sprites.set(key, made);
        }
        return made;
    }
    // (x, y): the baseline's middle or left end
    #type(text, x, y, { px, color = '#fff', edge = 3.5, centered = true }) {
        const s = this.#sprite(text, px, color, edge);
        this.#c.drawImage(s.canvas, x - s.pad - (centered ? s.wide / 2 : 0), y - s.pad - px, s.w, s.h);
    }

    #draw(now) {
        const c = this.#c, w = this.#w, h = this.#h;
        if (!w) return;
        let more = false;                                        // something is still on its way: another frame
        const soft = (since, long) => { const part = calm() ? 1 : clamp((now - since) / long, 0, 1); more ||= part < 1; return part; };
        c.setTransform(this.#dpr, 0, 0, this.#dpr, 0, 0);
        c.globalAlpha = 1;
        const m = this.#map;
        if (!m) { c.clearRect(0, 0, w, h); return; }
        if (this.#glide) { this.#moveAlong(now); more = true; }

        const k = this.#scale(), X = x => (x - this.#at.x) * k + w / 2, Y = y => (y - this.#at.y) * k + h / 2;
        const circle = (x, y, r) => { c.beginPath(); c.arc(x, y, r, 0, 2 * Math.PI); };
        const f = this.#focus(), { odds } = this.#view, rx = X(f.x), ry = Y(f.y), rr = m.radii[f.n - 1] * k;
        const line = (color, width, dash = []) => { c.strokeStyle = color; c.lineWidth = width; c.setLineDash(dash); c.stroke(); };

        this.#ground(c, X, Y, k, soft);

        // the odds, kept to where the ring can still close
        const fit = this.#oddsFit(), strength = fit ? soft(this.#oddsSince, SOFT) : 0;
        if (fit) {
            const o = this.#view.focus;
            c.save();
            c.globalAlpha = strength;
            circle(X(o.x), Y(o.y), (odds.limit + this.#tuning.slack[o.n] * .8) * k);
            c.clip();
            c.translate(X(0), Y(0));
            c.scale(k, k);
            c.fillStyle = red(MOST);
            c.fill(this.#most);
            c.fillStyle = red(HALF);
            c.fill(this.#half);
            c.strokeStyle = red(.85);
            c.lineWidth = 1 / k;
            c.stroke(this.#most);
            c.strokeStyle = '#c80000';
            c.lineWidth = 1.6 / k;
            c.stroke(this.#half);
            c.restore();
        }

        // everything outside the ring steps back
        c.beginPath();
        c.rect(0, 0, w, h);
        c.arc(rx, ry, rr, 0, 2 * Math.PI, true);
        c.fillStyle = black(.32);
        c.fill();

        // your other rings, thin; a ring still to come is dashed
        for (const p of this.#view.rings) if (p.n !== f.n) {
            const dash = p.n > f.n ? [6, 5] : [];
            circle(X(p.x), Y(p.y), m.radii[p.n - 1] * k);
            line(black(.6), 3.5, dash);
            line(white(.75), 1.5, dash);
        }
        // the ring the odds come from; the example ring is dashed
        circle(rx, ry, rr);
        line(black(.92), 6.5);
        line('#fff', 3, f.example ? [10, 7] : []);

        // the pull center, with a dotted line to the ring
        const px = X(m.pull.x), py = Y(m.pull.y), gone = Math.hypot(rx - px, ry - py), seen = px > 0 && px < w && py > 0 && py < h;
        if (seen && gone > 24) {
            const a = (rx - px) / gone, b = (ry - py) / gone;
            c.beginPath();
            c.moveTo(px + a * 13, py + b * 13);
            c.lineTo(rx - a * 9, ry - b * 9);
            line(white(.69), 2, [1, 6]);
        }
        if (seen) for (const [color, width] of [['#000', 6], ['#fff', 2.2]]) {
            c.beginPath();
            c.moveTo(px - 9, py); c.lineTo(px + 9, py); c.moveTo(px, py - 9); c.lineTo(px, py + 9);
            line(color, width);
        }
        // the middle of the ring
        circle(rx, ry, 4.5);
        c.fillStyle = '#fff';
        c.fill();
        line('#000', 2);

        // the three spots: a dashed circle each, and a numbered badge
        const { big, zoomed } = this.#sizes();
        if (fit) {
            c.globalAlpha = strength;
            c.save();
            circle(rx, ry, rr);
            c.clip();
            for (const s of odds.spots) {
                circle(X(s.x), Y(s.y), this.#tuning.spots[f.n] * k);
                line(black(.56), 3.4, [5, 4]);
                line('#f00', 1.5, [5, 4]);
            }
            c.restore();
            odds.spots.map((s, i) => [s, i]).reverse().forEach(([s, i]) => {
                const x = X(s.x), y = Y(s.y), r = this.#badge(i, big, zoomed);
                if (zoomed) {                                    // close up there is room for the figure too
                    const above = Math.hypot(x - rx, y + (r + 12 * big) - ry) < (i ? 24 : 30) * big;
                    this.#type(s.percent, x, above ? y - (r + 6) : y + (r + (i ? 18 : 23) * big), { px: Math.round((i ? 18 : 25) * big), edge: 5 });
                }
                const across = Math.round(2 * r), left = Math.round(x - r), top = Math.round(y - r);
                c.beginPath();
                c.roundRect(left - 1.5, top - 1.5, across + 3, across + 3, across * .32);
                c.fillStyle = '#000';
                c.fill();
                c.beginPath();
                c.roundRect(left, top, across, across, across * .28);
                c.fillStyle = '#eb0000';
                c.fill();
                const size = Math.round(r * 1.25);
                this.#type(String(i + 1), left + across / 2, top + across / 2 + size * .35, { px: size, edge: 0 });
            });
            c.globalAlpha = 1;
        }

        this.#drawNames(c, X, Y, soft);
        this.#drawScale(c);

        if (this.#ghost) {
            const part = soft(this.#ghost.since, SOFT);
            c.globalAlpha = 1 - part;
            c.drawImage(this.#ghost.copy, 0, 0, w, h);
            c.globalAlpha = 1;
            if (part === 1) this.#ghost = null;
        }
        if (more) this.#wake();
    }

    // The map's picture, or its locations as flat shapes when there is none, or the photo in its place
    #ground(c, X, Y, k, soft) {
        const m = this.#map, { small, large } = this.#pictures;
        c.fillStyle = '#141414';
        if (/^#[0-9a-f]{6}$/i.test(m.background)) c.fillStyle = m.background;
        c.fillRect(0, 0, this.#w, this.#h);
        const paint = (picture, x, y, wide, tall) => {
            // only the part that shows: drawing all of a large picture is slow on a phone
            const a = this.#toMap({ x: 0, y: 0 }), b = this.#toMap({ x: this.#w, y: this.#h });
            const x0 = Math.max(x, a.x), y0 = Math.max(y, a.y), x1 = Math.min(x + wide, b.x), y1 = Math.min(y + tall, b.y);
            if (x1 <= x0 || y1 <= y0) return;
            const sx = picture.width / wide, sy = picture.height / tall;
            c.drawImage(picture, (x0 - x) * sx, (y0 - y) * sy, (x1 - x0) * sx, (y1 - y0) * sy, X(x0), Y(y0), (x1 - x0) * k, (y1 - y0) * k);
        };
        if (this.#photo) {
            const { picture, shown: [x, y, wide, tall] } = this.#photo;
            c.fillStyle = '#141414';
            c.fillRect(0, 0, this.#w, this.#h);
            paint(picture, x * m.size, y * m.size, wide * m.size, tall * m.size);
            return;
        }
        if (small && !small.picture) {
            c.lineWidth = 1;
            c.setLineDash([]);
            c.strokeStyle = white(.28);
            c.fillStyle = white(.08);
            for (const z of m.pois) {
                if (z.outline.length < 6) continue;
                c.beginPath();
                for (let i = 0; i < z.outline.length; i += 2) c.lineTo(X(z.outline[i]), Y(z.outline[i + 1]));
                c.closePath();
                c.fill();
                c.stroke();
            }
            return;
        }
        c.imageSmoothingQuality = 'medium';
        const across = m.size * k * this.#dpr;                   // pixels of the screen for the whole map
        const wantsLarge = across > 1200;
        if (wantsLarge) this.#fetchLarge();
        const part = wantsLarge && large ? soft(large.since, SOFT) : 0;
        if (small && part < 1) { c.globalAlpha = soft(small.since, SOFT); paint(small.picture, 0, 0, m.size, m.size); }
        if (part) { c.globalAlpha = part; paint(large.picture, 0, 0, m.size, m.size); }
        c.globalAlpha = 1;
    }

    #drawNames(c, X, Y, soft) {
        const put = (n, alpha) => {
            if (alpha <= 0) return;
            c.globalAlpha = alpha;
            const tall = n.lines.length * n.px, x = X(n.x), y = Y(n.y);
            if (x < -120 || y < -40 || x > this.#w + 120 || y > this.#h + 40) return;
            n.lines.forEach((text, i) => this.#type(text, x, y - tall / 2 + n.px * (i + .8), { px: n.px, color: n.outside ? '#d8d8d8' : '#fff' }));
        };
        if (this.#namesBefore) {
            const part = soft(this.#namesBefore.since, NAMES_COME);
            for (const n of this.#namesBefore.list) put(n, 1 - part);
            if (part === 1) this.#namesBefore = null;
        }
        if (this.#names) {
            const { list, still, going, since } = this.#names, part = soft(since, going ? NAMES_GO : NAMES_COME);
            for (const n of list) put(n, going ? 1 - part : still?.has(n) ? 1 : part);
        }
        c.globalAlpha = 1;
    }

    #drawScale(c) {
        const { length, label, wide } = this.#scaleBar();
        c.beginPath();
        c.roundRect(12, 12, wide, 24, 8);
        c.fillStyle = black(.72);
        c.fill();
        c.beginPath();
        c.moveTo(20, 20); c.lineTo(20, 26); c.lineTo(20 + length, 26); c.lineTo(20 + length, 20);
        c.strokeStyle = '#fff';
        c.lineWidth = 1.5;
        c.setLineDash([]);
        c.stroke();
        this.#type(label, 26 + length, 28.5, { px: 13, edge: 0, centered: false });
    }
}
