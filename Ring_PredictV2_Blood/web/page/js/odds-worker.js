// Runs the Blood that knows the rings and the odds (web/odds.blood), away from the page so that a drag stays smooth.
import { answering } from './asking.js';
import { load } from './blood.js';

const engine = load('odds');

answering(async question => ({ result: (await engine).asked('ask', question) }));
