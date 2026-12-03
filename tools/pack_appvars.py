import os, json, struct, subprocess, glob

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
tmp_dir = os.path.join(ROOT, 'tools', 'build_tmp')
bin_dir = os.path.join(ROOT, 'bin')
import shutil as _sh; convbin = _sh.which('convbin') or os.path.join(os.environ.get('CEDEV', ''), 'bin', 'convbin')

manifest = json.load(open(os.path.join(tmp_dir, 'assets_manifest.json')))
scr_meta = json.load(open(os.path.join(tmp_dir, 'scripts_meta.json')))

os.makedirs(bin_dir, exist_ok=True)
for old in glob.glob(os.path.join(bin_dir, 'DDLC*.8xv')):
    os.remove(old)

MAX_APPVAR_DATA = 60000

def make_8xv(on_calc_name, raw_bytes):
    raw_path = os.path.join(tmp_dir, f'_av_{on_calc_name}.bin')
    out_path = os.path.join(bin_dir, f'{on_calc_name}.8xv')
    with open(raw_path, 'wb') as f:
        f.write(raw_bytes)
    subprocess.run([convbin, '-j', 'bin', '-k', '8xv', '-r', '-n', on_calc_name, '-i', raw_path, '-o', out_path], check=True, stdout=subprocess.DEVNULL)
    os.remove(raw_path)
    return os.path.getsize(out_path)

# 1. Pack GFX blobs into DDLCG00..DDLCGXX
assets_meta = manifest['assets_meta']
blobs_dir = os.path.join(tmp_dir, 'blobs')
gfx_appvars = []
cur = bytearray()
asset_entries = []

for i, meta in enumerate(assets_meta):
    data = open(os.path.join(blobs_dir, f'{i:04d}.bin'), 'rb').read()
    assert len(data) <= MAX_APPVAR_DATA
    if len(cur) + len(data) > MAX_APPVAR_DATA:
        gfx_appvars.append(bytes(cur))
        cur = bytearray()
    av_idx = len(gfx_appvars)
    off = len(cur)
    cur.extend(data)
    w = 0 if meta['kind'] == 'BG' else meta['w']
    flags = 1 if meta.get('is_zx0', 0) else 0
    asset_entries.append((av_idx, flags, off, len(data), w, meta['h'], meta['dx'], meta['dy']))

if len(cur) > 0:
    gfx_appvars.append(bytes(cur))

print(f"Packed {len(assets_meta)} GFX assets into {len(gfx_appvars)} AppVars (DDLCG00..DDLCG{len(gfx_appvars)-1:02d})")

# 2. Pack Script blocks into DDLCS00..DDLCSXX
scr_dir = os.path.join(tmp_dir, 'script_blocks')
scr_appvars = []
cur = bytearray()
block_entries = []
num_blocks = len(scr_meta['block_sizes'])
for i in range(num_blocks):
    data = open(os.path.join(scr_dir, f'{i:04d}.bin'), 'rb').read()
    if len(cur) + len(data) > MAX_APPVAR_DATA:
        scr_appvars.append(bytes(cur))
        cur = bytearray()
    av_idx = len(scr_appvars)
    off = len(cur)
    cur.extend(data)
    block_entries.append((av_idx, 0, off, len(data)))
if len(cur) > 0:
    scr_appvars.append(bytes(cur))

print(f"Packed {num_blocks} Script blocks into {len(scr_appvars)} AppVars (DDLCS00..DDLCS{len(scr_appvars)-1:02d})")

# 3. Build DDLCFNT.8xv (7 fonts)
font_keys = ['dlg', 'dlg_i', 'name', 'small', 'poem', 'edited', 'mono']
font_blobs = [open(os.path.join(tmp_dir, f'font_{k}.bin'), 'rb').read() for k in font_keys]
fnt_hdr_sz = 4 + 7 * 2
fnt_buf = bytearray(fnt_hdr_sz)
fnt_buf[0:4] = b'DFNT'
for i, fb in enumerate(font_blobs):
    struct.pack_into('<H', fnt_buf, 4 + i * 2, len(fnt_buf))
    fnt_buf.extend(fb)
assert len(fnt_buf) <= MAX_APPVAR_DATA

# 4. Build DDLCMET.8xv (Poses, Overlays, Poems, PoemWords, GUI)
asset_name_to_id = {m['name']: i for i, m in enumerate(assets_meta)}
piece_chunks = manifest['piece_chunks']
ovl_groups = manifest['ovl_groups']
gui_chunks = manifest['gui_chunks']
all_poses = scr_meta['all_poses']
pose_names = scr_meta['pose_names']
ovl_list = scr_meta['ovl_list']
poems = scr_meta['poems']
poemwords = scr_meta['poemwords']

# Poses data
poses_data = bytearray()
pose_offs = []
for pname in pose_names:
    pose_offs.append(len(poses_data))
    if pname == '__keep__':
        poses_data.append(0)
        continue
    files = all_poses[pname]
    aids = []
    for rel in files:
        for cname in piece_chunks.get(rel, []):
            aids.append(asset_name_to_id[cname])
    assert len(aids) <= 12, f"Pose {pname} has {len(aids)} chunks"
    poses_data.append(len(aids))
    for aid in aids:
        poses_data.extend(struct.pack('<H', aid))

# Overlays data
ovl_data = bytearray()
ovl_offs = []
for oname in ovl_list:
    ovl_offs.append(len(ovl_data))
    aids = []
    if oname in ovl_groups:
        for cname in ovl_groups[oname]:
            aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_s_kill':
        for cname in gui_chunks.get('s_kill', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_s_kill2':
        for cname in gui_chunks.get('s_kill2', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_s_kill_early':
        for cname in gui_chunks.get('s_kill_early', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_end':
        for cname in gui_chunks.get('end', []): aids.append(asset_name_to_id[cname])
    elif oname == 'menu_art_m_ghost':
        for cname in gui_chunks.get('menu_art_m_ghost', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_n_blackeyes':
        for cname in piece_chunks.get('natsuki/blackeyes.png', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_n_eye':
        for cname in piece_chunks.get('natsuki/eye.png', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_n_moving_mouth':
        for cname in piece_chunks.get('natsuki/mouth.png', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_natsuki_ghost_blood':
        for cname in piece_chunks.get('natsuki/ghost_blood.png', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_noface1':
        for cname in piece_chunks.get('sayori/noface1.png', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_noface2':
        for cname in piece_chunks.get('sayori/noface2.png', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_yuri_half2':
        for cname in piece_chunks.get('yuri/1r.png', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_y_glitch_head':
        for cname in piece_chunks.get('yuri/za.png', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_monika_body_glitch1':
        for cname in piece_chunks.get('monika/g1.png', []): aids.append(asset_name_to_id[cname])
    elif oname == 'ovl_monika_body_glitch2':
        for cname in piece_chunks.get('monika/g3.png', []): aids.append(asset_name_to_id[cname])
    ovl_data.append(len(aids))
    for aid in aids:
        ovl_data.extend(struct.pack('<H', aid))

# Poems data
AUTH_MAP = {'sayori': 0, 'natsuki': 1, 'yuri': 2, 'monika': 3}
poems_data = bytearray()
poem_offs = []
for vname, author, title, text, y2, y3 in poems:
    poem_offs.append(len(poems_data))
    flags = (1 if y2 else 0) | (2 if y3 else 0)
    poems_data.append(AUTH_MAP[author])
    poems_data.append(flags)
    poems_data.extend(title.encode('ascii', 'replace') + b'\x00')
    poems_data.extend(text.encode('ascii', 'replace') + b'\x00')

# Poemwords data
pw_data = bytearray(struct.pack('<H', len(poemwords)))
for s, n, y, w in poemwords:
    pw_data.extend([s, n, y])
    pw_data.extend(w.encode('ascii', 'replace') + b'\x00')

# GUI chunks table
GUI_ORDER = [
    'logo', 'end', 'menu_art_m', 'menu_art_m_ghost', 'menu_art_n', 'menu_art_n_ghost',
    'menu_art_s', 'menu_art_s_break', 'menu_art_s_ghost', 'menu_art_y', 'menu_art_y_ghost',
    's_sticker_1', 's_sticker_2', 'n_sticker_1', 'n_sticker_2',
    'y_sticker_1', 'y_sticker_2', 'y_sticker_cut_1', 'y_sticker_cut_2',
    'y_sticker_2g', 'y_sticker_1_broken', 'm_sticker_1', 'm_sticker_2',
    's_kill', 's_kill2', 's_kill_early', 'blood_drop',
]
gui_data = bytearray()
gui_offs = []
for gk in GUI_ORDER:
    gui_offs.append(len(gui_data))
    aids = [asset_name_to_id[c] for c in gui_chunks.get(gk, [])]
    gui_data.append(len(aids))
    for aid in aids:
        gui_data.extend(struct.pack('<H', aid))

# Assemble DDLCMET
met_hdr_sz = 14
met = bytearray(met_hdr_sz)
met[0:4] = b'DMET'

pose_offsets_off = len(met)
pose_table_base = pose_offsets_off + len(pose_offs) * 2
for off in pose_offs: met.extend(struct.pack('<H', pose_table_base + off))
met.extend(poses_data)

ovl_offsets_off = len(met)
ovl_table_base = ovl_offsets_off + len(ovl_offs) * 2
for off in ovl_offs: met.extend(struct.pack('<H', ovl_table_base + off))
met.extend(ovl_data)

poem_offsets_off = len(met)
poem_table_base = poem_offsets_off + len(poem_offs) * 2
for off in poem_offs: met.extend(struct.pack('<H', poem_table_base + off))
met.extend(poems_data)

poemwords_off = len(met)
met.extend(pw_data)

gui_offsets_off = len(met)
gui_table_base = gui_offsets_off + 2 + len(gui_offs) * 2
met.extend(struct.pack('<H', len(gui_offs)))
for off in gui_offs: met.extend(struct.pack('<H', gui_table_base + off))
met.extend(gui_data)

struct.pack_into('<HHHHH', met, 4, pose_offsets_off, ovl_offsets_off, poem_offsets_off, poemwords_off, gui_offsets_off)
assert len(met) <= MAX_APPVAR_DATA, f"DDLCMET too big: {len(met)}"

# 5. Build DDLCIDX.8xv
master_pal = open(os.path.join(tmp_dir, 'master_pal.bin'), 'rb').read()
bg_pals = open(os.path.join(tmp_dir, 'bg_pals.bin'), 'rb').read()
label_names = scr_meta['label_names']
label_locs = scr_meta['label_locs']

idx = bytearray(struct.pack('<4sHHHHHHHHBB',
    b'DIDX',
    len(asset_entries), len(pose_names), len(ovl_list),
    len(label_names), len(block_entries), len(poems), len(poemwords),
    len(scr_meta['bg_list']), len(gfx_appvars), len(scr_appvars)
))
idx.extend(master_pal)
idx.extend(bg_pals)
for e in asset_entries:
    idx.extend(struct.pack('<BBHHBBHH', *e))
for be in block_entries:
    idx.extend(struct.pack('<BBHH', *be))
for ln in label_names:
    bid, off = label_locs[ln]
    idx.extend(struct.pack('<BH', bid, off))
assert len(idx) <= MAX_APPVAR_DATA, f"DDLCIDX too big: {len(idx)}"

# Write all .8xv files!
total_bytes = 0
total_bytes += make_8xv('DDLCIDX', bytes(idx))
total_bytes += make_8xv('DDLCFNT', bytes(fnt_buf))
total_bytes += make_8xv('DDLCMET', bytes(met))
for i, buf in enumerate(scr_appvars):
    total_bytes += make_8xv(f'DDLCS{i:02d}', buf)
for i, buf in enumerate(gfx_appvars):
    total_bytes += make_8xv(f'DDLCG{i:02d}', buf)

print(f"\n=== FINAL APPVAR BUNDLE ===")
print(f"DDLCIDX: {len(idx)} B | DDLCFNT: {len(fnt_buf)} B | DDLCMET: {len(met)} B")
print(f"Script AppVars: {len(scr_appvars)} | GFX AppVars: {len(gfx_appvars)}")
print(f"Total AppVars: {3 + len(scr_appvars) + len(gfx_appvars)} files")
print(f"TOTAL ON-CALC DATA SIZE: {total_bytes} bytes ({total_bytes/1024:.1f} KB / {total_bytes/1024/1024:.2f} MB)")
