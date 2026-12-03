import os, re, glob, json, struct, subprocess, tempfile, hashlib, concurrent.futures
from PIL import Image

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
idir = os.path.join(ROOT, '_extracted', 'images')
ddir = os.path.join(ROOT, '_extracted', 'decompiled')
out_dir = os.path.join(ROOT, 'tools', 'build_tmp')
bin_dir = os.path.join(ROOT, 'bin')
import shutil as _sh; convbin = _sh.which('convbin') or os.path.join(os.environ.get('CEDEV', ''), 'bin', 'convbin')
os.makedirs(out_dir, exist_ok=True)
os.makedirs(bin_dir, exist_ok=True)

def rgb_to_1555(r, g, b):
    return ((r >> 3) << 10) | ((g >> 3) << 5) | (b >> 3)

# 1. Fixed 24 UI & font AA colors (indices 0..23)
UI_COLORS = [
    (255, 0, 255),   # 0: transparent
    (0, 0, 0),       # 1: black
    (255, 255, 255), # 2: white
    (255, 224, 240), # 3: textbox light pink fill
    (255, 160, 210), # 4: textbox border pink
    (244, 113, 178), # 5: DDLC hot pink
    (187, 85, 153),  # 6: deep pink
    (40, 18, 28),    # 7: dlg text dark core
    (120, 75, 100),  # 8: textbox AA mid
    (200, 165, 185), # 9: textbox AA soft
    (247, 155, 202), # 10: namebox AA mid
    (250, 200, 226), # 11: namebox AA soft
    (51, 51, 51),    # 12: console dark gray
    (0, 238, 0),     # 13: console green
    (136, 136, 136), # 14: mid gray
    (204, 204, 204), # 15: light gray
    (190, 0, 0),     # 16: blood red / edited core
    (68, 0, 0),      # 17: dark blood red
    (0, 120, 215),   # 18: BSOD blue
    (255, 253, 240), # 19: poem paper cream
    (112, 104, 96),  # 20: paper AA mid
    (196, 188, 176), # 21: paper AA soft
    (168, 168, 168), # 22: dark-bg white AA mid
    (88, 88, 88),    # 23: dark-bg white AA soft
]

# 2. Train 104-color Master Character Palette from ONLY opaque pixels
print("Training 104-color master character palette from opaque pixels...", flush=True)
opaque_samples = []
char_dirs = ['sayori', 'natsuki', 'yuri', 'monika']
sample_files = []
for ch in char_dirs:
    fs = sorted(glob.glob(os.path.join(idir, 'images', ch, '*.png')))
    for f in fs:
        bn = os.path.basename(f)
        if any(k in bn for k in ('1l', '1r', '2l', '2r', '3', 'a.', 'b.', 'd.', 'e.', 'h.', 'k.', 'm.', 'p.', 's.', 'ghost', 'cuts', 'stab/1', 'stab/6')):
            sample_files.append(f)
    sample_files += fs[:8]
sample_files += glob.glob(os.path.join(idir, 'gui', 'poemgame', '*.png'))
sample_files += glob.glob(os.path.join(idir, 'gui', 'menu_art_*.png'))

for p in sorted(set(sample_files)):
    im = Image.open(p).convert('RGBA').resize((64, 64), Image.Resampling.LANCZOS)
    for r, g, b, a in im.get_flattened_data():
        if a >= 180:
            opaque_samples.append((r, g, b))

step = max(1, len(opaque_samples) // 65536)
pts = opaque_samples[::step][:65536]
w_s = 256
h_s = (len(pts) + w_s - 1) // w_s
sample_img = Image.new('RGB', (w_s, h_s))
sample_img.putdata(pts + [pts[0]] * (w_s * h_s - len(pts)))
char_pal_q = sample_img.quantize(colors=104, method=Image.Quantize.MEDIANCUT)
CHAR_PAL_RGB = (char_pal_q.getpalette() + [0]*312)[:104*3]
char_only_pal_img = Image.new('P', (1, 1))
char_only_pal_img.putpalette(CHAR_PAL_RGB + [0, 0, 0] * (256 - 104))

MASTER_128_FLAT = []
for c in UI_COLORS: MASTER_128_FLAT.extend(c)
MASTER_128_FLAT.extend(CHAR_PAL_RGB)

master_1555 = bytearray()
for i in range(128):
    r, g, b = MASTER_128_FLAT[i*3:i*3+3]
    master_1555.extend(struct.pack('<H', rgb_to_1555(r, g, b)))

CACHE_DIR = os.path.join(out_dir, 'zx_cache')
os.makedirs(CACHE_DIR, exist_ok=True)

def compress_blob(raw_bytes, algo=None):
    if len(raw_bytes) == 0: return b'', 0
    if algo is None:
        algo = 'zx0' if len(raw_bytes) <= 26000 else 'zx7'
    h = hashlib.sha1(raw_bytes).hexdigest() + '.' + algo
    cp = os.path.join(CACHE_DIR, h)
    if os.path.isfile(cp):
        return open(cp, 'rb').read(), (1 if algo == 'zx0' else 0)
    with tempfile.NamedTemporaryFile(delete=False, suffix='.bin') as f:
        f.write(raw_bytes)
        p = f.name
    out = p + '.' + algo
    r = subprocess.run([convbin, '-j', 'bin', '-k', 'bin', '-c', algo, '-l', '0', '-i', p, '-o', out])
    if r.returncode != 0 or not os.path.exists(out):
        raise RuntimeError(f"convbin {algo} failed on {len(raw_bytes)} bytes")
    data = open(out, 'rb').read()
    os.remove(p); os.remove(out)
    with open(cp, 'wb') as cf: cf.write(data)
    return data, (1 if algo == 'zx0' else 0)

def load_space_backdrop():
    m2 = Image.open(os.path.join(idir, 'images/cg/monika/mask_2.png')).convert('RGBA').resize((1280, 720))
    m3 = Image.open(os.path.join(idir, 'images/cg/monika/mask_3.png')).convert('RGBA').resize((1280, 720))
    space = Image.new('RGBA', (1280, 720), (35, 10, 28, 255))
    space = Image.alpha_composite(space, m3)
    space = Image.alpha_composite(space, m2)
    return space
SPACE_BG = load_space_backdrop()

def load_rgba(rel):
    p1 = os.path.join(idir, rel)
    p2 = os.path.join(idir, 'images', rel)
    p = p1 if os.path.isfile(p1) else p2
    return Image.open(p).convert('RGBA')

def crop_fit_320x240(im, mode='crop', crop_x=160, bg_fill=(0,0,0,255)):
    if mode == 'crop':
        if im.width == 1280 and im.height == 720:
            im = im.crop((crop_x, 0, crop_x + 960, 720))
        elif im.width == 1920 and im.height == 1080:
            im = im.crop((240, 0, 1680, 1080))
        return im.resize((320, 240), Image.Resampling.LANCZOS)
    elif mode == 'fit':
        canvas = Image.new('RGBA', (320, 240), bg_fill)
        ratio = min(320.0 / im.width, 240.0 / im.height)
        nw, nh = max(1, int(round(im.width * ratio))), max(1, int(round(im.height * ratio)))
        resized = im.resize((nw, nh), Image.Resampling.LANCZOS)
        canvas.alpha_composite(resized, ((320 - nw) // 2, (240 - nh) // 2))
        return canvas
    return im.resize((320, 240), Image.Resampling.LANCZOS)

# (name, rel, mode, crop_x, comp_bg, n_colors)
# Text/warning/poem_special use clean 16-32 colors; rich scenes/CGs use 96 colors!
BG_SPECS = [
    ('residential_day', 'images/bg/residential.png', 'crop', 160, None, 96),
    ('class_day', 'images/bg/class.png', 'crop', 160, None, 96),
    ('corridor', 'images/bg/corridor.png', 'crop', 160, None, 96),
    ('club_day', 'images/bg/club.png', 'crop', 160, None, 96),
    ('closet', 'images/bg/closet.png', 'crop', 160, None, 96),
    ('bedroom', 'images/bg/bedroom.png', 'crop', 160, None, 96),
    ('sayori_bedroom', 'images/bg/sayori_bedroom.png', 'crop', 160, None, 96),
    ('house', 'images/bg/house.png', 'crop', 160, None, 96),
    ('kitchen', 'images/bg/kitchen.png', 'crop', 160, None, 96),
    ('notebook', 'images/bg/notebook.png', 'crop', 0, None, 48),
    ('notebook_glitch', 'images/bg/notebook-glitch.png', 'crop', 0, None, 48),
    ('poem_bg', 'images/bg/poem.jpg', 'crop', 160, None, 32),
    ('poem_glitch1', 'images/bg/poem-glitch1.png', 'crop', 160, (255,255,255,255), 32),
    ('poem_y1_bg', 'images/bg/poem_y1.jpg', 'crop', 160, None, 48),
    ('poem_y2_bg', 'images/bg/poem_y2.jpg', 'crop', 160, None, 64),
    ('eyes', 'images/bg/eyes.png', 'crop', 160, (0,0,0,255), 64),
    ('splash', 'images/bg/splash.png', 'fit', 0, (255,255,255,255), 32),
    ('splash_glitch', 'images/bg/splash-glitch.png', 'fit', 0, (255,255,255,255), 32),
    ('splash_glitch2', 'images/bg/splash-glitch2.png', 'fit', 0, (255,255,255,255), 32),
    ('tos', 'images/bg/warning.png', 'fit', 0, (255,255,255,255), 8),
    ('tos2', 'images/bg/warning2.png', 'fit', 0, (255,255,255,255), 8),
    ('bsod', 'images/bg/bsod.png', 'fit', 0, (0,120,215,255), 8),
    ('s_kill_bg', 'images/cg/s_kill_bg.png', 'crop', 160, None, 80),
    ('s_cg1', 'images/cg/s_cg1.png', 'crop', 160, None, 96),
    ('s_cg2_base1', 'images/cg/s_cg2_base1.png', 'crop', 160, None, 96),
    ('s_cg3', 'images/cg/s_cg3.png', 'crop', 160, None, 96),
    ('n_cg1_bg', 'images/cg/n_cg1_bg.png', 'crop', 320, None, 96),
    ('n_cg2_bg', 'images/cg/n_cg2_bg.png', 'crop', 80, None, 96),
    ('n_cg3_base', 'images/cg/n_cg3_base.png', 'crop', 160, None, 96),
    ('y_cg1_base', 'images/cg/y_cg1_base.png', 'crop', 80, None, 96),
    ('y_cg2_bg1', 'images/cg/y_cg2_bg1.png', 'crop', 320, None, 96),
    ('y_cg3_base', 'images/cg/y_cg3_base.png', 'crop', 160, None, 96),
    ('y_kill_1a', 'images/cg/y_kill/1a.png', 'crop', 180, None, 96),
    ('monika_bg', 'images/cg/monika/monika_bg.png', 'crop', 160, 'space', 96),
    ('room_glitch', 'images/cg/monika/monika_bg_glitch.png', 'crop', 160, 'space', 64),
    ('monika_room', 'images/cg/monika/monika_room.png', 'crop', 160, 'space', 96),
    ('monika_scare', 'images/cg/monika/monika_scare.png', 'crop', 160, (0,0,0,255), 64),
    ('menu_bg', 'gui/menu_bg.png', 'crop', 0, (255,255,255,255), 24),
    ('hxppy', 'hxppy thxughts.png', 'fit', 0, (0,0,0,255), 24),
    ('poem_special1', 'images/poem_special/poem_special1.png', 'fit', 0, (0,0,0,255), 16),
    ('poem_special2', 'images/poem_special/poem_special2.png', 'fit', 0, (0,0,0,255), 32),
    ('poem_special3', 'images/poem_special/poem_special3.png', 'fit', 0, (0,0,0,255), 16),
    ('poem_special4', 'images/poem_special/poem_special4.png', 'fit', 0, (0,0,0,255), 16),
    ('poem_special5a', 'images/poem_special/poem_special5a.png', 'fit', 0, (0,0,0,255), 16),
    ('poem_special6', 'images/poem_special/poem_special6.png', 'fit', 0, (0,0,0,255), 16),
    ('poem_special7a', 'images/poem_special/poem_special7a.png', 'fit', 0, (0,0,0,255), 32),
    ('poem_special8', 'images/poem_special/poem_special8.png', 'fit', 0, (0,0,0,255), 16),
    ('poem_special9', 'images/poem_special/poem_special9.png', 'fit', 0, (0,0,0,255), 32),
    ('poem_special10', 'images/poem_special/poem_special10.png', 'fit', 0, (0,0,0,255), 16),
    ('poem_special11', 'images/poem_special/poem_special11.png', 'fit', 0, (0,0,0,255), 16),
    ('poem_end', 'images/poem_special/poem_end.png', 'fit', 0, (255,255,255,255), 16),
    ('poem_end_clearall', 'images/poem_special/poem_end_clearall.png', 'fit', 0, (255,255,255,255), 16),
]

bg_palettes = {}
bg_rgba_cache = {}
raw_items = [] # (name, kind, w, h, dx, dy, raw_bytes, pal_1555_or_None)

print("Preparing backgrounds & CG bases...", flush=True)
for name, rel, mode, cx, comp_bg, n_colors in BG_SPECS:
    im = load_rgba(rel)
    if comp_bg == 'space':
        im = Image.alpha_composite(SPACE_BG, im)
    elif comp_bg is not None:
        im = Image.alpha_composite(Image.new('RGBA', im.size, comp_bg), im)
    im320 = crop_fit_320x240(im, mode, cx, comp_bg if isinstance(comp_bg, tuple) else (0,0,0,255))
    bg_rgba_cache[name] = im320
    rgb = im320.convert('RGB')
    pal128 = rgb.quantize(colors=n_colors, method=Image.Quantize.MEDIANCUT)
    bg_palettes[name] = pal128
    q = rgb.quantize(palette=pal128, dither=Image.Dither.NONE)
    px = bytes([p + 128 for p in q.tobytes()])
    pal_rgb = (pal128.getpalette() + [0]*(128*3))[:128*3]
    pal_1555 = bytearray()
    for i in range(128):
        pal_1555.extend(struct.pack('<H', rgb_to_1555(pal_rgb[i*3], pal_rgb[i*3+1], pal_rgb[i*3+2])))
    raw_items.append({'name': 'bg_' + name, 'kind': 'BG', 'w': 320, 'h': 240, 'dx': 0, 'dy': 0, 'raw': px, 'pal_1555': bytes(pal_1555)})

# Overlays & Diff Patches
OVL_SPECS = [
    ('club_day2', 'images/bg/club-skill.png', 'club_day', 'crop', 160, True),
    ('poem_special5b', 'images/poem_special/poem_special5b.png', 'poem_special5a', 'fit', 0, True),
    ('poem_special7b', 'images/poem_special/poem_special7b.png', 'poem_special7a', 'fit', 0, True),
    ('s_cg2_base2', 'images/cg/s_cg2_base2.png', 's_cg2_base1', 'crop', 160, True),
    ('s_cg2_exp1', 'images/cg/s_cg2_exp1.png', 's_cg2_base1', 'crop', 160, False),
    ('s_cg2_exp2', 'images/cg/s_cg2_exp2.png', 's_cg2_base1', 'crop', 160, False),
    ('s_cg2_exp3', 'images/cg/s_cg2_exp3.png', 's_cg2_base1', 'crop', 160, False),
    ('n_cg1_base', 'images/cg/n_cg1_base.png', 'n_cg1_bg', 'crop', 320, False),
    ('n_cg1_exp1', 'images/cg/n_cg1_exp1.png', 'n_cg1_bg', 'crop', 320, False),
    ('n_cg1_exp2', 'images/cg/n_cg1_exp2.png', 'n_cg1_bg', 'crop', 320, False),
    ('n_cg1_exp3', 'images/cg/n_cg1_exp3.png', 'n_cg1_bg', 'crop', 320, False),
    ('n_cg1_exp4', 'images/cg/n_cg1_exp4.png', 'n_cg1_bg', 'crop', 320, False),
    ('n_cg1_exp5', 'images/cg/n_cg1_exp5.png', 'n_cg1_bg', 'crop', 320, False),
    ('n_cg1b', 'images/cg/n_cg1b.png', 'n_cg1_bg', 'crop', 320, False),
    ('n_cg2_base', 'images/cg/n_cg2_base.png', 'n_cg2_bg', 'crop', 80, False),
    ('n_cg2_exp1', 'images/cg/n_cg2_exp1.png', 'n_cg2_bg', 'crop', 80, False),
    ('n_cg2_exp2', 'images/cg/n_cg2_exp2.png', 'n_cg2_bg', 'crop', 80, False),
    ('n_cg3_cake', 'images/cg/n_cg3_cake.png', 'n_cg3_base', 'crop', 160, False),
    ('n_cg3_exp1', 'images/cg/n_cg3_exp1.png', 'n_cg3_base', 'crop', 160, False),
    ('n_cg3_exp2', 'images/cg/n_cg3_exp2.png', 'n_cg3_base', 'crop', 160, False),
    ('y_cg1_exp1', 'images/cg/y_cg1_exp1.png', 'y_cg1_base', 'crop', 80, False),
    ('y_cg1_exp2', 'images/cg/y_cg1_exp2.png', 'y_cg1_base', 'crop', 80, False),
    ('y_cg1_exp3', 'images/cg/y_cg1_exp3.png', 'y_cg1_base', 'crop', 80, False),
    ('y_cg2_bg2', 'images/cg/y_cg2_bg2.png', 'y_cg2_bg1', 'crop', 320, True),
    ('y_cg2_base', 'images/cg/y_cg2_base.png', 'y_cg2_bg1', 'crop', 320, False),
    ('y_cg2_nochoc', 'images/cg/y_cg2_nochoc.png', 'y_cg2_bg1', 'crop', 320, False),
    ('y_cg2_details', 'images/cg/y_cg2_details.png', 'y_cg2_bg1', 'crop', 320, False),
    ('y_cg2_exp2', 'images/cg/y_cg2_exp2.png', 'y_cg2_bg1', 'crop', 320, False),
    ('y_cg2_exp3', 'images/cg/y_cg2_exp3.png', 'y_cg2_bg1', 'crop', 320, False),
    ('y_cg3_exp1', 'images/cg/y_cg3_exp1.png', 'y_cg3_base', 'crop', 160, False),
    ('y_kill_1b', 'images/cg/y_kill/1b.png', 'y_kill_1a', 'crop', 180, True),
    ('y_kill_1c', 'images/cg/y_kill/1c.png', 'y_kill_1a', 'crop', 180, True),
    ('y_kill_2a', 'images/cg/y_kill/2a.png', 'y_kill_1a', 'crop', 180, True),
    ('y_kill_2b', 'images/cg/y_kill/2b.png', 'y_kill_1a', 'crop', 180, True),
    ('y_kill_2c', 'images/cg/y_kill/2c.png', 'y_kill_1a', 'crop', 180, True),
    ('y_kill_3a', 'images/cg/y_kill/3a.png', 'y_kill_1a', 'crop', 180, True),
    ('y_kill_3b', 'images/cg/y_kill/3b.png', 'y_kill_1a', 'crop', 180, True),
    ('y_kill_3c', 'images/cg/y_kill/3c.png', 'y_kill_1a', 'crop', 180, True),
    ('s_kill_bg2', 'images/cg/s_kill_bg2.png', 's_kill_bg', 'crop', 160, True),
    ('monika_bg_hl', 'images/cg/monika/monika_bg_highlight.png', 'monika_bg', 'crop', 160, True),
    ('monika_room_hl', 'images/cg/monika/monika_room_highlight.png', 'monika_room', 'crop', 160, True),
    ('monika_glitch1', 'images/cg/monika/monika_glitch1.png', 'monika_room', 'crop', 160, False),
    ('monika_glitch2', 'images/cg/monika/monika_glitch2.png', 'monika_room', 'crop', 160, False),
    ('monika_glitch3', 'images/cg/monika/monika_glitch3.png', 'monika_room', 'crop', 160, False),
    ('monika_glitch4', 'images/cg/monika/monika_glitch4.png', 'monika_room', 'crop', 160, False),
]

def add_sprite_chunks(name, idx_grid, w, h, base_dx, base_dy, kind='SPR'):
    # Split horizontally (w <= 160 if > 255) AND vertically so every gfx_sprite_t is <= 255x255 AND <= 15800 bytes!
    chunks = []
    max_cw = w if w <= 255 else 160
    x0 = 0
    while x0 < w:
        cw = min(max_cw, w - x0)
        max_ch = min(255, max(1, 15600 // cw))
        y0 = 0
        while y0 < h:
            ch = min(max_ch, h - y0)
            chunks.append((x0, y0, cw, ch))
            y0 += ch
        x0 += cw
    chunk_names = []
    for ci, (cx, cy, cw, ch) in enumerate(chunks):
        buf = bytearray([cw, ch])
        for ry in range(ch):
            start = (cy + ry) * w + cx
            buf.extend(idx_grid[start:start + cw])
        cname = name if len(chunks) == 1 else f"{name}_p{ci}"
        raw_items.append({'name': cname, 'kind': kind, 'w': cw, 'h': ch, 'dx': base_dx + cx, 'dy': base_dy + cy, 'raw': bytes(buf)})
        chunk_names.append(cname)
    return chunk_names

ovl_groups = {}
print("Preparing CG overlays & diff patches...", flush=True)
for name, rel, parent_bg, mode, cx, is_diff in OVL_SPECS:
    im = load_rgba(rel)
    if 'monika_bg' in name or 'monika_room' in name:
        im = Image.alpha_composite(SPACE_BG, im)
    im320 = crop_fit_320x240(im, mode, cx, (0,0,0,0))
    if is_diff:
        p320 = bg_rgba_cache[parent_bg]
        im_px = im320.load(); p_px = p320.load()
        mask = Image.new('L', (320, 240), 0); m_px = mask.load()
        for y in range(240):
            for x in range(320):
                r1, g1, b1, a1 = im_px[x, y]
                r2, g2, b2, a2 = p_px[x, y]
                if a1 >= 128 and (abs(r1-r2) + abs(g1-g2) + abs(b1-b2) > 16 or abs(a1-a2) > 40):
                    m_px[x, y] = 255
        bb = mask.getbbox()
        if not bb:
            ovl_groups[name] = []; continue
        im_c = im320.crop(bb)
        a_bytes = mask.crop(bb).tobytes()
    else:
        bb = im320.getbbox()
        if not bb:
            ovl_groups[name] = []; continue
        im_c = im320.crop(bb)
        a_bytes = im_c.getchannel('A').tobytes()

    use_char_pal = any(name.startswith(p) for p in ('n_cg1_base', 'n_cg1_exp', 'n_cg1b', 'n_cg2_base', 'n_cg2_exp', 'y_cg2_base', 'y_cg2_nochoc', 'y_cg2_exp', 'monika_glitch'))
    if use_char_pal:
        q = im_c.convert('RGB').quantize(palette=char_only_pal_img, dither=Image.Dither.NONE)
        offset_pal = 24
    else:
        q = im_c.convert('RGB').quantize(palette=bg_palettes[parent_bg], dither=Image.Dither.NONE)
        offset_pal = 128
    px = bytearray(q.tobytes())
    for i in range(len(px)):
        px[i] = 0 if a_bytes[i] < 128 else (px[i] + offset_pal)
    ovl_groups[name] = add_sprite_chunks('ovl_' + name, bytes(px), im_c.width, im_c.height, bb[0], bb[1], kind='OVL')

# Character Sprites
defs_txt = open(os.path.join(ddir, 'definitions.rpy'), encoding='utf-8').read()
poses = {}
for m in re.finditer(r'image\s+([^\n=]+?)\s*=\s*im\.Composite\(\s*\(960,\s*960\)\s*,([^\n]+)\)', defs_txt):
    poses[m.group(1).strip()] = re.findall(r'"([^"]+\.png)"', m.group(2))

script_files = [
    'script.rpy', 'splash.rpy', 'console.rpy', 'poems.rpy', 'poems_special.rpy',
    'script-poemgame.rpy', 'script-ch0.rpy', 'script-ch1.rpy', 'script-ch2.rpy', 'script-ch3.rpy',
    'script-ch4.rpy', 'script-ch5.rpy', 'script-ch10.rpy', 'script-ch20.rpy', 'script-ch21.rpy',
    'script-ch22.rpy', 'script-ch23.rpy', 'script-ch30.rpy', 'script-ch40.rpy',
    'script-exclusives-sayori.rpy', 'script-exclusives-natsuki.rpy', 'script-exclusives-yuri.rpy',
    'script-exclusives2-natsuki.rpy', 'script-exclusives2-yuri.rpy',
    'script-poemresponses.rpy', 'script-poemresponses2.rpy',
]
used_poses = set()
for fn in script_files:
    txt = open(os.path.join(ddir, fn), encoding='utf-8').read()
    for m in re.finditer(r'^\s*show\s+([^\n]+)', txt, re.M):
        tok = m.group(1).split(' at ')[0].split(' zorder ')[0].split(' as ')[0].split(' behind ')[0].strip()
        if any(tok.startswith(c + ' ') for c in char_dirs):
            used_poses.add(tok)
    for m in re.finditer(r'img="([^"]+)"', txt):
        used_poses.add(m.group(1))

special_pieces = [
    'sayori/glitch1.png', 'sayori/glitch2.png', 'sayori/end-glitch1.png', 'sayori/end-glitch2.png',
    'sayori/noface1.png', 'sayori/noface1b.png', 'sayori/noface2.png',
    'natsuki/ghost1.png', 'natsuki/ghost2.png', 'natsuki/ghost3.png', 'natsuki/ghost_blood.png',
    'natsuki/glitch1.png', 'natsuki/blackeyes.png', 'natsuki/eye.png', 'natsuki/mouth.png',
    'natsuki/vomit.png', 'natsuki/scream.png',
    'yuri/cuts.png', 'yuri/dragon1.png', 'yuri/dragon2.png',
    'yuri/eyes1.png', 'yuri/eyes2.png', 'yuri/eyesfull.png', 'yuri/oneeye.png', 'yuri/oneeye2.png',
    'yuri/glitch1.png', 'yuri/glitch2.png', 'yuri/glitch3.png', 'yuri/glitch4.png', 'yuri/glitch5.png',
    'yuri/0a.png', 'yuri/0b.png', 'yuri/hisui.png',
    'yuri/za.png', 'yuri/zb.png', 'yuri/zc.png', 'yuri/zd.png',
    'yuri/stab/1.png', 'yuri/stab/2.png', 'yuri/stab/3.png', 'yuri/stab/4.png', 'yuri/stab/5.png',
    'yuri/stab/6.png', 'yuri/stab/6-eyes.png', 'yuri/stab/6-mask.png',
    'monika/g1.png', 'monika/g2.png', 'monika/g3.png', 'monika/g4.png',
]
for ch_c in 'abcdefghi':
    special_pieces.append(f'natsuki/2bt{ch_c}.png')
    special_pieces.append(f'natsuki/2t{ch_c}.png')

char_pieces = set(special_pieces)
for p in used_poses:
    if p in poses:
        char_pieces.update(poses[p])

print(f"Preparing {len(char_pieces)} character layer PNGs (diffing Natsuki 2t*/2bt* & Yuri stab* & Sayori end-glitch*)...", flush=True)
# Diff-encode animated frame sequences against their base!
DIFF_CHAR_BASES = {}
for ch_c in 'bcdefghi':
    DIFF_CHAR_BASES[f'natsuki/2t{ch_c}.png'] = 'natsuki/2ta.png'
    DIFF_CHAR_BASES[f'natsuki/2bt{ch_c}.png'] = 'natsuki/2bta.png'
for k in ('2', '3', '4', '5'):
    DIFF_CHAR_BASES[f'yuri/stab/{k}.png'] = 'yuri/stab/1.png'
DIFF_CHAR_BASES['sayori/end-glitch2.png'] = 'sayori/end-glitch1.png'

def load_char_scaled(rel):
    im = load_rgba(rel)
    if im.size == (1280, 720):
        return im.crop((160, 0, 1120, 720)).resize((320, 240), Image.Resampling.LANCZOS)
    elif rel in ('natsuki/blackeyes.png', 'natsuki/eye.png', 'natsuki/mouth.png', 'natsuki/ghost_blood.png', 'yuri/eyes2.png', 'yuri/oneeye2.png', 'yuri/stab/6-eyes.png', 'yuri/stab/6-mask.png'):
        scale = 0.25 if im.width <= 960 else 0.3333
        return im.resize((max(1, int(round(im.width*scale))), max(1, int(round(im.height*scale)))), Image.Resampling.LANCZOS)
    return im.resize((max(1, int(round(im.width*0.25))), max(1, int(round(im.height*0.25)))), Image.Resampling.LANCZOS)

scaled_char_cache = {rel: load_char_scaled(rel) for rel in sorted(char_pieces)}

piece_chunks = {}
for rel in sorted(char_pieces):
    im_s = scaled_char_cache[rel]
    if rel in DIFF_CHAR_BASES:
        base_s = scaled_char_cache[DIFF_CHAR_BASES[rel]]
        p1 = im_s.load(); p2 = base_s.load()
        mask = Image.new('L', im_s.size, 0); mp = mask.load()
        for y in range(im_s.height):
            for x in range(im_s.width):
                r1,g1,b1,a1 = p1[x,y]
                r2,g2,b2,a2 = p2[x,y]
                if a1 >= 128 and (a2 < 128 or abs(r1-r2)+abs(g1-g2)+abs(b1-b2) > 16):
                    mp[x,y] = 255
        bb = mask.getbbox()
        if not bb:
            piece_chunks[rel] = []; continue
        im_c = im_s.crop(bb)
        a_bytes = mask.crop(bb).tobytes()
    else:
        bb = im_s.getbbox()
        if not bb:
            piece_chunks[rel] = []; continue
        im_c = im_s.crop(bb)
        a_bytes = im_c.getchannel('A').tobytes()
    q = im_c.convert('RGB').quantize(palette=char_only_pal_img, dither=Image.Dither.NONE)
    px = bytearray(q.tobytes())
    for i in range(len(px)):
        px[i] = 0 if a_bytes[i] < 128 else (px[i] + 24)
    key = 'chr_' + rel.replace('/', '_').replace('.png', '')
    piece_chunks[rel] = add_sprite_chunks(key, bytes(px), im_c.width, im_c.height, bb[0], bb[1], kind='SPR')

# GUI Sprites
GUI_SPRITES = [
    ('logo', 'gui/logo.png', 0.24),
    ('end', 'gui/end.png', 0.35),
    ('menu_art_m', 'gui/menu_art_m.png', 0.22),
    ('menu_art_m_ghost', 'gui/menu_art_m_ghost.png', 0.22),
    ('menu_art_n', 'gui/menu_art_n.png', 0.16),
    ('menu_art_n_ghost', 'gui/menu_art_n_ghost.png', 0.16),
    ('menu_art_s', 'gui/menu_art_s.png', 0.18),
    ('menu_art_s_break', 'gui/menu_art_s_break.png', 0.20),
    ('menu_art_s_ghost', 'gui/menu_art_s_ghost.png', 0.18),
    ('menu_art_y', 'gui/menu_art_y.png', 0.16),
    ('menu_art_y_ghost', 'gui/menu_art_y_ghost.png', 0.16),
    ('s_sticker_1', 'gui/poemgame/s_sticker_1.png', 0.30),
    ('s_sticker_2', 'gui/poemgame/s_sticker_2.png', 0.30),
    ('n_sticker_1', 'gui/poemgame/n_sticker_1.png', 0.30),
    ('n_sticker_2', 'gui/poemgame/n_sticker_2.png', 0.30),
    ('y_sticker_1', 'gui/poemgame/y_sticker_1.png', 0.30),
    ('y_sticker_2', 'gui/poemgame/y_sticker_2.png', 0.30),
    ('y_sticker_cut_1', 'gui/poemgame/y_sticker_cut_1.png', 0.30),
    ('y_sticker_cut_2', 'gui/poemgame/y_sticker_cut_2.png', 0.30),
    ('y_sticker_2g', 'gui/poemgame/y_sticker_2g.png', 0.30),
    ('y_sticker_1_broken', 'gui/poemgame/y_sticker_1_broken.png', 0.45),
    ('m_sticker_1', 'gui/poemgame/m_sticker_1.png', 0.30),
    ('m_sticker_2', 'gui/poemgame/m_sticker_2.png', 0.30),
    ('s_kill', 'images/cg/s_kill.png', 0.22),
    ('s_kill2', 'images/cg/s_kill2.png', 0.22),
    ('s_kill_early', 'images/cg/s_kill_early.png', 0.28),
    ('blood_drop', 'gui/blood_drop.png', 0.35),
]
gui_chunks = {}
for name, rel, scale in GUI_SPRITES:
    im = load_rgba(rel)
    im_s = im.resize((max(1, int(round(im.width*scale))), max(1, int(round(im.height*scale)))), Image.Resampling.LANCZOS)
    bb = im_s.getbbox()
    if not bb: continue
    im_c = im_s.crop(bb)
    a_bytes = im_c.getchannel('A').tobytes()
    q = im_c.convert('RGB').quantize(palette=char_only_pal_img, dither=Image.Dither.NONE)
    px = bytearray(q.tobytes())
    for i in range(len(px)):
        px[i] = 0 if a_bytes[i] < 128 else (px[i] + 24)
    gui_chunks[name] = add_sprite_chunks('gui_' + name, bytes(px), im_c.width, im_c.height, bb[0], bb[1], kind='GUI')

print(f"Compressing {len(raw_items)} assets in parallel (zx0 <=26KB, zx7 >26KB)...", flush=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=12) as ex:
    comp_list = list(ex.map(lambda it: compress_blob(it['raw']), raw_items))

for it, (cdata, is_zx0) in zip(raw_items, comp_list):
    it['data'] = cdata
    it['is_zx0'] = is_zx0
    it['uncomp_size'] = len(it['raw'])

total_comp = sum(len(a['data']) for a in raw_items)
total_pal = sum(len(a.get('pal_1555', b'')) for a in raw_items)
print(f"\n=== OPTIMIZED ZX0 ASSET SUMMARY ===")
print(f"Total asset items: {len(raw_items)}")
for k in ('BG', 'OVL', 'SPR', 'GUI'):
    sub = [a for a in raw_items if a['kind'] == k]
    sz = sum(len(a['data']) for a in sub)
    print(f"  {k:4s}: {len(sub):3d} items = {sz:7d} bytes ({sz/1024:6.1f} KB)")
print(f"Master + BG palettes: {256 + total_pal} bytes ({(256+total_pal)/1024:.1f} KB)")
print(f"TOTAL COMPRESSED GFX: {total_comp} bytes ({total_comp/1024:.1f} KB / {total_comp/1024/1024:.2f} MB)")

manifest = {
    'bg_names': [b[0] for b in BG_SPECS],
    'ovl_groups': ovl_groups,
    'piece_chunks': piece_chunks,
    'gui_chunks': gui_chunks,
    'diff_char_bases': DIFF_CHAR_BASES,
    'poses': {p: poses[p] for p in used_poses if p in poses},
    'assets_meta': [{k: v for k, v in a.items() if k not in ('raw', 'data', 'pal_1555')} for a in raw_items],
}
with open(os.path.join(out_dir, 'assets_manifest.json'), 'w') as f:
    json.dump(manifest, f)
with open(os.path.join(out_dir, 'master_pal.bin'), 'wb') as f:
    f.write(master_1555)
bg_pals_blob = bytearray()
for a in raw_items:
    if a['kind'] == 'BG':
        bg_pals_blob.extend(a['pal_1555'])
with open(os.path.join(out_dir, 'bg_pals.bin'), 'wb') as f:
    f.write(bg_pals_blob)

blobs_dir = os.path.join(out_dir, 'blobs')
for f in glob.glob(os.path.join(blobs_dir, '*.bin')): os.remove(f)
for idx, a in enumerate(raw_items):
    with open(os.path.join(blobs_dir, f'{idx:04d}.bin'), 'wb') as f:
        f.write(a['data'])
print("Saved all optimized ZX0 blobs cleanly!")
