// 畫布的共用介面元件：圖示、工具列按鈕、右鍵選單、檔案選擇／輸入面板
'use strict';

window.CanvasUi = (function () {
    // Lucide（ISC 授權）的圖示路徑，與主程式的圖示字型同一套
    const icons = {
        text: '<path d="M16 3H5a2 2 0 0 0-2 2v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2V8Z"/><path d="M15 3v4a2 2 0 0 0 2 2h4M12 11v6M9 14h6"/>',
        note: '<path d="M15 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V7Z"/><path d="M14 2v4a2 2 0 0 0 2 2h4M16 13H8M16 17H8M10 9H8"/>',
        image: '<rect width="18" height="18" x="3" y="3" rx="2"/><circle cx="9" cy="9" r="2"/><path d="m21 15-3.1-3.1a2 2 0 0 0-2.8 0L6 21"/>',
        link: '<circle cx="12" cy="12" r="10"/><path d="M12 2a14.5 14.5 0 0 0 0 20 14.5 14.5 0 0 0 0-20M2 12h20"/>',
        group: '<rect width="18" height="18" x="3" y="3" rx="2" stroke-dasharray="4 3"/><rect width="8" height="6" x="8" y="9" rx="1"/>',
        plus: '<path d="M5 12h14M12 5v14"/>',
        minus: '<path d="M5 12h14"/>',
        fit: '<path d="M8 3H5a2 2 0 0 0-2 2v3M21 8V5a2 2 0 0 0-2-2h-3M3 16v3a2 2 0 0 0 2 2h3M16 21h3a2 2 0 0 0 2-2v-3"/>',
        undo: '<path d="M9 14 4 9l5-5"/><path d="M4 9h10.5a5.5 5.5 0 0 1 0 11H11"/>',
        redo: '<path d="m15 14 5-5-5-5"/><path d="M20 9H9.5a5.5 5.5 0 0 0 0 11H13"/>',
        export: '<path d="M12 15V3M7 10l5 5 5-5M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4"/>',
        trash: '<path d="M3 6h18M19 6v14a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V6M8 6V4a2 2 0 0 1 2-2h4a2 2 0 0 1 2 2v2"/>',
        edit: '<path d="M17 3a2.85 2.85 0 1 1 4 4L7.5 20.5 2 22l1.5-5.5Z"/>',
        open: '<path d="M15 3h6v6M10 14 21 3M18 13v6a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V8a2 2 0 0 1 2-2h6"/>',
        style: '<path d="M4 6h10M18 6h2M4 12h2M10 12h10M4 18h8M16 18h4"/><circle cx="16" cy="6" r="2"/><circle cx="8" cy="12" r="2"/><circle cx="14" cy="18" r="2"/>',
        arrow: '<path d="M5 12h14M12 5l7 7-7 7"/>'
    };

    const menu = document.getElementById('menu');
    const panel = document.getElementById('panel');
    let cancelPanel = null;

    /** icon：icons 的名稱，或 24×24 座標的 SVG 內容。 */
    function button(icon, title, action) {
        const b = document.createElement('button');
        b.title = title;
        b.innerHTML = svg(icons[icon] || icon);
        b.addEventListener('click', action);
        return b;
    }

    const svg = content => '<svg viewBox="0 0 24 24">' + content + '</svg>';

    function swatch(color, title, action) {
        const b = document.createElement('button');
        b.title = title;
        const dot = document.createElement('div');
        dot.className = 'swatch' + (color ? ' c' + color : '');
        b.append(dot);
        b.addEventListener('click', action);
        return b;
    }

    /** items：{ text, key, action } 或 null（分隔線） */
    function showMenu(x, y, items) {
        menu.replaceChildren(...items.map(item => {
            const el = document.createElement('div');
            el.className = item ? 'menu-item' : 'menu-line';
            if (item) {
                const key = document.createElement('span');
                key.textContent = item.key || '';
                el.append(item.text, key);
                el.addEventListener('click', () => { hideMenu(); item.action(); });
            }
            return el;
        }));
        menu.hidden = false;
        menu.style.left = Math.max(4, Math.min(x, innerWidth - menu.offsetWidth - 4)) + 'px';
        menu.style.top = Math.max(4, Math.min(y, innerHeight - menu.offsetHeight - 4)) + 'px';
    }

    function hideMenu() {
        menu.hidden = true;
    }

    /**
     * 顯示輸入面板。search 回傳要列出的項目（檔案選擇）；沒有 search 時 Enter 直接送出輸入的文字。
     * @returns {Promise<string|null>} 取消時為 null。
     */
    function ask(placeholder, note, search) {
        if (cancelPanel) cancelPanel();
        return new Promise(resolve => {
            const input = document.createElement('input');
            input.placeholder = placeholder;
            input.spellcheck = false;
            const list = document.createElement('div');
            list.className = 'list';
            const foot = document.createElement('div');
            foot.className = 'note';
            panel.replaceChildren(input, list, foot);
            panel.hidden = false;
            let items = [], active = 0;

            function done(value) {
                document.removeEventListener('pointerdown', outside, true);
                panel.hidden = true;
                cancelPanel = null;
                resolve(value);
            }
            function outside(e) {
                if (!panel.contains(e.target)) done(null);
            }
            function refresh() {
                items = search ? search(input.value.trim().toLowerCase()) : [];
                active = 0;
                list.replaceChildren(...items.map((text, i) => {
                    const el = document.createElement('div');
                    el.className = 'pick' + (i === active ? ' active' : '');
                    el.textContent = text;
                    el.addEventListener('click', () => done(text));
                    return el;
                }));
                foot.textContent = search && !items.length ? '沒有符合的檔案' : note;
            }
            input.addEventListener('input', refresh);
            input.addEventListener('keydown', e => {
                e.stopPropagation();
                if (e.isComposing) return;   // 輸入法選字的 Enter／Esc 不算
                if (e.key === 'Escape') done(null);
                else if (e.key === 'Enter') {
                    if (search) { if (items.length) done(items[active]); }
                    else if (input.value.trim()) done(input.value.trim());
                } else if ((e.key === 'ArrowDown' || e.key === 'ArrowUp') && items.length) {
                    e.preventDefault();
                    list.children[active].classList.remove('active');
                    active = (active + (e.key === 'ArrowDown' ? 1 : items.length - 1)) % items.length;
                    list.children[active].classList.add('active');
                    list.children[active].scrollIntoView({ block: 'nearest' });
                }
            });
            document.addEventListener('pointerdown', outside, true);
            cancelPanel = () => done(null);
            refresh();
            input.focus();
        });
    }

    return { button, swatch, showMenu, hideMenu, ask, closePanel: () => { if (cancelPanel) cancelPanel(); } };
})();
