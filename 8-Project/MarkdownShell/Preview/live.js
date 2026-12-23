// 即時編輯（仿 Obsidian Live Preview）：在排版後的畫面直接編輯。編輯器核心是 CodeMirror 6，文件內容永遠是 Markdown 原文
'use strict';

window.ShellLive = (function () {
    const CM = window.CM;
    const { EditorState, EditorView, Annotation, Prec, keymap } = CM;
    const D = window.LiveDecorations;
    const { slugify, resolveUrl } = window.ShellMarkdown;

    const host = document.getElementById('live');
    const fromHost = Annotation.define();   // 主程式送來的內容，不必再送回去
    const saved = new Map();                // 路徑 → { state, scroll }：切換分頁回來時保留復原紀錄、游標與捲動
    let hooks = { edited() { }, openLink() { }, pasteImage() { } };
    let view = null;
    let current = null;   // 顯示中的檔案路徑；null＝沒有在即時編輯

    // ------------------------------------------------------------------
    // 編輯指令
    // ------------------------------------------------------------------

    // 粗體（n＝2）、斜體（n＝1）：選取範圍外已有對應的 * 就拿掉，否則加上；沒有選取時插入成對符號
    function toggleStars(n) {
        const token = '*'.repeat(n);
        return v => {
            const doc = v.state.doc;
            v.dispatch(v.state.changeByRange(({ from, to }) => {
                const before = /\**$/.exec(doc.sliceString(Math.max(0, from - 3), from))[0].length;
                const after = /^\**/.exec(doc.sliceString(to, to + 3))[0].length;
                const stars = Math.min(before, after);   // 1＝斜體、2＝粗體、3＝兩者
                if (n === 2 ? stars >= 2 : stars % 2 === 1) {
                    return {
                        changes: [{ from: from - n, to: from }, { from: to, to: to + n }],
                        range: CM.EditorSelection.range(from - n, to - n)
                    };
                }
                return {
                    changes: [{ from, insert: token }, { from: to, insert: token }],
                    range: CM.EditorSelection.range(from + n, to + n)
                };
            }), { userEvent: 'input', scrollIntoView: true });
            return true;
        };
    }

    function insertLink(v) {
        const { from, to } = v.state.selection.main;
        const text = v.state.sliceDoc(from, to);
        const at = text ? from + text.length + 3 : from + 1;   // 有選取文字：游標停在網址；沒有：停在文字
        v.dispatch({ changes: { from, to, insert: '[' + text + ']()' }, selection: { anchor: at }, userEvent: 'input' });
        return true;
    }

    function inList(state) {
        for (let n = CM.syntaxTree(state).resolveInner(state.selection.main.head, -1); n; n = n.parent) {
            if (n.name === 'ListItem') return true;
        }
        return /^\s*([-*+]|\d+[.)])\s/.test(state.doc.lineAt(state.selection.main.head).text);
    }

    const tab = v => inList(v.state) || !v.state.selection.main.empty ? CM.indentMore(v) : CM.insertTab(v);

    // 上下鍵碰到整塊取代的內容：表格進入儲存格，其他顯示原始碼（預設行為會直接跳過）
    function enterBlock(forward) {
        return v => {
            const range = v.state.selection.main;
            if (!range.empty) return false;
            const doc = v.state.doc;
            const line = doc.lineAt(range.head);
            const block = D.blocksOf(v.state).find(b => forward ? b.from === line.to + 1 : b.to === line.from - 1);
            if (!block) return false;
            const moved = v.moveVertically(range, forward).head;
            if (moved >= line.from && moved <= line.to && moved !== range.head) return false;   // 還在同一段的其他視覺行
            if (block.kind === 'Table' && window.LiveTableWidget.enter(v, block.from, !forward)) return true;
            v.dispatch({ selection: { anchor: forward ? block.from : block.to }, scrollIntoView: true });
            return true;
        };
    }

    // ------------------------------------------------------------------
    // 連結與空白處的點擊
    // ------------------------------------------------------------------

    function scrollToHeading(slug) {
        const used = new Map();
        let target = -1;
        CM.syntaxTree(view.state).iterate({
            enter(node) {
                if (target >= 0) return false;
                if (!/^(ATX|Setext)Heading/.test(node.name)) return node.name === 'Document';
                const text = view.state.sliceDoc(node.from, node.to).replace(/^#+\s*|\s+#+\s*$|\n[=-]+\s*$/g, '');
                const base = slugify(text);
                const n = used.get(base) || 0;
                used.set(base, n + 1);
                if ((n ? base + '-' + n : base) === slug) target = node.from;
                return false;
            }
        });
        if (target >= 0) view.dispatch({ effects: EditorView.scrollIntoView(target, { y: 'start' }) });
    }

    function openLink(href) {
        if (!href.startsWith('#')) return hooks.openLink(resolveUrl(href, D.getContext().docBase));
        try {
            scrollToHeading(decodeURIComponent(href.slice(1)));
        } catch (e) { /* 不合法的 % 編碼：沒有對應的標題 */ }
    }

    // 排版後的連結點一下就開啟；正在編輯（顯示原文）的連結要 Ctrl+點
    function linkAt(e) {
        const el = e.button === 0 && e.target.closest && e.target.closest('.lp-link');
        return el && (e.ctrlKey || !el.classList.contains('lp-open')) ? el.dataset.href : null;
    }

    const clicks = Prec.highest(EditorView.domEventHandlers({
        mousedown(e, v) {
            if (linkAt(e)) {
                e.preventDefault();
                return true;
            }
            // 文件最後是表格、圖表時，點下方空白處要有地方可以打字
            const last = D.blocksOf(v.state).at(-1);
            const end = v.state.doc.length;
            if (e.target === v.contentDOM && last && last.to === end && e.clientY > v.contentDOM.lastElementChild.getBoundingClientRect().bottom) {
                e.preventDefault();
                v.dispatch({ changes: { from: end, insert: '\n' }, selection: { anchor: end + 1 } });
                v.focus();
                return true;
            }
            return false;
        },
        compositionend(e, v) {
            setTimeout(() => separateFromTable(v), 50);
            return false;
        },
        click(e) {
            const href = linkAt(e);
            if (!href) return false;
            e.preventDefault();
            openLink(href);
            return true;
        }
    }));

    // ------------------------------------------------------------------
    // 貼上圖片：主程式讀剪貼簿、存檔，再以 insertText 送回要插入的 Markdown
    // ------------------------------------------------------------------

    // capture 階段：文字與表格儲存格都由這裡先處理；剪貼簿同時有文字（Word、Excel）時照常貼文字
    host.addEventListener('paste', e => {
        const data = e.clipboardData;
        if (current === null || !data || e.target.closest('.cm-panels')) return;
        if (data.getData('text/plain') || ![...data.files].some(f => f.type.startsWith('image/'))) return;
        e.preventDefault();
        e.stopPropagation();
        hooks.pasteImage(current);
    }, true);

    // point：拖放的位置；沒有時插在游標處
    function insertText(path, text, point) {
        if (path !== current) return;
        if (point) return window.LiveDrop.insertAt(view, text, point);
        const active = document.activeElement;
        if (active && active.closest('.lp-table [data-r]')) document.execCommand('insertText', false, text);   // 觸發 input，由表格寫回原文
        else view.dispatch(view.state.replaceSelection(text), { userEvent: 'input.paste', scrollIntoView: true });
    }

    // ------------------------------------------------------------------
    // 緊接在表格下一行的文字會被 Markdown 當成表格的新列：在空白行開始打字時補一個空行隔開
    // ------------------------------------------------------------------

    let tableEnd = null;   // 等待處理的表格結尾；輸入法組字中不能改文件，結束後才補

    function trackTableEnd(u) {
        if (!u.docChanged) return;
        if (tableEnd !== null) tableEnd = u.changes.mapPos(tableEnd, -1);
        else if (u.transactions.some(tr => tr.isUserEvent('input.type'))) {
            const line = u.startState.doc.lineAt(u.startState.selection.main.head);
            const table = !line.length && D.blocksOf(u.startState).find(b => b.kind === 'Table' && b.to === line.from - 1);
            if (table) tableEnd = u.changes.mapPos(table.to, -1);
        }
        separateFromTable(u.view);
    }

    function separateFromTable(v) {
        if (tableEnd === null || v.composing) return;
        const at = tableEnd;
        tableEnd = null;
        if (at >= v.state.doc.length) return;
        const next = v.state.doc.lineAt(at + 1).text.trim();
        if (next && !next.startsWith('|')) v.dispatch({ changes: { from: at, insert: '\n' }, userEvent: 'input' });
    }

    // ------------------------------------------------------------------
    // 建立與切換文件
    // ------------------------------------------------------------------

    const extensions = [
        clicks,
        Prec.high(keymap.of([
            { key: 'Mod-b', run: toggleStars(2) },
            { key: 'Mod-i', run: toggleStars(1) },
            { key: 'Mod-k', run: insertLink },
            { key: 'ArrowDown', run: enterBlock(true) },
            { key: 'ArrowUp', run: enterBlock(false) },
            { key: 'Enter', run: CM.insertNewlineContinueMarkupCommand({ nonTightLists: false }) },
            { key: 'Backspace', run: CM.deleteMarkupBackward },
            { key: 'Tab', run: tab, shift: CM.indentLess }
        ])),
        CM.history(),
        CM.search({ top: true }),
        keymap.of([...CM.defaultKeymap, ...CM.historyKeymap, ...CM.searchKeymap]),
        CM.markdown({ base: CM.commonmarkLanguage, extensions: [CM.GFM, window.LiveSyntax.extension], addKeymap: false, completeHTMLTags: false }),
        CM.indentUnit.of('    '),   // 4 格對 - 與 1. 清單都能成為下一層
        EditorView.lineWrapping,
        EditorView.contentAttributes.of({ spellcheck: 'false' }),
        CM.placeholder('開始輸入…'),
        EditorState.phrases.of({
            'Find': '尋找', 'Replace': '取代', 'next': '下一個', 'previous': '上一個', 'all': '全選', 'match case': '區分大小寫',
            'by word': '全字', 'regexp': '正規表示式', 'replace': '取代', 'replace all': '全部取代', 'close': '關閉',
            'current match': '目前符合', 'on line': '在第', 'replaced $ matches': '已取代 $ 處', 'replaced match on line $': '已取代第 $ 行的符合項目'
        }),
        D.extension,
        EditorView.updateListener.of(u => {
            trackTableEnd(u);
            // 上一行可能又改了文件，一律送出最新內容
            if (u.docChanged && !u.transactions.every(tr => !tr.docChanged || tr.annotation(fromHost))) hooks.edited(current, u.view.state.doc.toString());
        })
    ];

    const createState = text => EditorState.create({ doc: text, extensions });

    // 只取代不同的部分，游標與捲動位置才不會跳
    function replaceText(text) {
        const old = view.state.doc.toString();
        if (old === text) return;
        const max = Math.min(old.length, text.length);
        let start = 0, end = 0;
        while (start < max && old[start] === text[start]) start++;
        while (end < max - start && old[old.length - 1 - end] === text[text.length - 1 - end]) end++;
        view.dispatch({ changes: { from: start, to: old.length - end, insert: text.slice(start, text.length - end) }, annotations: fromHost.of(true) });
    }

    function keepCurrent() {
        if (current === null) return;
        saved.delete(current);
        saved.set(current, { state: view.state, scroll: view.scrollSnapshot() });
        if (saved.size > 30) saved.delete(saved.keys().next().value);
    }

    // doc：{ path, text, embeds, docBase }；renamed＝同一份文件換了路徑
    function show(doc, renamed) {
        const contextChanged = D.setContext(doc.embeds, doc.docBase);
        host.hidden = false;
        if (!view) view = new EditorView({ parent: host, state: createState('') });

        if (current !== null && (doc.path === current || renamed)) {
            current = doc.path;
            replaceText(doc.text);
        } else {
            keepCurrent();
            const old = saved.get(doc.path);
            const same = old && old.state.doc.toString() === doc.text;
            tableEnd = null;
            view.setState(same ? old.state : createState(doc.text));
            current = doc.path;
            view.dispatch({ effects: [D.setFocus.of(view.hasFocus), D.refresh.of(null), ...(same ? [old.scroll] : [])] });
            if (!same) view.scrollDOM.scrollTop = 0;
            return;
        }
        if (contextChanged) view.dispatch({ effects: D.refresh.of(null) });
    }

    function hide() {
        keepCurrent();
        current = null;
        host.hidden = true;
    }

    function setContext(embeds, docBase) {
        if (current !== null && D.setContext(embeds, docBase)) redraw();
    }

    function redraw() {
        if (current !== null) view.dispatch({ effects: D.refresh.of(null) });
    }

    // 深淺色改變：Mermaid 的顏色寫在圖裡，要重畫
    function themeChanged() {
        const { embeds, docBase } = D.getContext();
        D.setContext({}, 'about:blank');
        D.setContext(embeds, docBase);
        redraw();
    }

    function scrollRatio() {
        const s = view && current !== null ? view.scrollDOM : null;
        return s && s.scrollHeight > s.clientHeight ? s.scrollTop / (s.scrollHeight - s.clientHeight) : 0;
    }

    function scrollTo(ratio) {
        const s = view.scrollDOM;
        s.scrollTop = ratio * (s.scrollHeight - s.clientHeight);
    }

    function showDropCursor(point) {
        if (current !== null) window.LiveDrop.showCursor(view, point);
    }

    return {
        show, hide, showDropCursor, setContext, insertText, themeChanged, scrollRatio, scrollTo,
        setHooks: h => { hooks = h; },
        isActive: () => current !== null,
        get view() { return view; }
    };
})();
