// 畫布的資料與幾何（JSON Canvas 1.0，https://jsoncanvas.org/）：純邏輯，不碰 DOM，可在 Node 直接測試
'use strict';

(function (root) {
    const Shapes = typeof module !== 'undefined' ? require('./canvas-shapes.js') : root.CanvasShapes;
    const Sides = ['top', 'right', 'bottom', 'left'];
    const Normal = { top: [0, -1], right: [1, 0], bottom: [0, 1], left: [-1, 0] };

    /**
     * 解析 .canvas 文字；不認識的欄位原樣保留，存檔時不會遺失。
     * @param {string} text 檔案內容；空白視為空畫布。
     * @returns {{nodes: object[], edges: object[], extra: object}}
     * @throws {Error} 不是合法的 JSON Canvas（訊息可直接給使用者看）。
     */
    function parse(text) {
        if (!text.trim()) return { nodes: [], edges: [], extra: {} };
        let data;
        try {
            data = JSON.parse(text);
        } catch (e) {
            throw new Error('JSON 格式錯誤：' + e.message);
        }
        if (!data || typeof data !== 'object' || Array.isArray(data)) throw new Error('最外層必須是物件');
        const { nodes = [], edges = [], ...extra } = data;
        if (!Array.isArray(nodes) || !Array.isArray(edges)) throw new Error('nodes 與 edges 必須是陣列');
        const ids = new Set();
        nodes.forEach((n, i) => {
            const ok = n && typeof n.id === 'string' && ['x', 'y', 'width', 'height'].every(k => Number.isFinite(n[k]));
            if (!ok) throw new Error('第 ' + (i + 1) + ' 個節點缺少 id、x、y、width 或 height');
            if (ids.has(n.id)) throw new Error('節點 id 重複：' + n.id);
            ids.add(n.id);
        });
        edges.forEach((e, i) => {
            const point = p => p && Number.isFinite(p.x) && Number.isFinite(p.y);
            const end = k => e[k + 'Point'] === undefined ? typeof e[k + 'Node'] === 'string' : point(e[k + 'Point']);
            const ok = e && typeof e.id === 'string' && end('from') && end('to');
            if (!ok) throw new Error('第 ' + (i + 1) + ' 條連線缺少 id，或端點不完整（fromNode／fromPoint、toNode／toPoint）');
            if (ids.has(e.id)) throw new Error('連線 id 重複：' + e.id);
            ids.add(e.id);
        });
        return { nodes, edges, extra };
    }

    /** 輸出與 Obsidian 相同的排版（一個節點一行），版本控制的差異才好讀。 */
    function serialize(doc) {
        const list = items => items.length ? '[\n' + items.map(i => '\t\t' + JSON.stringify(i)).join(',\n') + '\n\t]' : '[]';
        let out = '{\n\t"nodes":' + list(doc.nodes) + ',\n\t"edges":' + list(doc.edges);
        for (const [key, value] of Object.entries(doc.extra)) out += ',\n\t' + JSON.stringify(key) + ':' + JSON.stringify(value);
        return out + '\n}';
    }

    function newId() {
        return Array.from(crypto.getRandomValues(new Uint8Array(8)), b => b.toString(16).padStart(2, '0')).join('');
    }

    const validAt = at => Number.isFinite(at) && at >= 0 && at <= 1;

    /** 連接點的座標；at 是沿該邊的比例，省略或無效時為該邊的中點。 */
    function anchor(node, side, at) {
        if (validAt(at)) {
            const p = Shapes.edgePoint(node, side, at);
            return { x: node.x + p.x, y: node.y + p.y };
        }
        const [nx, ny] = Normal[side], shape = Shapes.of(node);
        const [fx, fy] = shape && shape.ports && shape.ports[side] || [(1 + nx) / 2, (1 + ny) / 2];
        return { x: node.x + node.width * fx, y: node.y + node.height * fy };
    }

    function nearestSide(node, point) {
        const distance = side => {
            const a = anchor(node, side);
            return Math.hypot(a.x - point.x, a.y - point.y);
        };
        return Sides.reduce((best, side) => distance(side) < distance(best) ? side : best);
    }

    /** 離 point 最近且在 reach 內的連接點 { side, at }；都不夠近時為最近一邊的中點 { side }。 */
    function nearestPort(node, point, reach) {
        let best = null, distance = reach;
        for (const port of Shapes.ports(node)) {
            const a = anchor(node, port.side, port.at), d = Math.hypot(a.x - point.x, a.y - point.y);
            if (d > distance || (best && d === distance)) continue;
            best = port;
            distance = d;
        }
        return best || { side: nearestSide(node, point) };
    }

    /** 線離開連接點的方向。角落與斜邊上的點同時面向兩邊，取較朝向 toward 的一邊；其他點就是 side。 */
    function exitSide(node, side, at, toward) {
        if (!validAt(at) || at === 0.5) return side;
        const across = side === 'top' || side === 'bottom';
        const other = across ? (at < 0.5 ? 'left' : 'right') : (at < 0.5 ? 'top' : 'bottom');
        const p = Shapes.edgePoint(node, side, at);
        const q = Shapes.edgePoint(node, other, across ? p.y / node.height : p.x / node.width);
        if (Math.hypot(p.x - q.x, p.y - q.y) > 0.5) return side;
        const facing = s => Normal[s][0] * (toward.x - node.x - p.x) + Normal[s][1] * (toward.y - node.y - p.y);
        return facing(other) > facing(side) ? other : side;
    }

    function center(node) {
        return { x: node.x + node.width / 2, y: node.y + node.height / 2 };
    }

    function bounds(nodes) {
        if (!nodes.length) return null;
        const x = Math.min(...nodes.map(n => n.x)), y = Math.min(...nodes.map(n => n.y));
        return {
            x, y,
            width: Math.max(...nodes.map(n => n.x + n.width)) - x,
            height: Math.max(...nodes.map(n => n.y + n.height)) - y
        };
    }

    function contains(outer, n) {
        return n.x >= outer.x && n.y >= outer.y && n.x + n.width <= outer.x + outer.width && n.y + n.height <= outer.y + outer.height;
    }

    function intersects(a, b) {
        return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
    }

    /** 移動 ids 時要一起移動的節點：本身，加上群組框內的所有節點與獨立的線。 */
    function withGroupContents(doc, ids) {
        const result = new Set(ids);
        for (const g of doc.nodes) {
            if (g.type !== 'group' || !ids.has(g.id)) continue;
            for (const n of doc.nodes) if (n !== g && contains(g, n)) result.add(n.id);
            for (const e of doc.edges) {
                const free = [e.fromPoint, e.toPoint].filter(Boolean);
                if (free.length && free.every(p => contains(g, { ...p, width: 0, height: 0 }))) result.add(e.id);
            }
        }
        return result;
    }

    /** 匯出 PNG 的倍率：預設兩倍清晰度；太大的畫布降低倍率，避免超過繪圖引擎的邊長上限或耗盡記憶體。 */
    function exportScale(width, height) {
        const MaxSide = 16000, MaxPixels = 100e6;
        return Math.min(2, MaxSide / width, MaxSide / height, Math.sqrt(MaxPixels / (width * height)));
    }

    const api = { exportScale, Sides, Normal, parse, serialize, newId, anchor, nearestSide, nearestPort, exitSide, center, bounds, contains, intersects, withGroupContents };
    if (typeof module !== 'undefined') module.exports = api;
    else root.CanvasModel = api;
})(typeof window !== 'undefined' ? window : globalThis);
