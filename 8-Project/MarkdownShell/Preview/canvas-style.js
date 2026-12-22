// 畫布右側的樣式面板：圖形的填滿、框線、文字，線條的粗細、線型、走法、箭頭
// 只修改傳入項目的欄位；存檔與重畫由 changed 回呼負責。選預設值時刪除欄位，檔案才不會多出無用的內容
'use strict';

/**
 * @param {{changed: (done: boolean) => void}} options done 為 false 表示還在調整（選色中），只需重畫。
 * @returns {{update: (nodes: object[], edges: object[]) => void}} 傳入可調整的圖形與線條；都沒有時隱藏。
 */
window.createStylePanel = function ({ changed }) {
    const panel = document.getElementById('style-panel');
    const presets = [['1', '紅'], ['2', '橘'], ['3', '黃'], ['4', '綠'], ['5', '青'], ['6', '紫']];
    const svg = content => '<svg viewBox="0 0 24 24">' + content + '</svg>';
    const line = (w, dash) => svg('<path d="M2 12h20" style="stroke-width:' + w + '"' + (dash ? ' stroke-dasharray="' + dash + '"' : '') + '/>');
    const rows = (...widths) => svg(widths.map(([x, w], i) => '<path d="M' + x + ' ' + (6 + i * 6) + 'h' + w + '"/>').join(''));

    function make(tag, className, parent) {
        const el = document.createElement(tag);
        el.className = className;
        parent.append(el);
        return el;
    }

    function row(title) {
        make('div', 'title', panel).textContent = title;
        return make('div', 'row', panel);
    }

    function set(items, key, value) {
        for (const item of items) {
            if (value === undefined) delete item[key];
            else item[key] = value;
        }
    }

    function option(parent, items, key, value, title, html) {
        const b = make('button', items[0][key] === value ? 'active' : '', parent);
        b.title = title;
        b.innerHTML = html;
        b.addEventListener('click', () => { set(items, key, value); changed(true); });
        return b;
    }

    /** choices：[值, 說明, 圖示]；值為 undefined 是預設。 */
    function choose(title, items, key, choices) {
        const parent = row(title);
        for (const c of choices) option(parent, items, key, ...c);
        return parent;
    }

    function colors(title, items, key, none) {
        const parent = row(title), current = items[0][key];
        option(parent, items, key, undefined, '預設', '<div class="swatch"></div>');
        if (none) option(parent, items, key, 'none', none, '<div class="swatch none"></div>');
        for (const [value, name] of presets) option(parent, items, key, value, name, '<div class="swatch c' + value + '"></div>');
        const custom = /^#[0-9a-f]{6}$/i.test(current || '');
        const label = make('label', 'custom' + (custom ? ' active' : ''), parent);
        label.title = '自訂顏色';
        const input = make('input', '', label);
        input.type = 'color';
        input.value = custom ? current : '#4a90d9';
        // 選色中只重畫；關閉選色視窗時才記一筆復原
        input.addEventListener('input', () => { set(items, key, input.value); changed(false); });
        input.addEventListener('change', () => { set(items, key, input.value); changed(true); });
    }

    function lineRows(items, widths) {
        choose('粗細', items, 'lineWidth', widths);
        choose('線型', items, 'dash', [[undefined, '實線', line(2)], ['dashed', '虛線', line(2, '5 4')], ['dotted', '點線', line(3, '0 5')]]);
    }

    function shapeRows(nodes) {
        const framed = nodes.filter(n => n.shape !== 'label');
        if (framed.length) {
            colors('填滿', framed, 'fill', '無填滿');
            colors('框線', framed, 'color');
            lineRows(framed, [[0, '無框線', svg('<path d="m5 5 14 14M19 5 5 19"/>')], [1, '細', line(1)], [undefined, '一般', line(2)], [4, '粗', line(4)], [6, '特粗', line(6)]]);
        }
        const text = row('文字');
        const size = make('select', '', text);
        size.title = '字級';
        const sizes = [12, 14, 15, 18, 24, 32, 48, 64], current = nodes[0].fontSize || 15;
        if (!sizes.includes(current)) sizes.push(current);
        for (const v of sizes) size.add(new Option(v, v, false, v === current));
        size.addEventListener('change', () => { set(nodes, 'fontSize', Number(size.value) === 15 ? undefined : Number(size.value)); changed(true); });
        const bold = !!nodes[0].bold;
        const b = option(text, nodes, 'bold', bold ? undefined : true, '粗體', '<b>B</b>');
        b.classList.toggle('active', bold);
        const align = choose('對齊', nodes, 'align', [['left', '靠左', rows([4, 16], [4, 9], [4, 13])], [undefined, '置中', rows([4, 16], [7, 10], [6, 12])], ['right', '靠右', rows([4, 16], [11, 9], [7, 13])]]);
        for (const c of [['top', '靠上', svg('<path d="M4 4h16M12 20V9M8 13l4-4 4 4"/>')], [undefined, '垂直置中', svg('<path d="M4 12h16M12 3v5M12 21v-5"/>')], ['bottom', '靠下', svg('<path d="M4 20h16M12 4v11M8 11l4 4 4-4"/>')]]) option(align, nodes, 'valign', ...c);
    }

    function edgeRows(edges) {
        colors('線條', edges, 'color');
        lineRows(edges, [[1, '細', line(1)], [undefined, '一般', line(2)], [4, '粗', line(4)], [6, '特粗', line(6)]]);
        choose('走法', edges, 'route', [
            [undefined, '曲線', svg('<path d="M3 19C14 19 10 5 21 5"/>')],
            ['straight', '直線', svg('<path d="M3 19 21 5"/>')],
            ['ortho', '直角折線', svg('<path d="M3 19h9V5h9"/>')]]);
        const ends = row('箭頭');
        const [e] = edges, start = e.fromEnd === 'arrow', end = e.toEnd !== 'none';
        const tail = option(ends, edges, 'fromEnd', start ? undefined : 'arrow', '起點箭頭', svg('<path d="M21 12H4M10 6l-6 6 6 6"/>'));
        const head = option(ends, edges, 'toEnd', end ? 'none' : undefined, '終點箭頭', svg('<path d="M3 12h17M14 6l6 6-6 6"/>'));
        tail.classList.toggle('active', start);
        head.classList.toggle('active', end);
    }

    return {
        update(nodes, edges) {
            panel.hidden = !nodes.length && !edges.length;
            panel.replaceChildren();
            if (nodes.length) shapeRows(nodes);
            if (edges.length) edgeRows(edges);
        }
    };
};
