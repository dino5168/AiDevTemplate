/* ==========================================================
   共用導覽：左側章節樹 + 上一章/下一章
   - 新增/完成章節時，只需修改下方 CHAPTERS 資料。
   - ready: true 表示該章已完成；false 會顯示「撰寫中」。
   - 每頁 <body data-page="ch07">，對應 CHAPTERS[].id。
   - 小節錨點 id 規則：s{章}-{節}，例如 7.3 → #s7-3；附錄 A → #sA
   ========================================================== */
const CHAPTERS = [
  { part: "開始" },
  { id: "index", title: "首頁", file: "index.html", ready: true, sections: [] },
  { id: "ch00", no: "0", title: "導讀與學習路線", file: "ch00.html", ready: true, sections: [
    ["0.1", "本教材怎麼讀"], ["0.2", "環境準備"], ["0.3", "免費方案能做到什麼"] ] },

  { part: "第一部　基礎觀念" },
  { id: "ch01", no: "1", title: "Cloudflare 全貌", file: "ch01.html", ready: true, sections: [
    ["1.1", "Cloudflare 是什麼"], ["1.2", "一個請求的旅程"], ["1.3", "帳號結構"],
    ["1.4", "產品地圖"], ["1.5", "方案與計費模型"] ] },
  { id: "ch02", no: "2", title: "DNS 與網域", file: "ch02.html", ready: true, sections: [
    ["2.1", "把網域接上 Cloudflare"], ["2.2", "記錄類型與 Proxy 狀態"], ["2.3", "CNAME Flattening、Wildcard、TTL"],
    ["2.4", "DNSSEC"], ["2.5", "Cloudflare Registrar"] ] },

  { part: "第二部　Application Services" },
  { id: "ch03", no: "3", title: "CDN 與快取", file: "ch03.html", ready: true, sections: [
    ["3.1", "預設快取行為"], ["3.2", "Cache-Control 與 TTL"], ["3.3", "Cache Rules 與 Cache Key"],
    ["3.4", "Purge 策略"], ["3.5", "Tiered Cache、Cache Reserve"], ["3.6", "除錯：cf-cache-status"] ] },
  { id: "ch04", no: "4", title: "SSL/TLS", file: "ch04.html", ready: true, sections: [
    ["4.1", "加密模式"], ["4.2", "Edge 憑證與 Origin CA"], ["4.3", "HSTS 與 HTTPS 強制"],
    ["4.4", "Authenticated Origin Pulls 與 mTLS"] ] },
  { id: "ch05", no: "5", title: "安全防護", file: "ch05.html", ready: true, sections: [
    ["5.1", "DDoS 防護機制"], ["5.2", "WAF"], ["5.3", "Rate Limiting"],
    ["5.4", "Bot 管理與 Turnstile"], ["5.5", "安全事件分析"] ] },
  { id: "ch06", no: "6", title: "Rules 規則引擎", file: "ch06.html", ready: true, sections: [
    ["6.1", "Rules 總覽與執行順序"], ["6.2", "Redirect Rules"], ["6.3", "Transform Rules"],
    ["6.4", "Origin / Configuration Rules"], ["6.5", "從 Page Rules 遷移"] ] },

  { part: "第三部　Developer Platform" },
  { id: "ch07", no: "7", title: "Workers 基礎", file: "ch07.html", ready: true, sections: [
    ["7.1", "執行模型：V8 Isolate"], ["7.2", "Wrangler 開發與部署"], ["7.3", "fetch handler、env、ctx"],
    ["7.4", "wrangler.jsonc、變數與 Secrets"], ["7.5", "Routes 與 Custom Domains"], ["7.6", "限制與計費"] ] },
  { id: "ch08", no: "8", title: "Workers 進階", file: "ch08.html", ready: true, sections: [
    ["8.1", "Hono 框架"], ["8.2", "Bindings 與 Service Bindings"], ["8.3", "Cron Triggers"],
    ["8.4", "Static Assets 部署前端"], ["8.5", "Pages 與 Workers"], ["8.6", "測試與 CI/CD"] ] },
  { id: "ch09", no: "9", title: "儲存服務", file: "ch09.html", ready: true, sections: [
    ["9.1", "選型總覽"], ["9.2", "Workers KV"], ["9.3", "D1"], ["9.4", "R2"], ["9.5", "Hyperdrive"] ] },
  { id: "ch10", no: "10", title: "狀態、非同步與工作流程", file: "ch10.html", ready: true, sections: [
    ["10.1", "Durable Objects"], ["10.2", "WebSocket 與 Hibernation"], ["10.3", "Queues"], ["10.4", "Workflows"] ] },
  { id: "ch11", no: "11", title: "AI 服務", file: "ch11.html", ready: true, sections: [
    ["11.1", "Workers AI"], ["11.2", "AI Gateway"], ["11.3", "Vectorize 與 RAG"], ["11.4", "Agents SDK"] ] },

  { part: "第四部　Zero Trust 與維運" },
  { id: "ch12", no: "12", title: "Zero Trust", file: "ch12.html", ready: true, sections: [
    ["12.1", "Zero Trust 觀念"], ["12.2", "Cloudflare Tunnel"], ["12.3", "Access"], ["12.4", "Gateway 與 WARP"] ] },
  { id: "ch13", no: "13", title: "可觀測性、自動化與 IaC", file: "ch13.html", ready: true, sections: [
    ["13.1", "Analytics 與 Observability"], ["13.2", "Logpush"], ["13.3", "API 與 Token 權限"], ["13.4", "Terraform"] ] },

  { part: "第五部　綜合實作" },
  { id: "ch14", no: "14", title: "實作：全端短網址服務", file: "ch14.html", ready: true, sections: [
    ["14.1", "架構設計"], ["14.2", "資料模型與 API"], ["14.3", "前端"],
    ["14.4", "安全與快取設定"], ["14.5", "部署與監控"] ] },

  { part: "附錄" },
  { id: "appendix", no: "附", title: "附錄", file: "appendix.html", ready: true, sections: [
    ["A", "名詞對照表"], ["B", "Wrangler 指令速查"], ["C", "免費額度與限制"], ["D", "延伸資源"] ] },
];

(function () {
  const current = document.body.dataset.page || "index";
  const pages = CHAPTERS.filter(c => c.id);
  const anchor = no => "s" + no.replace(".", "-");
  const label = c => (c.no ? (c.no === "附" ? "" : `第 ${c.no} 章　`) : "") + c.title;

  /* ---- 左側樹 ---- */
  const sidebar = document.getElementById("sidebar");
  if (sidebar) {
    let html = `<a class="brand" href="index.html"><span class="brand-logo">CF</span>
      <span><span class="brand-title">Cloudflare 教材</span><span class="brand-sub">給軟體設計師的實戰指南</span></span></a>
      <ul class="tree">`;
    for (const c of CHAPTERS) {
      if (c.part) { html += `<li class="tree-part">${c.part}</li>`; continue; }
      const cls = ["tree-chapter", c.id === current ? "is-current" : "", c.ready ? "" : "is-draft"].join(" ");
      const open = c.id === current ? " open" : "";
      const draft = c.ready ? "" : `<span class="badge-draft">撰寫中</span>`;
      const secs = c.sections.map(([no, t]) =>
        `<li><a href="${c.file}#${anchor(no)}" data-anchor="${anchor(no)}">${no}　${t}</a></li>`).join("");
      html += `<li class="${cls}"><details${open}><summary><a href="${c.file}">${label(c)}</a>${draft}</summary>
        ${secs ? `<ul class="tree-sections">${secs}</ul>` : ""}</details></li>`;
    }
    sidebar.innerHTML = html + "</ul>";

    // 手機版選單按鈕
    const btn = document.createElement("button");
    btn.className = "menu-toggle";
    btn.type = "button";
    btn.textContent = "☰ 目錄";
    btn.addEventListener("click", () => document.body.classList.toggle("nav-open"));
    document.body.appendChild(btn);
    sidebar.addEventListener("click", e => {
      if (e.target.closest(".tree-sections a")) document.body.classList.remove("nav-open");
    });
    sidebar.querySelector(".is-current")?.scrollIntoView({ block: "center" });
  }

  /* ---- 上一章 / 下一章 ---- */
  const pager = document.getElementById("pager");
  const idx = pages.findIndex(c => c.id === current);
  if (pager && idx >= 0) {
    const prev = pages[idx - 1], next = pages[idx + 1];
    pager.innerHTML =
      (prev ? `<a class="prev" href="${prev.file}"><small>← 上一章</small>${label(prev)}</a>` : "") +
      (next ? `<a class="next" href="${next.file}"><small>下一章 →</small>${label(next)}</a>` : "");
  }

  /* ---- 捲動時標示目前小節 ---- */
  const links = [...document.querySelectorAll(".is-current .tree-sections a")];
  const targets = links.map(a => document.getElementById(a.dataset.anchor)).filter(Boolean);
  if (targets.length && "IntersectionObserver" in window) {
    const io = new IntersectionObserver(entries => {
      for (const en of entries) {
        if (!en.isIntersecting) continue;
        links.forEach(a => a.classList.toggle("is-active", a.dataset.anchor === en.target.id));
      }
    }, { rootMargin: "0px 0px -70% 0px" });
    targets.forEach(t => io.observe(t));
  }
})();
