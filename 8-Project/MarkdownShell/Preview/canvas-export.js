// 匯出 PNG：把畫布暫時排成「整份內容、原始大小、沒有介面」的樣子，由主程式擷取畫面（Features/CanvasView/CanvasExport.cpp）
'use strict';

/**
 * @param store 見 canvas-view.js
 * @param view createCanvasView 的回傳值
 * @param fileInfo 取得檔案卡片內容的函式，回傳 Promise
 */
window.createCanvasExport = function (store, view, fileInfo) {
    const { viewport } = view;
    const Padding = 24, LoadTimeout = 5000;
    let session = null;   // { view }：匯出前的檢視位置

    const nextFrame = () => new Promise(resolve => requestAnimationFrame(resolve));

    /** 等檔案卡片與圖片載入；讀不到的圖片或太慢的網路圖片不擋住匯出。 */
    async function contentLoaded() {
        const files = store.doc.nodes.filter(n => n.type === 'file').map(n => fileInfo(n.file));
        const load = Promise.all(files)
            .then(() => Promise.all([document.fonts.ready, ...[...viewport.querySelectorAll('img')].map(img => img.decode().catch(() => null))]));
        await Promise.race([load, new Promise(resolve => setTimeout(resolve, LoadTimeout))]);
    }

    /** 實際畫出來的範圍（視窗座標）：曲線、標籤、群組名稱、超出圖形的文字都可能在節點範圍之外。 */
    function drawnBounds() {
        const rects = [...viewport.querySelectorAll('.node, .node > .name, .node.shape path, .edge .line, .edge .head, .edge-label')]
            .map(el => el.getBoundingClientRect());
        for (const body of viewport.querySelectorAll('.node.shape .body')) {
            const range = document.createRange();
            range.selectNodeContents(body);
            rects.push(range.getBoundingClientRect());
        }
        const drawn = rects.filter(r => r.width || r.height);
        const left = Math.min(...drawn.map(r => r.left)), top = Math.min(...drawn.map(r => r.top));
        return { left, top, width: Math.max(...drawn.map(r => r.right)) - left, height: Math.max(...drawn.map(r => r.bottom)) - top };
    }

    function show(x, y) {
        store.view = { x, y, s: 1 };
        view.applyView();
    }

    /**
     * 進入匯出狀態。
     * @returns {Promise<{width: number, height: number, scale: number}|null>} 擷取範圍（從左上角起算）；期間被 end() 取消時為 null。
     */
    async function begin() {
        const mine = session = { view: store.view };
        document.body.classList.add('exporting');
        await contentLoaded();
        if (session !== mine) return null;
        show(0, 0);
        const box = drawnBounds();
        const width = Math.ceil(box.width) + 2 * Padding, height = Math.ceil(box.height) + 2 * Padding;
        show(Padding - box.left, Padding - box.top);
        Object.assign(viewport.style, { inset: '0 auto auto 0', width: width + 'px', height: height + 'px' });
        await nextFrame();
        await nextFrame();
        if (session !== mine) return null;
        // 擷取結果會再乘上螢幕縮放比例，先除掉，任何螢幕匯出的大小才一致
        return { width, height, scale: window.CanvasModel.exportScale(width, height) / devicePixelRatio };
    }

    function end() {
        if (!session) return;
        document.body.classList.remove('exporting');
        Object.assign(viewport.style, { inset: '', width: '', height: '' });
        store.view = session.view;
        session = null;
        view.applyView();
    }

    return { begin, end, active: () => session !== null };
};
