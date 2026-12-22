// Markdown 表格文字的解析與修改（純函式，不碰 DOM）；畫面在 live-table-widget.js
'use strict';

(function (root, factory) {
    if (typeof module === 'object' && module.exports) module.exports = factory();
    else root.LiveTable = factory();
})(typeof self !== 'undefined' ? self : this, function () {
    // 一行 → { indent, outer, cells: [{ from, to, source }] }；from/to 是兩個 | 之間的範圍（行內位移）
    function parseRow(line) {
        const indent = /^\s*/.exec(line)[0].length;
        const end = line.trimEnd().length;
        const pipes = [];
        for (let i = indent; i < end; i++) {
            if (line[i] === '\\') i++;
            else if (line[i] === '|') pipes.push(i);
        }
        const leading = pipes.length > 0 && pipes[0] === indent;
        const trailing = pipes.length > (leading ? 1 : 0) && pipes[pipes.length - 1] === end - 1;
        const bounds = [leading ? indent : indent - 1, ...pipes.slice(leading ? 1 : 0, trailing ? -1 : undefined), trailing ? end - 1 : end];
        const cells = [];
        for (let i = 0; i + 1 < bounds.length; i++) {
            const from = bounds[i] + 1, to = bounds[i + 1];
            cells.push({ from, to, source: line.slice(from, to).trim() });
        }
        return { indent, outer: leading && trailing, cells };
    }

    // 表格文字 → { aligns, rows }；rows[0] 是標題列，不含 |---| 那行。line 是原文的第幾行
    function parse(text) {
        const lines = text.split('\n');
        const rows = [];
        let offset = 0;
        lines.forEach((line, i) => {
            if (i !== 1) rows.push({ ...parseRow(line), line: i, offset, text: line });
            offset += line.length + 1;
        });
        const aligns = parseRow(lines[1] || '').cells.map(c =>
            /^:-*:$/.test(c.source) ? 'center' : c.source.endsWith(':') ? 'right' : c.source.startsWith(':') ? 'left' : '');
        const columns = rows[0].cells.length;
        for (const row of rows) {
            row.cells.length = Math.min(row.cells.length, columns);
            row.sources = Array.from({ length: columns }, (_, c) => row.cells[c] ? row.cells[c].source : '');
        }
        return { aligns, rows, columns };
    }

    // 儲存格內的文字 ↔ 編輯時看到的文字：| 要跳脫，換行只能寫成 <br>
    const toSource = value => value.replace(/\r\n?/g, '\n').trim().replace(/\\\|/g, '|').replace(/\|/g, '\\|').replace(/\n/g, '<br>');
    const toValue = source => source.replace(/\\\|/g, '|');

    const joinRow = (indent, sources) => ' '.repeat(indent) + '| ' + sources.join(' | ') + ' |';

    // 改一格 → 對表格文字的一個取代 { from, to, insert }；只動那一格，其他格的排版不變
    function setCell(text, r, c, source) {
        const row = parse(text).rows[r];
        const cell = row.cells[c];
        if (row.outer && cell) {
            return { from: row.offset + cell.from, to: row.offset + cell.to, insert: source ? ' ' + source + ' ' : '  ' };
        }
        const sources = row.sources.slice();
        sources[c] = source;
        return { from: row.offset, to: row.offset + row.text.length, insert: joinRow(row.indent, sources) };
    }

    // 逐行改寫：edit(sources, 是否為分隔行) 回傳新的儲存格陣列，null＝刪除該行
    function mapLines(text, edit) {
        const columns = parse(text).columns;
        return text.split('\n').map((line, i) => {
            const row = parseRow(line);
            const sources = Array.from({ length: columns }, (_, c) => row.cells[c] ? row.cells[c].source : i === 1 ? '---' : '');
            const next = edit(sources, i === 1, i);
            return next && joinRow(row.indent, next);
        }).filter(line => line !== null).join('\n');
    }

    const addColumn = (text, after) => mapLines(text, (s, rule) => s.toSpliced(after + 1, 0, rule ? '---' : ''));
    const removeColumn = (text, c) => mapLines(text, s => s.toSpliced(c, 1));

    function addRow(text, after) {
        const t = parse(text);
        const lines = text.split('\n');
        const at = after === 0 ? 2 : t.rows[after].line + 1;   // 標題列之後要跳過分隔行
        lines.splice(at, 0, joinRow(t.rows[0].indent, Array(t.columns).fill('')));
        return lines.join('\n');
    }

    function removeRow(text, r) {
        const lines = text.split('\n');
        lines.splice(parse(text).rows[r].line, 1);
        return lines.join('\n');
    }

    return { parse, setCell, addRow, removeRow, addColumn, removeColumn, toSource, toValue };
});
