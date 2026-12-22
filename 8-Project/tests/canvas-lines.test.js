// 執行：node --test tests/canvas-lines.test.js（在 8-Project 資料夾）；圖形與連線
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const M = require('../MarkdownShell/Preview/canvas-model.js');
const S = require('../MarkdownShell/Preview/canvas-shapes.js');
const L = require('../MarkdownShell/Preview/canvas-lines.js');

const node = (id, x, y, width = 100, height = 50, more = {}) => ({ id, type: 'text', text: '', x, y, width, height, ...more });
const map = (...nodes) => new Map(nodes.map(n => [n.id, n]));
const points = path => path.slice(1).split('L').map(p => p.split(' ').map(Number));

test('沒有指定邊時取最接近對方的邊', () => {
    const c = L.geometry({ fromNode: 'a', toNode: 'b' }, map(node('a', 0, 0), node('b', 300, 0)));
    assert.ok(c.path.startsWith('M100 25C') && c.path.endsWith(' 300 25'));
    assert.deepEqual(c.mid, { x: 200, y: 25 });
    assert.equal(c.startArrow, '');
    assert.ok(c.endArrow.startsWith('M300 25L'));
});

test('連到不存在的節點時不畫', () => {
    assert.equal(L.geometry({ fromNode: 'a', toNode: 'x' }, map(node('a', 0, 0))), null);
});

test('獨立端點：不需要節點', () => {
    const c = L.geometry({ fromPoint: { x: 0, y: 0 }, toPoint: { x: 100, y: 0 }, route: 'straight' }, map());
    assert.equal(c.path, 'M0 0L100 0');
    assert.deepEqual(c.mid, { x: 50, y: 0 });
});

test('折線在任何方向組合都只有水平與垂直線段，且兩端正確', () => {
    for (const s1 of M.Sides) for (const s2 of M.Sides) for (const [x, y] of [[200, 90], [-200, 90], [10, -300], [0, 100], [100, 0], [0, 0]]) {
        const list = points(L.draw({ route: 'ortho' }, { x: 0, y: 0 }, s1, { x, y }, s2).path);
        const name = [s1, s2, x, y].join();
        assert.deepEqual(list[0], [0, 0], name);
        assert.deepEqual(list[list.length - 1], [x, y], name);
        assert.ok(list.every((p, i) => !i || p[0] === list[i - 1][0] || p[1] === list[i - 1][1]), name);
        assert.ok(list.flat().every(Number.isFinite), name);
    }
});

test('長度為 0 的線不會產生 NaN', () => {
    for (const route of ['straight', 'ortho', undefined]) {
        const c = L.draw({ route, lineWidth: 6, fromEnd: 'arrow' }, { x: 5, y: 5 }, 'left', { x: 5, y: 5 }, 'left');
        assert.doesNotMatch(c.path + c.startArrow + c.endArrow + c.mid.x, /NaN|undefined/, String(route));
    }
});

test('線條工具的端點：吸附節點，外框類節點只在邊緣吸附', () => {
    const inner = node('in', 100, 100), frame = node('frame', 0, 0, 400, 400), doc = { nodes: [frame, inner], edges: [] };
    assert.deepEqual(L.endAt(doc, { x: 195, y: 125 }, 10), { node: inner, side: 'right' });
    assert.deepEqual(L.endAt(doc, { x: 300, y: 300 }, 10), { point: { x: 300, y: 300 } });
    assert.deepEqual(L.endAt(doc, { x: 405, y: 200 }, 10), { node: frame, side: 'right' });
    assert.deepEqual(L.endAt(doc, { x: 195, y: 125 }, 10, 'in'), { point: { x: 195, y: 125 } });
});

test('改端點時清掉舊的欄位', () => {
    const e = { id: 'e', fromNode: 'a', fromSide: 'top', toNode: 'b' };
    L.setEnd(e, 'from', { point: { x: 1, y: 2 } });
    assert.deepEqual(e, { id: 'e', toNode: 'b', fromPoint: { x: 1, y: 2 } });
    L.setEnd(e, 'from', { node: node('c', 0, 0), side: 'left' });
    assert.deepEqual(e, { id: 'e', toNode: 'b', fromNode: 'c', fromSide: 'left' });
});

test('解析獨立端點；不完整時丟出錯誤', () => {
    const parse = edge => M.parse(JSON.stringify({ edges: [{ id: 'e', ...edge }] }));
    assert.equal(parse({ fromPoint: { x: 1, y: 2 }, toPoint: { x: 3, y: 4 } }).edges.length, 1);
    for (const bad of [{ fromPoint: { x: 1, y: 2 } }, { fromPoint: { x: 1 }, toNode: 'a' }, { fromPoint: null, toNode: 'a' }]) assert.throws(() => parse(bad));
    assert.throws(() => M.parse('{"edges":[null]}'), /第 1 條連線/);
});

test('群組帶走框內獨立的線', () => {
    const line = (id, x) => ({ id, fromPoint: { x: 10, y: 10 }, toPoint: { x, y: 10 } });
    const doc = { nodes: [node('g', 0, 0, 100, 100, { type: 'group' })], edges: [line('in', 50), line('out', 500)] };
    assert.deepEqual([...M.withGroupContents(doc, new Set(['g']))], ['g', 'in']);
});

test('每種圖形都有有效的外框，端點在框的範圍內', () => {
    for (const [shape, def] of Object.entries(S.Shapes)) {
        const n = node('a', 0, 0, ...def.size, { shape });
        assert.doesNotMatch(def.outline(n.width, n.height), /NaN|undefined/, shape);
        for (const side of M.Sides) {
            const p = M.anchor(n, side);
            assert.ok(p.x >= 0 && p.x <= n.width && p.y >= 0 && p.y <= n.height, shape + side);
        }
    }
    assert.equal(S.of(node('a', 0, 0)), null);
    assert.equal(S.of(node('a', 0, 0, 1, 1, { shape: 'constructor' })), S.Shapes.rect);
});

test('UML 各格以 --- 分隔', () => {
    assert.deepEqual(S.compartments('A\n---\n+ x\n+ y\n---\n'), ['A', '+ x\n+ y', '']);
    assert.deepEqual(S.compartments('A'), ['A']);
});
