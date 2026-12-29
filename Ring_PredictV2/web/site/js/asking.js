// A worker that answers every message once: the page asks it like a function that takes a while.
export class Asking {
    #worker;
    #waiting = new Map();
    #count = 0;
    #broken = null;

    constructor(url) {
        this.#worker = new Worker(url, { type: 'module' });
        this.#worker.onmessage = ({ data: { id, answer, error } }) => {
            const { resolve, reject } = this.#waiting.get(id);
            this.#waiting.delete(id);
            if (error) reject(new Error(error));
            else resolve(answer);
        };
        // The worker did not even start: a browser without module workers, or a file that did not arrive
        this.#worker.onerror = event => {
            event.preventDefault?.();
            this.#broken = new Error(event.message || 'The worker did not start');
            for (const { reject } of this.#waiting.values()) reject(this.#broken);
            this.#waiting.clear();
        };
    }

    // Ends the worker, and with it everything it held in memory
    stop() {
        this.#worker.terminate();
        this.#broken ??= new Error('stopped');
        for (const { reject } of this.#waiting.values()) reject(this.#broken);
        this.#waiting.clear();
    }

    ask(question, transfer = []) {
        if (this.#broken) return Promise.reject(this.#broken);
        const id = ++this.#count;
        return new Promise((resolve, reject) => {
            this.#waiting.set(id, { resolve, reject });
            this.#worker.postMessage({ id, question }, transfer);
        });
    }
}

// The other side: calls `answer(question)` for each message, one after the other
export function answering(answer) {
    let before = Promise.resolve();
    self.onmessage = ({ data: { id, question } }) => {
        before = before.then(async () => {
            try {
                const { result, transfer = [] } = await answer(question);
                self.postMessage({ id, answer: result }, transfer);
            } catch (e) {
                self.postMessage({ id, error: e?.message || String(e) });
            }
        });
    };
}
