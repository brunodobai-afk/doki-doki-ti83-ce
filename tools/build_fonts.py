import os, struct, random
from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
fdir = os.path.join(ROOT, '_extracted', 'fonts', 'gui', 'font')
out_dir = os.path.join(ROOT, 'tools', 'build_tmp')
os.makedirs(out_dir, exist_ok=True)

def render_font(ttf_path, size, height, baseline_off, italic=False, bold_sim=False, include_glitch=False):
    font = ImageFont.truetype(ttf_path, size)
    # Glyph table for chars 32..126 (95 chars) + optional 64 glitch glyphs (128..191)
    max_ch = 192 if include_glitch else 128
    glyphs = []
    rng = random.Random(1337)
    for code in range(32, max_ch):
        if 127 <= code < 128:
            glyphs.append((4, b'\x00' * height))
            continue
        if code >= 128:
            # Render authentic DDLC Latin-Extended-A / glitch glyph with slight corruption
            ch = chr(0x00A1 + (code - 128) * 3 % 200)
        else:
            ch = chr(code)
        # Render to temp canvas
        canvas = Image.new('L', (24, height + 6), 0)
        d = ImageDraw.Draw(canvas)
        d.text((2, baseline_off), ch, font=font, fill=255)
        if italic:
            canvas = canvas.transform(canvas.size, Image.Transform.AFFINE, (1, 0.22, -2, 0, 1, 0), Image.Resampling.BILINEAR)
        if bold_sim:
            # Slight horizontal thicken
            px = canvas.load()
            c2 = Image.new('L', canvas.size, 0)
            px2 = c2.load()
            for y in range(canvas.height):
                for x in range(canvas.width):
                    v = px[x, y]
                    if x > 0: v = max(v, int(px[x-1, y]*0.7))
                    px2[x, y] = v
            canvas = c2
        # Find advance width via font.getlength
        adv = max(2, min(18, int(round(font.getlength(ch))) + (1 if bold_sim else 0)))
        if ch == ' ':
            adv = max(3, int(round(font.getlength(' '))))
            glyphs.append((adv, b'\x00' * (height * ((adv + 3) // 4))))
            continue
        # Crop x=2..2+adv, y=0..height (wait check actual ink bounds)
        bb = canvas.getbbox()
        x0 = 2
        if bb and bb[0] < 2: x0 = bb[0]
        w = max(adv, (bb[2] - x0) if bb else adv)
        w = min(16, w)
        if code >= 128:
            # Corrupt 1-2 rows randomly for authentic glitchtext look
            px = canvas.load()
            shift = rng.choice([-1, 0, 1])
            ry = rng.randint(2, height - 3)
            for rx in range(w):
                sx = max(0, min(canvas.width - 1, x0 + rx + shift))
                px[x0 + rx, ry] = min(255, px[sx, ry] ^ 0xAA)
        # Pack 2 bits per pixel (4 pixels per byte, MSB first), row by row
        stride = (w + 3) // 4
        data = bytearray()
        px = canvas.load()
        for y in range(height):
            for bx in range(stride):
                b = 0
                for sub in range(4):
                    px_x = x0 + bx * 4 + sub
                    val = 0
                    if px_x < canvas.width:
                        g = px[px_x, y]
                        if g >= 192: val = 3
                        elif g >= 112: val = 2
                        elif g >= 48: val = 1
                    b |= (val << (6 - sub * 2))
                data.append(b)
        glyphs.append((adv, w, bytes(data)))
    # Normalize space tuple
    norm = []
    for g in glyphs:
        if len(g) == 2:
            norm.append((g[0], g[0], g[1]))
        else:
            norm.append(g)
    return height, norm

def pack_font_blob(height, glyphs):
    # Binary format:
    # uint8 height, uint8 num_glyphs (starts at 32)
    # table of num_glyphs * (uint8 adv, uint8 w, uint16 data_off)
    # followed by raw 2-bit packed glyph bitmaps
    n = len(glyphs)
    header_sz = 2 + n * 4
    blob = bytearray(header_sz)
    blob[0] = height
    blob[1] = n
    cur_off = header_sz
    for i, (adv, w, data) in enumerate(glyphs):
        struct.pack_into('<BBH', blob, 2 + i * 4, adv, w, cur_off)
        blob.extend(data)
        cur_off += len(data)
    return bytes(blob)

fonts_spec = [
    ('dlg', os.path.join(fdir, 'Aller_Rg.ttf'), 11, 13, 0, False, False, True),
    ('dlg_i', os.path.join(fdir, 'Aller_Rg.ttf'), 11, 13, 0, True, False, True),
    ('name', os.path.join(fdir, 'RifficFree-Bold.ttf'), 11, 14, 0, False, False, False),
    ('small', os.path.join(fdir, 'Aller_Rg.ttf'), 9, 11, 0, False, False, False),
    ('poem', os.path.join(fdir, 'Halogen.ttf'), 11, 13, 0, False, False, False),
    ('edited', os.path.join(fdir, 'VerilySerifMono.otf'), 10, 13, 1, False, True, True),
    ('mono', os.path.join(fdir, 'VerilySerifMono.otf'), 9, 11, 1, False, False, False),
]

all_blobs = {}
for key, path, sz, h, boff, it, bo, gl in fonts_spec:
    fh, gls = render_font(path, sz, h, boff, it, bo, gl)
    blob = pack_font_blob(fh, gls)
    all_blobs[key] = (fh, gls, blob)
    with open(os.path.join(out_dir, f'font_{key}.bin'), 'wb') as f:
        f.write(blob)
    print(f'Font {key:6s}: h={fh}, glyphs={len(gls)}, bytes={len(blob)}')

# Render visual verification strip
test_img = Image.new('RGB', (320, 140), (255, 224, 240))
def draw_2bit(img, glyphs, h, text, x, y, ramp):
    px = img.load()
    cx = x
    for ch in text:
        idx = ord(ch) - 32
        if not (0 <= idx < len(glyphs)): idx = ord('?') - 32
        adv, w, data = glyphs[idx]
        stride = (w + 3) // 4
        for gy in range(h):
            if y + gy >= img.height: break
            for gx in range(w):
                if cx + gx >= img.width: break
                b = data[gy * stride + (gx >> 2)]
                v = (b >> (6 - (gx & 3) * 2)) & 3
                if v > 0:
                    px[cx + gx, y + gy] = ramp[v]
        cx += adv

ramp_dark = [(255,224,240), (200,165,185), (120,75,100), (40,18,28)]
ramp_pink = [(255,255,255), (250,200,226), (247,155,202), (244,113,178)]
ramp_red  = [(255,224,240), (225,135,160), (200,60,80), (170,0,0)]

draw_2bit(test_img, all_blobs['name'][1], all_blobs['name'][0], "Sayori   Monika   Natsuki   Yuri", 10, 8, ramp_pink)
draw_2bit(test_img, all_blobs['dlg'][1], all_blobs['dlg'][0], "\"Welcome to the Literature Club! It's always been", 10, 30, ramp_dark)
draw_2bit(test_img, all_blobs['dlg_i'][1], all_blobs['dlg_i'][0], "a dream of mine to make something special...\"", 10, 45, ramp_dark)
draw_2bit(test_img, all_blobs['dlg'][1], all_blobs['dlg'][0], "Just Monika. \x81\x84\x8a\x91\x99\xa2\xaf\xb5\xbc", 10, 62, ramp_red)
draw_2bit(test_img, all_blobs['small'][1], all_blobs['small'][0], "History   Skip   Auto   Save   Files   New Game", 10, 84, ramp_dark)
draw_2bit(test_img, all_blobs['mono'][1], all_blobs['mono'][0], "> os.remove(\"characters/monika.chr\")", 10, 102, ramp_dark)
test_img.save(os.path.join(out_dir, 'font_test.png'))
print('Saved font_test.png')
