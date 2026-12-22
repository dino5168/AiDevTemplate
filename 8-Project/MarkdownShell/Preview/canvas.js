// 畫布頁：選取、拖曳、縮放、連線、編輯、復原，以及與主程式（Features/CanvasView）的訊息。
// 每次變更立即把整份 .canvas 文字送給主程式，由主程式合併短時間內的變更後存檔。
'use strict';

(function () {
    const M = window.CanvasModel, S = window.CanvasShapes, L = window.CanvasLines, Ui = window.CanvasUi;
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
    const exporter = window.createCanvasExport(store, view, fileInfo);
    const selectionBar = document.getElementById('selection-bar');
    const error = document.getElementById('error');

    let path = '';
    let text = '';              // 最後一次與主程式交換的內容
    let history = [''], position = 0;
    let needFit = false;
    let editing = null;         // { finish }
    let dragging = false;
    let tool = null;            // 工具列選中的繪圖工具：{ key, locked } 加上 shape 或 line（新連線的欄位）
    const toolButtons = new Map();             // 工具的 key -> 工具列按鈕
    let styleOpen = false;      // 樣式面板是否開啟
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
    const pointBox = p => ({ x: p.x, y: p.y, width: 0, height: 0 });
    /** 節點加上獨立端點的範圍。 */
    const extent = (nodes, edges) => M.bounds([...nodes, ...edges.flatMap(L.freePoints).map(pointBox)]);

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
        exporter.end();
        if (msg.path === path && msg.text === text && !broken()) return;
        const samePath = msg.path === path;
        if (editing) editing.finish();
        Ui.closePanel();
        setTool(null);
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
        needFit = !session && !view.fit(extent(store.doc.nodes, store.doc.edges), bars.padding());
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

    function toBack() {
        const back = new Set(selectedNodes().map(n => n.id));
        store.doc.nodes = [...store.doc.nodes.filter(n => back.has(n.id)), ...store.doc.nodes.filter(n => !back.has(n.id))];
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
                if (n.shape === 'label' && !(n.text || '').trim()) {
                    // 空的純文字看不到也點不到，不留在檔案裡
                    store.doc.nodes = store.doc.nodes.filter(o => o !== n);
                    store.doc.edges = store.doc.edges.filter(e => e.fromNode !== n.id && e.toNode !== n.id);
                    store.selection.delete(n.id);
                } else if (n.shape === 'label' || n.shape === 'uml') {
                    view.updateNode(n);
                    n.height = Math.max(n.height, Math.ceil(item.body.scrollHeight / Grid) * Grid);
                }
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
        const mid = view.edgeMid(e);
        if (!mid) return;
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

    /** 記住 ids 的位置，回傳把它們移動 (dx, dy) 的函式；線只有獨立的端點會移動。 */
    function mover(ids) {
        const items = [...store.doc.nodes.filter(n => ids.has(n.id)), ...store.doc.edges.filter(d => ids.has(d.id)).flatMap(L.freePoints)]
            .map(o => ({ o, x: o.x, y: o.y }));
        return (dx, dy) => {
            for (const { o, x, y } of items) {
                o.x = x + dx;
                o.y = y + dy;
                if (o.id) view.placeNode(o);
            }
            view.updateEdges(ids);
        };
    }

    /** n：節點或連線。 */
    function dragItem(e, n) {
        const wasSelected = store.selection.has(n.id);
        if (e.shiftKey) {
            if (!wasSelected) select(...store.selection, n.id);
        } else if (!wasSelected) {
            select(n.id);
        }
        let shift;
        track(e, {
            begin() {
                shift = mover(M.withGroupContents(store.doc, store.selection));
            },
            move(ev) {
                shift(snap((ev.clientX - e.clientX) / store.view.s), snap((ev.clientY - e.clientY) / store.view.s));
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

    /** 從 from 的連接點 port（{ side, at }）拉出一條線。 */
    function connect(e, from, port) {
        const shape = S.of(from);
        // 圖形之間用直角折線（流程圖），卡片維持曲線
        const edge = { id: M.newId(), ...(shape ? { route: 'ortho' } : {}) };
        L.setEnd(edge, 'from', { node: from, ...port });
        let target = null;
        track(e, {
            begin: () => viewport.classList.add('connecting'),
            move(ev) {
                const p = view.toWorld(ev.clientX, ev.clientY);
                const under = document.elementFromPoint(ev.clientX, ev.clientY);
                const el = under && under.closest('.node');
                const reach = 10 / store.view.s;
                // 沒有指著節點時也找附近的，角落與邊上的連接點才容易對準
                if (el) target = el.dataset.id !== from.id ? byId(el.dataset.id) : null;
                else target = L.endAt(store.doc, p, reach, from.id).node || null;
                const to = target ? { node: target, ...M.nearestPort(target, p, reach) } : { point: p };
                L.setEnd(edge, 'to', to);
                if (!target) edge.toSide = opposite(M.exitSide(from, port.side, port.at, p));   // 與放開後新增的卡片同方向
                markTarget(target, to);
                view.showDraft(L.geometry(edge, new Map([from, target].filter(Boolean).map(n => [n.id, n]))));
            },
            end(moved, ev) {
                viewport.classList.remove('connecting');
                view.showDraft(null);
                markTarget(null);
                if (!moved || ev.type === 'pointercancel') return;
                const p = view.toWorld(ev.clientX, ev.clientY);
                if (target) {
                    store.doc.edges.push(edge);
                    select(edge.id);
                    commit();
                    return;
                }
                // 放在空白處：新增一張相連的卡片；從圖形拉出時用同樣的圖形
                const same = shape && from.shape !== 'label' && from.shape !== 'uml';
                const n = addNode(same ? { type: 'text', shape: from.shape, text: '', width: from.width, height: from.height }
                    : { type: 'text', text: '', width: 250, height: 60 }, p);
                const side = M.exitSide(from, port.side, port.at, p), [nx, ny] = M.Normal[side];
                n.x = snap(p.x + (nx - 1) * n.width / 2);
                n.y = snap(p.y + (ny - 1) * n.height / 2);
                L.setEnd(edge, 'to', { node: n, side: opposite(side) });
                store.doc.edges.push(edge);
                select(n.id);
                commit();
                editNode(n);
            }
        });
    }

    /** 標示連線的目標節點與會接上的連接點；n 為 null 時清除。 */
    function markTarget(n, port) {
        for (const el of document.querySelectorAll('.node.target')) el.classList.remove('target');
        for (const el of document.querySelectorAll('.port.active')) el.classList.remove('active');
        if (!n) return;
        const item = view.node(n.id), hit = item.ports.find(o => o.side === port.side && o.at === port.at);
        item.el.classList.add('target');
        if (hit) hit.el.classList.add('active');
    }

    // ----- 繪圖工具 -----
    function setTool(next) {
        tool = next;
        viewport.classList.toggle('drawing', !!tool);
        for (const [key, b] of toolButtons) {
            b.classList.toggle('active', !!tool && tool.key === key);
            b.classList.toggle('locked', !!tool && tool.key === key && !!tool.locked);
        }
    }

    /** 畫完一個：回到選取；鎖定的工具繼續畫。 */
    function finishTool() {
        if (tool && !tool.locked) setTool(null);
    }

    const shapeProps = shape => {
        const { text = '', size: [width, height] } = S.Shapes[shape];
        return { type: 'text', shape, text, width, height };
    };

    /** 圖形加入後：選取、記入復原，需要文字的直接開始輸入。 */
    function finishShape(n) {
        view.render();
        select(n.id);
        // 純文字等輸入完才記入復原，空的不留下
        if (n.shape !== 'label') commit();
        if (n.shape === 'label' || n.shape === 'uml') {
            editNode(n);
            document.activeElement.select();   // UML 的範本文字：直接打字就取代
        }
    }

    /** 拖曳畫出圖形（Shift 為等寬高）；只點一下時用預設大小。 */
    function drawShape(e, shape) {
        const a = view.toWorld(e.clientX, e.clientY);
        let n = null;
        select();
        track(e, {
            begin() {
                n = addNode(shapeProps(shape), a);
                view.render();
            },
            move(ev) {
                const b = view.toWorld(ev.clientX, ev.clientY), x = snap(a.x), y = snap(a.y);
                let w = Math.max(MinSize, Math.abs(snap(b.x) - x)), h = Math.max(MinSize, Math.abs(snap(b.y) - y));
                if (ev.shiftKey) w = h = Math.max(w, h);
                Object.assign(n, { x: b.x < a.x ? x - w : x, y: b.y < a.y ? y - h : y, width: w, height: h });
                view.placeNode(n);
            },
            end() {
                finishTool();
                finishShape(n || addNode(shapeProps(shape), a));
            }
        });
    }

    /** 從工具列拖到畫布的線：獨立的線，中心在放開的位置。 */
    function dropLine(props, at) {
        const edge = { id: M.newId(), ...props }, dy = props.route === 'straight' ? 0 : 30;
        L.setEnd(edge, 'from', { point: { x: snap(at.x - 60), y: snap(at.y + dy) } });
        L.setEnd(edge, 'to', { point: { x: snap(at.x + 60), y: snap(at.y - dy) } });
        store.doc.edges.push(edge);
        view.render();
        select(edge.id);
        commit();
    }

    /** 拖曳連線的一端：靠近節點時吸附，否則是對齊格線的獨立端點。 */
    function moveEnd(edge, end, ev) {
        const p = view.toWorld(ev.clientX, ev.clientY);
        const other = edge[(end === 'from' ? 'to' : 'from') + 'Node'];
        const target = L.endAt(store.doc, p, 10 / store.view.s, other);
        if (target.point) target.point = { x: snap(p.x), y: snap(p.y) };
        L.setEnd(edge, end, target);
        markTarget(target.node, target);
    }

    function drawLine(e, props) {
        let edge = null;
        select();
        track(e, {
            begin() {
                edge = { id: M.newId(), ...props };
                moveEnd(edge, 'from', e);
                moveEnd(edge, 'to', e);
                store.doc.edges.push(edge);
                view.render();
            },
            move(ev) {
                moveEnd(edge, 'to', ev);
                view.updateEdges(new Set([edge.id]));
            },
            end(moved) {
                if (!moved) return;   // 只點一下不畫線，工具維持選取
                markTarget(null);
                finishTool();
                select(edge.id);
                commit();
            }
        });
    }

    function dragEnd(e, edge, end) {
        track(e, {
            move(ev) {
                moveEnd(edge, end, ev);
                view.updateEdges(new Set([edge.id]));
            },
            end(moved) {
                markTarget(null);
                if (moved) commit();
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
                const lines = store.doc.edges.filter(d => {
                    const mine = L.freePoints(d);
                    return mine.length && mine.every(p => M.contains(box, pointBox(p)));
                });
                select(...base, ...hit.map(n => n.id), ...lines.map(d => d.id));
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
        if (tool && e.button === 0) {
            if (tool.shape) drawShape(e, tool.shape);
            else drawLine(e, tool.line);
            return;
        }
        setTool(null);
        const nodeEl = e.target.closest('.node'), edgeEl = e.target.closest('.edge, .edge-label');
        const n = nodeEl && byId(nodeEl.dataset.id);
        if (e.button === 2) {
            const id = n ? n.id : edgeEl && edgeEl.dataset.id;
            if (id && !store.selection.has(id)) select(id);
            else if (!id) select();
            return;
        }
        if (e.button !== 0) return;
        if (e.target.dataset.end) dragEnd(e, selectedEdges()[0], e.target.dataset.end);
        else if (n && e.target.dataset.side) connect(e, n, portOf(e.target));
        else if (n && e.target.dataset.resize) resizeNode(e, n, e.target.dataset.resize);
        else if (n && onScrollbar(e)) return;
        else if (n) dragItem(e, n);
        else if (edgeEl) dragItem(e, edgeById(edgeEl.dataset.id));
        else marquee(e);
    });

    function portOf(el) {
        const { side, at } = el.dataset;
        return at === undefined ? { side } : { side, at: Number(at) };
    }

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
        if (broken() || editing || tool || e.target.closest('textarea, input, a, .handle')) return;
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
            const area = e.target.closest('textarea, .node.card.selected .body');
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
        if (broken() || editing || dragging || exporter.active()) return;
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
        else if (e.key === 'Escape') run(() => { Ui.hideMenu(); if (tool) setTool(null); else select(); });
        else if (e.key === ' ') run(() => { spaceDown = true; });
        else if (e.key === 'Enter' && nodes.length === 1) run(() => editNode(nodes[0]));
        else if (e.shiftKey && e.code === 'Digit1') run(() => fitTo(store.doc.nodes, store.doc.edges));
        else if (e.shiftKey && e.code === 'Digit2' && nodes.length) run(() => fitTo(nodes));
        else if (move && store.selection.size) run(() => {
            mover(M.withGroupContents(store.doc, store.selection))(move[0] * Grid, move[1] * Grid);
            commit();
        });
    });
    document.addEventListener('keyup', e => { if (e.key === ' ') spaceDown = false; });
    window.addEventListener('blur', () => { spaceDown = false; });

    const inField = () => editing || (document.activeElement && document.activeElement.matches('input, textarea'));

    function copy(e) {
        const nodes = selectedNodes();
        const ids = new Set(nodes.map(n => n.id));
        // 兩端都在選取範圍內的連線，以及選取的獨立線
        const edges = store.doc.edges.filter(d => {
            const attached = [d.fromPoint ? null : d.fromNode, d.toPoint ? null : d.toNode].filter(id => id !== null);
            return attached.every(id => ids.has(id)) && (attached.length || store.selection.has(d.id));
        });
        if (inField() || !(nodes.length || edges.length)) return false;
        const part = { nodes, edges, extra: {} };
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
            const box = extent(part.nodes, part.edges);
            const p = at || view.toWorld(viewport.clientWidth / 2, viewport.clientHeight / 2);
            const dx = snap(p.x - box.x - box.width / 2), dy = snap(p.y - box.y - box.height / 2);
            const ids = new Map(part.nodes.map(n => [n.id, M.newId()]));
            store.doc.nodes.push(...part.nodes.map(n => ({ ...n, id: ids.get(n.id), x: n.x + dx, y: n.y + dy })));
            const lines = [];
            for (const d of part.edges) {
                d.id = M.newId();
                for (const key of ['fromNode', 'toNode']) if (d[key]) d[key] = ids.get(d[key]);
                for (const p of L.freePoints(d)) {
                    p.x += dx;
                    p.y += dy;
                    lines.push(d.id);
                }
                store.doc.edges.push(d);
            }
            select(...ids.values(), ...lines);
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
        if (broken() || inField() || exporter.active()) return;
        e.preventDefault();
        paste(e.clipboardData);
    });

    // ------------------------------------------------------------------
    // 匯出 PNG：主程式選好檔名後送 export，頁面排好版回 exportReady，主程式擷取完送 exportDone
    // ------------------------------------------------------------------

    const isEmpty = () => !store.doc.nodes.length && !store.doc.edges.length;

    function requestExport() {
        if (!isEmpty()) post({ type: 'exportPng', path });
    }

    async function exportPng() {
        if (editing) editing.finish();
        Ui.closePanel();
        Ui.hideMenu();
        setTool(null);
        select();
        if (isEmpty()) return;
        const target = path, frame = await exporter.begin();
        if (frame) post({ type: 'exportReady', path: target, ...frame });
    }

    function endExport() {
        exporter.end();
        updateBars();
    }

    // ------------------------------------------------------------------
    // 工具列與選單
    // ------------------------------------------------------------------

    function zoomCenter(scale) {
        view.zoomAt(viewport.clientWidth / 2, viewport.clientHeight / 2, scale);
        updateBars();
    }

    function fitTo(nodes, edges = []) {
        view.fit(extent(nodes, edges), bars.padding());
        updateBars();
    }

    const undoButton = Ui.button('undo', '復原 (Ctrl+Z)', () => step(-1));
    const redoButton = Ui.button('redo', '重做 (Ctrl+Y)', () => step(1));

    const exportButton = Ui.button('export', '匯出成 PNG（整份畫布）', requestExport);

    /** 可拖到畫布上放開的按鈕；drop 收到畫布座標。 */
    function draggable(button, drop) {
        window.makeCanvasDraggable(button, (x, y) => {
            if (broken()) return;
            if (editing) editing.finish();
            setTool(null);
            viewport.focus({ preventScroll: true });
            drop(view.toWorld(x, y));
        });
        return button;
    }

    /** 繪圖工具的按鈕：按一下選取（再按取消）、雙擊鎖定連續畫、拖到畫布上直接加入。 */
    function drawButton(key, props, icon, title, drop) {
        const b = Ui.button(icon, title + '\n拖到畫布上放開，或按一下後在畫布上拖曳畫出；雙擊可連續畫（Esc 結束）', () => {
            if (broken()) return;
            setTool(tool && tool.key === key ? null : { key, ...props });
            viewport.focus({ preventScroll: true });   // 焦點留在按鈕上時，Enter 會再按一次
        });
        b.addEventListener('dblclick', () => { if (!broken()) setTool({ key, ...props, locked: true }); });
        toolButtons.set(key, b);
        return draggable(b, drop);
    }

    /** 圖形按鈕的圖示：照預設大小的比例放進 20×18 的範圍，太扁的加高，看起來才一樣大。 */
    function shapeIcon(shape, def) {
        if (shape === 'label') return '<path d="M4 7V4h16v3M9 20h6M12 4v16"/>';
        if (shape === 'cloud') return '<path d="M17.5 19H9a7 7 0 1 1 6.71-9h1.79a4.5 4.5 0 1 1 0 9Z"/>';
        const [w, h] = def.size, k = Math.min(20 / w, 18 / h);
        const [iw, ih] = shape === 'uml' ? [18, 18] : [w * k, Math.max(shape === 'diamond' ? 17 : 14, h * k)];
        const detail = shape === 'uml' ? 'M0 6H18M0 12H18' : def.detail ? def.detail(iw, ih) : '';
        return '<g transform="translate(' + (24 - iw) / 2 + ' ' + (24 - ih) / 2 + ')"><path d="' + def.outline(iw, ih) + '"/><path d="' + detail + '"/></g>';
    }

    const shapeButtons = Object.entries(S.Shapes).map(([shape, def]) =>
        drawButton(shape, { shape }, shapeIcon(shape, def), def.name, at => finishShape(addNode(shapeProps(shape), at))));
    const lineButtons = [
        ['直線箭頭', { route: 'straight' }, 'M4 20 20 4M11 4h9v9'],
        ['折線箭頭', { route: 'ortho' }, 'M3 18h9V7h9M17 3l4 4-4 4'],
        ['曲線箭頭', {}, 'M3 18C15 18 9 7 21 7M17 3l4 4-4 4'],
        ['雙向箭頭', { route: 'straight', fromEnd: 'arrow' }, 'M4 20 20 4M13 4h7v7M11 20H4v-7'],
        ['直線（無箭頭）', { route: 'straight', toEnd: 'none' }, 'M4 20 20 4']
    ].map(([title, line, d]) => drawButton(title, { line }, '<path d="' + d + '"/>', title, at => dropLine(line, at)));
    const contentButtons = [
        ['text', '新增卡片（雙擊空白處）', addText],
        ['note', '加入筆記', at => pickFile(noteExt, '搜尋筆記…', at)],
        ['image', '加入圖片', at => pickFile(imageExt, '搜尋圖片…', at)],
        ['link', '加入網址', pickLink],
        ['group', '新增群組（有選取時框住選取的卡片）', addGroup]
    ].map(([icon, title, add]) => draggable(Ui.button(icon, title, () => add()), add));
    const bars = window.createCanvasBars([
        { id: 'shapes', title: '圖形', dock: 'l', items: shapeButtons },
        { id: 'lines', title: '線條', dock: 't', items: lineButtons },
        { id: 'content', title: '內容', dock: 'b', items: contentButtons },
        { id: 'view', title: '檢視', dock: 'tr', items: [
            Ui.button('plus', '放大 (Ctrl+滾輪)', () => zoomCenter(store.view.s * 1.25)),
            Ui.button('fit', '顯示全部 (Shift+1)', () => fitTo(store.doc.nodes, store.doc.edges)),
            Ui.button('minus', '縮小 (Ctrl+滾輪)', () => zoomCenter(store.view.s / 1.25)),
            undoButton, redoButton, exportButton] }
    ]);
    const stylePanel = window.createStylePanel({
        changed(done) {
            if (done) commit();
            else view.render();
        }
    });
    /** 選取項目上方的工具列；拖曳與編輯中隱藏。 */
    function updateBars() {
        undoButton.disabled = position === 0;
        redoButton.disabled = position >= history.length - 1;
        exportButton.disabled = isEmpty();
        const nodes = selectedNodes(), edges = selectedEdges();
        const shapes = nodes.filter(S.of), styleable = shapes.length + edges.length > 0;
        stylePanel.update(...(styleOpen && !editing && !dragging ? [shapes, edges] : [[], []]));
        selectionBar.hidden = !(nodes.length || edges.length) || dragging || !!editing;
        if (selectionBar.hidden) return;

        const buttons = [Ui.button('trash', '刪除 (Delete)', removeSelected)];
        for (const [color, name] of [['', '預設顏色'], ['1', '紅'], ['2', '橘'], ['3', '黃'], ['4', '綠'], ['5', '青'], ['6', '紫']]) {
            buttons.push(Ui.swatch(color, name, () => setColor(color)));
        }
        if (styleable) {
            const b = Ui.button('style', '樣式：填滿、框線、線型、文字…', () => { styleOpen = !styleOpen; updateBars(); });
            b.classList.toggle('active', styleOpen);
            buttons.push(b);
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
        } else {
            anchor = view.edgeMid(edges[0]);
        }
        if (!anchor) {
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
            items.push({ text: '建立群組', action: () => addGroup() }, { text: '移到最上層', action: toFront }, { text: '移到最下層', action: toBack }, { text: '複製', key: 'Ctrl+C', action: () => document.execCommand('copy') });
        }
        if (edges.length === 1 && !nodes.length) items.push({ text: '編輯標籤', action: () => editEdge(edges[0]) }, { text: '切換方向', action: () => cycleDirection(edges[0]) });
        if (nodes.length || edges.length) items.push(null, { text: '刪除', key: 'Delete', action: removeSelected });
        else items.push(
            { text: '新增卡片', key: '雙擊', action: () => addText(at) },
            { text: '加入筆記…', action: () => pickFile(noteExt, '搜尋筆記…', at) },
            { text: '加入圖片…', action: () => pickFile(imageExt, '搜尋圖片…', at) },
            { text: '加入網址…', action: () => pickLink(at) },
            { text: '新增群組', action: () => addGroup(at) },
            ...(isEmpty() ? [] : [null, { text: '匯出成 PNG…', action: requestExport }]));
        Ui.showMenu(e.clientX, e.clientY, items);
    });

    // ------------------------------------------------------------------
    // 主程式訊息
    // ------------------------------------------------------------------

    new ResizeObserver(() => {
        if (exporter.active()) return;   // 匯出時暫時改了大小，結束後會再觸發
        bars.layout();
        if (needFit && view.fit(extent(store.doc.nodes, store.doc.edges), bars.padding())) needFit = false;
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
            else if (msg.type === 'export') exportPng();
            else if (msg.type === 'exportDone') endExport();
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
