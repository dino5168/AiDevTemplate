// Markdown Shell 預覽頁：由主程式透過 WebView2 PostWebMessageAsJson 傳入內容（Markdown 繪製在 markdown.js）
'use strict';

(function () {
    const host = window.chrome && window.chrome.webview;
    const content = document.getElementById('content');
    const { renderInto, highlight, escapeHtml, onThemeChanged } = window.ShellMarkdown;

    let state = { kind: 'empty', text: '', lang: '', embeds: {}, docBase: 'about:blank' };

    function post(msg) {
        if (host) host.postMessage(msg);
    }

    function render() {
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

    onThemeChanged(render);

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

    render();
    post({ type: 'ready' });
})();
