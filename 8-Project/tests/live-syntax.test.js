// 執行：node --test tests/live-syntax.test.js（在 8-Project 資料夾）；解析器取自打包好的 codemirror.min.js
'use strict';
const test = require('node:test');
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');
const S = require('../MarkdownShell/Preview/live-syntax.js');

const CM = vm.runInThisContext(fs.readFileSync(path.join(__dirname, '../MarkdownShell/Preview/lib/codemirror.min.js'), 'utf8') + ';CM');
const parser = CM.markdown({ base: CM.commonmarkLanguage, extensions: [CM.GFM, S.extension] }).language.parser;

function find(text, name) {
    const found = [];
    parser.parse(text).iterate({ enter: n => { if (n.name === name) found.push(text.slice(n.from, n.to)); } });
    return found;
}

test('行內公式：金額不是公式', () => {
    assert.deepEqual(find('$a^2$ 和 $5 與 $6，$$b$$ \\$c$', 'InlineMath'), ['$a^2$', '$$b$$']);
    assert.deepEqual(find('$5 和 $a$', 'InlineMath'), ['$a$']);
    assert.deepEqual(find('`$a$`', 'InlineMath'), []);
});

test('區塊公式', () => {
    assert.deepEqual(find('文\n\n$$\na\n$$\n後', 'BlockMath'), ['$$\na\n$$']);
    assert.deepEqual(find('$$a$$\n後', 'BlockMath'), ['$$a$$']);
    assert.deepEqual(find('文字\n$$\na\n$$', 'BlockMath'), ['$$\na\n$$']);
});

test('螢光筆與嵌入', () => {
    assert.deepEqual(find('==a **b**== a == b ===', 'Highlight'), ['==a **b**==']);
    assert.deepEqual(find('x ![[圖 1.png|300]] ![a](b)', 'Embed'), ['![[圖 1.png|300]]']);
});

test('檔案開頭的屬性區', () => {
    assert.equal(S.frontmatterEnd('---\na: 1\n---\n# x'), 12);
    assert.equal(S.frontmatterEnd('---\n---'), 7);
    assert.equal(S.frontmatterEnd('---\n文字'), 0);
    assert.equal(S.frontmatterEnd('x\n---\na\n---'), 0);
});
