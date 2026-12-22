// 畫布的繪製：把 store.doc 畫成 DOM／SVG、平移縮放。不處理輸入，也不修改文件內容
'use strict';

/**
 * @param {{doc: object, selection: Set<string>, view: {x: number, y: number, s: number}, info: (file: string) => object|null}} store
 */
window.createCanvasView = function (store) {
    const M = window.CanvasModel;
    const { renderInto } = window.ShellMarkdown;
    const $ = id => document.getElementById(id);
    const viewport = $('viewport'), world = $('world'), groups = $('groups'), nodes = $('nodes'), edges = $('edges'), labels = $('labels');
    const nodeElements = new Map();   // id -> { el, body, name, drawn }
    const edgeElements = new Map();   // id -> { el, line, hit, start, end, label }

    function make(tag, className, parent) {
        const el = document.createElement(tag);
        if (className) el.className = className;
        if (parent) parent.append(el);
        return el;
    }

    function makeSvg(className, parent) {
        const el = document.createElementNS('http://www.w3.org/2000/svg', 'path');
        el.setAttribute('class', className);
        parent.append(el);
        return el;
    }

    // "1"～"6" 是預設色，其他是 #rrggbb
    function applyColor(el, color) {
        for (let i = 1; i <= 6; i++) el.classList.toggle('c' + i, color === String(i));
        if (/^#[0-9a-f]{3,8}$/i.test(color || '')) el.style.setProperty('--c', color);
        else el.style.removeProperty('--c');
    }

    function fileName(path) {
        return path.split('/').pop();
    }

    function plain(body, title, detail) {
        body.className = 'body plain';
        const b = make('b');
        b.textContent = title;
        body.replaceChildren(b, detail);
    }

    // ----- 節點內容 -----
    function contentKey(n) {
        if (n.type === 'text') return 't' + n.text;
        if (n.type === 'file') return 'f' + n.file + JSON.stringify(store.info(n.file));
        if (n.type === 'link') return 'l' + n.url;
        return n.type;
    }

    function drawContent(n, body) {
        if (n.type === 'text') {
            body.className = 'body markdown-body';
            renderInto(body, String(n.text || ''), store.textContext);
        } else if (n.type === 'link') {
            const a = make('a');
            a.href = a.textContent = String(n.url || '');
            plain(body, '網址', a);
        } else if (n.type === 'file') {
            const info = store.info(n.file);
            if (!info) plain(body, fileName(n.file), '讀取中…');
            else if (info.kind === 'markdown') {
                body.className = 'body markdown-body';
                renderInto(body, info.text, info);
            } else if (info.kind === 'image') {
                body.className = 'body picture';
                const img = make('img');
                img.src = info.url;
                body.replaceChildren(img);
            } else if (info.kind === 'missing') plain(body, fileName(n.file), '找不到檔案：' + n.file);
            else plain(body, fileName(n.file), '雙擊開啟');
        } else if (n.type !== 'group') {
            plain(body, '不支援的卡片', String(n.type));
        }
    }

    function createNode(n) {
        const el = make('div', 'node ' + (n.type === 'group' ? 'group' : 'card'));
        el.dataset.id = n.id;
        const frame = make('div', 'frame', el);
        const body = make('div', 'body', frame);
        const name = n.type === 'group' || n.type === 'file' ? make('div', 'name', el) : null;
        for (const h of ['n', 's', 'w', 'e', 'nw', 'ne', 'sw', 'se']) make('div', 'rs ' + h, el).dataset.resize = h;
        for (const s of M.Sides) make('div', 'port ' + s, el).dataset.side = s;
        return { el, frame, body, name, drawn: null };
    }

    function placeNode(n) {
        const { style } = nodeElements.get(n.id).el;
        style.left = n.x + 'px';
        style.top = n.y + 'px';
        style.width = n.width + 'px';
        style.height = n.height + 'px';
    }

    function updateNode(n) {
        const item = nodeElements.get(n.id);
        placeNode(n);
        applyColor(item.el, n.color);
        if (item.name) item.name.textContent = n.type === 'group' ? (n.label || '') : fileName(n.file || '') + (n.subpath || '');
        const key = contentKey(n);
        if (key !== item.drawn) {
            item.drawn = key;
            drawContent(n, item.body);
        }
    }

    // ----- 連線 -----
    function createEdge(e) {
        const el = document.createElementNS('http://www.w3.org/2000/svg', 'g');
        el.dataset.id = e.id;
        edges.append(el);
        const item = { el, line: makeSvg('line', el), start: makeSvg('head', el), end: makeSvg('head', el), hit: makeSvg('hit', el), label: null };
        el.classList.add('edge');
        return item;
    }

    function updateEdge(e, byId) {
        const item = edgeElements.get(e.id);
        const from = byId.get(e.fromNode), to = byId.get(e.toNode);
        const visible = !!(from && to);
        item.el.style.display = visible ? '' : 'none';
        if (item.label) item.label.hidden = !visible;
        if (!visible) return;
        const c = M.edgeCurve(e, from, to);
        item.line.setAttribute('d', c.path);
        item.hit.setAttribute('d', c.path);
        // 規格預設：起點沒有箭頭、終點有
        item.start.setAttribute('d', e.fromEnd === 'arrow' ? c.startArrow : '');
        item.end.setAttribute('d', e.toEnd === 'none' ? '' : c.endArrow);
        applyColor(item.el, e.color);
        if (e.label && !item.label) {
            item.label = make('div', 'edge-label', labels);
            item.label.dataset.id = e.id;
        } else if (!e.label && item.label) {
            item.label.remove();
            item.label = null;
        }
        if (item.label) {
            if (item.label.textContent !== e.label) item.label.textContent = e.label;
            item.label.style.left = c.mid.x + 'px';
            item.label.style.top = c.mid.y + 'px';
        }
    }

    function updateEdges(movedIds) {
        const byId = new Map(store.doc.nodes.map(n => [n.id, n]));
        for (const e of store.doc.edges) {
            if (!movedIds || movedIds.has(e.fromNode) || movedIds.has(e.toNode)) updateEdge(e, byId);
        }
    }

    // ----- 整體 -----
    function drop(map, keep) {
        for (const [id, item] of map) {
            if (keep.has(id)) continue;
            item.el.remove();
            if (item.label) item.label.remove();
            map.delete(id);
        }
    }

    function render() {
        const { doc } = store;
        drop(nodeElements, new Set(doc.nodes.map(n => n.id)));
        drop(edgeElements, new Set(doc.edges.map(e => e.id)));
        const order = new Map([[groups, []], [nodes, []]]);
        for (const n of doc.nodes) {
            if (!nodeElements.has(n.id)) nodeElements.set(n.id, createNode(n));
            order.get(n.type === 'group' ? groups : nodes).push(nodeElements.get(n.id).el);
        }
        // 陣列順序就是疊放順序；順序沒變時不重排，避免捲動位置與焦點遺失
        for (const [layer, list] of order) {
            if (list.length !== layer.children.length || list.some((el, i) => layer.children[i] !== el)) layer.replaceChildren(...list);
        }
        doc.nodes.forEach(updateNode);
        for (const e of doc.edges) if (!edgeElements.has(e.id)) edgeElements.set(e.id, createEdge(e));
        updateEdges();
        renderSelection();
        $('hint').hidden = doc.nodes.length > 0;
    }

    function renderSelection() {
        for (const map of [nodeElements, edgeElements]) {
            for (const [id, { el, body }] of map) {
                const selected = store.selection.has(id);
                if (!selected && body && el.classList.contains('selected')) body.scrollTop = 0;
                el.classList.toggle('selected', selected);
            }
        }
    }

    // 深淺色或圖表設定改變：內容全部重畫
    function redrawContent() {
        nodeElements.forEach(item => { item.drawn = null; });
        store.doc.nodes.forEach(updateNode);
    }

    // 換文件：同一個 id 在另一份畫布可能是不同內容，全部重建
    function reset() {
        drop(nodeElements, new Set());
        drop(edgeElements, new Set());
    }

    function applyView() {
        const { x, y, s } = store.view;
        world.style.transform = 'translate(' + x + 'px,' + y + 'px) scale(' + s + ')';
        world.style.setProperty('--inv', 1 / s);
        let grid = 20 * s;
        while (grid < 14) grid *= 4;   // 縮很小時放大格距，避免變成一片雜點
        viewport.style.backgroundSize = grid + 'px ' + grid + 'px';
        viewport.style.backgroundPosition = (x - grid / 2) + 'px ' + (y - grid / 2) + 'px';
    }

    function toWorld(clientX, clientY) {
        const { x, y, s } = store.view;
        return { x: (clientX - x) / s, y: (clientY - y) / s };
    }

    function zoomAt(clientX, clientY, scale) {
        const p = toWorld(clientX, clientY);
        const s = Math.min(4, Math.max(0.05, scale));
        store.view = { s, x: clientX - p.x * s, y: clientY - p.y * s };
        applyView();
    }

    /** 把範圍放進視窗；null 時回到原點。視窗還沒有大小（分頁隱藏中）時回傳 false。 */
    function fit(box) {
        const w = viewport.clientWidth, h = viewport.clientHeight;
        if (!w || !h) return false;
        if (!box) {
            store.view = { x: w / 2, y: h / 2, s: 1 };
        } else {
            const s = Math.min(1, Math.max(0.05, Math.min((w - 120) / box.width, (h - 140) / box.height)));
            store.view = { s, x: w / 2 - (box.x + box.width / 2) * s, y: h / 2 - (box.y + box.height / 2) * s };
        }
        applyView();
        return true;
    }

    /** 拉線時的暫時連線；null 移除。 */
    let draft = null;
    function showDraft(curve) {
        if (!curve) {
            if (draft) draft.el.remove();
            draft = null;
            return;
        }
        if (!draft) {
            draft = createEdge({ id: '' });
            draft.hit.remove();
        }
        draft.line.setAttribute('d', curve.path);
        draft.end.setAttribute('d', curve.endArrow);
    }

    return {
        viewport, render, renderSelection, redrawContent, reset, updateNode, placeNode, updateEdges, applyView, toWorld, zoomAt, fit, showDraft, applyColor,
        node: id => nodeElements.get(id),
        edge: id => edgeElements.get(id),
        edgeMid(e) {
            const byId = new Map(store.doc.nodes.map(n => [n.id, n]));
            return M.edgeCurve(e, byId.get(e.fromNode), byId.get(e.toNode)).mid;
        }
    };
};
