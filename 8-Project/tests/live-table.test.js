// 執行：node --test tests/live-table.test.js（在 8-Project 資料夾）
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const T = require('../MarkdownShell/Preview/live-table.js');

const table = '| a | b |\n|:--|--:|\n| 1 | x \\| y |\n| 2 |';
const apply = (text, c) => text.slice(0, c.from) + c.insert + text.slice(c.to);

test('解析：對齊、跳脫的 |、缺少的儲存格', () => {
    const t = T.parse(table);
    assert.deepEqual(t.aligns, ['left', 'right']);
    assert.deepEqual(t.rows.map(r => r.sources), [['a', 'b'], ['1', 'x \\| y'], ['2', '']]);
});

test('沒有外側 | 的表格', () => {
    const text = 'a | b\n--|--\n1 | 2';
    assert.deepEqual(T.parse(text).rows.map(r => r.sources), [['a', 'b'], ['1', '2']]);
    assert.equal(apply(text, T.setCell(text, 1, 0, '')), 'a | b\n--|--\n|  | 2 |');
});

test('改一格只動那一格，缺少的儲存格會補上', () => {
    assert.equal(apply(table, T.setCell(table, 1, 0, '9')), table.replace('| 1 |', '| 9 |'));
    assert.equal(apply(table, T.setCell(table, 2, 1, 'z')), table.replace('| 2 |', '| 2 | z |'));
});

test('儲存格文字與原文互轉', () => {
    assert.equal(T.toSource(' a|b\nc '), 'a\\|b<br>c');
    assert.equal(T.toSource(T.toValue('x \\| y')), 'x \\| y');
});

test('新增與刪除列、欄', () => {
    const text = '| a | b |\n|---|---|\n| 1 | 2 |';
    assert.equal(T.addRow(text, 0), '| a | b |\n|---|---|\n|  |  |\n| 1 | 2 |');
    assert.equal(T.addRow(text, 1), text + '\n|  |  |');
    assert.equal(T.removeRow(text, 1), '| a | b |\n|---|---|');
    assert.equal(T.addColumn(text, 1), '| a | b |  |\n| --- | --- | --- |\n| 1 | 2 |  |');
    assert.equal(T.removeColumn(text, 0), '| b |\n| --- |\n| 2 |');
});
