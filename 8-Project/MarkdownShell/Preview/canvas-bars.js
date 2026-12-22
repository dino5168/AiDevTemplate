// 畫布的停靠工具列：分組顯示、拖曳握把停靠到八個位置、按鈕可拖到畫布上放開
'use strict';

/**
 * 建立工具列。
 * @param groups { id, title, dock, items: [按鈕元素] }，dock 為預設位置
 * @returns {{ layout: function, padding: function }}
 */
window.createCanvasBars = function (groups) {
    const D = window.CanvasDocks;
    const StorageKey = 'canvasBars';
    const area = document.getElementById('viewport');
    const stylePanel = document.getElementById('style-panel');
    const defaults = groups.map(g => ({ id: g.id, dock: g.dock, count: g.items.length }));
    const elements = new Map();
    let bars = D.restore(load(), defaults);
    let boxes = new Map();

    // 位置只是偏好：無法使用 localStorage 時照預設位置顯示即可
    function load() {
        try {
            return localStorage.getItem(StorageKey);
        } catch (e) {
            console.warn('無法讀取工具列位置', e);
            return null;
        }
    }

    function save() {
        try {
            localStorage.setItem(StorageKey, JSON.stringify(bars.map(({ id, dock }) => ({ id, dock }))));
        } catch (e) {
            console.warn('無法儲存工具列位置', e);
        }
    }

    function layout() {
        const W = area.clientWidth, H = area.clientHeight;
        if (!W || !H) return;
        boxes = D.arrange(bars, W, H);
        for (const [id, box] of boxes) {
            const el = elements.get(id);
            el.classList.toggle('column', box.column);
            el.style.setProperty('--cols', box.cols);
            el.style.left = box.x + 'px';
            el.style.top = box.y + 'px';
        }
        placeStylePanel(W, H);
    }

    /** 樣式面板在右側，避開停在右邊的工具列。 */
    function placeStylePanel(W, H) {
        const Width = 256, MinHeight = 160;
        let right = D.Margin, top = D.Margin, bottom = D.Margin;
        for (const { id, dock } of bars) if (dock === 'r') right = Math.max(right, W - boxes.get(id).x + 8);
        for (const box of boxes.values()) {
            if (box.column || box.x + box.width < W - right - Width) continue;
            if (box.y + box.height / 2 < H / 2) top = Math.max(top, box.y + box.height + 8);
            else if (H - top - (H - box.y + 8) >= MinHeight) bottom = Math.max(bottom, H - box.y + 8);
        }
        stylePanel.style.right = right + 'px';
        stylePanel.style.top = top + 'px';
        stylePanel.style.maxHeight = H - top - bottom + 'px';
    }

    /** 工具列在四邊占用的寬度，「顯示全部」時避開。 */
    function padding() {
        const pad = { left: 60, right: 60, top: 70, bottom: 70 };
        for (const { id, dock } of bars) {
            const box = boxes.get(id);
            if (!box) continue;
            if (dock === 'l') pad.left = Math.max(pad.left, box.x + box.width + 16);
            if (dock === 'r') pad.right = Math.max(pad.right, area.clientWidth - box.x + 16);
        }
        return pad;
    }

    function showZones() {
        const layer = document.createElement('div');
        layer.id = 'dock-zones';
        for (const [dock, [x, y]] of Object.entries(D.Docks)) {
            const zone = document.createElement('div');
            zone.dataset.dock = dock;
            zone.className = D.isColumn(dock) ? 'column' : '';
            Object.assign(zone.style, { left: x * 100 + '%', top: y * 100 + '%', transform: `translate(${-x * 100}%, ${-y * 100}%)` });
            layer.append(zone);
        }
        area.after(layer);
        return layer;
    }

    function dragBar(e, id) {
        const el = elements.get(id), box = boxes.get(id);
        if (e.button !== 0 || !box) return;
        e.preventDefault();
        let zones = null, dock = null;
        window.CanvasBarDrag(e, e.currentTarget, {
            move(ev) {
                zones = zones || showZones();
                el.classList.add('moving');
                el.style.left = box.x + ev.clientX - e.clientX + 'px';
                el.style.top = box.y + ev.clientY - e.clientY + 'px';
                dock = D.nearest(ev.clientX, ev.clientY, area.clientWidth, area.clientHeight);
                for (const zone of zones.children) zone.classList.toggle('active', zone.dataset.dock === dock);
            },
            end(ev) {
                if (zones) zones.remove();
                el.classList.remove('moving');
                if (ev && dock) {
                    // 移到最後：停在已有工具列的位置時排在它後面
                    const bar = bars.find(b => b.id === id);
                    bars = [...bars.filter(b => b !== bar), { ...bar, dock }];
                    save();
                }
                layout();
            }
        });
    }

    function reset() {
        bars = defaults;
        save();
        layout();
    }

    for (const { id, title, items } of groups) {
        const el = document.createElement('div');
        el.className = 'bar tool-bar';
        el.dataset.bar = id;
        const grip = document.createElement('div');
        grip.className = 'grip';
        grip.title = title + '：拖曳可停靠到四角與四邊，按右鍵還原預設位置';
        grip.addEventListener('pointerdown', e => dragBar(e, id));
        grip.addEventListener('contextmenu', e => window.CanvasUi.showMenu(e.clientX, e.clientY, [{ text: '還原工具列預設位置', action: reset }]));
        const cells = document.createElement('div');
        cells.className = 'cells';
        cells.append(...items);
        el.append(grip, cells);
        elements.set(id, el);
        document.getElementById('bars').append(el);
    }
    layout();
    return { layout, padding };
};

/** 追蹤一次拖曳：move(ev) 在移動超過 4px 後呼叫；end(ev) 在放開時呼叫，取消（Esc）或沒有移動時 ev 為 null。 */
window.CanvasBarDrag = function (e, el, { move, end }) {
    let moved = false;
    el.setPointerCapture(e.pointerId);
    function onMove(ev) {
        if (!moved && Math.hypot(ev.clientX - e.clientX, ev.clientY - e.clientY) < 4) return;
        moved = true;
        move(ev);
    }
    function finish(ev) {
        el.removeEventListener('pointermove', onMove);
        el.removeEventListener('pointerup', finish);
        el.removeEventListener('pointercancel', cancel);
        document.removeEventListener('keydown', onKey, true);
        end(moved ? ev : null);
    }
    const cancel = () => finish(null);
    function onKey(ev) {
        ev.stopPropagation();   // 拖曳中不處理其他快捷鍵
        ev.preventDefault();
        if (ev.key === 'Escape') cancel();
    }
    el.addEventListener('pointermove', onMove);
    el.addEventListener('pointerup', finish);
    el.addEventListener('pointercancel', cancel);
    document.addEventListener('keydown', onKey, true);
};

/**
 * 讓按鈕可以拖到畫布上放開；拖曳後不觸發 click。
 * @param drop 收到放開時的視窗座標
 */
window.makeCanvasDraggable = function (button, drop) {
    const area = document.getElementById('viewport');
    let dragged = false;
    button.addEventListener('click', e => { if (dragged) e.stopImmediatePropagation(); }, true);
    button.addEventListener('pointerdown', e => {
        if (e.button !== 0) return;
        let ghost = null;
        dragged = false;
        window.CanvasBarDrag(e, button, {
            move(ev) {
                if (!ghost) {
                    dragged = true;
                    ghost = button.cloneNode(true);
                    ghost.id = 'drag-ghost';
                    document.body.append(ghost);
                }
                ghost.style.left = ev.clientX + 'px';
                ghost.style.top = ev.clientY + 'px';
            },
            end(ev) {
                if (ghost) ghost.remove();
                setTimeout(() => { dragged = false; });   // click 在 pointerup 之後才發生
                if (ev && area.contains(document.elementFromPoint(ev.clientX, ev.clientY))) drop(ev.clientX, ev.clientY);
            }
        });
    });
};
