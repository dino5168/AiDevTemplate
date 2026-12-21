# 2026-12-21 測試網站：Three.js × Anime.js

## 目的
提供第二個測試網站，用來測網頁分頁（`Features/WebViewer`）對 WebGL、外部 CDN 腳本、JS 動畫的支援。

## 內容（`98-TestWeb/WebSite/`）
- `index.html`：以一般 `<script>` 從 cdnjs 載入 Three.js r128、Anime.js 3.2.2（非 ES module，`file://` 也能跑）。
- `style.css`：深色背景、半透明控制面板與卡片。
- `main.js`：
  - Three.js：TorusKnot 主物體（MeshStandardMaterial）、1500 顆粒子、兩盞點光源、霧、滑鼠視差、自動旋轉。
  - Anime.js：標題逐字進場、主物體彈性放大、卡片依序浮現（timeline）；直接補間 Three.js 物件屬性（`mesh.scale`、`mesh.rotation`、`material.color`、`camera.position`）。
  - 按鈕：旋轉一圈、換顏色、粒子爆開、切換形狀（4 種）、鏡頭推近；FPS 卡片。
  - CDN 載入失敗時副標題顯示提示。

## 驗證
- 只做了 `node --check main.js` 語法檢查；尚未在瀏覽器或 App 網頁分頁實際開啟。

## 待確認
- App 網頁分頁（虛擬主機 `https://site.example/`）能否載入 cdnjs 外部腳本、WebGL 是否正常。
