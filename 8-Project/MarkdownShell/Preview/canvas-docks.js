// 工具列的停靠計算：八個停靠位置、每組的格數與大小、彼此不重疊的排列。純邏輯，不碰 DOM，可在 Node 直接測試
'use strict';

(function (root) {
    // 位置以 0～1 表示在畫布上的水平、垂直比例；左中、右中直排，其餘橫排
    const Docks = { tl: [0, 0], tr: [1, 0], bl: [0, 1], br: [1, 1], t: [0.5, 0], b: [0.5, 1], l: [0, 0.5], r: [1, 0.5] };
    const Pitch = 34, CellGap = 2, Frame = 8, Grip = 14;   // 與 canvas.css 的 .tool-bar 一致
    const Margin = 12, Gap = 8, LongBar = 8;

    const isColumn = dock => dock === 'l' || dock === 'r';
    const clamp = (v, min, max) => Math.max(min, Math.min(max, v));

    /** 一組工具列的欄數與大小；放不下時折成多排，直排超過 LongBar 個時分兩欄（畫布下方是終端機，高度有限）。 */
    function measure(count, dock, W, H) {
        const column = isColumn(dock);
        const fit = clamp(Math.floor(((column ? H : W) - 2 * Margin - Frame - Grip + CellGap) / Pitch), 1, count);
        const along = Math.min(fit, column && count > LongBar ? Math.ceil(count / 2) : count);
        const across = Math.ceil(count / along);
        const length = along * Pitch - CellGap + Frame + Grip, thickness = across * Pitch - CellGap + Frame;
        return column ? { column, cols: across, width: thickness, height: length } : { column, cols: along, width: length, height: thickness };
    }

    const overlaps = (a, b) => a.x < b.x + b.width + Gap && b.x < a.x + a.width + Gap && a.y < b.y + b.height + Gap && b.y < a.y + a.height + Gap;

    /** 把同一停靠位置的工具列依序排成一或多排，每排不超過可用長度。 */
    function split(sizes, column, limit) {
        const along = column ? 'height' : 'width', across = column ? 'width' : 'height';
        const lines = [];
        for (const size of sizes) {
            let line = lines[lines.length - 1];
            if (!line || line[along] + Gap + size[along] > limit) lines.push(line = { items: [], [along]: -Gap, [across]: 0 });
            line.items.push({ size, offset: line[along] + Gap });
            line[along] += Gap + size[along];
            line[across] = Math.max(line[across], size[across]);
        }
        return lines;
    }

    /** 找一排的位置：先試停靠位置，中間的位置可沿著邊滑動，仍重疊時往畫布內側移。 */
    function place(line, dock, placed, W, H) {
        const [fx, fy] = Docks[dock], column = isColumn(dock);
        const box = { width: line.width, height: line.height, x: Margin + (W - 2 * Margin - line.width) * fx, y: Margin + (H - 2 * Margin - line.height) * fy };
        const hit = b => placed.find(p => overlaps(b, p));
        if (!hit(box)) return box;
        if (dock.length === 1) {
            const key = column ? 'y' : 'x', max = (column ? H - line.height : W - line.width) - Margin;
            for (let d = 10; d < Math.max(W, H); d += 10) {
                for (const v of [box[key] - d, box[key] + d]) {
                    if (v >= Margin && v <= max && !hit({ ...box, [key]: v })) return { ...box, [key]: v };
                }
            }
        }
        for (let blocker = hit(box), i = 0; blocker && i < 20; blocker = hit(box), i++) {
            if (column) box.x = fx ? blocker.x - Gap - box.width : blocker.x + blocker.width + Gap;
            else box.y = fy ? blocker.y - Gap - box.height : blocker.y + blocker.height + Gap;
        }
        // 畫布太小時寧可重疊，也不要跑出畫面而按不到
        box.x = Math.max(0, Math.min(box.x, W - box.width));
        box.y = Math.max(0, Math.min(box.y, H - box.height));
        return box;
    }

    /**
     * 排列所有工具列。
     * @param bars 依序的 { id, dock, count }
     * @returns {Map} id -> { x, y, width, height, cols, column }
     */
    function arrange(bars, W, H) {
        const placed = [], result = new Map();
        for (const dock of Object.keys(Docks)) {
            const column = isColumn(dock);
            const sizes = bars.filter(b => b.dock === dock).map(b => ({ id: b.id, ...measure(b.count, dock, W, H) }));
            for (const line of split(sizes, column, (column ? H : W) - 2 * Margin)) {
                const box = place(line, dock, placed, W, H);
                placed.push(box);
                for (const { size: { id, ...size }, offset } of line.items) {
                    // 同一排厚度不同時靠外側對齊
                    const x = column ? (dock === 'r' ? box.x + box.width - size.width : box.x) : box.x + offset;
                    const y = column ? box.y + offset : (Docks[dock][1] ? box.y + box.height - size.height : box.y);
                    result.set(id, { ...size, x: Math.round(x), y: Math.round(y) });
                }
            }
        }
        return result;
    }

    /** 離游標最近的停靠位置。 */
    function nearest(x, y, W, H) {
        const distance = ([fx, fy]) => Math.hypot(x - fx * W, y - fy * H);
        return Object.keys(Docks).reduce((a, b) => distance(Docks[b]) < distance(Docks[a]) ? b : a);
    }

    /** 讀取儲存的順序與位置；內容不合法、缺少或多出的工具列以預設值處理。 */
    function restore(saved, defaults) {
        let list;
        try {
            list = JSON.parse(saved);
        } catch (e) {
            if (!(e instanceof SyntaxError)) throw e;
        }
        const known = new Map(defaults.map(d => [d.id, d]));
        const result = [];
        for (const item of Array.isArray(list) ? list : []) {
            if (!item || !known.has(item.id) || !Object.hasOwn(Docks, item.dock)) continue;
            result.push({ ...known.get(item.id), dock: item.dock });
            known.delete(item.id);
        }
        return [...result, ...known.values()];
    }

    const api = { Docks, Margin, isColumn, measure, arrange, nearest, restore };
    if (typeof module !== 'undefined') module.exports = api;
    else root.CanvasDocks = api;
})(typeof window !== 'undefined' ? window : globalThis);
