// Runs src/scripts/bibi_drag.js in jsdom and checks when a drag-pan ends.
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { dirname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { JSDOM } from 'jsdom';

const here = dirname(fileURLToPath(import.meta.url));
const source = readFileSync(join(here, '..', '..', 'src', 'scripts', 'bibi_drag.js'), 'utf8');

// A page larger than the viewport both ways, so dragging is allowed.
function open() {
    const dom = new JSDOM('<!DOCTYPE html><html><body><p><span>text</span></p></body></html>', {
        runScripts: 'outside-only',
        pretendToBeVisual: true,
    });
    const { window } = dom;
    const root = window.document.documentElement;
    for (const [name, value] of [['scrollWidth', 2000], ['clientWidth', 100],
                                 ['scrollHeight', 2000], ['clientHeight', 100]]) {
        Object.defineProperty(root, name, { configurable: true, get: () => value });
    }
    window.eval(source);
    const fire = (target, type, init = {}) =>
        target.dispatchEvent(new window.MouseEvent(type, { bubbles: type !== 'mouseleave', ...init }));
    const dragging = () => root.style.userSelect === 'none';
    const startDrag = () => fire(window.document.querySelector('span'), 'mousedown', { button: 0, buttons: 1 });
    return { window, root, fire, dragging, startDrag };
}

test('crossing child elements keeps the drag going', () => {
    const { window, fire, dragging, startDrag } = open();
    startDrag();
    assert.ok(dragging());
    fire(window.document.querySelector('span'), 'mouseleave');
    fire(window.document.querySelector('p'), 'mouseleave');
    fire(window.document.body, 'mousemove', { buttons: 1 });
    assert.ok(dragging());
});

test('leaving the page ends the drag', () => {
    const { root, fire, dragging, startDrag } = open();
    startDrag();
    fire(root, 'mouseleave');
    assert.equal(dragging(), false);
});

test('returning with the button released ends the drag', () => {
    const { window, fire, dragging, startDrag } = open();
    startDrag();
    fire(window.document.body, 'mousemove', { buttons: 0 });
    assert.equal(dragging(), false);
});

test('mouseup ends the drag', () => {
    const { window, fire, dragging, startDrag } = open();
    startDrag();
    fire(window.document.body, 'mouseup', { button: 0 });
    assert.equal(dragging(), false);
});
