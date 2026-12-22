// 畫布的資料與幾何（JSON Canvas 1.0，https://jsoncanvas.org/）：純邏輯，不碰 DOM，可在 Node 直接測試
'use strict';

(function (root) {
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
            const ok = e && ['id', 'fromNode', 'toNode'].every(k => typeof e[k] === 'string');
            if (!ok) throw new Error('第 ' + (i + 1) + ' 條連線缺少 id、fromNode 或 toNode');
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

    function anchor(node, side) {
        const [nx, ny] = Normal[side];
        return { x: node.x + node.width * (1 + nx) / 2, y: node.y + node.height * (1 + ny) / 2 };
    }

    function nearestSide(node, point) {
        const distance = side => {
            const a = anchor(node, side);
            return Math.hypot(a.x - point.x, a.y - point.y);
        };
        return Sides.reduce((best, side) => distance(side) < distance(best) ? side : best);
    }

    function center(node) {
        return { x: node.x + node.width / 2, y: node.y + node.height / 2 };
    }

    /** 連線曲線：路徑、中點（放標籤）、兩端箭頭。side 為終點所在的邊。 */
    function curve(p1, side1, p2, side2) {
        const [ax, ay] = Normal[side1], [bx, by] = Normal[side2];
        const reach = Math.min(200, Math.max(30, Math.hypot(p2.x - p1.x, p2.y - p1.y) / 2));
        const c1 = { x: p1.x + ax * reach, y: p1.y + ay * reach };
        const c2 = { x: p2.x + bx * reach, y: p2.y + by * reach };
        const mid = k => (p1[k] + 3 * c1[k] + 3 * c2[k] + p2[k]) / 8;
        const arrow = (p, [nx, ny]) => 'M' + p.x + ' ' + p.y
            + 'L' + (p.x + nx * 12 - ny * 6) + ' ' + (p.y + ny * 12 + nx * 6)
            + 'L' + (p.x + nx * 12 + ny * 6) + ' ' + (p.y + ny * 12 - nx * 6) + 'Z';
        return {
            path: 'M' + p1.x + ' ' + p1.y + 'C' + c1.x + ' ' + c1.y + ' ' + c2.x + ' ' + c2.y + ' ' + p2.x + ' ' + p2.y,
            mid: { x: mid('x'), y: mid('y') },
            startArrow: arrow(p1, Normal[side1]),
            endArrow: arrow(p2, Normal[side2])
        };
    }

    /** 兩個節點間的連線；檔案沒有指定邊時（規格允許）取最接近對方的邊。 */
    function edgeCurve(edge, from, to) {
        const s1 = Normal[edge.fromSide] ? edge.fromSide : nearestSide(from, center(to));
        const s2 = Normal[edge.toSide] ? edge.toSide : nearestSide(to, center(from));
        return curve(anchor(from, s1), s1, anchor(to, s2), s2);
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

    /** 移動 ids 時要一起移動的節點：本身，加上群組框內的所有節點。 */
    function withGroupContents(doc, ids) {
        const result = new Set(ids);
        for (const g of doc.nodes) {
            if (g.type !== 'group' || !ids.has(g.id)) continue;
            for (const n of doc.nodes) if (n !== g && contains(g, n)) result.add(n.id);
        }
        return result;
    }

    const api = { Sides, Normal, parse, serialize, newId, anchor, nearestSide, center, curve, edgeCurve, bounds, contains, intersects, withGroupContents };
    if (typeof module !== 'undefined') module.exports = api;
    else root.CanvasModel = api;
})(typeof window !== 'undefined' ? window : globalThis);
