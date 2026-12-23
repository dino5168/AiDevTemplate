// Markdown Shell 預覽頁：由主程式透過 WebView2 PostWebMessageAsJson 傳入內容（Markdown 繪製在 markdown.js、即時編輯在 live.js）
'use strict';

(function () {
    const host = window.chrome && window.chrome.webview;
    const content = document.getElementById('content');
    const { renderInto, highlight, escapeHtml, onThemeChanged } = window.ShellMarkdown;

    const live = window.ShellLive;

    let state = { kind: 'empty', text: '', lang: '', embeds: {}, docBase: 'about:blank' };

    function post(msg) {
        if (host) host.postMessage(msg);
    }

    // 主程式以視窗的比例傳位置（頁面可能有縮放）
    const pointOf = msg => typeof msg.x === 'number' ? { x: msg.x * window.innerWidth, y: msg.y * window.innerHeight } : null;

    // 預覽模式的 Markdown 直接編輯；分割模式與其他文字檔只顯示
    const isLive = () => state.kind === 'markdown' && state.editable;

    function render() {
        content.hidden = isLive();
        if (isLive()) return;
        if (state.kind === 'markdown') {
            renderInto(content, state.text, state);
        } else if (state.kind === 'code') {
            const code = highlight(state.text, state.lang) || escapeHtml(state.text);
            content.innerHTML = '<pre><code class="hljs">' + code + '</code></pre>';
        } else {
            content.innerHTML = '<p class="placeholder">' + escapeHtml(state.text || '沒有開啟檔案') + '</p>';
        }
    }

    function scrollToRatio(ratio) {
        if (live.isActive()) return live.scrollTo(ratio);
        const max = document.documentElement.scrollHeight - window.innerHeight;
        if (max > 0) window.scrollTo(0, Math.round(max * Math.min(1, Math.max(0, ratio))));
    }

    // ------------------------------------------------------------------
    // 事件
    // ------------------------------------------------------------------

    document.addEventListener('click', e => {
        const a = e.target.closest && e.target.closest('a[href]');
        if (!a || e.defaultPrevented) return;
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

    onThemeChanged(() => {
        render();
        live.themeChanged();
    });

    live.setHooks({
        edited: (path, text) => post({ type: 'edit', path, seq: state.seq, text }),
        openLink: href => post({ type: 'link', href }),
        pasteImage: path => post({ type: 'pasteImage', path })
    });

    if (host) {
        host.addEventListener('message', e => {
            const msg = e.data;
            if (!msg || typeof msg !== 'object') return;
            if (msg.type === 'render') {
                const samePath = state.path === msg.path;
                const ratio = live.isActive() ? live.scrollRatio() : window.scrollY / Math.max(1, document.documentElement.scrollHeight - window.innerHeight);
                const wasLive = live.isActive();
                state = {
                    path: msg.path || '',
                    seq: msg.seq || 0,
                    editable: !!msg.editable,
                    kind: msg.kind || 'markdown',
                    text: msg.text || '',
                    lang: msg.lang || '',
                    embeds: msg.embeds || {},
                    docBase: msg.docBase || 'about:blank'
                };
                render();
                if (isLive()) live.show(state, wasLive && !samePath && !msg.resetScroll);
                else live.hide();
                if (msg.resetScroll) window.scrollTo(0, 0);
                else if (samePath && wasLive !== isLive()) scrollToRatio(ratio);   // 切換預覽與分割：停在差不多的位置
            } else if (msg.type === 'context') {
                live.setContext(msg.embeds || {}, msg.docBase || 'about:blank');
            } else if (msg.type === 'insertText') {
                live.insertText(msg.path, msg.text, pointOf(msg));
            } else if (msg.type === 'dropCursor') {
                live.showDropCursor(pointOf(msg));
            } else if (msg.type === 'scroll') {
                scrollToRatio(msg.ratio);
            }
        });
    }

    render();
    post({ type: 'ready' });
})();
