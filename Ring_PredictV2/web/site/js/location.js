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
    $('#location-body').setAttribute('aria-busy', 'true');
    write($('#location-title'), '');
    $('#location-title').append(wait('Energy Bank (on E-DISTRICT)'));
    const line = text => make('p', {}, wait(text));
    const spot = (n, name) => make('li', { class: 'spot' }, make('b', { class: 'badge' }, n), make('div', {}, make('h3', {}, wait(name)), line('200 M NORTH OF CENTER')));
    const bar = name => make('li', { class: 'bar' }, wait(name), make('i'), make('b', { class: 'wait' }, '50%'));
    $('#location-body').replaceChildren(make('div', {}, make('div', { class: 'board wait' }), legend(), make('p', { class: 'about' }, wait('The white circle is Ring 2, centered on Energy Bank. The numbers mark the likeliest spots.'))),
        card('COMMON ENDING ZONES', line('Where the last ring closes when Ring 2 is centered on Energy Bank:'),
            make('ol', { class: 'spots' }, spot('1', '62% — ENERGY BANK'), spot('2', '13% — HEIGHTS'), spot('3', '10% — GALLERIA')),
            make('ul', { class: 'bars' }, ...['Energy Bank', 'Heights', 'Galleria', 'City Hall'].map(bar))),
        card('APPEARANCE FREQUENCY', make('p', { class: 'figure' }, wait('16.7%')), line('of the 4,022 recorded games on E-District ended on Energy Bank.')),
        card('PULL CENTER RELATION', make('p', { class: 'figure' }, wait('240 M')), line('from the pull center of E-District to the middle of Energy Bank.')),
        card('RING TRANSITIONS', line('How far the rings move from one to the next around Energy Bank.')));
}

function render() {
    const body = $('#location-body'), title = $('#location-title');
    outlined = false;
    body.setAttribute('aria-busy', 'false');
    const [, name, where] = /^(.*) (\(on [^()]*\))$/.exec(page.title) ?? [];                 // "(on STORM POINT)" stays in one piece
    title.replaceChildren(...(where ? [`${name} `, make('span', { class: 'whole' }, where)] : [page.exists ? page.title : 'LOCATION NOT FOUND']));
    if (!page.exists) {
        map = null;
        body.replaceChildren(make('p', {}, 'This location is not in the data files. Go back to Maps for the ones that are.'));
        return;
    }
    const { view, zones, frequency, pull, steps } = page, parts = [];
    if (view) parts.push(make('div', {}, board(), view.odds.has ? legend() : null, make('p', { class: 'about' }, page.about)));

    const ending = [make('p', {}, zones.lead || zones.missing || zones.note)];
    if (zones.lead && view?.odds.has) {
        ending.push(spots(make('ol', { class: 'spots' }), view.odds.spots), ...(view.odds.where.length > 1 ? [list(view.odds.where, 'Share of the odds')] : []));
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

const index = number => Number.isInteger(number) && number < 1e6 ? number : -1;       // an address can say anything

export function start() {
    onPrepare('location', async numbers => {
        const m = index(numbers[0]), p = index(numbers[1]), mine = asked = `${m}-${p}`;
        page = null;
        const answer = await session.location(m, p);
        if (asked !== mine) return;
        page = answer;
        if (outlined && onShow() === 'location') render();       // the player is waiting in front of it
    });
    onEnter('location', () => { if (page) render(); else outline(); });
    $('#back').addEventListener('click', () => go('maps'));
    if (onShow() === 'location') outline();                      // the address leads straight to it
}
