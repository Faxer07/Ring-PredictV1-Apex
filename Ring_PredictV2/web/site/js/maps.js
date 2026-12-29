// The Maps page: the maps, and under each its locations
import { $, icon, make, write } from './dom.js';
import { pictureOf } from './map-art.js';
import { go, onEnter, page } from './route.js';
import { session } from './session.js';

const NO_LOCATIONS = 'This map has no locations yet. Add them under "pois" in maps.json. Settings exports the file and imports it again.';
const NO_MAPS = 'There are no maps in the data files. "Reset Data to Defaults" on the Settings page puts the five maps back.';

let shown = null;                                                // the data the cards were made from

function row(map, line) {
    const measured = line.fill >= 0;
    return make('li', {}, make('button', { class: measured ? 'row' : 'row empty', type: 'button', onclick: () => go(`location-${map}-${line.poi}`) },
        make('span', {}, line.name), make('i', { style: `--share:${Math.max(0, line.fill).toFixed(4)}` }), make('b', {}, line.figure), icon('open')));
}

function card(map, index) {
    const picture = pictureOf(map, 'thumb'), thumb = make('span', { class: 'thumb' });
    if (picture) {
        const image = make('img', { src: picture, alt: '', width: 64, height: 64, decoding: 'async' });
        const done = () => thumb.classList.remove('wait');
        thumb.classList.add('wait');
        image.addEventListener('load', done);
        image.addEventListener('error', () => { done(); image.remove(); });
        thumb.append(image);
    }
    const inside = make('div'), fold = make('div', { class: 'fold', id: `map-${index}` }, inside);
    const head = make('button', { class: 'head', type: 'button', 'aria-expanded': 'false', 'aria-controls': fold.id, onclick: () => open(index) },
        thumb, make('span', {}, make('strong', {}, map.name), make('small', {}, map.summary)), icon('open'));
    return make('article', { class: 'card' }, make('h2', {}, head), fold);
}

// One map is open at a time: a second list of twenty would only push the first out of sight
function open(index) {
    [...$('#atlas').children].forEach((element, i) => {
        const head = $('.head', element), fold = $('.fold', element), yes = i === index && head.getAttribute('aria-expanded') !== 'true';
        if (yes && !fold.firstChild.firstChild) {
            const { lines } = session.info.maps[i];
            fold.firstChild.append(make('p', {}, lines.length ? 'How often recorded games ended on each location:' : NO_LOCATIONS),
                make('ul', {}, ...lines.map(line => row(i, line))));
        }
        head.setAttribute('aria-expanded', yes);
        requestAnimationFrame(() => fold.classList.toggle('open', yes));
    });
}

function render() {
    if (!session.info || shown === session.info) return;
    shown = session.info;
    write($('#maps-lead'), shown.maps.length ? 'Open a map for its locations. Pick a location to see where games end around it.' : NO_MAPS);
    $('#atlas').replaceChildren(...shown.maps.map(card));
    $('#atlas').setAttribute('aria-busy', 'false');
}

export function start() {
    onEnter('maps', render);
    session.addEventListener('view', () => { if (page() === 'maps') render(); });
}
