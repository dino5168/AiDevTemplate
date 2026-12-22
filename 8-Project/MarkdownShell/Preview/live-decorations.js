// 即時編輯的畫面：把 Markdown 原文裝飾成排版後的樣子；游標碰到的元素才顯示 **、#、[]() 等符號
'use strict';

window.LiveDecorations = (function () {
    const { StateField, StateEffect, EditorView, ViewPlugin, Decoration, WidgetType, syntaxTree, ensureSyntaxTree, IterMode } = window.CM;
    const { renderInto, renderInline, highlight } = window.ShellMarkdown;
    const { TableWidget } = window.LiveTableWidget;
    const { frontmatterEnd } = window.LiveSyntax;

    // 目前文件的嵌入檔案網址與相對路徑基準；version 改變時所有嵌入內容重畫
    let context = { embeds: {}, docBase: 'about:blank', version: 0 };

    // ------------------------------------------------------------------
    // 哪些位置要顯示原始符號
    // ------------------------------------------------------------------

    const setFocus = StateEffect.define();
    const setDragging = StateEffect.define();
    const refresh = StateEffect.define();

    // 只看游標端點（head）：全選時不會整份變回原始碼。滑鼠按著時凍結，避免版面位移造成誤選
    const revealField = StateField.define({
        create: () => ({ focused: false, dragging: false, heads: [] }),
        update(value, tr) {
            let { focused, dragging } = value;
            for (const e of tr.effects) {
                if (e.is(setFocus)) focused = e.value;
                else if (e.is(setDragging)) dragging = e.value;
            }
            const heads = dragging ? value.heads.map(h => tr.changes.mapPos(h))
                : focused ? tr.state.selection.ranges.map(r => r.head) : [];
            const same = focused === value.focused && dragging === value.dragging
                && heads.length === value.heads.length && heads.every((h, i) => h === value.heads[i]);
            return same ? value : { focused, dragging, heads };
        }
    });

    const touches = (state, from, to) => state.field(revealField).heads.some(h => h >= from && h <= to);

    // ------------------------------------------------------------------
    // 整塊取代的內容：表格、Mermaid、區塊數學、HTML
    // ------------------------------------------------------------------

    class RenderWidget extends WidgetType {
        constructor(source, block, className) {
            super();
            this.source = source;
            this.block = block;
            this.className = className;
            this.version = context.version;
        }

        eq(other) {
            return other.source === this.source && other.className === this.className && other.version === this.version;
        }

        toDOM(view) {
            const dom = document.createElement(this.block ? 'div' : 'span');
            dom.className = this.className;
            (this.block ? renderInto : renderInline)(dom, this.source, context);
            // 圖片與 Mermaid 之後才有高度，通知編輯器重新量測
            dom.lpResize = new ResizeObserver(() => view.requestMeasure());
            dom.lpResize.observe(dom);
            return dom;
        }

        destroy(dom) {
            if (dom.lpResize) dom.lpResize.disconnect();
        }

        ignoreEvent(e) {
            return !!(e.target.closest && e.target.closest('a, summary, audio, video, button, input'));
        }
    }

    function blockKind(state, node) {
        if (node.name === 'Table' || node.name === 'BlockMath' || node.name === 'HTMLBlock') return node.name;
        if (node.name !== 'FencedCode') return null;
        const info = node.node.getChild('CodeInfo');
        return info && state.sliceDoc(info.from, info.to).trim() === 'mermaid' ? 'Mermaid' : null;
    }

    // 只有空殼的 HTML（例如單獨一行 </div>）畫出來看不見，保留原文才點得到
    const visibleHtml = new Map();
    function hasVisibleHtml(source) {
        if (!visibleHtml.has(source)) {
            const t = document.createElement('template');
            t.innerHTML = source;
            visibleHtml.set(source, !!(t.content.textContent.trim() || t.content.querySelector('img, video, audio, iframe, hr, svg, input')));
        }
        return visibleHtml.get(source);
    }

    function buildBlocks(state) {
        const doc = state.doc;
        const tree = ensureSyntaxTree(state, doc.length, 80) || syntaxTree(state);
        const front = frontmatterEnd(doc.sliceString(0, 20000));
        const blocks = [], ranges = [];
        tree.iterate({
            mode: IterMode.IgnoreMounts,
            enter(node) {
                if (node.name === 'Document' || node.name === 'BulletList' || node.name === 'OrderedList' || node.name === 'ListItem') return true;
                if (node.to <= front) return false;
                const kind = blockKind(state, node);
                if (!kind) return false;
                const first = doc.lineAt(node.from);
                const to = doc.lineAt(node.to).to;
                // 與清單符號同一行、或後面還有其他文字的區塊無法整行取代
                if (doc.sliceString(first.from, node.from).trim() || doc.sliceString(node.to, to).trim()) return false;
                if (touches(state, first.from, to)) return false;
                const source = doc.sliceString(first.from, to);
                if (kind === 'HTMLBlock' && !hasVisibleHtml(source)) return false;
                const widget = kind === 'Table' ? new TableWidget(source, context.version, (el, text) => renderInline(el, text, context))
                    : new RenderWidget(source, true, 'lp-block lp-render lp-' + kind.toLowerCase());
                blocks.push({ from: first.from, to, kind });
                ranges.push(Decoration.replace({ widget, block: true }).range(first.from, to));
                return false;
            }
        });
        return { tree: syntaxTree(state), blocks, decorations: Decoration.set(ranges, true) };
    }

    const blockField = StateField.define({
        create: buildBlocks,
        update(value, tr) {
            const changed = tr.docChanged || syntaxTree(tr.state) !== value.tree
                || tr.startState.field(revealField) !== tr.state.field(revealField) || tr.effects.some(e => e.is(refresh));
            return changed ? buildBlocks(tr.state) : value;
        },
        provide: f => EditorView.decorations.from(f, v => v.decorations)
    });

    // ------------------------------------------------------------------
    // 文字內的裝飾
    // ------------------------------------------------------------------

    class ElementWidget extends WidgetType {
        constructor(tag, className, text) {
            super();
            Object.assign(this, { tag, className, text: text || '' });
        }

        eq(other) {
            return other.tag === this.tag && other.className === this.className && other.text === this.text;
        }

        toDOM() {
            const span = document.createElement('span');
            const el = document.createElement(this.tag);
            el.className = this.className;
            el.textContent = this.text;
            if (this.tag === 'span') return el;
            span.appendChild(el);
            return span;
        }

        ignoreEvent() {
            return false;
        }
    }

    class CheckboxWidget extends WidgetType {
        constructor(checked) {
            super();
            this.checked = checked;
        }

        eq(other) {
            return other.checked === this.checked;
        }

        toDOM(view) {
            const box = document.createElement('input');
            box.type = 'checkbox';
            box.className = 'lp-task';
            box.checked = this.checked;
            box.addEventListener('mousedown', e => e.preventDefault());   // 不移動游標
            box.addEventListener('click', e => {
                e.preventDefault();   // 勾選狀態由原文決定，重畫後才會改變
                const at = view.posAtDOM(box) + 1;
                view.dispatch({ changes: { from: at, to: at + 1, insert: this.checked ? ' ' : 'x' }, userEvent: 'input.task' });
            });
            return box;
        }

        ignoreEvent() {
            return true;
        }
    }

    // highlight.js 的結果 → [{ from, to, className }]，相對於程式碼開頭
    const codeCache = new Map();
    function codeTokens(code, lang) {
        const key = lang + '\n' + code;
        let tokens = codeCache.get(key);
        if (tokens) return tokens;
        tokens = [];
        const html = code.length > 100000 ? '' : highlight(code, lang);
        if (html) {
            const t = document.createElement('template');
            t.innerHTML = html;
            let offset = 0;
            const walk = parent => {
                for (const child of parent.childNodes) {
                    const from = offset;
                    if (child.nodeType === Node.TEXT_NODE) offset += child.data.length;
                    else {
                        walk(child);
                        if (offset > from) tokens.push({ from, to: offset, className: child.className });
                    }
                }
            };
            walk(t.content);
        }
        if (codeCache.size > 200) codeCache.clear();
        codeCache.set(key, tokens);
        return tokens;
    }

    const inlineClass = {
        Emphasis: 'lp-em', StrongEmphasis: 'lp-strong', Strikethrough: 'lp-strike', Highlight: 'lp-mark', InlineCode: 'lp-inline-code'
    };
    const inlineMark = { EmphasisMark: 1, StrikethroughMark: 1, HighlightMark: 1, CodeMark: 1 };
    const htmlTags = /^<(\/?)(kbd|sub|sup|u|ins|mark|b|strong|i|em|s|del|small)\s*>$/i;

    function linkTarget(state, url) {
        let href = state.sliceDoc(url.from, url.to).replace(/^<|>$/g, '');
        if (/^www\./i.test(href)) href = 'http://' + href;
        else if (/^[^\s:/@]+@[^\s/@]+$/.test(href)) href = 'mailto:' + href;
        return href;
    }

    function buildInline(view) {
        const state = view.state, doc = state.doc;
        const out = [];
        const lineClasses = new Map();   // 行開頭 → { classes, depth, quote }
        const front = frontmatterEnd(doc.sliceString(0, 20000));
        const blocks = state.field(blockField).blocks;

        const lineInfo = at => {
            let info = lineClasses.get(at);
            if (!info) lineClasses.set(at, info = { classes: new Set(), depth: 0, first: false, quote: 0 });
            return info;
        };
        const mark = (from, to, className, attributes) => {
            if (to > from) out.push(Decoration.mark({ class: className, attributes }).range(from, to));
        };
        // 外掛程式的取代裝飾不能跨行
        const replace = (from, to, widget) => {
            if (to > from && doc.lineAt(from).to >= to) out.push(Decoration.replace(widget ? { widget } : {}).range(from, to));
        };
        const eachLine = (from, to, visible, callback) => {
            let line = doc.lineAt(Math.max(from, doc.lineAt(visible.from).from));
            for (;;) {
                callback(line);
                if (line.to >= to || line.to >= visible.to || line.number >= doc.lines) break;
                line = doc.line(line.number + 1);
            }
        };
        const lineTouched = at => {
            const line = doc.lineAt(at);
            return touches(state, line.from, line.to);
        };
        const spacesAfter = at => /^[ \t]*/.exec(doc.sliceString(at, doc.lineAt(at).to))[0].length;

        function heading(node, level) {
            lineInfo(doc.lineAt(node.from).from).classes.add('lp-h').add('lp-h' + level);
            const marks = node.node.getChildren('HeaderMark');
            marks.forEach((m, i) => {
                if (lineTouched(m.from)) return mark(m.from, m.to, 'lp-syntax');
                if (i === 0) return replace(m.from, m.to + spacesAfter(m.to));
                const before = doc.sliceString(node.from, m.from);
                replace(m.from - (before.length - before.trimEnd().length), m.to);
            });
        }

        function setext(node, level) {
            const m = node.node.getChild('HeaderMark');
            if (!m) return;
            for (let n = doc.lineAt(node.from).number; n < doc.lineAt(m.from).number; n++) {
                lineInfo(doc.line(n).from).classes.add('lp-h').add('lp-h' + level);
            }
            if (touches(state, node.from, node.to)) mark(m.from, m.to, 'lp-syntax');
            else replace(m.from, m.to);
        }

        function link(node) {
            const url = node.node.getChild('URL');
            if (!url) return;   // [文字] 與 [文字][參照]：保留原文
            const marks = node.node.getChildren('LinkMark');
            const open = touches(state, node.from, node.to);
            const textFrom = marks[0].to, textTo = marks[1] ? marks[1].from : url.to;
            const attributes = { 'data-href': linkTarget(state, url), title: linkTarget(state, url) };
            if (node.name === 'Autolink') {
                mark(url.from, url.to, 'lp-link' + (open ? ' lp-open' : ''), attributes);
                if (!open) marks.forEach(m => replace(m.from, m.to));
                return;
            }
            mark(textFrom, textTo, 'lp-link' + (open ? ' lp-open' : ''), attributes);
            if (open || textTo === textFrom) {
                mark(node.from, textFrom, 'lp-syntax');
                mark(textTo, node.to, 'lp-syntax');
            } else {
                replace(node.from, textFrom);
                replace(textTo, node.to);
            }
        }

        function embedded(node, className) {
            const source = doc.sliceString(node.from, node.to);
            const widget = new RenderWidget(source, false, className);
            if (!touches(state, node.from, node.to)) return replace(node.from, node.to, widget);
            mark(node.from, node.to, 'lp-syntax');
            if (className === 'lp-image') out.push(Decoration.widget({ widget, side: 1 }).range(node.to));   // 編輯路徑時圖片仍看得到
        }

        function listMark(node) {
            const item = node.node.parent, list = item.parent;
            const line = doc.lineAt(node.from);
            const task = item.getChild('Task');
            // 編號與符號改用固定寬度，縮排由行的 padding 負責，原文的空白就不必顯示
            const lead = /[ \t]*$/.exec(doc.sliceString(line.from, node.from))[0].length;
            if (lead && !state.field(revealField).heads.some(h => h >= node.from - lead && h < node.from)) replace(node.from - lead, node.from);
            const end = Math.min(node.to + Math.min(1, spacesAfter(node.to)), line.to);
            if (task) {
                const marker = task.getChild('TaskMarker');
                if (touches(state, node.from, marker.to - 1)) return mark(node.from, marker.to, 'lp-syntax');
                replace(node.from, marker.from);
                const checked = doc.sliceString(marker.from + 1, marker.from + 2) !== ' ';
                replace(marker.from, marker.to, new CheckboxWidget(checked));
                if (checked) mark(marker.to, task.to, 'lp-done');
            } else if (list.name === 'OrderedList') {
                mark(node.from, end, 'lp-number');
            } else if (touches(state, node.from, node.to)) {
                mark(node.from, end, 'lp-bullet lp-syntax');
            } else {
                replace(node.from, end, new ElementWidget('span', 'lp-bullet', '•'));
            }
        }

        function listItem(node, visible) {
            let depth = 0;
            for (let p = node.node.parent; p; p = p.parent) if (p.name === 'BulletList' || p.name === 'OrderedList') depth++;
            const firstLine = doc.lineAt(node.from).from;
            eachLine(node.from, node.to, visible, line => {
                const info = lineInfo(line.from);
                info.depth = depth;   // 內層的項目較晚走訪，會覆蓋外層
                info.first = line.from === firstLine;
            });
        }

        function code(node, visible) {
            const first = doc.lineAt(node.from), last = doc.lineAt(node.to);
            const fenced = node.name === 'FencedCode';
            eachLine(node.from, node.to, visible, line => {
                const classes = lineInfo(line.from).classes.add('lp-code');
                if (line.from === first.from) classes.add('lp-code-first');
                if (line.to === last.to) classes.add('lp-code-last');
            });
            if (!fenced) return;
            const info = node.node.getChild('CodeInfo');
            const lang = info ? doc.sliceString(info.from, info.to).split(/\s/)[0].toLowerCase() : '';
            const marks = node.node.getChildren('CodeMark');
            if (touches(state, first.from, last.to)) {
                marks.forEach(m => mark(m.from, m.to, 'lp-syntax'));
                if (info) mark(info.from, info.to, 'lp-syntax');
            } else {
                replace(marks[0].from, first.to, new ElementWidget('span', 'lp-code-lang', lang));
                if (marks[1]) replace(marks[1].from, marks[1].to);
            }
            const from = first.to + 1, to = marks[1] ? last.from - 1 : last.to;
            if (!lang || to <= from) return;
            for (const token of codeTokens(doc.sliceString(from, to), lang)) {
                if (from + token.to >= visible.from && from + token.from <= visible.to) mark(from + token.from, from + token.to, token.className);
            }
        }

        // <kbd>、<sub> 等成對標籤：隱藏標籤、套用樣式
        const openTags = [];
        function htmlTag(node) {
            const text = doc.sliceString(node.from, node.to);
            if (/^<br\s*\/?>$/i.test(text) && !touches(state, node.from, node.to)) {
                return replace(node.from, node.to, new ElementWidget('br', ''));
            }
            const m = htmlTags.exec(text);
            const range = { name: m && m[2].toLowerCase(), from: node.from, to: node.to, parent: node.node.parent.from };
            const top = openTags[openTags.length - 1];
            if (m && !m[1]) {
                openTags.push(range);
            } else if (m && top && top.name === range.name && top.parent === range.parent) {
                openTags.pop();
                mark(top.to, range.from, 'lp-tag-' + range.name);
                if (!touches(state, top.from, range.to)) {
                    replace(top.from, top.to);
                    replace(range.from, range.to);
                    return;
                }
            }
            mark(node.from, node.to, 'lp-syntax');
        }

        for (const visible of view.visibleRanges) {
            if (visible.from < front) eachLine(0, front, visible, line => lineInfo(line.from).classes.add('lp-front'));
            syntaxTree(state).iterate({
                from: visible.from,
                to: visible.to,
                mode: IterMode.IgnoreMounts,
                enter(node) {
                    const name = node.name;
                    if (name === 'Document') return true;
                    if (node.to <= front) return false;
                    if (blocks.some(b => b.from <= node.from && b.to >= node.to)) return false;

                    if (name.startsWith('ATXHeading')) heading(node, +name.slice(10));
                    else if (name.startsWith('SetextHeading')) setext(node, +name.slice(13));
                    else if (inlineClass[name]) mark(node.from, node.to, inlineClass[name]);
                    else if (inlineMark[name]) {
                        const parent = node.node.parent;
                        if (!inlineClass[parent.name]) return false;
                        if (touches(state, parent.from, parent.to)) mark(node.from, node.to, 'lp-syntax');
                        else replace(node.from, node.to);
                    }
                    else if (name === 'Link' || name === 'Autolink') link(node);
                    else if (name === 'URL') {
                        if (!/^(Link|Autolink|Image|LinkReference)$/.test(node.node.parent.name)) {
                            mark(node.from, node.to, 'lp-link' + (touches(state, node.from, node.to) ? ' lp-open' : ''), { 'data-href': linkTarget(state, node) });
                        }
                    }
                    else if (name === 'Image' || name === 'Embed') {
                        if (name === 'Image' && !node.node.getChild('URL')) return false;
                        embedded(node, 'lp-image');
                        return false;
                    }
                    else if (name === 'InlineMath' || name === 'Entity') { embedded(node, 'lp-inline'); return false; }
                    else if (name === 'ListItem') listItem(node, visible);
                    else if (name === 'ListMark') listMark(node);
                    else if (name === 'Blockquote') eachLine(node.from, node.to, visible, line => { lineInfo(line.from).quote++; });
                    else if (name === 'QuoteMark') {
                        if (lineTouched(node.from)) mark(node.from, node.to, 'lp-syntax');
                        else replace(node.from, node.to + Math.min(1, spacesAfter(node.to)));
                    }
                    else if (name === 'HorizontalRule') {
                        if (touches(state, node.from, node.to)) mark(node.from, node.to, 'lp-syntax');
                        else replace(node.from, node.to, new ElementWidget('span', 'lp-hr'));
                    }
                    else if (name === 'FencedCode' || name === 'CodeBlock') { code(node, visible); return false; }
                    else if (name === 'HTMLTag') { htmlTag(node); return false; }
                    else if (name === 'Escape') { if (!touches(state, node.from, node.to)) replace(node.from, node.from + 1); }
                    else if (/^(Comment|CommentBlock|HTMLBlock|ProcessingInstruction\w*|LinkReference|BlockMath|Table)$/.test(name)) {
                        mark(node.from, node.to, name === 'Table' || name === 'BlockMath' ? 'lp-source' : 'lp-syntax');
                        return false;
                    }
                    return true;
                }
            });
        }

        for (const [at, info] of lineClasses) {
            const styles = [];
            if (info.depth) {
                info.classes.add('lp-li');
                if (info.first) info.classes.add('lp-li-first');
                styles.push('--lp-depth:' + info.depth);
            }
            if (info.quote) {
                info.classes.add('lp-quote');
                styles.push('--lp-quote:' + info.quote);
            }
            out.push(Decoration.line({ class: [...info.classes].join(' '), attributes: styles.length ? { style: styles.join(';') } : undefined }).range(at));
        }
        return Decoration.set(out, true);
    }

    const inlinePlugin = ViewPlugin.fromClass(class {
        constructor(view) {
            this.decorations = buildInline(view);
        }

        update(u) {
            if (u.docChanged || u.viewportChanged || syntaxTree(u.startState) !== syntaxTree(u.state)
                || u.startState.field(revealField) !== u.state.field(revealField)
                || u.startState.field(blockField) !== u.state.field(blockField)) {
                this.decorations = buildInline(u.view);
            }
        }
    }, { decorations: v => v.decorations });

    const pointer = EditorView.domEventHandlers({
        mousedown(e, view) {
            if (e.button !== 0) return;
            view.dispatch({ effects: setDragging.of(true) });
            window.addEventListener('mouseup', () => {
                // 等編輯器處理完這次點擊再顯示符號
                setTimeout(() => view.dispatch({ effects: setDragging.of(false) }));
            }, { once: true, capture: true });
        }
    });

    // 回傳是否真的改變（沒變就不必重畫）
    function setContext(embeds, docBase) {
        if (docBase === context.docBase && JSON.stringify(embeds) === JSON.stringify(context.embeds)) return false;
        context = { embeds, docBase, version: context.version + 1 };
        return true;
    }

    return {
        extension: [revealField, blockField, inlinePlugin, pointer, EditorView.focusChangeEffect.of((_, focused) => setFocus.of(focused))],
        blocksOf: state => state.field(blockField).blocks,
        getContext: () => context,
        setContext, setFocus, refresh
    };
})();
