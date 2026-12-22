// 執行：node --test tests/canvas-docks.test.js（在 8-Project 資料夾）；工具列停靠
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const D = require('../MarkdownShell/Preview/canvas-docks.js');

const defaults = [{ id: 'shapes', dock: 'l', count: 14 }, { id: 'lines', dock: 't', count: 5 }, { id: 'content', dock: 'b', count: 5 }, { id: 'view', dock: 'tr', count: 6 }];
const cross = (a, b) => a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;

function check(bars, W, H) {
    const boxes = [...D.arrange(bars, W, H).values()];
    assert.equal(boxes.length, bars.length);
    for (const b of boxes) assert.ok(b.x >= 0 && b.y >= 0 && b.x + b.width <= W && b.y + b.height <= H, '超出畫面 ' + JSON.stringify([bars, b]));
    boxes.forEach((a, i) => boxes.slice(i + 1).forEach(b => assert.ok(!cross(a, b), '重疊 ' + JSON.stringify([bars.map(x => x.dock), a, b]))));
}

test('所有停靠組合都不重疊、不超出畫面', () => {
    const docks = Object.keys(D.Docks);
    for (const a of docks) for (const b of docks) for (const c of docks) for (const d of docks) {
        check([a, b, c, d].map((dock, i) => ({ ...defaults[i], dock })), 1200, 500);
    }
});

test('預設位置在較小的畫布也不重疊', () => {
    for (const [W, H] of [[1600, 900], [900, 400], [640, 360]]) check(defaults, W, H);
});

test('左中、右中直排，按鈕多時分兩欄；其餘橫排', () => {
    assert.deepEqual([D.measure(14, 'l', 1200, 600).cols, D.measure(5, 'r', 1200, 600).cols], [2, 1]);
    assert.equal(D.measure(14, 't', 1200, 600).cols, 14);
    assert.ok(D.measure(14, 't', 400, 600).width <= 400);
});

test('同一位置的工具列依順序並排', () => {
    const boxes = D.arrange([{ id: 'a', dock: 'bl', count: 5 }, { id: 'b', dock: 'bl', count: 5 }], 1200, 600);
    assert.ok(boxes.get('b').x >= boxes.get('a').x + boxes.get('a').width);
    assert.equal(boxes.get('a').y, boxes.get('b').y);
});

test('停靠到離游標最近的位置', () => {
    assert.deepEqual([[5, 5], [600, 10], [1190, 250], [600, 490], [10, 490]].map(([x, y]) => D.nearest(x, y, 1200, 500)), ['tl', 't', 'r', 'b', 'bl']);
});

test('還原儲存的位置：不合法的內容用預設值', () => {
    for (const saved of [null, '', '{', '{}', '[null, 1]', '[{"id":"lines","dock":"constructor"}]']) assert.deepEqual(D.restore(saved, defaults), defaults);
    const bars = D.restore('[{"id":"view","dock":"bl"},{"id":"view","dock":"t"},{"id":"gone","dock":"t"}]', defaults);
    assert.deepEqual(bars.map(b => b.id + ':' + b.dock), ['view:bl', 'shapes:l', 'lines:t', 'content:b']);
});
