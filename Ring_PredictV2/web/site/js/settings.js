// The Settings page: what the phone may do, the camera, and the data files
import { $, icon, make } from './dom.js';
import { NAMES, canSave, reset, save, take, texts } from './data-files.js';
import { notice } from './parts.js';
import { buzz, can, talk } from './phone.js';
import { switches } from './switches.js';

function toggle(name, title, text, turned = () => {}) {
    const box = make('input', { type: 'checkbox', role: 'switch', checked: switches.get(name) });
    box.addEventListener('change', () => { switches.set(name, box.checked); turned(box.checked); });
    return make('label', { class: 'setting' }, make('span', {}, title), box, make('small', {}, text));
}

const card = (title, ...inside) => make('article', { class: 'card' }, make('h2', {}, title), ...inside);
const fold = (...inside) => make('div', { class: 'fold' }, make('div', {}, make('div', { class: 'inner' }, ...inside)));
const soft = (sign, text, work) => make('button', { class: 'soft', type: 'button', onclick: work }, sign ? icon(sign) : null, text);
const size = text => `${Math.max(1, Math.round(new Blob([text]).size / 1000))} KB`;
const listed = names => names.length > 1 ? `${names.slice(0, -1).join(', ')} and ${names.at(-1)}` : names[0];

function phone() {
    const rows = [];
    if (can.awake) rows.push(toggle('awake', 'Keep the screen on', 'While a ring is on the map.'));
    if (can.buzz) rows.push(toggle('buzz', 'Vibrate', 'When you place a ring, and when a photo has been read.', on => on && buzz(20)));
    if (can.talk) rows.push(toggle('aloud', 'Say the call out loud', 'The three likeliest spots, each time your ring changes.', on => talk(on ? 'I will say the call.' : '')));
    return rows.length ? card('PHONE', ...rows) : null;
}

function camera() {
    if (!can.camera || can.captureScreen) return null;           // without the live camera there is nothing to choose
    return card('CAMERA', toggle('byItself', 'Take the photo by itself', 'As soon as the map is in view. When this is off, press the button.'));
}

function data(loaded) {
    const said = make('p', { role: 'status', hidden: true });
    const tell = (kind, text) => { notice(said, kind, text); said.style.margin = '14px 0 0'; };
    const files = make('div', { class: 'files' }), saving = fold(make('p', {}, 'Save the files you want. The Windows program reads the same ones.'), files);
    const sure = fold(make('p', {}, 'This replaces maps.json, zoneStats.json and recordedGames.json with the built-in data, and your edits to them are lost.'),
        make('div', { class: 'pair' }, make('button', { class: 'primary', type: 'button', onclick: clear }, 'Yes, Reset'), make('button', { class: 'soft', type: 'button', onclick: () => sure.classList.remove('open') }, 'Keep My Data')));

    const picker = $('#from-files');
    picker.onchange = async () => {
        const picked = [...picker.files];
        picker.value = '';
        if (!picked.length) return;
        tell('busy', `Reading ${listed(picked.map(file => file.name))}...`);
        try {
            tell('good', `Imported ${listed(await take(picked))}. The page is using the new data.`);
        } catch (e) {
            tell('bad', `Nothing was imported. ${e.message}.`);
        }
    };
    const bring = soft('', 'Import Data...', () => { saving.classList.remove('open'); sure.classList.remove('open'); picker.click(); });
    const hand = soft('', 'Export Data...', () => {
        sure.classList.remove('open');
        files.replaceChildren(...NAMES.map((name, i) => make('button', { class: 'soft', type: 'button', 'aria-label': `Save ${name}`, onclick: async () => {
            try { await save(name); } catch { tell('bad', `${name} was not saved.`); }
        } }, make('span', {}, name, make('small', { class: 'quiet' }, `  ${size(texts[i])}`)), icon('save'))));
        saving.classList.toggle('open');
    });
    canSave().then(yes => { hand.parentElement.hidden = !yes; });
    const undo = soft('', 'Reset Data to Defaults', () => { saving.classList.remove('open'); sure.classList.toggle('open'); });
    // Not before there is data to take the place of
    for (const button of [bring, hand, undo]) {
        button.disabled = true;
        loaded.then(() => { button.disabled = false; }, () => {});
    }
    async function clear() {
        sure.classList.remove('open');
        try {
            await reset();
            tell('good', 'The built-in data is back in use.');
        } catch (e) {
            tell('bad', `The data could not be reset. ${e.message}.`);
        }
    }
    return card('DATA', make('p', { class: 'more' }, 'The maps, the odds per location and the recorded games. Your own files stay in this browser.'), said,
        make('div', { class: 'stack' }, make('div', {}, bring), make('div', {}, hand, saving), make('div', {}, undo, sure)));
}

// `loaded` resolves when the data files are in use. The rest of the page does not wait for them.
export function start(loaded) {
    $('#settings').append(...[camera(), phone(), data(loaded)].filter(Boolean), make('p', { class: 'lead', style: 'margin:4px 4px 0;font-size:15px' }, 'Your pictures are read on this device. They are not sent anywhere.'));
}
