// The page of one location: where games end around it, and how the rings move there
import { $, icon, make, write } from './dom.js';
import { MapView } from './map-view.js';
import { bars, legend, notice, spots } from './parts.js';
import { go, onEnter, onPrepare, page as onShow } from './route.js';
import { session } from './session.js';

let map = null, page = null, asked = '', outlined = true;        // the page as it was loaded is an outline already

const wait = text => make('span', { class: 'wait' }, text);
const card = (title, ...inside) => make('article', { class: 'card' }, make('h2', {}, title), ...inside);
const paragraphs = (lines, kind) => lines.map(line => make('p', { class: kind }, line));
const list = (items, label, quiet) => bars(make('ul', { class: 'bars', 'aria-label': label }), items, quiet);
// Shares that are all small: the longest bar takes the whole width
function compared(items, label, quiet) {
    const most = Math.max(...items.map(item => item.share)) || 1, made = list(items.map(item => ({ ...item, share: item.share / most })), label, quiet);
    made.classList.add('compared');
    return made;
}

function figure({ figure: number, caption, lines, placeholder }, more) {
    return [make('p', { class: placeholder ? 'figure quiet' : 'figure' }, number), make('p', {}, caption), more, ...paragraphs(lines, 'more')];
}

function board() {
    const canvas = make('canvas', { role: 'img', 'aria-label': 'Map' }), box = make('div', { class: 'board wait' }, canvas);
    map = new MapView(canvas, { interactive: false, on: { loading: yes => box.classList.toggle('wait', yes) } });
    return box;
}

// The outline of the page while the engine is still counting
function outline() {
    outlined = true;
    map = null;
    write($('#location-title'), '');
    $('#location-title').append(wait('Energy Bank (on E-DISTRICT)'));
    $('#location-body').replaceChildren(make('div', {}, make('div', { class: 'board wait' })),
        ...['COMMON ENDING ZONES', 'APPEARANCE FREQUENCY', 'PULL CENTER RELATION'].map(title =>
            card(title, make('p', {}, wait('Where the last ring closes when Ring 2 is centered here, and how often'), ' ', wait('a recorded game ended there')))));
}

function render() {
    const body = $('#location-body'), title = $('#location-title');
    outlined = false;
    title.replaceChildren(page.title);
    if (!page.exists) {
        map = null;
        body.replaceChildren(make('p', {}, `${page.title || 'This location'} is not in the data files any more. Go back to Maps for the locations that are.`));
        return;
    }
    const { view, zones, frequency, pull, steps } = page, parts = [];
    if (view) parts.push(make('div', {}, board(), view.odds.has ? legend() : null, make('p', { class: 'about' }, page.about)));

    const ending = [make('p', {}, zones.lead || zones.missing || zones.note)];
    if (zones.lead && view?.odds.has) {
        ending.push(spots(make('ol', { class: 'spots' }), view.odds.spots), list(view.odds.where, 'Share of the odds'));
        if (zones.note) { const line = make('p'); notice(line, 'warn', zones.note); line.style.margin = '14px 0 0'; ending.push(line); }
        ending.push(make('p', { class: 'print', style: 'margin-top:14px' }, view.odds.basis));
    }
    parts.push(card('COMMON ENDING ZONES', ...ending));
    parts.push(card('APPEARANCE FREQUENCY', ...figure(frequency, frequency.bars.length ? compared(frequency.bars, 'Share of the games', i => i === 1) : null)));
    parts.push(card('PULL CENTER RELATION', ...figure(pull, null)));
    parts.push(card('RING TRANSITIONS', ...(steps.length ? steps.map(step => make('div', { class: 'step' }, make('h3', {}, step.heading), make('p', {}, step.lead),
        step.bars.length ? list(step.bars, 'Share of the games') : null, step.note ? make('p', { class: 'more' }, step.note) : null)) : [make('p', {}, page.stepsMissing)])));
    body.replaceChildren(...parts);
    if (view) {
        const { spots: radii, slack } = session.info;
        map.show(session.info.maps[page.map], view, { spots: radii, slack });
        map.zoom(true);
    }
}

export function start() {
    onPrepare('location', async ([m, p]) => {
        const mine = asked = `${m}-${p}`;
        page = null;
        const answer = await session.location(m, p);
        if (asked !== mine) return;
        page = answer;
        if (outlined && onShow() === 'location') render();       // the player is waiting in front of it
    });
    onEnter('location', () => { if (page) render(); else outline(); });
    $('#back').addEventListener('click', () => go('maps'));
}
