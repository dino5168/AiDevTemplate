// Markdown Shell 預覽頁：由主程式透過 WebView2 PostWebMessageAsJson 傳入內容
'use strict';

(function () {
    const host = window.chrome && window.chrome.webview;
    const content = document.getElementById('content');
    const darkQuery = window.matchMedia('(prefers-color-scheme: dark)');

    let state = { kind: 'empty', text: '', lang: '', embeds: {}, docBase: 'about:blank' };
    let generation = 0;
    let mermaidSeq = 0;
    const mermaidCache = new Map();   // 原始碼 -> svg（避免每次打字都重畫圖表）

    function post(msg) {
        if (host) host.postMessage(msg);
    }

    // ------------------------------------------------------------------
    // markdown-it 設定
    // ------------------------------------------------------------------

    function escapeHtml(s) {
        return s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;').replace(/"/g, '&quot;');
    }

    function highlight(str, lang) {
        if (!lang || lang === 'mermaid') return '';
        if (hljs.getLanguage(lang)) {
            try {
                return hljs.highlight(str, { language: lang, ignoreIllegals: true }).value;
            } catch (e) { /* 交給預設的跳脫處理 */ }
        }
        return '';
    }

    const md = window.markdownit({ html: true, linkify: true, typographer: false, highlight });

    md.use(texmath, { engine: katex, delimiters: 'dollars', katexOptions: { throwOnError: false } });

    // 相對路徑以目前檔案所在資料夾（主程式傳入的 docBase）為基準
    function isAbsoluteUrl(u) {
        return /^[a-z][a-z0-9+.-]*:/i.test(u) || u.startsWith('//') || u.startsWith('#');
    }

    function resolveUrl(u) {
        if (!u || isAbsoluteUrl(u)) return u;
        try {
            return new URL(u, state.docBase).href;
        } catch (e) {
            return u;
        }
    }

    const defaultImage = md.renderer.rules.image;
    md.renderer.rules.image = function (tokens, idx, options, env, self) {
        const token = tokens[idx];
        token.attrSet('src', resolveUrl(token.attrGet('src')));
        return defaultImage(tokens, idx, options, env, self);
    };

    const defaultLinkOpen = md.renderer.rules.link_open || function (tokens, idx, options, env, self) {
        return self.renderToken(tokens, idx, options);
    };
    md.renderer.rules.link_open = function (tokens, idx, options, env, self) {
        const token = tokens[idx];
        token.attrSet('href', resolveUrl(token.attrGet('href')));
        return defaultLinkOpen(tokens, idx, options, env, self);
    };

    // Obsidian 嵌入寫法：![[檔名.png]]、![[檔名.png|300]]、![[檔名.png|300x200]]
    const imageExt = /\.(png|jpe?g|gif|bmp|webp|svg|ico|avif)$/i;

    md.inline.ruler.before('image', 'obsidian_embed', function (s, silent) {
        const pos = s.pos;
        if (s.src.charCodeAt(pos) !== 0x21 /* ! */ || !s.src.startsWith('[[', pos + 1)) return false;
        const end = s.src.indexOf(']]', pos + 3);
        if (end < 0) return false;
        const inner = s.src.slice(pos + 3, end);
        if (!inner.trim() || inner.includes('\n')) return false;
        if (!silent) {
            const token = s.push('obsidian_embed', '', 0);
            token.content = inner;
        }
        s.pos = end + 2;
        return true;
    });

    md.renderer.rules.obsidian_embed = function (tokens, idx) {
        const inner = tokens[idx].content;
        const bar = inner.indexOf('|');
        let target = (bar >= 0 ? inner.slice(0, bar) : inner).trim();
        const size = bar >= 0 ? inner.slice(bar + 1).trim() : '';
        const hash = target.indexOf('#');
        if (hash >= 0) target = target.slice(0, hash).trim();

        const url = state.embeds[target];
        if (!url) {
            return '<span class="missing-embed" title="找不到檔案">' + escapeHtml(target) + '</span>';
        }
        if (!imageExt.test(target)) {
            return '<a href="' + escapeHtml(url) + '">' + escapeHtml(target) + '</a>';
        }
        let attrs = '';
        const m = /^(\d+)(?:x(\d+))?$/.exec(size);
        if (m) {
            attrs += ' width="' + m[1] + '"';
            if (m[2]) attrs += ' height="' + m[2] + '"';
        }
        return '<img src="' + escapeHtml(url) + '" alt="' + escapeHtml(target) + '"' + attrs + '>';
    };

    // 核取方塊清單：- [ ] 待辦 / - [x] 完成
    md.core.ruler.push('task_lists', function (s) {
        const t = s.tokens;
        for (let i = 2; i < t.length; i++) {
            if (t[i].type !== 'inline' || t[i - 1].type !== 'paragraph_open' || t[i - 2].type !== 'list_item_open') continue;
            const first = t[i].children && t[i].children[0];
            if (!first || first.type !== 'text') continue;
            const m = /^\[([ xX])\](?=\s|$)/.exec(first.content);
            if (!m) continue;
            first.content = first.content.slice(3).replace(/^\s/, '');
            const box = new s.Token('html_inline', '', 0);
            box.content = '<input type="checkbox" disabled' + (m[1] === ' ' ? '' : ' checked') + '>';
            t[i].children.unshift(box);
            t[i - 2].attrJoin('class', 'task-list-item');
            for (let j = i - 3; j >= 0; j--) {
                if ((t[j].type === 'bullet_list_open' || t[j].type === 'ordered_list_open') && t[j].level === t[i - 2].level - 1) {
                    t[j].attrJoin('class', 'contains-task-list');
                    break;
                }
            }
        }
    });

    // 標題加上 id，讓 [連結](#標題) 可以跳轉
    md.core.ruler.push('heading_ids', function (s) {
        const used = new Map();
        const t = s.tokens;
        for (let i = 0; i < t.length - 1; i++) {
            if (t[i].type !== 'heading_open') continue;
            let slug = t[i + 1].content.trim().toLowerCase()
                .replace(/[\s]+/g, '-')
                .replace(/[!-,.\/:-@\[-\^`{-~]/g, '');   // 去掉 ASCII 標點（保留 - 與 _）
            const n = used.get(slug) || 0;
            used.set(slug, n + 1);
            if (n > 0) slug += '-' + n;
            t[i].attrSet('id', slug);
        }
    });

    // ------------------------------------------------------------------
    // Mermaid
    // ------------------------------------------------------------------

    function initMermaid() {
        mermaid.initialize({
            startOnLoad: false,
            securityLevel: 'strict',
            theme: darkQuery.matches ? 'dark' : 'default',
            fontFamily: '"Segoe UI", "Microsoft JhengHei UI", sans-serif'
        });
    }

    async function renderMermaid(div, source, gen) {
        try {
            const { svg } = await mermaid.render('mermaid-svg-' + (++mermaidSeq), source);
            mermaidCache.set(source, svg);
            if (gen === generation) div.innerHTML = svg;
        } catch (e) {
            if (gen !== generation) return;
            div.className = 'mermaid-error';
            div.textContent = 'Mermaid 語法錯誤：' + (e && e.message ? e.message : e);
        }
        // mermaid.render 失敗時可能留下暫存元素
        document.querySelectorAll('body > [id^="dmermaid-svg-"]').forEach(el => el.remove());
    }

    // ------------------------------------------------------------------
    // 繪製
    // ------------------------------------------------------------------

    function render() {
        const gen = ++generation;
        const container = document.createElement('div');

        if (state.kind === 'markdown') {
            container.innerHTML = md.render(state.text);
        } else if (state.kind === 'code') {
            const code = highlight(state.text, state.lang) || escapeHtml(state.text);
            container.innerHTML = '<pre><code class="hljs">' + code + '</code></pre>';
        } else {
            container.innerHTML = '<p class="placeholder">' + escapeHtml(state.text || '沒有開啟檔案') + '</p>';
        }

        const pending = [];
        container.querySelectorAll('pre > code.language-mermaid').forEach(code => {
            const source = code.textContent;
            const div = document.createElement('div');
            div.className = 'mermaid';
            const cached = mermaidCache.get(source);
            if (cached) {
                div.innerHTML = cached;
            } else {
                pending.push([div, source]);
            }
            code.parentElement.replaceWith(div);
        });

        content.replaceChildren(...container.childNodes);
        pending.forEach(([div, source]) => renderMermaid(div, source, gen));
    }

    function scrollToRatio(ratio) {
        const max = document.documentElement.scrollHeight - window.innerHeight;
        if (max > 0) window.scrollTo(0, Math.round(max * Math.min(1, Math.max(0, ratio))));
    }

    // ------------------------------------------------------------------
    // 事件
    // ------------------------------------------------------------------

    document.addEventListener('click', e => {
        const a = e.target.closest && e.target.closest('a[href]');
        if (!a) return;
        e.preventDefault();
        const raw = a.getAttribute('href');
        if (raw.startsWith('#')) {
            const id = decodeURIComponent(raw.slice(1));
            const target = document.getElementById(id);
            if (target) target.scrollIntoView();
            return;
        }
        post({ type: 'link', href: a.href });
    });

    // 焦點在預覽時，讓 Ctrl+S、Ctrl+1/2/3 仍然有效
    document.addEventListener('keydown', e => {
        if (!e.ctrlKey || e.altKey || e.shiftKey) return;
        const key = e.key.toLowerCase();
        if (key === 's' || key === '1' || key === '2' || key === '3') {
            e.preventDefault();
            post({ type: 'key', key });
        }
    });

    darkQuery.addEventListener('change', () => {
        mermaidCache.clear();
        initMermaid();
        render();
    });

    if (host) {
        host.addEventListener('message', e => {
            const msg = e.data;
            if (!msg || typeof msg !== 'object') return;
            if (msg.type === 'render') {
                state = {
                    kind: msg.kind || 'markdown',
                    text: msg.text || '',
                    lang: msg.lang || '',
                    embeds: msg.embeds || {},
                    docBase: msg.docBase || 'about:blank'
                };
                render();
                if (msg.resetScroll) window.scrollTo(0, 0);
            } else if (msg.type === 'scroll') {
                scrollToRatio(msg.ratio);
            }
        });
    }

    initMermaid();
    render();
    post({ type: 'ready' });
})();
