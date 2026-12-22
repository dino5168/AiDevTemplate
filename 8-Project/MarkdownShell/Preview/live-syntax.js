// 即時編輯的語法擴充（@lezer/markdown）：$數學$、$$區塊數學$$、==螢光筆==、![[嵌入]]。規則與 markdown.js 一致
'use strict';

(function (root, factory) {
    if (typeof module === 'object' && module.exports) module.exports = factory();
    else root.LiveSyntax = factory();
})(typeof self !== 'undefined' ? self : this, function () {
    const Dollar = 36, Backslash = 92, Bang = 33, Bracket = 91, Equals = 61, Newline = 10;
    const isSpace = c => c === 32 || c === 9 || c === Newline || c < 0;
    const isDigit = c => c >= 48 && c <= 57;

    // $x$ 與寫在文字中的 $$x$$：開頭後面、結尾前面不能是空白，「$5 和 $6」才不會變成公式
    function parseInlineMath(cx, next, pos) {
        if (next !== Dollar) return -1;
        const size = cx.char(pos + 1) === Dollar ? 2 : 1;
        const start = pos + size;
        if (isSpace(cx.char(start)) || cx.char(start) === Dollar) return -1;
        for (let i = start; i < cx.end; i++) {
            const c = cx.char(i);
            if (c === Newline) return -1;
            if (c === Backslash) { i++; continue; }
            if (c !== Dollar) continue;
            if (size === 2 && cx.char(i + 1) !== Dollar) continue;
            // 中間遇到不能當結尾的 $：前一個 $ 只是金額
            if (isSpace(cx.char(i - 1)) || (size === 1 && (isDigit(cx.char(i + 1)) || cx.char(i + 1) === Dollar))) return -1;
            return cx.addElement(cx.elt('InlineMath', pos, i + size));
        }
        return -1;
    }

    function parseBlockMath(cx, line) {
        const text = line.text.slice(line.pos);
        if (cx.depth > 1 || !text.startsWith('$$')) return false;
        const from = cx.lineStart + line.pos;
        const close = text.indexOf('$$', 2);
        if (close >= 0) {
            if (text.slice(close + 2).trim() || close === 2) return false;
            const to = from + close + 2;
            cx.nextLine();
            cx.addElement(cx.elt('BlockMath', from, to));
            return true;
        }
        let to = cx.lineStart + line.text.length;
        while (cx.nextLine()) {
            to = cx.lineStart + line.text.length;
            if (line.text.trimEnd().endsWith('$$')) {
                cx.nextLine();
                break;
            }
        }
        cx.addElement(cx.elt('BlockMath', from, to));
        return true;
    }

    function parseEmbed(cx, next, pos) {
        if (next !== Bang || cx.char(pos + 1) !== Bracket || cx.char(pos + 2) !== Bracket) return -1;
        const m = /^!\[\[([^\n]+?)\]\]/.exec(cx.slice(pos, cx.end));
        return m && m[1].trim() ? cx.addElement(cx.elt('Embed', pos, pos + m[0].length)) : -1;
    }

    const highlightDelimiter = { resolve: 'Highlight', mark: 'HighlightMark' };
    function parseHighlight(cx, next, pos) {
        if (next !== Equals || cx.char(pos + 1) !== Equals || cx.char(pos + 2) === Equals || (pos > cx.offset && cx.char(pos - 1) === Equals)) return -1;
        const before = pos > cx.offset ? cx.char(pos - 1) : -1;
        return cx.addDelimiter(highlightDelimiter, pos, pos + 2, !isSpace(cx.char(pos + 2)), !isSpace(before));
    }

    const extension = {
        defineNodes: [{ name: 'InlineMath' }, { name: 'BlockMath', block: true }, { name: 'Embed' }, { name: 'Highlight' }, { name: 'HighlightMark' }],
        parseInline: [
            { name: 'InlineMath', parse: parseInlineMath, before: 'Escape' },
            { name: 'Embed', parse: parseEmbed, before: 'Link' },
            { name: 'Highlight', parse: parseHighlight, after: 'Emphasis' }
        ],
        parseBlock: [{
            name: 'BlockMath', parse: parseBlockMath, before: 'FencedCode',
            endLeaf: (cx, line) => cx.depth <= 1 && /^\$\$\s*$/.test(line.text)
        }]
    };

    // 檔案開頭的 YAML 屬性（--- … ---）結束位置；沒有回傳 0。語法樹會把它誤認成分隔線與標題
    function frontmatterEnd(text) {
        const m = /^---[ \t]*\n(?:[\s\S]*?\n)?(?:---|\.\.\.)[ \t]*(?=\n|$)/.exec(text);
        return m ? m[0].length : 0;
    }

    return { extension, frontmatterEnd };
});
