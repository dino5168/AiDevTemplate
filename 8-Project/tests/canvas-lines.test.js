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

test('矩形有 16 個連接點，位置同 draw.io，沒有重複', () => {
    const n = node('a', 10, 20, 100, 40, { shape: 'rect' });
    const list = S.ports(n).map(p => M.anchor(n, p.side, p.at)).map(p => p.x + ',' + p.y);
    assert.equal(new Set(list).size, 16);
    for (const p of ['10,20', '35,20', '60,20', '110,20', '110,30', '110,60', '10,50']) assert.ok(list.includes(p), p);
});

test('每種圖形的連接點都在外框上且不重複', () => {
    const at = (shape, side, t) => M.anchor(node('a', 0, 0, 100, 100, { shape }), side, t);
    const near = (p, x, y) => assert.ok(Math.hypot(p.x - x, p.y - y) < 0.2, JSON.stringify([p, x, y]));
    near(at('diamond', 'top', 0.25), 25, 25);
    near(at('diamond', 'bottom', 0.75), 75, 75);
    near(at('ellipse', 'top', 0.25), 25, 6.7);
    near(at('ellipse', 'right', 0.75), 93.3, 75);
    near(at('stadium', 'left', 0.25), 6.7, 25);
    near(at('triangle', 'left', 0.25), 37.5, 25);
    near(at('hexagon', 'top', 0.2), 20, 0);
    near(at('star', 'bottom', 0.191), 19.1, 100);
    near(at('document', 'bottom', 0), 0, 88);
    near(at('cylinder', 'top', 0.25), 25, 15 * (1 - Math.sqrt(0.75)));
    for (const [shape, def] of Object.entries(S.Shapes)) {
        for (const [w, h] of [def.size, [40, 40], [400, 50], [50, 400]]) {
            const n = node('a', 0, 0, w, h, { shape });
            const list = S.ports(n).map(p => M.anchor(n, p.side, p.at));
            assert.ok(list.every(p => p.x >= 0 && p.x <= w && p.y >= 0 && p.y <= h), shape);
            list.forEach((p, i) => list.slice(0, i).forEach(q => assert.ok(Math.hypot(p.x - q.x, p.y - q.y) > 1, shape + JSON.stringify([w, h, p, q]))));
        }
    }
});

test('靠近連接點時吸附該點，否則取最近一邊的中點', () => {
    const n = node('a', 0, 0, 200, 100);
    assert.deepEqual(M.nearestPort(n, { x: 52, y: 3 }, 10), { side: 'top', at: 0.25 });
    assert.deepEqual(M.nearestPort(n, { x: 98, y: 3 }, 10), { side: 'top' });
    assert.deepEqual(M.nearestPort(n, { x: 60, y: 45 }, 10), { side: 'left' });
});

test('連線使用 fromAt／toAt；無效的值當成中點', () => {
    const nodes = map(node('a', 0, 0), node('b', 300, 0));
    const path = more => L.geometry({ fromNode: 'a', fromSide: 'right', toNode: 'b', toSide: 'left', route: 'straight', ...more }, nodes).path;
    assert.equal(path({ fromAt: 0.2, toAt: 0.8 }), 'M100 10L300 40');
    for (const bad of [-1, 2, '0.2', null]) assert.equal(path({ fromAt: bad }), 'M100 25L300 25');
    const e = { id: 'e' };
    L.setEnd(e, 'from', { node: node('a', 0, 0), side: 'top', at: 0 });
    assert.deepEqual(e, { id: 'e', fromNode: 'a', fromSide: 'top', fromAt: 0 });
    L.setEnd(e, 'from', { node: node('a', 0, 0), side: 'top' });
    assert.deepEqual(e, { id: 'e', fromNode: 'a', fromSide: 'top' });
});

test('角落與斜邊的點朝對方所在的一邊離開', () => {
    const rect = node('a', 0, 0, 100, 50, { shape: 'rect' }), diamond = node('d', 0, 0, 100, 100, { shape: 'diamond' });
    assert.equal(M.exitSide(rect, 'top', 1, { x: 300, y: -20 }), 'right');
    assert.equal(M.exitSide(rect, 'top', 1, { x: 120, y: -200 }), 'top');
    assert.equal(M.exitSide(rect, 'top', 0.75, { x: 300, y: 0 }), 'top');
    assert.equal(M.exitSide(rect, 'top', undefined, { x: 300, y: 0 }), 'top');
    assert.equal(M.exitSide(diamond, 'top', 0.25, { x: -200, y: 0 }), 'left');
});
