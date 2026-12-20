// 右下終端機：xterm.js 前端。主程式（C++）透過 ConPTY 執行 PowerShell，
// 雙方以 WebView2 訊息溝通：
//   頁面 → 主程式：init、ready{cols,rows}、input{data}、resize{cols,rows}、copy{text}、paste、link{url}
//   主程式 → 頁面：config{fontFamily,fontSize,theme,colors}、output{data}、paste{data}、clear、reset、focus
(() => {
  'use strict';

  const host = window.chrome && window.chrome.webview;
  const send = (msg) => { if (host) host.postMessage(msg); };

  // Windows Terminal 的 Campbell（深色）與 One Half Light（淺色）
  const themes = {
    dark: {
      background: '#0c0c0c', foreground: '#cccccc', cursor: '#ffffff', cursorAccent: '#0c0c0c',
      selectionBackground: '#3a5a8c',
      black: '#0c0c0c', red: '#c50f1f', green: '#13a10e', yellow: '#c19c00',
      blue: '#0037da', magenta: '#881798', cyan: '#3a96dd', white: '#cccccc',
      brightBlack: '#767676', brightRed: '#e74856', brightGreen: '#16c60c', brightYellow: '#f9f1a5',
      brightBlue: '#3b78ff', brightMagenta: '#b4009e', brightCyan: '#61d6d6', brightWhite: '#f2f2f2',
    },
    light: {
      background: '#fafafa', foreground: '#383a42', cursor: '#4f525d', cursorAccent: '#fafafa',
      selectionBackground: '#bfd4f2',
      black: '#383a42', red: '#e45649', green: '#50a14f', yellow: '#c18301',
      blue: '#0184bc', magenta: '#a626a4', cyan: '#0997b3', white: '#a0a1a7',
      brightBlack: '#4f525d', brightRed: '#df6c75', brightGreen: '#98c379', brightYellow: '#e4c07a',
      brightBlue: '#61afef', brightMagenta: '#c577dd', brightCyan: '#56b5c1', brightWhite: '#ffffff',
    },
  };
  const colorKeys = new Set(Object.keys(themes.dark));

  let config = { fontFamily: "'Cascadia Mono', Consolas, 'Microsoft JhengHei UI', monospace", fontSize: 13, theme: 'auto', colors: '' };
  let started = false;

  const term = new Terminal({
    allowProposedApi: true,
    cursorBlink: true,
    scrollback: 10000,
    fontFamily: config.fontFamily,
    fontSize: config.fontSize,
    windowsPty: { backend: 'conpty', buildNumber: 22621 },
    theme: themes.dark,
  });
  const fit = new FitAddon.FitAddon();
  term.loadAddon(fit);
  term.loadAddon(new Unicode11Addon.Unicode11Addon());
  term.loadAddon(new WebLinksAddon.WebLinksAddon((event, uri) => {
    event.preventDefault();
    send({ type: 'link', url: uri });
  }));
  term.unicode.activeVersion = '11';
  term.open(document.getElementById('terminal'));

  // ----- 外觀 -----
  const darkQuery = window.matchMedia('(prefers-color-scheme: dark)');

  // "background=#1e1e1e; red=#f44747" → { background: '#1e1e1e', red: '#f44747' }
  function parseColors(text) {
    const result = {};
    for (const part of (text || '').split(/[;,]/)) {
      const eq = part.indexOf('=');
      if (eq < 0) continue;
      const key = part.slice(0, eq).trim();
      const value = part.slice(eq + 1).trim();
      if (colorKeys.has(key) && /^#[0-9a-fA-F]{3,8}$/.test(value)) result[key] = value;
    }
    return result;
  }

  function themeName() {
    const name = (config.theme || 'auto').toLowerCase();
    if (name === 'dark' || name === 'light') return name;
    return darkQuery.matches ? 'dark' : 'light';
  }

  function applyConfig() {
    const name = themeName();
    const theme = Object.assign({}, themes[name], parseColors(config.colors));
    term.options.theme = theme;
    // PSReadLine 等程式預設以深色背景配色（例如數字用亮白色），淺色主題下自動提高對比避免看不到
    term.options.minimumContrastRatio = name === 'light' ? 4.5 : 1;
    term.options.fontFamily = config.fontFamily;
    term.options.fontSize = config.fontSize;
    document.body.style.background = theme.background;
    refit();
  }

  darkQuery.addEventListener('change', () => applyConfig());

  // ----- 大小 -----
  let fitPending = false;
  function refit() {
    if (fitPending) return;
    fitPending = true;
    requestAnimationFrame(() => {
      fitPending = false;
      try { fit.fit(); } catch { /* 面板高度為 0 時忽略 */ }
    });
  }
  new ResizeObserver(refit).observe(document.getElementById('terminal'));
  term.onResize(({ cols, rows }) => send({ type: 'resize', cols, rows }));

  // ----- 輸入、複製、貼上 -----
  term.onData((data) => send({ type: 'input', data }));

  function copySelection() {
    const text = term.getSelection();
    if (text) send({ type: 'copy', text });
    term.clearSelection();
  }

  term.attachCustomKeyEventHandler((e) => {
    if (e.type !== 'keydown') return true;
    const key = e.key.toLowerCase();
    const ctrlOnly = e.ctrlKey && !e.altKey && !e.metaKey;
    // Ctrl+C：有選取時複製，沒選取時照常送出中斷（^C）
    if (ctrlOnly && key === 'c' && (e.shiftKey || term.hasSelection())) {
      copySelection();
      e.preventDefault();
      return false;
    }
    if ((ctrlOnly && key === 'insert') && term.hasSelection()) {
      copySelection();
      e.preventDefault();
      return false;
    }
    // Ctrl+V、Ctrl+Shift+V、Shift+Insert：由主程式讀剪貼簿後送回（避免瀏覽器的剪貼簿權限問題）
    if ((ctrlOnly && key === 'v') || (e.shiftKey && !e.ctrlKey && !e.altKey && key === 'insert')) {
      send({ type: 'paste' });
      e.preventDefault();
      return false;
    }
    // Ctrl+1/2/3：切換編輯器檢視模式（終端機用不到這些組合）。Ctrl+S 保留給 shell（PSReadLine 的往後搜尋）
    if (ctrlOnly && !e.shiftKey && (key === '1' || key === '2' || key === '3')) {
      send({ type: 'key', key });
      e.preventDefault();
      return false;
    }
    return true;
  });

  // 右鍵：有選取時複製，否則貼上（與 Windows Terminal 相同）
  document.addEventListener('contextmenu', (e) => {
    e.preventDefault();
    if (term.hasSelection()) copySelection();
    else send({ type: 'paste' });
  });

  // ----- 主程式訊息 -----
  if (host) {
    host.addEventListener('message', (e) => {
      const msg = e.data;
      if (!msg || typeof msg !== 'object') return;
      switch (msg.type) {
        case 'output':
          term.write(msg.data);
          break;
        case 'paste':
          if (msg.data) term.paste(msg.data);
          term.focus();
          break;
        case 'clear':
          term.clear();
          term.focus();
          break;
        case 'reset':
          term.reset();
          break;
        case 'focus':
          term.focus();
          break;
        case 'config':
          config = Object.assign(config, {
            fontFamily: msg.fontFamily || config.fontFamily,
            fontSize: Number(msg.fontSize) > 0 ? Number(msg.fontSize) : config.fontSize,
            theme: msg.theme || 'auto',
            colors: msg.colors || '',
          });
          applyConfig();
          if (!started) {
            started = true;
            // 等字型載入、量好大小後才請主程式啟動 shell，讓 ConPTY 一開始就是正確的行列數
            document.fonts.ready.then(() => requestAnimationFrame(() => {
              try { fit.fit(); } catch { }
              send({ type: 'ready', cols: term.cols, rows: term.rows });
              term.focus();
            }));
          }
          break;
      }
    });
  }

  send({ type: 'init' });
})();
