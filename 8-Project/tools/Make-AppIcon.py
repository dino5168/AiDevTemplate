# 產生 MarkdownShell\AppIcon.ico（多尺寸）與預覽 PNG。
# 用法：python Make-AppIcon.py <輸出資料夾>   需要 Pillow。
# 設計：靛藍→紫的圓角方塊；上方 Markdown 標記「M↓」，下方深色終端機條「>_」。
import sys
from pathlib import Path
from PIL import Image, ImageDraw

S = 1024  # 繪製解析度，再縮小到各尺寸


def lerp(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(len(a)))


def draw_icon(simple=False):
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))

    # 背景：對角線漸層，圓角方塊遮罩
    m = 40 if not simple else 0
    grad = Image.new("RGBA", (S, S))
    gp = grad.load()
    c1, c2 = (79, 70, 229, 255), (147, 51, 234, 255)  # indigo-600 → purple-600
    for y in range(S):
        for x in range(S):
            gp[x, y] = lerp(c1, c2, (x + y) / (2 * S))
    mask = Image.new("L", (S, S), 0)
    ImageDraw.Draw(mask).rounded_rectangle((m, m, S - 1 - m, S - 1 - m), radius=210, fill=255)
    img.paste(grad, (0, 0), mask)

    d = ImageDraw.Draw(img)
    white = (255, 255, 255, 255)
    accent = (94, 234, 212, 255)  # teal-300

    if simple:
        # 小尺寸（≤24px）：只畫放大的 M↓，避免糊成一團
        w = 130
        d.line([(170, 800), (170, 250), (370, 520), (570, 250), (570, 800)], fill=white, width=w, joint="curve")
        d.rectangle((715, 250, 845, 560), fill=white)
        d.polygon([(620, 540), (940, 540), (780, 800)], fill=white)
        return img

    # 上方：Markdown 標記 M↓
    dx = 22
    d.line([(200 + dx, 540), (200 + dx, 230), (335 + dx, 395), (470 + dx, 230), (470 + dx, 540)],
           fill=white, width=84, joint="curve")
    d.rectangle((640 + dx, 230, 720 + dx, 420), fill=white)
    d.polygon([(575 + dx, 405), (785 + dx, 405), (680 + dx, 540)], fill=white)

    # 下方：終端機條 >_
    d.rounded_rectangle((150, 630, 874, 860), radius=56, fill=(30, 27, 75, 255))  # 不透明（ImageDraw 不做混色）
    d.line([(235, 690), (320, 745), (235, 800)], fill=accent, width=40, joint="curve")
    d.rectangle((365, 778, 500, 812), fill=accent)
    return img


def main():
    out = Path(sys.argv[1] if len(sys.argv) > 1 else ".")
    full, simple = draw_icon(), draw_icon(simple=True)
    sizes = [16, 20, 24, 32, 40, 48, 64, 96, 128, 256]
    frames = [(simple if s <= 24 else full).resize((s, s), Image.LANCZOS) for s in sizes]
    frames[-1].save(out / "AppIcon.ico", sizes=[(s, s) for s in sizes], append_images=frames[:-1])
    full.resize((256, 256), Image.LANCZOS).save(out / "AppIcon-256.png")

    # 預覽：各尺寸並排
    W = sum(sizes) + 12 * len(sizes)
    sheet = Image.new("RGBA", (W, 280), (243, 243, 243, 255))
    x = 6
    for f in frames:
        sheet.paste(f, (x, 270 - f.height), f)
        x += f.width + 12
    sheet.save(out / "AppIcon-preview.png")


if __name__ == "__main__":
    main()
