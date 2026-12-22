// 畫布頁：選取、拖曳、縮放、連線、編輯、復原，以及與主程式（Features/CanvasView）的訊息。
// 每次變更立即把整份 .canvas 文字送給主程式，由主程式合併短時間內的變更後存檔。
'use strict';

(function () {
    const M = window.CanvasModel, Ui = window.CanvasUi;
    const host = window.chrome && window.chrome.webview;
    const Grid = 10, MinSize = 40, HistoryLimit = 200;
    const imageExt = /\.(png|jpe?g|jfif|gif|bmp|webp|ico|svg|avif)$/i;
    const noteExt = /\.(md|markdown)$/i;

    const store = {
        doc: { nodes: [], edges: [], extra: {} },
        selection: new Set(),
        view: { x: 0, y: 0, s: 1 },
        textContext: {},                       // 文字卡片的嵌入網址與相對路徑基準
        info: file => files.get(file) || request(file)
    };
    const files = new Map();                   // 檔案 -> 主程式回覆的內容
    const waiting = new Map();                 // 檔案 -> 等待回覆的 [resolve]
    const sessions = new Map();                // 畫布路徑 -> 切走時的狀態，切回來時還原
    const view = window.createCanvasView(store);
    const { viewport } = view;
    const selectionBar = document.getElementById('selection-bar');
    const error = document.getElementById('error');

    let path = '';
    let text = '';              // 最後一次與主程式交換的內容
    let history = [''], position = 0;
    let needFit = false;
    let editing = null;         // { finish }
    let dragging = false;
    let spaceDown = false;
    let pointer = null;         // 滑鼠最後位置（貼上、快捷鍵新增用）
    let fileListWaiting = [];

    function post(msg) {
        if (host) host.postMessage(msg);
    }

    const byId = id => store.doc.nodes.find(n => n.id === id);
    const edgeById = id => store.doc.edges.find(e => e.id === id);
    const selectedNodes = () => store.doc.nodes.filter(n => store.selection.has(n.id));
    const selectedEdges = () => store.doc.edges.filter(e => store.selection.has(e.id));
    const snap = v => Math.round(v / Grid) * Grid;
    const broken = () => !error.hidden;

    // ------------------------------------------------------------------
    // 文件：載入、送出、復原
    // ------------------------------------------------------------------

    function send() {
        const next = M.serialize(store.doc);
        if (next === text) return;
        text = next;
        post({ type: 'changed', path, text });
    }

    /** 完成一個操作：記入復原紀錄並送出。 */
    function commit() {
        const next = M.serialize(store.doc);
        if (next !== history[position]) {
            history = history.slice(Math.max(0, position + 2 - HistoryLimit), position + 1);
            history.push(next);
            position = history.length - 1;
        }
        send();
        view.render();
        updateBars();
    }

    function step(offset) {
        if (broken() || position + offset < 0 || position + offset >= history.length) return;
        position += offset;
        store.doc = M.parse(history[position]);
        store.selection.clear();
        send();
        view.render();
        updateBars();
    }

    function load(msg) {
        if (msg.path === path && msg.text === text && !broken()) return;
        const samePath = msg.path === path;
        if (editing) editing.finish();
        Ui.closePanel();
        Ui.hideMenu();
        if (path && !broken()) sessions.set(path, { text, history, position, view: store.view });
        if (!samePath) files.clear();

        path = msg.path;
        text = msg.text;
        store.textContext = msg.context || {};
        store.selection.clear();
        view.reset();
        try {
            store.doc = M.parse(text);
            error.hidden = true;
        } catch (e) {
            // 不能解析時完全不允許操作，才不會用空畫布蓋掉使用者的檔案
            store.doc = { nodes: [], edges: [], extra: {} };
            error.textContent = '無法顯示這個畫布\n' + e.message + '\n\n按 Ctrl+U 檢視原始碼';
            error.hidden = false;
        }
        const session = sessions.get(path);
        if (session && session.text === text) {
            ({ history, position } = session);
        } else {
            history = [broken() ? text : M.serialize(store.doc)];
            position = 0;
        }
        if (session) store.view = session.view;
        needFit = !session && !view.fit(M.bounds(store.doc.nodes));
        view.applyView();
        view.render();
        updateBars();
    }

    // ------------------------------------------------------------------
    // 檔案卡片的內容
    // ------------------------------------------------------------------

    function request(file) {
        if (!waiting.has(file)) {
            waiting.set(file, []);
            post({ type: 'requestFile', path, file });
        }
        return null;
    }

    function fileInfo(file) {
        const known = files.get(file);
        if (known) return Promise.resolve(known);
        request(file);
        return new Promise(resolve => waiting.get(file).push(resolve));
    }

    function onFile(msg) {
        if (msg.path !== path) return;
        files.set(msg.file, msg.info);
        const resolvers = waiting.get(msg.file) || [];
        waiting.delete(msg.file);
        resolvers.forEach(r => r(msg.info));
        for (const n of store.doc.nodes) if (n.type === 'file' && n.file === msg.file && view.node(n.id)) view.updateNode(n);
    }

    // 磁碟上的檔案有變動：重新要求畫布用到的檔案，內容沒變的卡片不會重畫
    function refreshFiles() {
        const used = new Set(store.doc.nodes.filter(n => n.type === 'file').map(n => n.file));
        for (const file of files.keys()) if (!used.has(file)) files.delete(file);
        used.forEach(request);
    }

    function listFiles() {
        return new Promise(resolve => {
            fileListWaiting.push(resolve);
            post({ type: 'listFiles', path });
        });
    }

    // ------------------------------------------------------------------
    // 新增、刪除、修改
    // ------------------------------------------------------------------

    function select(...ids) {
        store.selection = new Set(ids);
        view.renderSelection();
        updateBars();
    }

    function addNode(props, at) {
        const p = at || view.toWorld(viewport.clientWidth / 2, viewport.clientHeight / 2);
        const { width, height, ...rest } = props;
        const n = { id: M.newId(), ...rest, x: snap(p.x - width / 2), y: snap(p.y - height / 2), width, height };
        if (!at) {
            // 從工具列新增：避開已有的卡片往下排，不在視窗內時把畫面移過去
            const taken = () => store.doc.nodes.find(o => o.type !== 'group' && M.intersects(o, n));
            for (let o = taken(); o && n.type !== 'group'; o = taken()) n.y = snap(o.y + o.height + 2 * Grid + Grid / 2);
            const c = M.center(n), { x, y, s } = store.view;
            if (c.y * s + y > viewport.clientHeight - 60) {
                store.view = { s, x, y: viewport.clientHeight / 2 - c.y * s };
                view.applyView();
            }
        }
        store.doc.nodes.push(n);
        return n;
    }

    function addText(at, value) {
        const n = addNode({ type: 'text', text: value || '', width: 250, height: 60 }, at);
        select(n.id);
        commit();
        if (!value) editNode(n);
    }

    function imageSize(url) {
        return new Promise(resolve => {
            const img = new Image();
            img.onload = () => resolve({ w: img.naturalWidth, h: img.naturalHeight });
            img.onerror = () => resolve(null);
            img.src = url;
        });
    }

    async function addFile(file, at) {
        const target = path;
        const info = await fileInfo(file);
        let width = 400, height = info.kind === 'markdown' ? 400 : 100;
        if (info.kind === 'image') {
            const size = await imageSize(info.url);
            if (size && size.w && size.h) {
                width = Math.max(MinSize, Math.min(400, size.w));
                height = Math.max(MinSize, Math.round(width * size.h / size.w));
            }
        }
        if (path !== target || broken()) return;   // 等待期間已切到別的畫布
        const n = addNode({ type: 'file', file, width, height }, at);
        select(n.id);
        commit();
    }

    async function pickFile(filter, placeholder, at) {
        const target = path;
        const all = (await listFiles()).filter(f => filter.test(f));
        const file = await Ui.ask(placeholder, '↑↓ 選擇，Enter 加入，Esc 取消', query =>
            all.filter(f => query.split(/\s+/).every(word => f.toLowerCase().includes(word))).slice(0, 200));
        if (file && path === target) addFile(file, at);
    }

    async function pickLink(at) {
        const target = path;
        const input = await Ui.ask('https://…', 'Enter 加入，Esc 取消');
        if (!input || path !== target) return;
        const url = /^https?:\/\//i.test(input) ? input : 'https://' + input;
        const n = addNode({ type: 'link', url, width: 400, height: 100 }, at);
        select(n.id);
        commit();
    }

    // 有選取卡片時把它們框起來，否則在指定位置放空的群組
    function addGroup(at) {
        const box = M.bounds(selectedNodes());
        let n;
        if (box) {
            n = addNode({ type: 'group', label: '未命名群組', width: box.width + 40, height: box.height + 40 }, M.center(box));
            n.x = box.x - 20;
            n.y = box.y - 20;
        } else {
            n = addNode({ type: 'group', label: '未命名群組', width: 400, height: 300 }, at);
        }
        select(n.id);
        commit();
        editNode(n);
    }

    function removeSelected() {
        const gone = store.selection;
        if (!gone.size) return;
        store.doc.nodes = store.doc.nodes.filter(n => !gone.has(n.id));
        store.doc.edges = store.doc.edges.filter(e => !gone.has(e.id) && !gone.has(e.fromNode) && !gone.has(e.toNode));
        store.selection = new Set();
        commit();
    }

    function setColor(color) {
        for (const item of [...selectedNodes(), ...selectedEdges()]) {
            if (color) item.color = color;
            else delete item.color;
        }
        commit();
    }

    function toFront() {
        const front = new Set(selectedNodes().map(n => n.id));
        store.doc.nodes = [...store.doc.nodes.filter(n => !front.has(n.id)), ...store.doc.nodes.filter(n => front.has(n.id))];
        commit();
    }

    // 連線方向：單向 → 雙向 → 沒有箭頭
    function cycleDirection(e) {
        const start = e.fromEnd === 'arrow', end = e.toEnd !== 'none';
        delete e.fromEnd;
        delete e.toEnd;
        if (end && !start) e.fromEnd = 'arrow';
        else if (end) e.toEnd = 'none';
        commit();
    }

    function openNode(n) {
        if (n.type === 'file') post({ type: 'openFile', path, file: n.file });
        else if (n.type === 'link') post({ type: 'link', href: n.url });
    }

    // ------------------------------------------------------------------
    // 就地編輯
    // ------------------------------------------------------------------

    /** 讓 input／textarea 編輯一段文字：輸入時即送出（不記復原），結束時記一筆復原。 */
    function startEdit(input, value, apply, cleanup) {
        if (editing) editing.finish();
        input.value = value;
        const session = {
            finish() {
                if (editing !== session) return;
                editing = null;   // 先清掉：移除元素會再觸發 blur
                cleanup();
                commit();
            }
        };
        editing = session;
        input.addEventListener('input', () => { apply(input.value); send(); });
        input.addEventListener('blur', () => session.finish());
        input.addEventListener('keydown', e => {
            const save = (e.ctrlKey && e.key.toLowerCase() === 's');
            if (!save) e.stopPropagation();
            if (e.isComposing) return;
            if (e.key === 'Escape' || (e.key === 'Enter' && input.tagName === 'INPUT')) {
                e.preventDefault();
                session.finish();
                viewport.focus();
            }
        });
        input.focus();
        input.select();
        updateBars();
    }

    function editNode(n) {
        const item = view.node(n.id);
        if (n.type === 'text') {
            const area = document.createElement('textarea');
            area.spellcheck = false;
            item.el.classList.add('editing');
            item.frame.append(area);
            startEdit(area, n.text || '', v => { n.text = v; }, () => {
                item.el.classList.remove('editing');
                area.remove();
            });
            area.setSelectionRange(area.value.length, area.value.length);
        } else if (n.type === 'group') {
            const input = document.createElement('input');
            input.className = 'inline-edit';
            item.name.replaceChildren(input);
            startEdit(input, n.label || '', v => { n.label = v; }, () => input.remove());
        } else {
            openNode(n);
        }
    }

    function editEdge(e) {
        if (!byId(e.fromNode) || !byId(e.toNode)) return;
        const mid = view.edgeMid(e);
        const box = document.createElement('div');
        box.className = 'edge-label';
        box.style.left = mid.x + 'px';
        box.style.top = mid.y + 'px';
        const input = document.createElement('input');
        input.className = 'inline-edit';
        box.append(input);
        document.getElementById('labels').append(box);
        startEdit(input, e.label || '', v => {
            if (v) e.label = v;
            else delete e.label;
        }, () => box.remove());
    }

    // ------------------------------------------------------------------
    // 滑鼠
    // ------------------------------------------------------------------

    /** 追蹤一次拖曳。超過 3px 才算開始，避免點選時誤移動；capture 也延後，否則 click／dblclick 的目標會變成 viewport。 */
    function track(e, { begin, move, end }) {
        let started = false;
        function onMove(ev) {
            if (!started) {
                if (Math.hypot(ev.clientX - e.clientX, ev.clientY - e.clientY) < 3) return;
                started = dragging = true;
                viewport.setPointerCapture(e.pointerId);
                if (begin) begin();
                updateBars();
            }
            move(ev);
        }
        function onEnd(ev) {
            viewport.removeEventListener('pointermove', onMove);
            viewport.removeEventListener('pointerup', onEnd);
            viewport.removeEventListener('pointercancel', onEnd);
            dragging = false;
            if (end) end(started, ev);
            updateBars();
        }
        viewport.addEventListener('pointermove', onMove);
        viewport.addEventListener('pointerup', onEnd);
        viewport.addEventListener('pointercancel', onEnd);
    }

    function pan(e) {
        const { x, y, s } = store.view;
        viewport.classList.add('panning');
        track(e, {
            move(ev) {
                store.view = { s, x: x + ev.clientX - e.clientX, y: y + ev.clientY - e.clientY };
                view.applyView();
            },
            end: () => viewport.classList.remove('panning')
        });
    }

    function dragNodes(e, n) {
        const wasSelected = store.selection.has(n.id);
        if (e.shiftKey) {
            if (!wasSelected) select(...store.selection, n.id);
        } else if (!wasSelected) {
            select(n.id);
        }
        let origin, ids;
        track(e, {
            begin() {
                ids = M.withGroupContents(store.doc, store.selection);
                origin = store.doc.nodes.filter(m => ids.has(m.id)).map(m => ({ n: m, x: m.x, y: m.y }));
            },
            move(ev) {
                const dx = snap((ev.clientX - e.clientX) / store.view.s), dy = snap((ev.clientY - e.clientY) / store.view.s);
                for (const o of origin) {
                    o.n.x = o.x + dx;
                    o.n.y = o.y + dy;
                    view.placeNode(o.n);
                }
                view.updateEdges(ids);
            },
            end(moved) {
                if (moved) commit();
                else if (e.shiftKey && wasSelected) select(...[...store.selection].filter(id => id !== n.id));
                else if (!e.shiftKey && store.selection.size > 1) select(n.id);
            }
        });
    }

    function resizeNode(e, n, handle) {
        if (!store.selection.has(n.id)) select(n.id);
        const { x, y, width, height } = n;
        track(e, {
            move(ev) {
                const dx = (ev.clientX - e.clientX) / store.view.s, dy = (ev.clientY - e.clientY) / store.view.s;
                if (handle.includes('e')) n.width = Math.max(MinSize, snap(x + width + dx) - x);
                if (handle.includes('s')) n.height = Math.max(MinSize, snap(y + height + dy) - y);
                if (handle.includes('w')) {
                    n.x = Math.min(x + width - MinSize, snap(x + dx));
                    n.width = x + width - n.x;
                }
                if (handle.includes('n')) {
                    n.y = Math.min(y + height - MinSize, snap(y + dy));
                    n.height = y + height - n.y;
                }
                view.placeNode(n);
                view.updateEdges(new Set([n.id]));
            },
            end(moved) { if (moved) commit(); }
        });
    }

    function connect(e, from, side) {
        const start = M.anchor(from, side);
        let target = null;
        const setTarget = n => {
            if (target) view.node(target.id).el.classList.remove('target');
            target = n;
            if (target) view.node(target.id).el.classList.add('target');
        };
        track(e, {
            begin: () => viewport.classList.add('connecting'),
            move(ev) {
                const p = view.toWorld(ev.clientX, ev.clientY);
                const under = document.elementFromPoint(ev.clientX, ev.clientY);
                const el = under && under.closest('.node');
                const n = el && el.dataset.id !== from.id ? byId(el.dataset.id) : null;
                if (n !== target) setTarget(n);
                const toSide = target ? M.nearestSide(target, p) : opposite(side);
                view.showDraft(M.curve(start, side, target ? M.anchor(target, toSide) : p, toSide));
            },
            end(moved, ev) {
                viewport.classList.remove('connecting');
                view.showDraft(null);
                const to = target;
                setTarget(null);
                if (!moved || ev.type === 'pointercancel') return;
                const p = view.toWorld(ev.clientX, ev.clientY);
                const edge = { id: M.newId(), fromNode: from.id, fromSide: side, toNode: '', toSide: '' };
                if (to) {
                    edge.toNode = to.id;
                    edge.toSide = M.nearestSide(to, p);
                    store.doc.edges.push(edge);
                    select(edge.id);
                    commit();
                    return;
                }
                // 放在空白處：新增一張相連的卡片
                const n = addNode({ type: 'text', text: '', width: 250, height: 60 }, p);
                const [nx, ny] = M.Normal[side];
                n.x = snap(p.x + (nx - 1) * n.width / 2);
                n.y = snap(p.y + (ny - 1) * n.height / 2);
                edge.toNode = n.id;
                edge.toSide = opposite(side);
                store.doc.edges.push(edge);
                select(n.id);
                commit();
                editNode(n);
            }
        });
    }

    function opposite(side) {
        return M.Sides[(M.Sides.indexOf(side) + 2) % 4];
    }

    function marquee(e) {
        const el = document.getElementById('marquee');
        const base = e.shiftKey ? [...store.selection] : [];
        if (!e.shiftKey) select();
        const a = view.toWorld(e.clientX, e.clientY);
        track(e, {
            begin() { el.hidden = false; },
            move(ev) {
                el.style.left = Math.min(e.clientX, ev.clientX) + 'px';
                el.style.top = Math.min(e.clientY, ev.clientY) + 'px';
                el.style.width = Math.abs(ev.clientX - e.clientX) + 'px';
                el.style.height = Math.abs(ev.clientY - e.clientY) + 'px';
                const b = view.toWorld(ev.clientX, ev.clientY);
                const box = { x: Math.min(a.x, b.x), y: Math.min(a.y, b.y), width: Math.abs(a.x - b.x), height: Math.abs(a.y - b.y) };
                // 群組要整個框住才算，否則在群組內框選卡片時會連群組一起選到
                const hit = store.doc.nodes.filter(n => n.type === 'group' ? M.contains(box, n) : M.intersects(box, n));
                select(...base, ...hit.map(n => n.id));
            },
            end() { el.hidden = true; }
        });
    }

    viewport.addEventListener('pointerdown', e => {
        Ui.hideMenu();
        if (broken() || dragging || e.target.closest('textarea, input')) return;
        if (editing) editing.finish();
        viewport.focus({ preventScroll: true });
        if (e.button === 1 || (e.button === 0 && spaceDown)) {
            e.preventDefault();
            pan(e);
            return;
        }
        const nodeEl = e.target.closest('.node'), edgeEl = e.target.closest('.edge, .edge-label');
        const n = nodeEl && byId(nodeEl.dataset.id);
        if (e.button === 2) {
            const id = n ? n.id : edgeEl && edgeEl.dataset.id;
            if (id && !store.selection.has(id)) select(id);
            else if (!id) select();
            return;
        }
        if (e.button !== 0) return;
        if (n && e.target.dataset.side) connect(e, n, e.target.dataset.side);
        else if (n && e.target.dataset.resize) resizeNode(e, n, e.target.dataset.resize);
        else if (n && onScrollbar(e)) return;
        else if (n) dragNodes(e, n);
        else if (edgeEl) select(...(e.shiftKey ? store.selection : []), edgeEl.dataset.id);
        else marquee(e);
    });

    // 點在卡片的捲軸上時交給瀏覽器捲動，不要拖走卡片
    function onScrollbar(e) {
        const body = e.target.closest('.body');
        if (!body || body !== e.target) return false;
        const r = body.getBoundingClientRect();
        return e.clientX > r.left + body.clientWidth * store.view.s || e.clientY > r.top + body.clientHeight * store.view.s;
    }

    viewport.addEventListener('mousedown', e => { if (e.button === 1) e.preventDefault(); });   // 不要啟動自動捲動
    viewport.addEventListener('pointermove', e => { pointer = { x: e.clientX, y: e.clientY }; });

    viewport.addEventListener('dblclick', e => {
        if (broken() || editing || e.target.closest('textarea, input, a')) return;
        const nodeEl = e.target.closest('.node'), edgeEl = e.target.closest('.edge, .edge-label');
        if (nodeEl) editNode(byId(nodeEl.dataset.id));
        else if (edgeEl) editEdge(edgeById(edgeEl.dataset.id));
        else addText(view.toWorld(e.clientX, e.clientY));
    });

    document.addEventListener('dragstart', e => e.preventDefault());
    document.addEventListener('click', e => {
        const a = e.target.closest && e.target.closest('a[href]');
        if (!a) return;
        e.preventDefault();
        if (!a.getAttribute('href').startsWith('#')) post({ type: 'link', href: a.href });
    });

    viewport.addEventListener('wheel', e => {
        if (broken()) return;
        if (!e.ctrlKey) {
            // 選取中的卡片與編輯框：內容可捲動時先捲內容
            const area = e.target.closest('textarea, .node.selected .body');
            if (area && area.scrollHeight > area.clientHeight + 1) return;
        }
        e.preventDefault();
        if (e.ctrlKey) {
            view.zoomAt(e.clientX, e.clientY, store.view.s * Math.exp(-e.deltaY * 0.0015));
        } else {
            const [dx, dy] = e.shiftKey && !e.deltaX ? [e.deltaY, 0] : [e.deltaX, e.deltaY];
            store.view = { ...store.view, x: store.view.x - dx, y: store.view.y - dy };
            view.applyView();
        }
        updateBars();
    }, { passive: false });

    // ------------------------------------------------------------------
    // 鍵盤與剪貼簿
    // ------------------------------------------------------------------

    document.addEventListener('keydown', e => {
        const key = e.key.toLowerCase();
        if (e.ctrlKey && !e.shiftKey && !e.altKey && (key === 's' || key === 'u')) {
            e.preventDefault();
            post({ type: key === 's' ? 'save' : 'source' });
            return;
        }
        if (broken() || editing || dragging) return;
        const nodes = selectedNodes();
        const run = action => { e.preventDefault(); action(); };
        if (e.ctrlKey) {
            if (key === 'z') run(() => step(e.shiftKey ? 1 : -1));
            else if (key === 'y') run(() => step(1));
            else if (key === 'a') run(() => select(...store.doc.nodes.map(n => n.id), ...store.doc.edges.map(d => d.id)));
            else if (key === '0') run(() => zoomCenter(1));
            else if (key === '=' || key === '+') run(() => zoomCenter(store.view.s * 1.25));
            else if (key === '-') run(() => zoomCenter(store.view.s / 1.25));
            return;
        }
        const move = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[e.key];
        if (e.key === 'Delete' || e.key === 'Backspace') run(removeSelected);
        else if (e.key === 'Escape') run(() => { Ui.hideMenu(); select(); });
        else if (e.key === ' ') run(() => { spaceDown = true; });
        else if (e.key === 'Enter' && nodes.length === 1) run(() => editNode(nodes[0]));
        else if (e.shiftKey && e.code === 'Digit1') run(() => fitTo(store.doc.nodes));
        else if (e.shiftKey && e.code === 'Digit2' && nodes.length) run(() => fitTo(nodes));
        else if (move && nodes.length) run(() => {
            const ids = M.withGroupContents(store.doc, store.selection);
            for (const n of store.doc.nodes) {
                if (!ids.has(n.id)) continue;
                n.x += move[0] * Grid;
                n.y += move[1] * Grid;
            }
            commit();
        });
    });
    document.addEventListener('keyup', e => { if (e.key === ' ') spaceDown = false; });
    window.addEventListener('blur', () => { spaceDown = false; });

    const inField = () => editing || (document.activeElement && document.activeElement.matches('input, textarea'));

    function copy(e) {
        const nodes = selectedNodes();
        if (inField() || !nodes.length) return false;
        const ids = new Set(nodes.map(n => n.id));
        const part = { nodes, edges: store.doc.edges.filter(d => ids.has(d.fromNode) && ids.has(d.toNode)), extra: {} };
        e.preventDefault();
        e.clipboardData.setData('application/x-json-canvas', M.serialize(part));
        e.clipboardData.setData('text/plain', nodes.map(n => n.text || n.file || n.url || n.label || '').join('\n\n'));
        return true;
    }

    function paste(data) {
        const at = pointer ? view.toWorld(pointer.x, pointer.y) : null;
        const json = data.getData('application/x-json-canvas');
        if (json) {
            const part = M.parse(json);
            const box = M.bounds(part.nodes);
            const p = at || view.toWorld(viewport.clientWidth / 2, viewport.clientHeight / 2);
            const dx = snap(p.x - box.x - box.width / 2), dy = snap(p.y - box.y - box.height / 2);
            const ids = new Map(part.nodes.map(n => [n.id, M.newId()]));
            store.doc.nodes.push(...part.nodes.map(n => ({ ...n, id: ids.get(n.id), x: n.x + dx, y: n.y + dy })));
            store.doc.edges.push(...part.edges.map(d => ({ ...d, id: M.newId(), fromNode: ids.get(d.fromNode), toNode: ids.get(d.toNode) })));
            select(...ids.values());
            commit();
            return;
        }
        const value = data.getData('text/plain').replace(/\r\n?/g, '\n').trim();
        if (/^https?:\/\/\S+$/i.test(value)) {
            const n = addNode({ type: 'link', url: value, width: 400, height: 100 }, at);
            select(n.id);
            commit();
        } else if (value) {
            addText(at, value);
        }
    }

    document.addEventListener('copy', copy);
    document.addEventListener('cut', e => { if (!broken() && copy(e)) removeSelected(); });
    document.addEventListener('paste', e => {
        if (broken() || inField()) return;
        e.preventDefault();
        paste(e.clipboardData);
    });

    // ------------------------------------------------------------------
    // 工具列與選單
    // ------------------------------------------------------------------

    function zoomCenter(scale) {
        view.zoomAt(viewport.clientWidth / 2, viewport.clientHeight / 2, scale);
        updateBars();
    }

    function fitTo(nodes) {
        view.fit(M.bounds(nodes));
        updateBars();
    }

    const undoButton = Ui.button('undo', '復原 (Ctrl+Z)', () => step(-1));
    const redoButton = Ui.button('redo', '重做 (Ctrl+Y)', () => step(1));
    document.getElementById('view-bar').append(
        Ui.button('plus', '放大 (Ctrl+滾輪)', () => zoomCenter(store.view.s * 1.25)),
        Ui.button('fit', '顯示全部 (Shift+1)', () => fitTo(store.doc.nodes)),
        Ui.button('minus', '縮小 (Ctrl+滾輪)', () => zoomCenter(store.view.s / 1.25)),
        undoButton, redoButton);
    document.getElementById('add-bar').append(
        Ui.button('text', '新增卡片（雙擊空白處）', () => addText()),
        Ui.button('note', '加入筆記', () => pickFile(noteExt, '搜尋筆記…')),
        Ui.button('image', '加入圖片', () => pickFile(imageExt, '搜尋圖片…')),
        Ui.button('link', '加入網址', () => pickLink()),
        Ui.button('group', '新增群組（有選取時框住選取的卡片）', () => addGroup()));

    /** 選取項目上方的工具列；拖曳與編輯中隱藏。 */
    function updateBars() {
        undoButton.disabled = position === 0;
        redoButton.disabled = position >= history.length - 1;
        const nodes = selectedNodes(), edges = selectedEdges();
        selectionBar.hidden = !(nodes.length || edges.length) || dragging || !!editing;
        if (selectionBar.hidden) return;

        const buttons = [Ui.button('trash', '刪除 (Delete)', removeSelected)];
        for (const [color, name] of [['', '預設顏色'], ['1', '紅'], ['2', '橘'], ['3', '黃'], ['4', '綠'], ['5', '青'], ['6', '紫']]) {
            buttons.push(Ui.swatch(color, name, () => setColor(color)));
        }
        if (nodes.length) buttons.push(Ui.button('fit', '縮放到選取範圍 (Shift+2)', () => fitTo(nodes)));
        if (nodes.length === 1 && !edges.length) {
            const [n] = nodes;
            const editable = n.type === 'text' || n.type === 'group';
            if (editable) buttons.push(Ui.button('edit', n.type === 'group' ? '重新命名 (Enter)' : '編輯 (Enter)', () => editNode(n)));
            else if (n.type === 'file' || n.type === 'link') buttons.push(Ui.button('open', '開啟（雙擊）', () => openNode(n)));
        } else if (edges.length === 1 && !nodes.length) {
            buttons.push(Ui.button('arrow', '切換方向：單向／雙向／無箭頭', () => cycleDirection(edges[0])));
            buttons.push(Ui.button('edit', '編輯標籤（雙擊）', () => editEdge(edges[0])));
        }
        selectionBar.replaceChildren(...buttons);

        let anchor;
        if (nodes.length) {
            const box = M.bounds(nodes);
            anchor = { x: box.x + box.width / 2, y: box.y };
        } else if (byId(edges[0].fromNode) && byId(edges[0].toNode)) {
            anchor = view.edgeMid(edges[0]);
        } else {
            selectionBar.hidden = true;
            return;
        }
        const { x, y, s } = store.view, half = selectionBar.offsetWidth / 2 + 4;
        selectionBar.style.left = Math.min(innerWidth - half, Math.max(half, anchor.x * s + x)) + 'px';
        selectionBar.style.top = Math.min(innerHeight - 8, Math.max(selectionBar.offsetHeight + 4, anchor.y * s + y - 32)) + 'px';
    }

    document.addEventListener('contextmenu', e => {
        if (e.target.closest('textarea, input')) return;
        e.preventDefault();
        if (broken() || !viewport.contains(e.target)) return;
        const at = view.toWorld(e.clientX, e.clientY);
        const nodes = selectedNodes(), edges = selectedEdges();
        const items = [];
        if (nodes.length === 1) items.push({ text: nodes[0].type === 'text' || nodes[0].type === 'group' ? '編輯' : '開啟', key: 'Enter', action: () => editNode(nodes[0]) });
        if (nodes.length) {
            items.push({ text: '建立群組', action: () => addGroup() }, { text: '移到最上層', action: toFront }, { text: '複製', key: 'Ctrl+C', action: () => document.execCommand('copy') });
        }
        if (edges.length === 1 && !nodes.length) items.push({ text: '編輯標籤', action: () => editEdge(edges[0]) }, { text: '切換方向', action: () => cycleDirection(edges[0]) });
        if (nodes.length || edges.length) items.push(null, { text: '刪除', key: 'Delete', action: removeSelected });
        else items.push(
            { text: '新增卡片', key: '雙擊', action: () => addText(at) },
            { text: '加入筆記…', action: () => pickFile(noteExt, '搜尋筆記…', at) },
            { text: '加入圖片…', action: () => pickFile(imageExt, '搜尋圖片…', at) },
            { text: '加入網址…', action: () => pickLink(at) },
            { text: '新增群組', action: () => addGroup(at) });
        Ui.showMenu(e.clientX, e.clientY, items);
    });

    // ------------------------------------------------------------------
    // 主程式訊息
    // ------------------------------------------------------------------

    new ResizeObserver(() => {
        if (needFit && view.fit(M.bounds(store.doc.nodes))) needFit = false;
        updateBars();
    }).observe(viewport);

    window.ShellMarkdown.onThemeChanged(() => view.redrawContent());

    if (host) {
        host.addEventListener('message', e => {
            const msg = e.data;
            if (!msg || typeof msg !== 'object') return;
            if (msg.type === 'load') load(msg);
            else if (msg.type === 'file') onFile(msg);
            else if (msg.type === 'files') fileListWaiting.splice(0).forEach(r => r(msg.files));
            else if (msg.type === 'filesChanged') refreshFiles();
            else if (msg.type === 'context') {
                if (JSON.stringify(msg.context) === JSON.stringify(store.textContext)) return;
                store.textContext = msg.context;
                view.redrawContent();
            }
            else if (msg.type === 'dropFile' && !broken()) addFile(msg.file, view.toWorld(msg.x, msg.y));
        });
    }
    post({ type: 'ready' });
})();
