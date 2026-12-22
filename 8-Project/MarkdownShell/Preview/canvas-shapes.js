// 畫布的幾何圖形：外框路徑、連線端點、文字範圍、預設大小。純邏輯，不碰 DOM，可在 Node 直接測試
// 圖形在檔案中是帶有 shape 欄位的文字節點：{ "type": "text", "shape": "diamond", ... }，Obsidian 會顯示成一般卡片
'use strict';

(function (root) {
    const polygon = points => (w, h) => 'M' + points.map(([x, y]) => round(x * w) + ' ' + round(y * h)).join('L') + 'Z';
    const round = v => Math.round(v * 100) / 100;

    function rounded(w, h, r) {
        const arc = (x, y) => 'A' + r + ' ' + r + ' 0 0 1 ' + x + ' ' + y;
        return 'M' + r + ' 0H' + (w - r) + arc(w, r) + 'V' + (h - r) + arc(w - r, h) + 'H' + r + arc(0, h - r) + 'V' + r + arc(r, 0) + 'Z';
    }

    /** 以 0～1 座標寫的路徑（只含 M、C、Q、L、Z 絕對座標）放大到實際大小。 */
    const scaled = path => (w, h) => {
        let i = 0;
        return path.replace(/\d*\.?\d+/g, v => round(v * (i++ % 2 ? h : w)));
    };

    function starPoints() {
        return Array.from({ length: 10 }, (_, i) => {
            const r = i % 2 ? 0.382 : 1, a = (i * 36 - 90) * Math.PI / 180;
            return [(r * Math.cos(a) + 0.951) / 1.902, (r * Math.sin(a) + 1) / 1.809];
        });
    }

    const lid = h => round(Math.min(24, h * 0.15));   // 圓柱上蓋的半高

    // outline：外框；detail：框內的線；inset：文字離左右、上下的比例；ports：端點不在外框矩形邊中點時的位置（比例）
    const Shapes = {
        rect: { name: '矩形', size: [140, 70], outline: polygon([[0, 0], [1, 0], [1, 1], [0, 1]]) },
        round: { name: '圓角矩形', size: [140, 70], outline: (w, h) => rounded(w, h, round(Math.min(20, Math.min(w, h) * 0.2))) },
        ellipse: { name: '橢圓／圓', size: [100, 100], inset: [0.14, 0.14],
            outline: (w, h) => 'M0 ' + h / 2 + 'A' + w / 2 + ' ' + h / 2 + ' 0 0 1 ' + w + ' ' + h / 2 + 'A' + w / 2 + ' ' + h / 2 + ' 0 0 1 0 ' + h / 2 + 'Z' },
        diamond: { name: '菱形（判斷）', size: [140, 100], inset: [0.2, 0.2], outline: polygon([[0.5, 0], [1, 0.5], [0.5, 1], [0, 0.5]]) },
        stadium: { name: '膠囊形（開始／結束）', size: [140, 60], inset: [0.08, 0], outline: (w, h) => rounded(w, h, Math.min(w, h) / 2) },
        parallelogram: { name: '平行四邊形（輸入／輸出）', size: [150, 70], inset: [0.16, 0],
            outline: polygon([[0.2, 0], [1, 0], [0.8, 1], [0, 1]]), ports: { left: [0.1, 0.5], right: [0.9, 0.5] } },
        cylinder: { name: '圓柱（資料庫）', size: [100, 120], inset: [0, 0.2],
            outline(w, h) {
                const r = lid(h), arc = 'A' + w / 2 + ' ' + r + ' 0 0 1 ';
                return 'M0 ' + r + arc + w + ' ' + r + 'V' + (h - r) + arc + '0 ' + (h - r) + 'Z';
            },
            detail: (w, h) => 'M0 ' + lid(h) + 'A' + w / 2 + ' ' + lid(h) + ' 0 0 0 ' + w + ' ' + lid(h) },
        document: { name: '文件', size: [140, 90], inset: [0, 0.08],
            outline: scaled('M0 0L1 0L1 .88Q.75 .76 .5 .88Q.25 1 0 .88Z'), ports: { bottom: [0.5, 0.88] } },
        triangle: { name: '三角形', size: [120, 100], inset: [0.24, 0.2],
            outline: polygon([[0.5, 0], [1, 1], [0, 1]]), ports: { left: [0.25, 0.5], right: [0.75, 0.5] } },
        hexagon: { name: '六角形', size: [140, 90], inset: [0.12, 0], outline: polygon([[0.2, 0], [0.8, 0], [1, 0.5], [0.8, 1], [0.2, 1], [0, 0.5]]) },
        star: { name: '星形', size: [120, 120], inset: [0.26, 0.26], outline: polygon(starPoints()),
            ports: { left: [0, 0.382], right: [1, 0.382], bottom: [0.5, 0.764] } },
        cloud: { name: '雲', size: [160, 110], inset: [0.18, 0.2],
            outline: scaled('M.25 .25C.05 .25 0 .5 .16 .55C0 .66 .18 .9 .31 .8C.4 1 .7 1 .8 .8C1 .8 1 .6 .875 .5C1 .3 .8 .1 .625 .2C.5 .05 .3 .05 .25 .25Z'),
            ports: { left: [0.16, 0.55], right: [0.875, 0.5], top: [0.5, 0.107], bottom: [0.5, 0.946] } },
        label: { name: '純文字', size: [160, 40], outline: () => '' },
        uml: { name: 'UML 類別', size: [200, 150], outline: polygon([[0, 0], [1, 0], [1, 1], [0, 1]]),
            text: 'ClassName\n---\n+ field: Type\n---\n+ method(): Type' }
    };

    /** 節點的圖形定義；一般卡片為 null，不認識的圖形當成矩形。 */
    function of(node) {
        if (node.type !== 'text' || typeof node.shape !== 'string') return null;
        return Object.hasOwn(Shapes, node.shape) ? Shapes[node.shape] : Shapes.rect;
    }

    /** UML 類別的各格文字；以只有 --- 的一行分隔。 */
    function compartments(text) {
        return String(text || '').split(/^[ \t]*-{3,}[ \t]*$/m).map(part => part.replace(/^\n|\n$/g, ''));
    }

    const api = { Shapes, of, compartments };
    if (typeof module !== 'undefined') module.exports = api;
    else root.CanvasShapes = api;
})(typeof window !== 'undefined' ? window : globalThis);
