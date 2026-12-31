// Calls a WebAssembly module written in Blood. Text and pixels are copied into the module's memory for a call; a module
// keeps its state behind a handle, and hands out its last answer when asked for it.
const packed = new TextEncoder(), read = new TextDecoder();

export function start(module, name) {
    const { exports: m } = new WebAssembly.Instance(module, {});
    m.__wasm_call_ctors?.();
    const handle = m[`${name}_open`]();

    // `bytes` of memory for one call. The memory may grow while a call runs, so it is looked at anew each time.
    function room(bytes) {
        const at = m.blood_alloc(Math.max(bytes, 1), 16) >>> 0;
        if (!at) throw new Error('There is not enough memory for this picture');
        return at;
    }
    const memory = (at, bytes) => new Uint8Array(m.memory.buffer, at, bytes);

    // Texts and pixels become a place and a length, everything else is passed as it is
    function call(what, ...values) {
        const places = [], passed = values.flatMap(value => {
            const bytes = typeof value === 'string' ? packed.encode(value) : value;
            if (!ArrayBuffer.isView(bytes)) return [bytes];
            const at = room(bytes.length);
            places.push([at, bytes.length]);
            memory(at, bytes.length).set(bytes);
            return [at, bytes.length];
        });
        const said = m[`${name}_${what}`](handle, ...passed);
        for (const [at, bytes] of places) m.blood_free(at, bytes);
        return said;
    }

    // Has the module fill a piece of memory and copies it out
    function filled(what, bytes) {
        const at = room(bytes);
        m[`${name}_${what}`](handle, at, bytes);
        const copy = memory(at, bytes).slice();
        m.blood_free(at, bytes);
        return copy;
    }

    return { call, filled, asked: (what, ...values) => read.decode(filled('answer', call(what, ...values) >>> 0)), size: () => m.memory.buffer.byteLength };
}

export async function load(name) {
    const file = new URL(`../engine/${name}.wasm`, import.meta.url);
    try {
        return start(await WebAssembly.compileStreaming(fetch(file)), name);
    } catch (e) {
        if (e instanceof WebAssembly.CompileError || e instanceof WebAssembly.LinkError || e instanceof WebAssembly.RuntimeError) throw e;
        const response = await fetch(file);                      // a server that names the file's kind wrongly
        if (!response.ok) throw new Error(`${name}.wasm did not load (${response.status})`);
        return start(await WebAssembly.compile(await response.arrayBuffer()), name);
    }
}
