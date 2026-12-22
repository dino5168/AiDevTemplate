// 畫布的連線：端點（連在節點上或獨立的座標）、走法（曲線／直線／直角折線）、箭頭。純邏輯，不碰 DOM
// 獨立端點以 fromPoint／toPoint: { x, y } 取代 fromNode／toNode；不在邊中點的連接點以 fromAt／toAt 記沿該邊的比例（0～1）
'use strict';

(function (root) {
    const M = typeof module !== 'undefined' ? require('./canvas-model.js') : root.CanvasModel;
    const { Normal } = M;
    const DefaultWidth = 2.5;
    const Ends = ['from', 'to'];

    const width = edge => Number.isFinite(edge.lineWidth) ? Math.min(20, Math.max(0.5, edge.lineWidth)) : DefaultWidth;
    const unit = (a, b) => {
        const d = Math.hypot(b.x - a.x, b.y - a.y) || 1;
        return [(b.x - a.x) / d, (b.y - a.y) / d];
    };

    function facing(from, to) {
        const dx = to.x - from.x, dy = to.y - from.y;
        if (Math.abs(dx) >= Math.abs(dy)) return dx >= 0 ? 'right' : 'left';
        return dy >= 0 ? 'bottom' : 'top';
    }

    /** 直角折線的轉折點（含兩端）；兩端先沿所在的邊走出一小段再轉彎。 */
    function orthoPoints(p1, s1, p2, s2) {
        const n1 = Normal[s1], n2 = Normal[s2];
        const stub = Math.min(20, Math.max(Math.abs(p2.x - p1.x), Math.abs(p2.y - p1.y)) / 4);
        const a = { x: p1.x + n1[0] * stub, y: p1.y + n1[1] * stub };
        const b = { x: p2.x + n2[0] * stub, y: p2.y + n2[1] * stub };
        const k = n1[0] ? 'x' : 'y', o = n1[0] ? 'y' : 'x';   // k：起點前進的軸
        const d1 = n1[0] || n1[1], d2 = n2[0] || n2[1];
        const at = (kv, ov) => ({ [k]: kv, [o]: ov });
        let middle;
        if (!!n1[0] === !!n2[0]) {
            if (d1 === d2) {
                const far = d1 > 0 ? Math.max(a[k], b[k]) : Math.min(a[k], b[k]);
                middle = [at(far, a[o]), at(far, b[o])];
            } else if ((b[k] - a[k]) * d1 >= 0) {
                const half = (a[k] + b[k]) / 2;
                middle = [at(half, a[o]), at(half, b[o])];
            } else {
                const half = (a[o] + b[o]) / 2;
                middle = [at(a[k], half), at(b[k], half)];
            }
        } else {
            const direct = (b[k] - a[k]) * d1 >= 0 && (a[o] - b[o]) * d2 >= 0;
            middle = [direct ? at(b[k], a[o]) : at(a[k], b[o])];
        }
        // 去掉重複與同一直線上的點
        const result = [];
        for (const p of [p1, a, ...middle, b, p2]) {
            const last = result[result.length - 1], before = result[result.length - 2];
            if (last && last.x === p.x && last.y === p.y) continue;
            if (before && ((before.x === last.x && last.x === p.x) || (before.y === last.y && last.y === p.y))) result.pop();
            result.push(p);
        }
        return result;
    }

    function halfway(points) {
        const lengths = points.slice(1).map((p, i) => Math.hypot(p.x - points[i].x, p.y - points[i].y));
        let rest = lengths.reduce((sum, v) => sum + v, 0) / 2;
        for (let i = 0; i < lengths.length; i++) {
            if (rest <= lengths[i] && lengths[i]) {
                const t = rest / lengths[i];
                return { x: points[i].x + (points[i + 1].x - points[i].x) * t, y: points[i].y + (points[i + 1].y - points[i].y) * t };
            }
            rest -= lengths[i];
        }
        return points[0];
    }

    /**
     * 畫一條線。edge 只看 route、lineWidth、fromEnd、toEnd。
     * @returns {{path: string, mid: object, startArrow: string, endArrow: string, p1: object, p2: object}}
     */
    function draw(edge, p1, s1, p2, s2) {
        const w = width(edge), size = 12 * Math.max(1, w / DefaultWidth);
        const start = edge.fromEnd === 'arrow', end = edge.toEnd !== 'none';
        const points = edge.route === 'straight' ? [p1, p2] : edge.route === 'ortho' ? orthoPoints(p1, s1, p2, s2) : null;
        // 箭頭尖端往線身的方向
        const back1 = points ? unit(points[0], points[1] || p2) : Normal[s1];
        const back2 = points ? unit(points[points.length - 1], points[points.length - 2] || p1) : Normal[s2];
        // 粗線要縮短，否則方形的線端會超出箭頭尖端
        const trim = (p, [nx, ny], on) => on && w > 3 ? { x: p.x + nx * size * 0.7, y: p.y + ny * size * 0.7 } : p;
        const q1 = trim(p1, back1, start), q2 = trim(p2, back2, end);
        const arrow = (p, [nx, ny]) => 'M' + p.x + ' ' + p.y
            + 'L' + (p.x + nx * size - ny * size / 2) + ' ' + (p.y + ny * size + nx * size / 2)
            + 'L' + (p.x + nx * size + ny * size / 2) + ' ' + (p.y + ny * size - nx * size / 2) + 'Z';
        const result = { p1, p2, startArrow: start ? arrow(p1, back1) : '', endArrow: end ? arrow(p2, back2) : '' };
        if (points) {
            const drawn = points.length > 1 ? [q1, ...points.slice(1, -1), q2] : [q1, q2];
            return { ...result, path: 'M' + drawn.map(p => p.x + ' ' + p.y).join('L'), mid: halfway(points) };
        }
        const reach = Math.min(200, Math.max(30, Math.hypot(p2.x - p1.x, p2.y - p1.y) / 2));
        const c1 = { x: p1.x + back1[0] * reach, y: p1.y + back1[1] * reach };
        const c2 = { x: p2.x + back2[0] * reach, y: p2.y + back2[1] * reach };
        const mid = k => (p1[k] + 3 * c1[k] + 3 * c2[k] + p2[k]) / 8;
        return {
            ...result,
            path: 'M' + q1.x + ' ' + q1.y + 'C' + c1.x + ' ' + c1.y + ' ' + c2.x + ' ' + c2.y + ' ' + q2.x + ' ' + q2.y,
            mid: { x: mid('x'), y: mid('y') }
        };
    }

    /**
     * 一條連線的圖形。沒有指定邊（規格允許）時取最接近對方的邊；獨立端點沒有指定方向時朝向對方。
     * @param {Map<string, object>} byId 節點 id -> 節點
     * @returns {object|null} 連到不存在的節點時為 null。
     */
    function geometry(edge, byId) {
        const nodes = Ends.map(end => edge[end + 'Point'] ? null : byId.get(edge[end + 'Node']));
        if (nodes.includes(undefined)) return null;
        const rough = nodes.map((n, i) => n ? M.center(n) : edge[Ends[i] + 'Point']);
        const sides = nodes.map((n, i) => {
            const side = edge[Ends[i] + 'Side'];
            if (Normal[side]) return side;
            return n ? M.nearestSide(n, rough[1 - i]) : null;
        });
        const ats = Ends.map(end => Normal[edge[end + 'Side']] ? edge[end + 'At'] : undefined);   // 沒有邊時比例沒有意義
        const points = nodes.map((n, i) => n ? M.anchor(n, sides[i], ats[i]) : { x: rough[i].x, y: rough[i].y });
        const [s1, s2] = sides.map((side, i) => nodes[i] ? M.exitSide(nodes[i], side, ats[i], points[1 - i]) : side || facing(points[i], points[1 - i]));
        return draw(edge, points[0], s1, points[1], s2);
    }

    const freePoints = edge => Ends.map(end => edge[end + 'Point']).filter(Boolean);

    /** 線條工具在 p 的端點：節點上（或 margin 內）為 { node, side, at? }，否則為 { point }。 */
    function endAt(doc, p, margin, exclude) {
        const grow = (n, d) => ({ x: n.x - d, y: n.y - d, width: n.width + 2 * d, height: n.height + 2 * d });
        const dot = { x: p.x, y: p.y, width: 0, height: 0 };
        const order = [...doc.nodes.filter(n => n.type === 'group'), ...doc.nodes.filter(n => n.type !== 'group')].reverse();
        for (const n of order) {
            if (n.id === exclude || !M.contains(grow(n, margin), dot)) continue;
            // 當外框用的節點（群組、裡面還有別的節點）只有靠近邊緣才算，否則無法在框內畫獨立的線
            const frame = n.type === 'group' || doc.nodes.some(o => o !== n && M.contains(n, o));
            const inner = grow(n, -margin);
            if (frame && inner.width > 0 && inner.height > 0 && M.contains(inner, dot)) continue;
            return { node: n, ...M.nearestPort(n, p, margin) };
        }
        return { point: p };
    }

    /** 設定連線的一端。end 為 'from' 或 'to'，target 來自 endAt。 */
    function setEnd(edge, end, target) {
        for (const key of ['Node', 'Side', 'At', 'Point']) delete edge[end + key];
        if (target.node) {
            edge[end + 'Node'] = target.node.id;
            edge[end + 'Side'] = target.side;
            if (target.at !== undefined) edge[end + 'At'] = target.at;
        } else {
            edge[end + 'Point'] = { x: target.point.x, y: target.point.y };
        }
    }

    /** SVG 的 stroke-dasharray；實線為空字串。 */
    function dashes(style, w) {
        if (style === 'dashed') return w * 4 + ' ' + w * 3;
        if (style === 'dotted') return '0 ' + w * 2.5;   // 搭配圓形線端成為圓點
        return '';
    }

    const api = { DefaultWidth, width, draw, geometry, freePoints, endAt, setEnd, dashes };
    if (typeof module !== 'undefined') module.exports = api;
    else root.CanvasLines = api;
})(typeof window !== 'undefined' ? window : globalThis);
