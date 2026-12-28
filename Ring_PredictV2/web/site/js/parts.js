// Pieces that more than one page shows: bars, meters, the numbered spots, the legend, and lines with a sign
import { count, icon, make, write } from './dom.js';

// Keeps as many children as there are items and fills each one, so that a bar grows from where it was
function fill(list, items, build, put) {
    while (list.children.length > items.length) list.lastChild.remove();
    while (list.children.length < items.length) list.append(build());
    items.forEach((item, i) => put(list.children[i], item, i));
    return list;
}

const barLine = kind => () => make('li', { class: kind }, make('span'), kind === 'bar' ? make('i') : make('b'), kind === 'bar' ? make('b') : make('i'));

function putBar(line, { share, percent, label }, quiet) {
    const name = line.querySelector('span'), figure = line.querySelector('b');
    name.className = figure.className = '';
    write(name, label);
    line.classList.toggle('quiet', quiet);
    line.querySelector('i').style.setProperty('--share', Math.min(1, share).toFixed(4));
    count(figure, percent);
}

// { share, percent, label } each; `quiet(index)`: a line to compare with, in gray
export const bars = (list, items, quiet = () => false) => fill(list, items, barLine('bar'), (line, item, i) => putBar(line, item, quiet(i)));
export const meters = (list, items, quiet = () => false) => fill(list, items, barLine('meter'), (line, item, i) => putBar(line, item, quiet(i)));

export function spots(list, items, first = 1) {
    return fill(list, items, () => make('li', { class: 'spot' }, make('b', { class: 'badge' }), make('div', {}, make('h3'), make('p'))), (line, spot, i) => {
        write(line.querySelector('.badge'), String(first + i));
        write(line.querySelector('h3'), spot.line);
        write(line.querySelector('p'), spot.offset);
    });
}

export const legend = () => make('ul', { class: 'legend', 'aria-label': 'WHERE IT SHOULD END' },
    make('li', {}, make('i', { class: 'half' }), 'HALF OF GAMES END HERE'), make('li', {}, make('i', { class: 'most' }), '8 IN 10 END IN HERE'));

// A line with a sign in front, in the color of its meaning: good, info, warn, bad or busy
export const signed = (kind, text) => [icon(kind), make('span', {}, text)];

export function notice(element, kind, text) {
    element.hidden = !text;
    element.className = `notice ${kind}`;
    element.replaceChildren(...(text ? signed(kind, text) : []));
}
