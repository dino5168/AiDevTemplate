// 即時編輯的拖放：拖曳中的插入點、把文字插在指定位置。拖放由主程式接收（PreviewDrop.cpp），這裡只處理位置
'use strict';

window.LiveDrop = (function () {
    const D = window.LiveDecorations;
    let cursor = null;   // 顯示插入點的直線

    // 放在 point（視窗座標）時要插入的位置：表格儲存格，或文件中的位置；
    // 整塊顯示的內容（圖表、表格框線等）不能從中間插入，改放在它後面另起一段
    function targetAt(view, point) {
        const el = document.elementFromPoint(point.x, point.y);
        const cell = el && el.closest('.lp-table [data-r]');
        if (cell) return { cell };
        const pos = view.posAtCoords(point, false);
        const block = D.blocksOf(view.state).find(b => pos >= b.from && pos <= b.to);
        return block ? { pos: block.to, block } : { pos };
    }

    function showCursor(view, point) {
        const target = point && targetAt(view, point);
        const rect = target && (target.cell ? target.cell.getBoundingClientRect() : view.coordsAtPos(target.pos));
        if (!rect) {
            if (cursor) cursor.hidden = true;
            return;
        }
        if (!cursor) {
            cursor = document.getElementById('live').appendChild(document.createElement('div'));
            cursor.className = 'lp-drop-cursor';
        }
        cursor.hidden = false;
        cursor.style.left = rect.left + 'px';
        cursor.style.top = rect.top + 'px';
        cursor.style.height = (rect.bottom - rect.top) + 'px';
    }

    function insertAt(view, text, point) {
        const target = targetAt(view, point);
        if (target.cell) {
            window.LiveTableWidget.editCell(target.cell, point);
            document.execCommand('insertText', false, text);   // 觸發 input，由表格寫回原文
            return;
        }
        const insert = target.block ? '\n\n' + text : text;
        view.dispatch({
            changes: { from: target.pos, insert }, selection: { anchor: target.pos + insert.length },
            userEvent: 'input.drop', scrollIntoView: true
        });
        view.focus();
    }

    return { showCursor, insertAt };
})();
