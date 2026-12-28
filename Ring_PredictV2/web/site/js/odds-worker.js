// Runs the C++ that knows the rings and the odds (web/engine/Odds.h), away from the page so that a drag stays smooth.
import create from '../engine/odds.js';
import { answering } from './asking.js';

const engine = create();

answering(async question => {
    const m = await engine;
    const text = m.stringToNewUTF8(question);
    const result = m.UTF8ToString(m._rp_answer(text));
    m._free(text);
    return { result };
});
