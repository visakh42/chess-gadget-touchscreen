#!/usr/bin/env python3
"""
Generate 44x44 anti-aliased Staunton chess piece sprites (12 pieces: WP..WK, BP..BK)
encoded as 1 byte per pixel: (alpha4 << 4) | lum4.
Renders at 4x supersampling (176x176) using Pillow and downsamples with LANCZOS.
"""
import os
import math
from PIL import Image, ImageDraw

SIZE = 44
SS = 4
W = SIZE * SS  # 176

# Colors in L+A space during supersampling (gray 0..255, alpha 0..255)
W_FILL = (248, 255)
W_SHADE = (212, 255)
W_LINE = (24, 255)

B_FILL = (28, 255)
B_SHADE = (58, 255)
B_OUTLINE = (18, 255)
B_LINE = (224, 255)
B_RIM = (155, 255)

SW = 6  # stroke width at 176x176 (~1.5px at 44x44)


def s(x):
    return int(round(x * W / 100.0))


def pts(coords):
    return [(s(x), s(y)) for x, y in coords]


def draw_filled_poly_with_outline(draw, coords, fill, outline, width=SW):
    p = pts(coords)
    draw.polygon(p, fill=fill)
    draw.line(p + [p[0]], fill=outline, width=width, joint="curve")


def draw_base(draw, is_white):
    fill = W_FILL if is_white else B_FILL
    shade = W_SHADE if is_white else B_SHADE
    out = W_LINE if is_white else B_RIM
    detail = W_LINE if is_white else B_LINE

    # Bottom pedestal (rounded/trapezoid Staunton base)
    draw.rounded_rectangle([s(18), s(80), s(82), s(91)], radius=s(3.5), fill=fill, outline=out, width=SW)
    draw.rounded_rectangle([s(23), s(72), s(77), s(82)], radius=s(3), fill=shade, outline=out, width=SW)
    # Inner base highlight/line
    draw.line(pts([(25, 81), (75, 81)]), fill=detail, width=4)


def draw_pawn(draw, is_white):
    fill = W_FILL if is_white else B_FILL
    shade = W_SHADE if is_white else B_SHADE
    out = W_LINE if is_white else B_RIM
    detail = W_LINE if is_white else B_LINE

    # Base
    draw.rounded_rectangle([s(23), s(78), s(77), s(89)], radius=s(3.5), fill=fill, outline=out, width=SW)
    # Stem
    draw_filled_poly_with_outline(
        draw,
        [(33, 78), (39, 55), (43, 45), (57, 45), (61, 55), (67, 78)],
        shade,
        out,
    )
    # Collar
    draw.rounded_rectangle([s(33), s(42), s(67), s(49)], radius=s(3), fill=fill, outline=out, width=SW)
    # Head sphere
    draw.ellipse([s(34), s(19), s(66), s(47)], fill=fill, outline=out, width=SW)
    if not is_white:
        draw.arc([s(38), s(23), s(62), s(43)], start=200, end=320, fill=detail, width=4)


def draw_rook(draw, is_white):
    fill = W_FILL if is_white else B_FILL
    shade = W_SHADE if is_white else B_SHADE
    out = W_LINE if is_white else B_RIM
    detail = W_LINE if is_white else B_LINE

    draw_base(draw, is_white)
    # Tower body
    draw_filled_poly_with_outline(
        draw,
        [(29, 73), (33, 35), (67, 35), (71, 73)],
        shade,
        out,
    )
    # Top turret + crenellations
    draw_filled_poly_with_outline(
        draw,
        [
            (25, 36), (25, 16), (35, 16), (35, 24),
            (44, 24), (44, 16), (56, 16), (56, 24),
            (65, 24), (65, 16), (75, 16), (75, 36),
        ],
        fill,
        out,
    )
    # Stonework horizontal bands
    draw.line(pts([(30, 36), (70, 36)]), fill=detail, width=4)
    draw.line(pts([(31, 69), (69, 69)]), fill=detail, width=4)


def draw_knight(draw, is_white):
    fill = W_FILL if is_white else B_FILL
    shade = W_SHADE if is_white else B_SHADE
    out = W_LINE if is_white else B_RIM
    detail = W_LINE if is_white else B_LINE

    draw_base(draw, is_white)
    # Horse head & neck silhouette facing left (classic Staunton)
    horse = [
        (30, 73), (34, 58), (45, 45), (42, 42),
        (28, 47), (20, 44), (19, 36), (29, 25),
        (36, 19), (39, 11), (47, 17), (52, 11), (56, 18),
        (68, 25), (75, 40), (74, 58), (69, 73),
    ]
    draw_filled_poly_with_outline(draw, horse, fill, out)

    # Jaw / snout / nostril / eye / mane details
    draw.ellipse([s(32), s(24), s(38), s(30)], fill=detail)
    draw.ellipse([s(23), s(37), s(27), s(41)], fill=detail)
    # Mane ridge line
    draw.arc([s(46), s(20), s(71), s(65)], start=280, end=55, fill=detail, width=4)
    # Chin shading
    draw.line(pts([(34, 43), (47, 45)]), fill=detail, width=4)
    if is_white:
        draw.line(pts([(63, 28), (68, 52)]), fill=shade, width=5)


def draw_bishop(draw, is_white):
    fill = W_FILL if is_white else B_FILL
    shade = W_SHADE if is_white else B_SHADE
    out = W_LINE if is_white else B_RIM
    detail = W_LINE if is_white else B_LINE

    draw_base(draw, is_white)
    # Body cone
    draw_filled_poly_with_outline(
        draw,
        [(31, 73), (38, 53), (62, 53), (69, 73)],
        shade,
        out,
    )
    # Collar
    draw.rounded_rectangle([s(33), s(49), s(67), s(56)], radius=s(3), fill=fill, outline=out, width=SW)
    # Mitre
    mitre = [
        (37, 50), (32, 37), (37, 25), (50, 17),
        (63, 25), (68, 37), (63, 50),
    ]
    draw_filled_poly_with_outline(draw, mitre, fill, out)
    # Top finial knob
    draw.ellipse([s(44), s(9), s(56), s(20)], fill=fill, outline=out, width=SW)
    # Classic bishop cross / diagonal mitre cut
    draw.line(pts([(50, 27), (50, 41)]), fill=detail, width=5)
    draw.line(pts([(43, 34), (57, 34)]), fill=detail, width=5)
    draw.line(pts([(58, 23), (45, 36)]), fill=detail, width=4)


def draw_queen(draw, is_white):
    fill = W_FILL if is_white else B_FILL
    shade = W_SHADE if is_white else B_SHADE
    out = W_LINE if is_white else B_RIM
    detail = W_LINE if is_white else B_LINE

    draw_base(draw, is_white)
    # Coronet spikes
    crown = [
        (29, 73), (18, 31), (32, 47), (35, 22),
        (44, 44), (50, 19), (56, 44), (65, 22),
        (68, 47), (82, 31), (71, 73),
    ]
    draw_filled_poly_with_outline(draw, crown, fill, out)
    # Jewels / balls on crown tips
    tips = [(18, 28), (35, 19), (50, 16), (65, 19), (82, 28)]
    for tx, ty in tips:
        draw.ellipse([s(tx - 4.5), s(ty - 4.5), s(tx + 4.5), s(ty + 4.5)], fill=fill, outline=out, width=4)
    # Waist & skirt band
    draw.line(pts([(30, 62), (70, 62)]), fill=detail, width=4)
    draw.line(pts([(31, 68), (69, 68)]), fill=detail, width=4)
    if is_white:
        draw.line(pts([(35, 55), (65, 55)]), fill=shade, width=5)


def draw_king(draw, is_white):
    fill = W_FILL if is_white else B_FILL
    shade = W_SHADE if is_white else B_SHADE
    out = W_LINE if is_white else B_RIM
    detail = W_LINE if is_white else B_LINE

    # Cross at very top
    draw.line(pts([(50, 7), (50, 25)]), fill=out, width=8)
    draw.line(pts([(41, 14), (59, 14)]), fill=out, width=8)
    draw.line(pts([(50, 8), (50, 24)]), fill=fill, width=4)
    draw.line(pts([(42, 14), (58, 14)]), fill=fill, width=4)

    draw_base(draw, is_white)
    # Royal lobed crown
    crown = [
        (30, 73), (19, 44), (24, 30), (37, 29),
        (45, 42), (50, 24), (55, 42), (63, 29),
        (76, 30), (81, 44), (70, 73),
    ]
    draw_filled_poly_with_outline(draw, crown, fill, out)
    # Center mitre dome & bands
    draw.line(pts([(50, 26), (50, 62)]), fill=detail, width=4)
    draw.line(pts([(29, 62), (71, 62)]), fill=detail, width=4)
    draw.line(pts([(31, 68), (69, 68)]), fill=detail, width=4)
    if is_white:
        draw.line(pts([(26, 48), (74, 48)]), fill=shade, width=4)


PIECE_DRAWERS = [
    ("WP", draw_pawn, True),
    ("WN", draw_knight, True),
    ("WB", draw_bishop, True),
    ("WR", draw_rook, True),
    ("WQ", draw_queen, True),
    ("WK", draw_king, True),
    ("BP", draw_pawn, False),
    ("BN", draw_knight, False),
    ("BB", draw_bishop, False),
    ("BR", draw_rook, False),
    ("BQ", draw_queen, False),
    ("BK", draw_king, False),
]


def render_piece(fn, is_white):
    img = Image.new("LA", (W, W), (0, 0))
    draw = ImageDraw.Draw(img)
    fn(draw, is_white)
    small = img.resize((SIZE, SIZE), Image.Resampling.LANCZOS)
    return small


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    out_h = os.path.join(root, "include", "piece_sprites.h")

    sprites = []
    for name, fn, is_white in PIECE_DRAWERS:
        im = render_piece(fn, is_white)
        sprites.append((name, im))

    # Write C header
    with open(out_h, "w", encoding="utf-8") as f:
        f.write("#pragma once\n\n")
        f.write("#include <stdint.h>\n\n")
        f.write("#ifdef ARDUINO\n")
        f.write("#include <pgmspace.h>\n")
        f.write("#else\n")
        f.write("#ifndef PROGMEM\n#define PROGMEM\n#endif\n")
        f.write("#endif\n\n")
        f.write("// 12 Staunton chess pieces (44x44): 0..5 = White (P,N,B,R,Q,K), 6..11 = Black (p,n,b,r,q,k)\n")
        f.write("// Each byte encodes (alpha4 << 4) | lum4 (1936 bytes/piece, 23232 bytes total)\n")
        f.write(f"static constexpr uint8_t PIECE_SPRITE_SIZE = {SIZE};\n")
        f.write(f"static constexpr uint16_t PIECE_SPRITE_BYTES = {SIZE * SIZE};\n\n")
        f.write(f"static const uint8_t PIECE_SPRITES[12][{SIZE * SIZE}] PROGMEM = {{\n")
        for idx, (name, im) in enumerate(sprites):
            f.write(f"  // [{idx}] {name}\n  {{\n")
            px = list(im.getdata())
            for r in range(SIZE):
                row_vals = []
                for c in range(SIZE):
                    lum, alpha = px[r * SIZE + c]
                    a4 = min(15, (alpha + 8) // 17)
                    l4 = min(15, (lum + 8) // 17)
                    val = (a4 << 4) | l4
                    row_vals.append(f"0x{val:02X}")
                f.write("    " + ",".join(row_vals) + ("," if r < SIZE - 1 else "") + "\n")
            f.write("  }" + ("," if idx < len(sprites) - 1 else "") + "\n")
        f.write("};\n")

    print(f"Generated {out_h} ({len(sprites) * SIZE * SIZE} bytes)")

    # Render contact sheet preview on light & dark chess squares
    scratch_dir = "/home/antigravity/.gemini/jetski/brain/v1/default/jetski_remote_agents_3p_devbox/8dcf9195-8262-4334-9996-cccd30c735cf/scratch"
    os.makedirs(scratch_dir, exist_ok=True)
    sheet = Image.new("RGB", (6 * 56 + 16, 4 * 56 + 16), (30, 32, 38))
    light_sq = (240, 217, 181)
    dark_sq = (140, 98, 57)

    for row_pair, bg in enumerate([light_sq, dark_sq]):
        for p_row in range(2):
            for col in range(6):
                idx = p_row * 6 + col
                _, im = sprites[idx]
                x0 = 8 + col * 56
                y0 = 8 + (row_pair * 2 + p_row) * 56
                tile = Image.new("RGB", (52, 52), bg)
                px = list(im.getdata())
                tile_px = tile.load()
                for py in range(SIZE):
                    for px_i in range(SIZE):
                        lum, alpha = px[py * SIZE + px_i]
                        if alpha == 0:
                            continue
                        a = alpha / 255.0
                        # Tint slightly warm ivory for white, cool charcoal for black
                        if idx < 6:
                            fg = (min(255, int(lum * 1.02 + 6)), min(255, int(lum * 1.00 + 4)), min(255, int(lum * 0.94)))
                        else:
                            fg = (lum, lum, min(255, int(lum * 1.04)))
                        br, bg_c, bb = bg
                        nr = int(fg[0] * a + br * (1 - a))
                        ng = int(fg[1] * a + bg_c * (1 - a))
                        nb = int(fg[2] * a + bb * (1 - a))
                        tile_px[px_i + 4, py + 4] = (nr, ng, nb)
                sheet.paste(tile, (x0, y0))

    preview_path = os.path.join(scratch_dir, "pieces_preview.png")
    sheet.save(preview_path)
    print(f"Saved preview contact sheet to {preview_path}")


if __name__ == "__main__":
    main()
