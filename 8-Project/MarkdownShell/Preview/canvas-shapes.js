// 畫布的幾何圖形：外框路徑、連線端點、文字範圍、預設大小。純邏輯，不碰 DOM，可在 Node 直接測試
// 圖形在檔案中是帶有 shape 欄位的文字節點：{ "type": "text", "shape": "diamond", ... }，Obsidian 會顯示成一般卡片
'use strict';

(function (root) {
    // unit：0～1 座標的外框頂點，用來找外框上的連接點
    const polygon = points => Object.assign(
        (w, h) => 'M' + points.map(([x, y]) => round(x * w) + ' ' + round(y * h)).join('L') + 'Z', { unit: points });
    const round = v => Math.round(v * 100) / 100;

    function rounded(w, h, r) {
        const arc = (x, y) => 'A' + r + ' ' + r + ' 0 0 1 ' + x + ' ' + y;
        return 'M' + r + ' 0H' + (w - r) + arc(w, r) + 'V' + (h - r) + arc(w - r, h) + 'H' + r + arc(0, h - r) + 'V' + r + arc(r, 0) + 'Z';
    }

    /** 以 0～1 座標寫的路徑（只含 M、C、Q、L、Z 絕對座標）放大到實際大小。 */
    const scaled = path => Object.assign((w, h) => {
        let i = 0;
        return path.replace(/\d*\.?\d+/g, v => round(v * (i++ % 2 ? h : w)));
    }, { unit: flatten(path) });

    /** 把 scaled 的路徑轉成折線頂點；曲線每段取 16 點。 */
    function flatten(path) {
        const result = [];
        for (const [, command, args] of path.matchAll(/([MLQC])([^MLQCZ]*)/g)) {
            const v = args.match(/\d*\.?\d+/g).map(Number);
            let points = v.flatMap((x, i) => i % 2 ? [] : [[x, v[i + 1]]]);
            if (command === 'M' || command === 'L') {
                result.push(...points);
                continue;
            }
            const all = [result[result.length - 1], ...points];
            for (let i = 1; i <= 16; i++) {
                // de Casteljau：反覆取中間點，二次與三次曲線通用
                for (points = all; points.length > 1;) {
                    points = points.slice(1).map((p, k) => [0, 1].map(axis => points[k][axis] + (p[axis] - points[k][axis]) * i / 16));
                }
                result.push(points[0]);
            }
        }
        return result;
    }

    /** 圓角矩形在離角 along 處，外框比矩形邊內縮多少。 */
    function cornerDepth(along, length, r) {
        const d = r - Math.min(along, length - along);
        return d > 0 ? r - Math.sqrt(Math.max(0, r * r - d * d)) : 0;
    }

    function starPoints() {
        return Array.from({ length: 10 }, (_, i) => {
            const r = i % 2 ? 0.382 : 1, a = (i * 36 - 90) * Math.PI / 180;
            return [(r * Math.cos(a) + 0.951) / 1.902, (r * Math.sin(a) + 1) / 1.809];
        });
    }

    const lid = h => round(Math.min(24, h * 0.15));   // 圓柱上蓋的半高
    const roundRadius = (w, h) => round(Math.min(20, Math.min(w, h) * 0.2));
    const circle = Array.from({ length: 72 }, (_, i) => [0.5 + Math.cos(i * Math.PI / 36) / 2, 0.5 + Math.sin(i * Math.PI / 36) / 2]);

    // 每邊中點以外的連接點（沿該邊的比例，由左到右、由上到下）。四角只列在上下兩邊，避免重複
    const Quarters = [0.25, 0.75], Corners = [0, 0.25, 0.75, 1];
    const Even = { top: Quarters, right: Quarters, bottom: Quarters, left: Quarters };
    const Boxed = { ...Even, top: Corners, bottom: Corners };

    // outline：外框；detail：框內的線；inset：文字離左右、上下的比例；ports：中點不在外框矩形邊中點時的位置（比例）
    // stops：中點以外的連接點，省略為 Even；depth：外框隨大小改變、沒有 unit 時，外框比矩形邊內縮多少
    const Shapes = {
        rect: { name: '矩形', size: [140, 70], stops: Boxed, outline: polygon([[0, 0], [1, 0], [1, 1], [0, 1]]) },
        round: { name: '圓角矩形', size: [140, 70], outline: (w, h) => rounded(w, h, roundRadius(w, h)),
            depth: (side, along, length, w, h) => cornerDepth(along, length, roundRadius(w, h)) },
        ellipse: { name: '橢圓／圓', size: [100, 100], inset: [0.14, 0.14],
            outline: Object.assign((w, h) => 'M0 ' + h / 2 + 'A' + w / 2 + ' ' + h / 2 + ' 0 0 1 ' + w + ' ' + h / 2 + 'A' + w / 2 + ' ' + h / 2 + ' 0 0 1 0 ' + h / 2 + 'Z', { unit: circle }) },
        diamond: { name: '菱形（判斷）', size: [140, 100], inset: [0.2, 0.2], stops: { top: Quarters, bottom: Quarters }, outline: polygon([[0.5, 0], [1, 0.5], [0.5, 1], [0, 0.5]]) },
        stadium: { name: '膠囊形（開始／結束）', size: [140, 60], inset: [0.08, 0], outline: (w, h) => rounded(w, h, Math.min(w, h) / 2),
            depth: (side, along, length, w, h) => cornerDepth(along, length, Math.min(w, h) / 2) },
        parallelogram: { name: '平行四邊形（輸入／輸出）', size: [150, 70], inset: [0.16, 0], stops: { ...Even, top: [0.2, 0.75, 1], bottom: [0, 0.25, 0.8] },
            outline: polygon([[0.2, 0], [1, 0], [0.8, 1], [0, 1]]), ports: { left: [0.1, 0.5], right: [0.9, 0.5] } },
        cylinder: { name: '圓柱（資料庫）', size: [100, 120], inset: [0, 0.2],
            outline(w, h) {
                const r = lid(h), arc = 'A' + w / 2 + ' ' + r + ' 0 0 1 ';
                return 'M0 ' + r + arc + w + ' ' + r + 'V' + (h - r) + arc + '0 ' + (h - r) + 'Z';
            },
            depth: (side, along, length, w, h) => side === 'top' || side === 'bottom' ? lid(h) * (1 - Math.sqrt(1 - (2 * along / length - 1) ** 2)) : 0,
            detail: (w, h) => 'M0 ' + lid(h) + 'A' + w / 2 + ' ' + lid(h) + ' 0 0 0 ' + w + ' ' + lid(h) },
        document: { name: '文件', size: [140, 90], inset: [0, 0.08], stops: Boxed,
            outline: scaled('M0 0L1 0L1 .88Q.75 .76 .5 .88Q.25 1 0 .88Z'), ports: { bottom: [0.5, 0.88] } },
        triangle: { name: '三角形', size: [120, 100], inset: [0.24, 0.2], stops: { right: Quarters, bottom: Corners, left: Quarters },
            outline: polygon([[0.5, 0], [1, 1], [0, 1]]), ports: { left: [0.25, 0.5], right: [0.75, 0.5] } },
        hexagon: { name: '六角形', size: [140, 90], inset: [0.12, 0], stops: { ...Even, top: [0.2, 0.8], bottom: [0.2, 0.8] }, outline: polygon([[0.2, 0], [0.8, 0], [1, 0.5], [0.8, 1], [0.2, 1], [0, 0.5]]) },
        star: { name: '星形', size: [120, 120], inset: [0.26, 0.26], stops: { top: [0.382, 0.618], right: [0.618], bottom: [0.191, 0.809], left: [0.618] }, outline: polygon(starPoints()),
            ports: { left: [0, 0.382], right: [1, 0.382], bottom: [0.5, 0.764] } },
        cloud: { name: '雲', size: [160, 110], inset: [0.18, 0.2], stops: { ...Even, left: [0.35, 0.75], right: [0.3, 0.72] },
            outline: scaled('M.25 .25C.05 .25 0 .5 .16 .55C0 .66 .18 .9 .31 .8C.4 1 .7 1 .8 .8C1 .8 1 .6 .875 .5C1 .3 .8 .1 .625 .2C.5 .05 .3 .05 .25 .25Z'),
            ports: { left: [0.16, 0.55], right: [0.875, 0.5], top: [0.5, 0.107], bottom: [0.5, 0.946] } },
        label: { name: '純文字', size: [160, 40], stops: Boxed, outline: () => '' },
        uml: { name: 'UML 類別', size: [200, 150], stops: Boxed, outline: polygon([[0, 0], [1, 0], [1, 1], [0, 1]]),
            text: 'ClassName\n---\n+ field: Type\n---\n+ method(): Type' }
    };

    /** 節點的圖形定義；一般卡片為 null，不認識的圖形當成矩形。 */
    function of(node) {
        if (node.type !== 'text' || typeof node.shape !== 'string') return null;
        return Object.hasOwn(Shapes, node.shape) ? Shapes[node.shape] : Shapes.rect;
    }

    /** 節點所有的連接點：每邊中點（只有 side）與其他位置（加上 at）。 */
    function ports(node) {
        const shape = of(node), stops = shape && shape.stops || Even;
        return ['top', 'right', 'bottom', 'left'].flatMap(side => [{ side }, ...(stops[side] || []).map(at => ({ side, at }))]);
    }

    /** 從 side 邊的 at 處垂直往內碰到外框的位置，相對於節點左上角。 */
    function edgePoint(node, side, at) {
        const { width: w, height: h } = node, shape = of(node);
        const across = side === 'top' || side === 'bottom', far = side === 'right' || side === 'bottom';
        const length = across ? w : h, size = across ? h : w;
        let depth = 0;
        if (shape && shape.depth) depth = shape.depth(side, at * length, length, w, h);
        else if (shape && shape.outline.unit) depth = size * unitDepth(shape.outline.unit, across ? 0 : 1, far, at);
        const inward = far ? size - depth : depth;
        return across ? { x: at * w, y: inward } : { x: inward, y: at * h };
    }

    /** 0～1 座標的多邊形，從一邊的 at 處（axis：該邊的座標軸）往內第一個交點的深度。 */
    function unitDepth(points, axis, far, at) {
        let best = Infinity;
        points.forEach((a, i) => {
            const b = points[(i + 1) % points.length], span = b[axis] - a[axis], t = (at - a[axis]) / span;
            if (!span || t < 0 || t > 1) return;   // 與前進方向平行的邊由相鄰的邊處理
            const v = a[1 - axis] + (b[1 - axis] - a[1 - axis]) * t;
            best = Math.min(best, far ? 1 - v : v);
        });
        return Number.isFinite(best) ? best : 0;
    }

    /** UML 類別的各格文字；以只有 --- 的一行分隔。 */
    function compartments(text) {
        return String(text || '').split(/^[ \t]*-{3,}[ \t]*$/m).map(part => part.replace(/^\n|\n$/g, ''));
    }

    const api = { Shapes, of, ports, edgePoint, compartments };
    if (typeof module !== 'undefined') module.exports = api;
    else root.CanvasShapes = api;
})(typeof window !== 'undefined' ? window : globalThis);
