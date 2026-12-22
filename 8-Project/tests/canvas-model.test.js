// 執行：node --test tests/canvas-model.test.js（在 8-Project 資料夾）
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const M = require('../MarkdownShell/Preview/canvas-model.js');

const node = (id, x, y, width = 100, height = 50, more = {}) => ({ id, type: 'text', text: '', x, y, width, height, ...more });

test('空白檔案是空畫布', () => {
    assert.deepEqual(M.parse(' \n'), { nodes: [], edges: [], extra: {} });
    assert.deepEqual(M.parse('{}'), { nodes: [], edges: [], extra: {} });
});

test('解析再輸出：保留不認識的欄位，排版與 Obsidian 相同', () => {
    const text = '{\n\t"nodes":[\n\t\t{"id":"a","type":"text","text":"中文\\n第二行","x":-10,"y":0,"width":250,"height":60,"zzz":1}\n\t],\n\t"edges":[],\n\t"metadata":{"v":1}\n}';
    assert.equal(M.serialize(M.parse(text)), text);
});

test('不合法的內容要丟出錯誤，不能當成空畫布', () => {
    for (const bad of ['{', '[]', '1', '{"nodes":{}}', '{"nodes":[{"id":"a"}]}', '{"edges":[{"id":"e"}]}',
        JSON.stringify({ nodes: [node('a', 0, 0), node('a', 1, 1)] })]) {
        assert.throws(() => M.parse(bad), Error, bad);
    }
});

test('端點與最接近的邊', () => {
    const n = node('a', 0, 0);
    assert.deepEqual(M.anchor(n, 'right'), { x: 100, y: 25 });
    assert.deepEqual(M.anchor(n, 'top'), { x: 50, y: 0 });
    assert.equal(M.nearestSide(n, { x: 300, y: 25 }), 'right');
    assert.equal(M.nearestSide(n, { x: 50, y: 300 }), 'bottom');
});

test('連線沒有指定邊時取最接近對方的邊', () => {
    const c = M.edgeCurve({ fromNode: 'a', toNode: 'b' }, node('a', 0, 0), node('b', 300, 0));
    assert.ok(c.path.startsWith('M100 25C') && c.path.endsWith(' 300 25'));
    assert.deepEqual(c.mid, { x: 200, y: 25 });
});

test('群組只帶走完全在框內的節點', () => {
    const doc = { nodes: [node('g', 0, 0, 300, 300, { type: 'group' }), node('in', 10, 10), node('partly', 250, 10), node('out', 500, 0)], edges: [] };
    assert.deepEqual([...M.withGroupContents(doc, new Set(['g']))].sort(), ['g', 'in']);
    assert.deepEqual([...M.withGroupContents(doc, new Set(['in']))], ['in']);
});

test('範圍與 id', () => {
    assert.equal(M.bounds([]), null);
    assert.deepEqual(M.bounds([node('a', -10, 5), node('b', 100, 100)]), { x: -10, y: 5, width: 210, height: 145 });
    assert.match(M.newId(), /^[0-9a-f]{16}$/);
});
