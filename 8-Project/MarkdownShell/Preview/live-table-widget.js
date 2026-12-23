// 即時編輯的表格：平常顯示排版後的儲存格，點一下就地編輯，每次輸入立即寫回 Markdown 原文
'use strict';

window.LiveTableWidget = (function () {
    const { WidgetType, undo, redo } = window.CM;
    const T = window.LiveTable;

    // 目前表格在文件中的範圍（位置會隨編輯改變，用到時才查）
    function locate(view, dom) {
        const from = view.state.doc.lineAt(view.posAtDOM(dom)).from;
        return { from, to: from + dom.lpText.length };
    }

    // 以最小範圍取代，讓復原與游標位置正常
    function replaceTable(view, dom, next) {
        const { from, to } = locate(view, dom);
        view.dispatch({ changes: { from, to, insert: next }, userEvent: 'input.table' });
    }

    const cellAt = (dom, r, c) => dom.querySelector('[data-r="' + r + '"][data-c="' + c + '"]');
    const position = cell => ({ r: +cell.dataset.r, c: +cell.dataset.c });

    function placeCaret(cell, point) {
        const range = document.createRange();
        range.selectNodeContents(cell);
        range.collapse(false);
        if (point) {
            const hit = document.caretRangeFromPoint(point.x, point.y);
            if (hit && cell.contains(hit.startContainer)) {
                range.setStart(hit.startContainer, hit.startOffset);
                range.collapse(true);
            }
        }
        const selection = getSelection();
        selection.removeAllRanges();
        selection.addRange(range);
    }

    function editCell(cell, point) {
        if (cell.contentEditable !== 'plaintext-only') {
            cell.contentEditable = 'plaintext-only';
            cell.textContent = T.toValue(cell.lpSource);
        }
        cell.focus();
        placeCaret(cell, point);
    }

    function leaveTable(view, dom, below) {
        const { from, to } = locate(view, dom);
        const doc = view.state.doc;
        if (below && to >= doc.length) view.dispatch({ changes: { from: doc.length, insert: '\n' }, selection: { anchor: doc.length + 1 }, scrollIntoView: true });
        else if (below || from > 0) view.dispatch({ selection: { anchor: below ? to + 1 : from - 1 }, scrollIntoView: true });
        view.focus();
    }

    function onKeydown(view, dom, e) {
        const cell = e.target.closest('[data-r]');
        if (!cell || e.isComposing || e.keyCode === 229) return;   // 輸入法選字中的 Enter／方向鍵不處理
        const { r, c } = position(cell);
        const t = T.parse(dom.lpText);
        const go = (row, col) => editCell(cellAt(dom, row, col));
        const key = e.key.toLowerCase();
        if ((e.ctrlKey || e.metaKey) && (key === 'z' || key === 'y')) {
            (key === 'y' || e.shiftKey ? redo : undo)(view);
            if (!dom.isConnected) view.focus();   // 整個表格被復原掉
        } else if (e.ctrlKey || e.altKey || e.metaKey) {
            return;
        } else if (key === 'tab') {
            const next = r * t.columns + c + (e.shiftKey ? -1 : 1);
            if (next < 0) leaveTable(view, dom, false);
            else {
                if (next >= t.rows.length * t.columns) replaceTable(view, dom, T.addRow(dom.lpText, r));
                go(Math.floor(next / t.columns), next % t.columns);
            }
        } else if (key === 'enter' && !e.shiftKey) {
            if (r + 1 >= t.rows.length) replaceTable(view, dom, T.addRow(dom.lpText, r));
            go(r + 1, c);
        } else if (key === 'arrowdown' || key === 'arrowup') {
            const next = r + (key === 'arrowdown' ? 1 : -1);
            if (cell.textContent.includes('\n')) return;
            if (next < 0 || next >= t.rows.length) leaveTable(view, dom, next > 0);
            else go(next, c);
        } else if (key === 'escape') {
            leaveTable(view, dom, true);
        } else if (key === 'backspace' && !cell.textContent) {
            // 空白的整列／整欄：在其中的空格按 Backspace 刪除
            if (r > 0 && t.rows[r].sources.every(s => !s)) {
                replaceTable(view, dom, T.removeRow(dom.lpText, r));
                go(r - 1, c);
            } else if (t.columns > 1 && t.rows.every(row => !row.sources[c])) {
                replaceTable(view, dom, T.removeColumn(dom.lpText, c));
                go(r, Math.max(0, c - 1));
            }
        } else {
            return;
        }
        e.preventDefault();
    }

    function onInput(view, dom, e) {
        const cell = e.target.closest('[data-r]');
        if (!cell) return;
        const source = T.toSource(cell.textContent);
        if (source === cell.lpSource) return;
        const { r, c } = position(cell);
        const change = T.setCell(dom.lpText, r, c, source);
        const { from } = locate(view, dom);
        cell.lpSource = source;
        view.dispatch({ changes: { from: from + change.from, to: from + change.to, insert: change.insert }, userEvent: 'input.type' });
    }

    function showCell(cell, source, renderInline) {
        cell.lpSource = source;
        cell.contentEditable = 'inherit';
        renderInline(cell, T.toValue(source));
    }

    // 內容改變時更新既有的 DOM；正在編輯的那一格不重畫，游標與輸入法才不會中斷
    function sync(dom, text, renderInline, force) {
        const t = T.parse(text);
        dom.lpText = text;
        const table = dom.querySelector('table');
        const active = dom.contains(document.activeElement) && document.activeElement.closest('[data-r]');
        const sameShape = table.rows.length === t.rows.length && table.rows[0] && table.rows[0].cells.length === t.columns;
        if (!sameShape) {
            const head = document.createElement('thead'), body = document.createElement('tbody');
            t.rows.forEach((row, r) => {
                const tr = (r === 0 ? head : body).appendChild(document.createElement('tr'));
                row.sources.forEach((_, c) => {
                    const cell = tr.appendChild(document.createElement(r === 0 ? 'th' : 'td'));
                    cell.dataset.r = r;
                    cell.dataset.c = c;
                });
            });
            table.replaceChildren(head, body);
        }
        t.rows.forEach((row, r) => row.sources.forEach((source, c) => {
            const cell = cellAt(dom, r, c);
            cell.style.textAlign = t.aligns[c] || '';
            if (cell === document.activeElement) {
                if (cell.lpSource === source) return;
                cell.lpSource = source;   // 復原／重做、外部修改
                cell.textContent = T.toValue(source);
                placeCaret(cell);
            } else if (force || cell.lpSource !== source) {
                showCell(cell, source, renderInline);
            }
        }));
        // 列或欄的數量改變時儲存格是重建的：焦點留在原來的位置
        if (!sameShape && active) {
            const { r, c } = position(active);
            editCell(cellAt(dom, Math.min(r, t.rows.length - 1), Math.min(c, t.columns - 1)));
        }
    }

    function button(className, text, title, action) {
        const b = document.createElement('button');
        b.type = 'button';
        b.className = className;
        b.textContent = text;
        b.title = title;
        b.tabIndex = -1;
        b.addEventListener('mousedown', e => e.preventDefault());
        b.addEventListener('click', action);
        return b;
    }

    class TableWidget extends WidgetType {
        constructor(text, version, renderInline) {
            super();
            this.text = text;
            this.version = version;   // 嵌入圖片的網址改變時要重畫
            this.renderInline = renderInline;
        }

        eq(other) {
            return other.text === this.text && other.version === this.version;
        }

        toDOM(view) {
            const dom = document.createElement('div');
            dom.className = 'lp-block lp-table';
            const frame = dom.appendChild(document.createElement('div'));
            frame.className = 'lp-table-frame';
            frame.appendChild(document.createElement('table'));
            const renderInline = this.renderInline;
            frame.append(
                button('lp-add-column', '+', '新增欄', () => {
                    const columns = T.parse(dom.lpText).columns;
                    replaceTable(view, dom, T.addColumn(dom.lpText, columns - 1));
                    editCell(cellAt(dom, 0, columns));
                }),
                button('lp-add-row', '+', '新增列', () => {
                    const rows = T.parse(dom.lpText).rows.length;
                    replaceTable(view, dom, T.addRow(dom.lpText, rows - 1));
                    editCell(cellAt(dom, rows, 0));
                }),
                button('lp-table-source', '</>', '編輯表格原始碼', () => {
                    view.dispatch({ selection: { anchor: locate(view, dom).from } });
                    view.focus();
                }));
            sync(dom, this.text, renderInline, true);

            dom.addEventListener('mousedown', e => {
                const cell = e.target.closest('[data-r]');
                if (!cell || e.button !== 0 || e.target.closest('a')) return;
                if (cell.contentEditable === 'plaintext-only') return;
                e.preventDefault();
                editCell(cell, { x: e.clientX, y: e.clientY });
            });
            dom.addEventListener('focusout', e => {
                const cell = e.target.closest('[data-r]');
                if (cell && document.hasFocus()) showCell(cell, cell.lpSource, renderInline);
            });
            dom.addEventListener('input', e => onInput(view, dom, e));
            dom.addEventListener('keydown', e => onKeydown(view, dom, e));
            dom.lpResize = new ResizeObserver(() => view.requestMeasure());
            dom.lpResize.observe(dom);
            return dom;
        }

        updateDOM(dom, view, from) {
            if (!dom.lpText) return false;
            sync(dom, this.text, this.renderInline, !from || from.version !== this.version);
            return true;
        }

        destroy(dom) {
            if (dom.lpResize) dom.lpResize.disconnect();
        }

        ignoreEvent() {
            return true;
        }
    }

    // 用方向鍵從文字移進表格：進入第一列或最後一列的第一格；dom 不在畫面上回傳 false
    function enter(view, from, last) {
        for (const dom of view.contentDOM.querySelectorAll('.lp-table')) {
            if (locate(view, dom).from !== from) continue;
            const cell = cellAt(dom, last ? T.parse(dom.lpText).rows.length - 1 : 0, 0);
            editCell(cell);
            cell.scrollIntoView({ block: 'nearest' });
            return true;
        }
        return false;
    }

    return { TableWidget, enter, editCell };
})();
