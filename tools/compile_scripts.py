import os, sys, re, json, struct, subprocess, tempfile, concurrent.futures

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, 'tools'))
import decompile_all as da

sdir = os.path.join(ROOT, '_extracted', 'scripts')
ddir = os.path.join(ROOT, '_extracted', 'decompiled')
out_dir = os.path.join(ROOT, 'tools', 'build_tmp')
src_dir = os.path.join(ROOT, 'src')
import shutil as _sh; convbin = _sh.which('convbin') or os.path.join(os.environ.get('CEDEV', ''), 'bin', 'convbin')

manifest = json.load(open(os.path.join(out_dir, 'assets_manifest.json')))

# Parse opcodes from src/vm_opcodes.h so Python & C stay 100% synced
def parse_opcodes():
    txt = open(os.path.join(src_dir, 'vm_opcodes.h'), encoding='utf-8').read()
    txt = re.sub(r'/\*.*?\*/', '', txt, flags=re.S)
    consts = {}
    for m in re.finditer(r'enum\s*\{([^}]+)\};', txt, re.S):
        body = m.group(1)
        val = 0
        for tok in body.split(','):
            tok = tok.strip()
            if not tok: continue
            if '=' in tok:
                k, v = [x.strip() for x in tok.split('=', 1)]
                val = int(v, 0)
            else:
                k = tok
            consts[k] = val
            val += 1
    for m in re.finditer(r'#define\s+(\w+)\s+(0x[0-9a-fA-F]+|\d+)', txt):
        consts[m.group(1)] = int(m.group(2), 0)
    return consts

OP = parse_opcodes()

# Build lookup tables from assets_manifest.json
BG_LIST = manifest['bg_names']
BG_MAP = {name: i for i, name in enumerate(BG_LIST)}
# Map Ren'Py scene/bg names -> our BG IDs
SCENE_ALIAS = {
    'bg residential_day': 'residential_day',
    'bg class_day': 'class_day',
    'bg corridor': 'corridor',
    'bg club_day': 'club_day',
    'bg club_day2': 'club_day', # plus overlay club_day2!
    'bg closet': 'closet',
    'bg bedroom': 'bedroom',
    'bedroom': 'bedroom',
    'bg sayori_bedroom': 'sayori_bedroom',
    'bg house': 'house',
    'bg kitchen': 'kitchen',
    'bg notebook': 'notebook',
    'bg notebook-glitch': 'notebook_glitch',
    'bg eyes': 'eyes',
    'bg eyes_move': 'eyes',
    'bg glitch': 'glitch_proc',
    'bsod': 'bsod',
    'tos': 'tos',
    'tos2': 'tos2',
    'intro': 'splash',
    'splash-glitch2': 'splash_glitch2',
    'splash_glitch': 'splash_glitch',
    'n_cg1_bg': 'n_cg1_bg',
    'n_cg2_bg': 'n_cg2_bg',
    'n_cg3_base': 'n_cg3_base',
    's_cg1': 's_cg1',
    's_cg2_base1': 's_cg2_base1',
    's_cg3': 's_cg3',
    'y_cg1_base': 'y_cg1_base',
    'y_cg2_bg': 'y_cg2_bg1',
    'y_cg3_base': 'y_cg3_base',
    's_kill_bg': 's_kill_bg',
    's_kill_bg2': 's_kill_bg',
    'y_kill': 'y_kill_1a',
    'monika_bg': 'monika_bg',
    'monika_room': 'monika_room',
    'room_glitch': 'room_glitch',
    'monika_scare': 'monika_scare',
}
SOLID_COLORS = {
    'black': 1, 'white': 2, 'dark': 1, 'darkred': 17,
    'exception_bg': 15, 'Solid("#440000")': 17, 'Solid("ff0000")': 16, 'Solid("#ff0000")': 16,
}

# Build Overlay ID list
OVL_LIST = [
    'none',
    'club_day2', 's_cg2_base2', 's_cg2_exp1', 's_cg2_exp2', 's_cg2_exp3',
    'n_cg1_base', 'n_cg1_exp1', 'n_cg1_exp2', 'n_cg1_exp3', 'n_cg1_exp4', 'n_cg1_exp5', 'n_cg1b',
    'n_cg2_base', 'n_cg2_exp1', 'n_cg2_exp2',
    'n_cg3_cake', 'n_cg3_exp1', 'n_cg3_exp2',
    'y_cg1_exp1', 'y_cg1_exp2', 'y_cg1_exp3',
    'y_cg2_bg2', 'y_cg2_base', 'y_cg2_nochoc', 'y_cg2_details', 'y_cg2_exp2', 'y_cg2_exp3',
    'y_cg3_exp1',
    'y_kill_1b', 'y_kill_1c', 'y_kill_2a', 'y_kill_2b', 'y_kill_2c', 'y_kill_3a', 'y_kill_3b', 'y_kill_3c',
    's_kill_bg2', 'monika_bg_hl', 'monika_room_hl',
    'monika_glitch1', 'monika_glitch2', 'monika_glitch3', 'monika_glitch4',
    # Procedural / Special Overlays (>= 44):
    'ovl_s_kill', 'ovl_s_kill2', 'ovl_s_kill_zoom', 'ovl_s_kill_early',
    'ovl_noise', 'ovl_vignette', 'ovl_blood', 'ovl_blood_eye', 'ovl_blood_eye2',
    'ovl_n_blackeyes', 'ovl_n_eye', 'ovl_n_moving_mouth',
    'ovl_n_rects_ghost1', 'ovl_n_rects_ghost2', 'ovl_n_rects_ghost3', 'ovl_n_rects_ghost4', 'ovl_n_rects_ghost5',
    'ovl_glitch_color', 'ovl_glitch_color2', 'ovl_m_rectstatic', 'ovl_m_rectstatic2', 'ovl_m_rectstatic3',
    'ovl_room_mask', 'ovl_room_mask2', 'ovl_mask_2', 'ovl_mask_3',
    'ovl_end', 'ovl_poem_dismiss', 'ovl_paper_glitch',
    'ovl_fake_exception', 'ovl_fake_exception2', 'ovl_exception_bg',
    'ovl_splash_glitch', 'ovl_splash_glitch2', 'ovl_splash_glitch_m', 'ovl_splash_glitch_n', 'ovl_splash_glitch_y',
    'ovl_black_50', 'ovl_white_flash', 'ovl_dark_overlay', 'ovl_yuri_eyes_bg', 'ovl_yuripupils',
    'ovl_sayori_end_text', 'ovl_s_kill_bg_zoom', 'ovl_s_kill_bg2_zoom', 'ovl_s_kill2_zoom',
    'ovl_monika_body_glitch1', 'ovl_monika_body_glitch2', 'ovl_room_glitch',
    'ovl_monika_scare', 'ovl_splash_glitch2_bg', 'ovl_poem_special_bg',
    'ovl_fake_skip', 'ovl_yuri_half2', 'ovl_veins', 'ovl_y_glitch_head',
    'ovl_noface1', 'ovl_noface2', 'ovl_natsuki_ghost_blood',
]
OVL_MAP = {n: i for i, n in enumerate(OVL_LIST)}
# Also add poem_special* and splash_warning and menu_art_m_ghost
for i in range(1, 12):
    if i == 5:
        OVL_MAP['poem_special5'] = len(OVL_LIST); OVL_LIST.append('poem_special5')
    elif i == 7:
        OVL_MAP['poem_special7a'] = len(OVL_LIST); OVL_LIST.append('poem_special7a')
        OVL_MAP['poem_special7b'] = len(OVL_LIST); OVL_LIST.append('poem_special7b')
    else:
        OVL_MAP[f'poem_special{i}'] = len(OVL_LIST); OVL_LIST.append(f'poem_special{i}')
OVL_MAP['splash_warning'] = len(OVL_LIST); OVL_LIST.append('splash_warning')
OVL_MAP['menu_art_m_ghost'] = len(OVL_LIST); OVL_LIST.append('menu_art_m_ghost')
OVL_MAP['bg_eyes'] = len(OVL_LIST); OVL_LIST.append('bg_eyes')
OVL_MAP['bg_eyes_move'] = len(OVL_LIST); OVL_LIST.append('bg_eyes_move')
OVL_MAP['bg_club_day'] = len(OVL_LIST); OVL_LIST.append('bg_club_day')
OVL_MAP['poem_end'] = len(OVL_LIST); OVL_LIST.append('poem_end')

# Build Pose Table (all standard im.Composite poses + special character poses)
POSES_DICT = manifest['poses']
SPECIAL_POSES = {
    'sayori glitch': ['sayori/glitch1.png'],
    'sayori end-glitch': ['sayori/end-glitch1.png'],
    'natsuki ghost1': ['natsuki/1l.png', 'natsuki/1r.png', 'natsuki/1t.png'],
    'natsuki ghost_base': ['natsuki/ghost1.png'],
    'natsuki ghost2': ['natsuki/ghost2.png'],
    'natsuki ghost3': ['natsuki/ghost3.png'],
    'natsuki ghost4': ['natsuki/ghost3.png'],
    'natsuki glitch1': ['natsuki/glitch1.png'],
    'natsuki scream': ['natsuki/1l.png', 'natsuki/1r.png', 'natsuki/scream.png'],
    'natsuki vomit': ['natsuki/vomit.png'],
    'natsuki ghost_blood': ['natsuki/ghost_blood.png'],
    'yuri cuts': ['yuri/cuts.png'],
    'yuri dragon': ['yuri/2l.png', 'yuri/2r.png', 'yuri/dragon1.png'],
    'yuri eyes': ['yuri/eyes1.png'],
    'yuri eyes_base': ['yuri/eyes1.png'],
    'yuri glitch': ['yuri/glitch1.png'],
    'yuri glitch2': ['yuri/0a.png'],
    'yuri half': ['yuri/1l.png', 'yuri/1r.png', 'yuri/a.png'],
    'yuri stab_1': ['yuri/stab/1.png'],
    'yuri stab_2': ['yuri/stab/2.png'],
    'yuri stab_3': ['yuri/stab/3.png'],
    'yuri stab_4': ['yuri/stab/4.png'],
    'yuri stab_5': ['yuri/stab/5.png'],
    'yuri stab_6': ['yuri/stab/6.png'],
    'monika g1': ['monika/g1.png'],
    'monika g2': ['monika/g2.png'],
    'monika g3': ['monika/g3.png'],
    'monika g4': ['monika/g4.png'],
    'noface1': ['sayori/noface1.png'],
    'noface2': ['sayori/noface2.png'],
    'natsuki_ghost_blood': ['natsuki/ghost_blood.png'],
}
ALL_POSES = {}
for k, v in POSES_DICT.items(): ALL_POSES[k] = v
for k, v in SPECIAL_POSES.items(): ALL_POSES[k] = v
POSE_NAMES = ['__keep__'] + sorted(ALL_POSES.keys())
POSE_MAP = {n: i for i, n in enumerate(POSE_NAMES)}

# Extract all Poem objects from poems.rpy
poems_txt = open(os.path.join(ddir, 'poems.rpy'), encoding='utf-8').read()
POEMS = [] # list of (var_name, author, title, text, yuri2, yuri3)
for m in re.finditer(r'(poem_\w+)\s*=\s*Poem\((.*?)\n\s*\)', poems_txt, re.S):
    vname, body = m.group(1), m.group(2)
    ns = {'Poem': lambda author='', title='', text='', yuri_2=False, yuri_3=False: (author, title, text, yuri_2, yuri_3)}
    # Evaluate safely in Python
    # Dedent body
    lines = body.splitlines()
    code_str = f"res = Poem({body}\n)"
    # Adjust indentation in triple-quoted string inside body
    auth_m = re.search(r'author\s*=\s*"([^"]*)"', body)
    title_m = re.search(r'title\s*=\s*"([^"]*)"', body)
    text_m = re.search(r'text\s*=\s*"""(.*?)"""', body, re.S)
    y2 = 'yuri_2 = True' in body
    y3 = 'yuri_3 = True' in body
    raw_t = text_m.group(1)
    if raw_t.startswith('\\\n'): raw_t = raw_t[2:]
    clean_lines = []
    for ln in raw_t.splitlines():
        if ln.startswith('        '): clean_lines.append(ln[8:])
        else: clean_lines.append(ln.lstrip())
    clean_t = '\n'.join(clean_lines).replace('\\n', '\n').replace('—', '--').replace('’', "'").replace('“', '"').replace('”', '"')
    clean_t = clean_t.replace('\\\n', ' ')
    POEMS.append((vname, auth_m.group(1), title_m.group(1), clean_t, y2, y3))
POEM_MAP = {p[0]: i for i, p in enumerate(POEMS)}
print(f"Loaded {len(POEMS)} poems, {len(POSE_NAMES)-1} poses, {len(BG_LIST)} BGs, {len(OVL_LIST)} OVLs")

# Load poemwords.txt
poemwords = []
for ln in open(os.path.join(sdir, 'poemwords.txt'), encoding='utf-8'):
    ln = ln.strip()
    if not ln or ln.startswith('#'): continue
    parts = ln.split(',')
    poemwords.append((int(parts[1]), int(parts[2]), int(parts[3]), parts[0].strip()))
print(f"Loaded {len(poemwords)} poem words")

# Helpers to normalize Ren'Py text strings for C
VAR_CODE_MAP = {
    'player': 0, 's_name': 1, 'm_name': 2, 'n_name': 3, 'y_name': 4,
    'ch4_name': 8, 'ch2_winner': 6, 'gtext': 12, 'ntext': 13, 'menutext': 14,
    'splash_message': 15, 'unfairto': 16, 'currentname': 17,
    'persistent.playername': 0, 'persistent.yuri_kill': 20, 'currentuser': 21, 'basedir': 22,
}

def encode_text(s):
    s = s.replace('—', '--').replace('’', "'").replace('“', '"').replace('”', '"')
    s = s.replace('%%', '%').replace('\\"', '"').replace("\\'", "'").replace('\\n', '\n')
    flags = 0
    if '{nw}' in s:
        flags |= OP['SAY_FLAG_NW']; s = s.replace('{nw}', '')
    if '{fast}' in s:
        flags |= OP['SAY_FLAG_FAST']; s = s.replace('{fast}', '')
    out = bytearray()
    i = 0
    while i < len(s):
        if s[i] == '{':
            end = s.find('}', i)
            if end != -1:
                tag = s[i+1:end]
                if tag == 'i': out.append(2)
                elif tag == '/i': out.append(3)
                elif tag == '/cps': out.extend([4, 255])
                elif tag.startswith('cps='):
                    raw_cps = tag[4:]
                    if raw_cps.startswith('*'):
                        val = int(round(35 * float(raw_cps[1:])))
                    else:
                        val = int(float(raw_cps))
                    out.extend([4, max(1, min(254, val))])
                elif tag.startswith('space='):
                    px = int(float(tag[6:]))
                    if px < 400:
                        out.extend([5, max(1, min(200, px // 4))])
                elif tag.startswith('w='):
                    cs = int(round(float(tag[2:]) * 100))
                    out.extend([6, max(1, min(255, cs))])
                elif tag.startswith('color='):
                    out.extend([7, 2])
                elif tag == '/color':
                    out.extend([7, 1])
                i = end + 1
                continue
        elif s[i] == '[':
            end = s.find(']', i)
            if end != -1:
                vn = s[i+1:end]
                if vn in VAR_CODE_MAP:
                    out.extend([1, VAR_CODE_MAP[vn] + 1])
                    i = end + 1
                    continue
        ch = ord(s[i])
        if ch == 10 or (32 <= ch <= 126):
            out.append(ch)
        elif ch >= 128:
            out.append(128 + ((ch - 128) % 64))
        i += 1
    out.append(0)
    return bytes(out), flags

# Variable Maps
INT_VARS = {
    'persistent.playthrough': OP['V_PLAYTHROUGH'],
    'chapter': OP['V_CHAPTER'],
    'persistent.first_run': OP['V_FIRST_RUN'],
    'anticheat': OP['V_ANTICHEAT'],
    'persistent.anticheat': OP['V_P_ANTICHEAT'],
    'persistent.yuri_kill': OP['V_YURI_KILL'],
    'persistent.seen_eyes': OP['V_SEEN_EYES'],
    'persistent.seen_sticker': OP['V_SEEN_STICKER'],
    'persistent.ghost_menu': OP['V_GHOST_MENU'],
    'persistent.seen_ghost_menu': OP['V_SEEN_GHOST_MENU'],
    'seen_eyes_this_chapter': OP['V_SEEN_EYES_CH'],
    'persistent.clearall': OP['V_CLEARALL'],
    'persistent.first_load': OP['V_FIRST_LOAD'],
    'persistent.first_poem': OP['V_FIRST_POEM'],
    'persistent.seen_colors_poem': OP['V_SEEN_COLORS_POEM'],
    'persistent.monika_back': OP['V_MONIKA_BACK'],
    'persistent.monika_reload': OP['V_MONIKA_RELOAD'],
    'persistent.monika_kill': OP['V_MONIKA_KILL'],
    'persistent.current_monikatopic': OP['V_CURRENT_TOPIC'],
    'persistent.tried_skip': OP['V_TRIED_SKIP'],
    'persistent.deleted_saves': OP['V_DELETED_SAVES'],
    'in_sayori_kill': OP['V_IN_SAYORI_KILL'],
    'in_yuri_kill': OP['V_IN_YURI_KILL'],
    'allow_skipping': OP['V_ALLOW_SKIPPING'],
    'config.allow_skipping': OP['V_ALLOW_SKIPPING'],
    'quick_menu': OP['V_QUICK_MENU'],
    'faint_effect': OP['V_FAINT_EFFECT'],
    'n_appeal': OP['V_N_APPEAL'],
    's_appeal': OP['V_S_APPEAL'],
    'y_appeal': OP['V_Y_APPEAL'],
    'm_appeal': OP['V_M_APPEAL'],
    'poemsread': OP['V_POEMSREAD'],
    'n_exclusivewatched': OP['V_N_EXCL_WATCHED'],
    'y_exclusivewatched': OP['V_Y_EXCL_WATCHED'],
    'y_gave': OP['V_Y_GAVE'],
    'y_ranaway': OP['V_Y_RANAWAY'],
    'n_readpoem': OP['V_N_READPOEM'],
    's_readpoem': OP['V_S_READPOEM'],
    'y_readpoem': OP['V_Y_READPOEM'],
    'm_readpoem': OP['V_M_READPOEM'],
    'n_read3': OP['V_N_READ3'],
    'y_read3': OP['V_Y_READ3'],
    'n_poemearly': OP['V_N_POEMEARLY'],
    'help_sayori': OP['V_HELP_SAYORI'],
    'help_monika': OP['V_HELP_MONIKA'],
    'sayori_confess': OP['V_SAYORI_CONFESS'],
    'natsuki_23': OP['V_NATSUKI_23'],
    'skip_poem': OP['V_SKIP_POEM'],
    'skip_transition': OP['V_SKIP_TRANSITION'],
    'ac': OP['V_AC_X2'],
    'ad': OP['V_AD'],
    'menu_clicked': OP['V_MENU_CLICKED'],
    'waittime': OP['V_WAITTIME'],
    's_kill_early': OP['V_S_KILL_EARLY'],
    '_return': OP['V_RET_VAL'],
    'pause_length': OP['V_PAUSE_LEN'],
}
STR_VARS = {
    'persistent.playername': OP['STR_PLAYER'],
    'player': OP['STR_PLAYER'],
    's_name': OP['STR_S_NAME'],
    'm_name': OP['STR_M_NAME'],
    'n_name': OP['STR_N_NAME'],
    'y_name': OP['STR_Y_NAME'],
    'ch1_choice': OP['STR_CH1_CHOICE'],
    'ch2_winner': OP['STR_CH2_WINNER'],
    'ch4_scene': OP['STR_CH4_SCENE'],
    'ch4_name': OP['STR_CH4_NAME'],
    'nextscene': OP['STR_NEXTSCENE'],
    'poemopinion': OP['STR_POEMOPINION'],
    'pt': OP['STR_PT'],
    'gtext': OP['STR_GTEXT'],
    'ntext': OP['STR_NTEXT'],
    'menutext': OP['STR_MENUTEXT'],
    'splash_message': OP['STR_SPLASH_MSG'],
    'unfairto': OP['STR_UNFAIRTO'],
    'currentname': OP['STR_CURRENTNAME'],
    'madechoice': OP['STR_MADECHOICE'],
    'persistent.autoload': OP['STR_AUTOLOAD'],
}
ARR_VARS = {
    'n_poemappeal': OP['ARR_N_POEMAPPEAL'],
    's_poemappeal': OP['ARR_S_POEMAPPEAL'],
    'y_poemappeal': OP['ARR_Y_POEMAPPEAL'],
    'm_poemappeal': OP['ARR_M_POEMAPPEAL'],
    'poemwinner': OP['ARR_POEMWINNER'],
    'persistent.special_poems': OP['ARR_SPECIAL_POEMS'],
    'persistent.clear': OP['ARR_CLEAR'],
}

# Expression compiler (using Python ast!)
import ast

def compile_expr_node(node):
    b = bytearray()
    def emit_node(n):
        if isinstance(n, ast.Constant):
            v = n.value
            if v is True: b.extend([OP['EX_CONST_I16'], 1, 0])
            elif v is False or v is None: b.extend([OP['EX_CONST_I16'], 0, 0])
            elif isinstance(v, (int, float)):
                iv = int(round(v))
                b.append(OP['EX_CONST_I16']); b.extend(struct.pack('<h', iv))
            else:
                raise ValueError(f"Unexpected bare string constant in expr: {v!r}")
        elif isinstance(n, ast.Name):
            id_ = n.id
            if id_ == 'True': b.extend([OP['EX_CONST_I16'], 1, 0])
            elif id_ in ('False', 'None'): b.extend([OP['EX_CONST_I16'], 0, 0])
            elif id_ in INT_VARS: b.extend([OP['EX_VAR'], INT_VARS[id_]])
            elif id_ in STR_VARS:
                # Truthiness of string (non-empty)
                b.extend([OP['EX_STR_EMPTY'], STR_VARS[id_], OP['EX_NOT']])
            elif id_ in ('config', 'renpy', 'firstrun'):
                b.append(OP['EX_ALWAYS_TRUE'])
            else:
                raise ValueError(f"Unknown Name in expr: {id_}")
        elif isinstance(n, ast.Attribute):
            full = ast.unparse(n)
            if full in INT_VARS: b.extend([OP['EX_VAR'], INT_VARS[full]])
            elif full in STR_VARS:
                b.extend([OP['EX_STR_EMPTY'], STR_VARS[full], OP['EX_NOT']])
            elif full == 'persistent.special_poems':
                b.extend([OP['EX_ARR'], OP['ARR_SPECIAL_POEMS'], OP['EX_CONST_I16'], 0, 0, OP['EX_END']])
            elif full in ('config.developer', 'renpy.macintosh', 'persistent.demo', 'config.skipping'):
                b.append(OP['EX_ALWAYS_FALSE'])
            elif full in ('persistent.steam',):
                b.append(OP['EX_ALWAYS_TRUE'])
            else:
                raise ValueError(f"Unknown Attr in expr: {full}")
        elif isinstance(n, ast.Subscript):
            arr_name = ast.unparse(n.value)
            if arr_name not in ARR_VARS:
                raise ValueError(f"Unknown Array in expr: {arr_name}")
            b.extend([OP['EX_ARR'], ARR_VARS[arr_name]])
            emit_node(n.slice)
            b.append(OP['EX_END'])
        elif isinstance(n, ast.UnaryOp):
            if isinstance(n.op, ast.Not):
                emit_node(n.operand); b.append(OP['EX_NOT'])
            elif isinstance(n.op, ast.USub):
                b.extend([OP['EX_CONST_I16'], 0, 0])
                emit_node(n.operand); b.append(OP['EX_SUB'])
            else: raise ValueError(f"UnaryOp {n.op}")
        elif isinstance(n, ast.BinOp):
            emit_node(n.left); emit_node(n.right)
            if isinstance(n.op, ast.Add): b.append(OP['EX_ADD'])
            elif isinstance(n.op, ast.Sub): b.append(OP['EX_SUB'])
            else: raise ValueError(f"BinOp {n.op}")
        elif isinstance(n, ast.BoolOp):
            op_code = OP['EX_AND'] if isinstance(n.op, ast.And) else OP['EX_OR']
            emit_node(n.values[0])
            for v in n.values[1:]:
                emit_node(v); b.append(op_code)
        elif isinstance(n, ast.Compare):
            assert len(n.ops) == 1
            op = n.ops[0]
            left, right = n.left, n.comparators[0]
            # Handle string comparisons
            ls = ast.unparse(left)
            if ls in STR_VARS and isinstance(right, ast.Constant) and isinstance(right.value, str):
                code = OP['EX_STR_EQ_LIT'] if isinstance(op, ast.Eq) else OP['EX_STR_NE_LIT']
                b.extend([code, STR_VARS[ls]])
                b.extend(right.value.encode('ascii') + b'\x00')
                return
            if isinstance(left, ast.Subscript) and ast.unparse(left.value) == 'poemwinner' and isinstance(right, ast.Constant) and isinstance(right.value, str):
                code = OP['EX_ARR_STR_EQ'] if isinstance(op, ast.Eq) else OP['EX_ARR_STR_NE']
                idx = int(ast.unparse(left.slice))
                b.extend([code, OP['ARR_POEMWINNER'], idx])
                b.extend(right.value.encode('ascii') + b'\x00')
                return
            if ls == 'currentuser' or 'renpy.music' in ls or 'config.version' in ls:
                b.append(OP['EX_ALWAYS_FALSE']); return
            emit_node(left); emit_node(right)
            cmp_map = {ast.Eq: 'EX_EQ', ast.NotEq: 'EX_NE', ast.Lt: 'EX_LT', ast.LtE: 'EX_LE', ast.Gt: 'EX_GT', ast.GtE: 'EX_GE'}
            b.append(OP[cmp_map[type(op)]])
        elif isinstance(n, ast.Call):
            fn = ast.unparse(n.func)
            if fn == 'renpy.random.randint':
                lo = int(ast.literal_eval(n.args[0])); hi = int(ast.literal_eval(n.args[1]))
                b.append(OP['EX_RAND_INT']); b.extend(struct.pack('<hh', lo, hi))
            elif fn == 'renpy.music.get_playing':
                b.append(OP['EX_IS_BGM_PLAYING'])
            elif fn == 'len' and 'monikatopics' in ast.unparse(n.args[0]):
                b.append(OP['EX_TOPICS_EMPTY']) # len(...) == 0 handled cleanly
            else:
                b.append(OP['EX_ALWAYS_FALSE'])
        else:
            raise ValueError(f"Unhandled AST expr: {ast.dump(n)}")
    emit_node(node)
    b.append(OP['EX_END'])
    return bytes(b)

def compile_cond_str(s):
    s = s.strip()
    if s == 'True': return bytes([OP['EX_ALWAYS_TRUE'], OP['EX_END']])
    if s in ('False', 'None'): return bytes([OP['EX_ALWAYS_FALSE'], OP['EX_END']])
    if 'stream_list' in s:
        # Never OBS streaming on calculator
        if s.startswith('not '): return bytes([OP['EX_ALWAYS_TRUE'], OP['EX_END']])
        return bytes([OP['EX_ALWAYS_FALSE'], OP['EX_END']])
    if 'renpy.windows and renpy.game.preferences.fullscreen' in s:
        return bytes([OP['EX_ALWAYS_TRUE'], OP['EX_END']]) # Show BSOD!
    if s == 'config.version != persistent.oldversion':
        return bytes([OP['EX_ALWAYS_FALSE'], OP['EX_END']])
    if 'renpy.music.get_playing' in s:
        return bytes([OP['EX_ALWAYS_FALSE'], OP['EX_END']])
    if 'currentuser' in s:
        return bytes([OP['EX_ALWAYS_FALSE'], OP['EX_END']])
    if 'renpy.get_return_stack()' in s:
        return bytes([OP['EX_ALWAYS_TRUE'], OP['EX_END']])
    if s == 'not persistent.current_monikatopic or persistent.current_monikatopic == 26':
        return compile_cond_str('persistent.current_monikatopic == 0 or persistent.current_monikatopic == 26')
    if s == 'not firstrun':
        return bytes([OP['EX_VAR'], OP['V_FIRST_RUN'], OP['EX_NOT'], OP['EX_END']])
    if s.startswith('persistent.first_run and ('):
        return bytes([OP['EX_VAR'], OP['V_FIRST_RUN'], OP['EX_END']])
    return compile_expr_node(ast.parse(s, mode='eval').body)

# Transform string -> XF_* ID
def parse_transform(at_list):
    if not at_list: return OP['XF_KEEP']
    t = str(at_list[0]).split('(')[0].strip()
    if t == 'face' and 'y=' in str(at_list[0]): return OP['XF_FACE_LOW']
    key = 'XF_' + t.upper()
    if key in OP: return OP[key]
    if t == 'n_cg2_wiggle_loop': return OP['XF_WIGGLE_LOOP']
    if t == 'n_cg2_wiggle': return OP['XF_WIGGLE']
    return OP['XF_CENTER']

def parse_transition(expr):
    if not expr or str(expr) == 'None': return OP['TR_NONE']
    s = str(expr).strip()
    if s in ('dissolve', 'Dissolve(0.25)', 'Dissolve(.25)'): return OP['TR_DISSOLVE_FAST']
    if s in ('dissolve_cg', 'Dissolve(0.5)', 'Dissolve(.5)', 'Dissolve(0.5, alpha=True)', 'Dissolve(0.75)'): return OP['TR_DISSOLVE_MED']
    if 'Dissolve' in s or s == 'dissolve_scene': return OP['TR_DISSOLVE_SLOW']
    m = {
        'dissolve_scene_full': 'TR_DISSOLVE_SCENE_FULL',
        'dissolve_scene_half': 'TR_DISSOLVE_SCENE_HALF',
        'wipeleft': 'TR_WIPELEFT',
        'wipeleft_scene': 'TR_WIPELEFT_SCENE',
        'trueblack': 'TR_TRUEBLACK',
        'close_eyes': 'TR_CLOSE_EYES',
        'open_eyes': 'TR_OPEN_EYES',
    }
    if s in m: return OP[m[s]]
    if '4_wipe.png' in s: return OP['TR_IMAGE_WIPE_4']
    return OP['TR_DISSOLVE_FAST']

WHO_MAP = {None: OP['CH_NARRATOR'], 'mc': OP['CH_MC'], 's': OP['CH_SAYORI'], 'm': OP['CH_MONIKA'], 'n': OP['CH_NATSUKI'], 'y': OP['CH_YURI'], 'ny': OP['CH_NY']}

# Script Files to Compile
FILES = [
    'script.rpyc', 'splash.rpyc', 'console.rpyc', 'poems.rpyc', 'poems_special.rpyc',
    'script-poemgame.rpyc', 'script-ch0.rpyc', 'script-ch1.rpyc', 'script-ch2.rpyc', 'script-ch3.rpyc',
    'script-ch4.rpyc', 'script-ch5.rpyc', 'script-ch10.rpyc', 'script-ch20.rpyc', 'script-ch21.rpyc',
    'script-ch22.rpyc', 'script-ch23.rpyc', 'script-ch30.rpyc', 'script-ch40.rpyc',
    'script-exclusives-sayori.rpyc', 'script-exclusives-natsuki.rpyc', 'script-exclusives-yuri.rpyc',
    'script-exclusives2-natsuki.rpyc', 'script-exclusives2-yuri.rpyc',
    'script-poemresponses.rpyc', 'script-poemresponses2.rpyc',
]

# First pass: collect ALL top-level blocks and all Label names
all_asts = []
all_label_names = set()
def collect_labels(blk, in_init=False):
    for s in blk:
        t = type(s).__name__
        if t == 'Init': collect_labels(s.block, True); continue
        if not in_init and t == 'Label':
            all_label_names.add(s.name)
            collect_labels(s.block, False)
        elif not in_init:
            if hasattr(s, 'block') and isinstance(s.block, list): collect_labels(s.block, False)
            if hasattr(s, 'entries') and isinstance(s.entries, list):
                for e in s.entries:
                    if len(e)>=2 and isinstance(e[-1], list): collect_labels(e[-1], False)
            if hasattr(s, 'items') and isinstance(s.items, list):
                for it in s.items:
                    if isinstance(it, tuple) and len(it)>=3 and isinstance(it[2], list): collect_labels(it[2], False)

for fn in FILES:
    _, stmts = da.read_rpyc(os.path.join(sdir, fn))
    all_asts.append((fn, stmts))
    collect_labels(stmts)

LABEL_NAMES = sorted(all_label_names)
LABEL_MAP = {n: i for i, n in enumerate(LABEL_NAMES)}

# Track emitter per-chunk (splitting cleanly on label / top-level boundaries so every chunk <= 15500 bytes!)
# Wait: what if a single label (e.g. ch4_main) > 15500 bytes? We allow splitting inside any label's statement list between top-level statements by creating an internal continuation label!
blocks = [] # list of bytearray
cur_buf = bytearray()
label_locs = {} # label_name -> (block_id, offset)
patch_local_refs = [] # not needed if we stay within one block for local jumps; if split happens, we prevent splitting inside If/Menu/While!

def flush_block():
    global cur_buf
    if len(cur_buf) > 0:
        blocks.append(bytes(cur_buf))
        cur_buf = bytearray()

def compile_stmt_list(stmts, in_init=False, allow_split=True):
    for s in stmts:
        t = type(s).__name__
        if t == 'Init':
            continue
        if allow_split and len(cur_buf) > 13500:
            # Emit jump to new block's start!
            cont_name = f"__cont_{len(blocks)}"
            cont_id = len(LABEL_NAMES)
            LABEL_NAMES.append(cont_name)
            LABEL_MAP[cont_name] = cont_id
            cur_buf.append(OP['OP_JUMP_LBL'])
            cur_buf.extend(struct.pack('<H', cont_id))
            flush_block()
            label_locs[cont_name] = (len(blocks), 0)

        if t == 'Label':
            # Special native overrides for poem & showpoem & splashscreen pieces
            if s.name == 'poem':
                label_locs[s.name] = (len(blocks), len(cur_buf))
                # Run OP_POEMGAME + seen_eyes easter egg
                cur_buf.extend([OP['OP_POEMGAME'], 1])
                cur_buf.append(OP['OP_RET'])
                continue
            elif s.name == 'showpoem':
                label_locs[s.name] = (len(blocks), len(cur_buf))
                cur_buf.append(OP['OP_RET'])
                continue
            elif s.name in ('updateconsole', 'updateconsole_old', 'updateconsole_clearall', 'drawconsole', 'updateconsolehistory'):
                label_locs[s.name] = (len(blocks), len(cur_buf))
                if s.name == 'updateconsole_old':
                    label_locs['drawconsole'] = (len(blocks), len(cur_buf))
                    label_locs['updateconsole_loop'] = (len(blocks), len(cur_buf))
                cur_buf.append(OP['OP_RET'])
                continue
            elif s.name == 'hideconsole':
                label_locs[s.name] = (len(blocks), len(cur_buf))
                cur_buf.extend([OP['OP_CONSOLE'], 2, 0, 0])
                cur_buf.append(OP['OP_RET'])
                continue
            elif s.name == 'ch30_waitloop':
                label_locs[s.name] = (len(blocks), len(cur_buf))
                # Check monika.chr -> if missing jump ch30_end; else wait with key/skip support, then return to loop
                cur_buf.extend([OP['OP_JZ_LOCAL'], OP['EX_CH30_MONIKA_MISSING'], OP['EX_END']])
                j1 = len(cur_buf); cur_buf.extend([0, 0])
                cur_buf.append(OP['OP_JUMP_LBL']); cur_buf.extend(struct.pack('<H', LABEL_MAP['ch30_end']))
                struct.pack_into('<H', cur_buf, j1, len(cur_buf))
                cur_buf.extend([OP['OP_WINDOW'], 0])
                cur_buf.extend([OP['OP_PAUSE'], 0, 0]) # Wait for key or 6s idle + monika blink!
                cur_buf.extend([OP['OP_JZ_LOCAL'], OP['EX_CH30_MONIKA_MISSING'], OP['EX_END']])
                j2 = len(cur_buf); cur_buf.extend([0, 0])
                cur_buf.append(OP['OP_JUMP_LBL']); cur_buf.extend(struct.pack('<H', LABEL_MAP['ch30_end']))
                struct.pack_into('<H', cur_buf, j2, len(cur_buf))
                cur_buf.extend([OP['OP_WINDOW'], 2])
                cur_buf.append(OP['OP_CH30_PICK_TOPIC'])
                cur_buf.extend([OP['OP_CALL_EXPR'], OP['DYN_CH30_TOPIC']])
                cur_buf.append(OP['OP_JUMP_LBL']); cur_buf.extend(struct.pack('<H', LABEL_MAP['ch30_loop']))
                continue
            label_locs[s.name] = (len(blocks), len(cur_buf))
            compile_stmt_list(s.block, False, allow_split=allow_split)
        elif t == 'Pass':
            pass
        elif t == 'Return':
            cur_buf.append(OP['OP_RET'])
        elif t == 'Say':
            who = WHO_MAP.get(getattr(s, 'who', None), OP['CH_NARRATOR'])
            txt, flags = encode_text(s.what)
            cur_buf.extend([OP['OP_SAY'], who, flags])
            cur_buf.extend(txt)
        elif t == 'Jump':
            if getattr(s, 'expression', False):
                if 'autoload' in str(s.target):
                    cur_buf.extend([OP['OP_JUMP_EXPR'], OP['DYN_AUTOLOAD']])
                else: raise ValueError(f"Unknown jump expr: {s.target}")
            else:
                tgt = str(s.target)
                if tgt == 'credits':
                    cur_buf.extend([OP['OP_SPECIAL'], OP['SPEC_ACT4_CREDITS']])
                    cur_buf.append(OP['OP_END'])
                else:
                    cur_buf.append(OP['OP_JUMP_LBL'])
                    cur_buf.extend(struct.pack('<H', LABEL_MAP[tgt]))
        elif t == 'Call':
            lbl = str(s.label)
            args = getattr(getattr(s, 'arguments', None), 'arguments', []) or []
            if getattr(s, 'expression', False):
                if 'ch30_' in lbl: cur_buf.extend([OP['OP_CALL_EXPR'], OP['DYN_CH30_TOPIC']])
                elif 'ch30_reload_' in lbl: cur_buf.extend([OP['OP_CALL_EXPR'], OP['DYN_CH30_RELOAD']])
                elif 'ch4_exclusive_' in lbl: cur_buf.extend([OP['OP_CALL_EXPR'], OP['DYN_CH4_EXCLUSIVE']])
                elif 'special_poems[0]' in lbl: cur_buf.extend([OP['OP_CALL_EXPR'], OP['DYN_SPECIAL_POEM_0']])
                elif 'special_poems[1]' in lbl: cur_buf.extend([OP['OP_CALL_EXPR'], OP['DYN_SPECIAL_POEM_1']])
                elif 'special_poems[2]' in lbl: cur_buf.extend([OP['OP_CALL_EXPR'], OP['DYN_SPECIAL_POEM_2']])
                elif lbl == 'nextscene': cur_buf.extend([OP['OP_CALL_EXPR'], OP['DYN_NEXTSCENE']])
                else: raise ValueError(f"Unknown call expr: {lbl}")
            elif lbl == 'poem':
                trans = 0 if (args and str(args[0][1]) == 'False') else 1
                cur_buf.extend([OP['OP_POEMGAME'], trans])
            elif lbl == 'showpoem':
                pname = str(args[0][1])
                pid = POEM_MAP[pname]
                paper = 0; pose_id = 0; flags = 0 # bit0=music(def 1), bit1=revert(def 1)
                music = 1; revert = 1
                for k, v in args[1:]:
                    vs = str(v).strip('"')
                    if k == 'music' and vs == 'False': music = 0
                    elif k == 'revert_music' and vs == 'False': revert = 0
                    elif k == 'paper':
                        if 'poem_y1' in vs: paper = 1
                        elif 'poem_y2' in vs: paper = 2
                    elif k == 'img':
                        pose_id = POSE_MAP.get(vs, 0)
                flags = (music) | (revert << 1)
                cur_buf.extend([OP['OP_SHOWPOEM'], pid, paper])
                cur_buf.extend(struct.pack('<H', pose_id))
                cur_buf.append(flags)
            elif lbl in ('updateconsole', 'updateconsole_old'):
                cmd = str(args[0][1]).strip('"').replace('\\"', '"') if len(args) > 0 else ''
                hist = str(args[1][1]).strip('"').replace('\\"', '"') if len(args) > 1 else ''
                cur_buf.extend([OP['OP_CONSOLE'], 0 if lbl == 'updateconsole' else 1])
                cur_buf.extend(cmd.encode('ascii', 'replace') + b'\x00')
                cur_buf.extend(hist.encode('ascii', 'replace') + b'\x00')
            elif lbl == 'hideconsole':
                cur_buf.extend([OP['OP_CONSOLE'], 2, 0, 0])
            else:
                cur_buf.append(OP['OP_CALL_LBL'])
                cur_buf.extend(struct.pack('<H', LABEL_MAP[lbl]))
        elif t == 'Scene':
            spec = ' '.join(str(x) for x in s.imspec[0]) if s.imspec else 'black'
            if spec in SOLID_COLORS:
                cur_buf.extend([OP['OP_SCENE'], 255, SOLID_COLORS[spec]])
            elif spec == 'bg club_day2':
                cur_buf.extend([OP['OP_SCENE'], BG_MAP['club_day'], 0])
                cur_buf.extend([OP['OP_SHOW_OVL'], OVL_MAP['club_day2'], OP['XF_CENTER'], 0])
            elif spec == 'bg glitch':
                cur_buf.extend([OP['OP_SCENE'], 254, 0]) # procedural glitch static
            else:
                bname = SCENE_ALIAS.get(spec, spec.replace('bg ', ''))
                if bname not in BG_MAP:
                    raise ValueError(f"Unknown scene: {spec!r}")
                cur_buf.extend([OP['OP_SCENE'], BG_MAP[bname], 0])
        elif t == 'Show':
            im = s.imspec
            spec = ' '.join(str(x) for x in im[0]) if im and im[0] else ''
            expr = str(im[1]) if im and len(im) > 1 and im[1] else ''
            alias = str(im[2]) if im and len(im) > 2 and im[2] else ''
            at_l = im[3] if im and len(im) > 3 else []
            zorder = int(im[5]) if im and len(im) > 5 and im[5] is not None else -127
            if zorder != -127:
                zorder = max(-120, min(120, zorder))
            xf = parse_transform(at_l)
            # Check character vs overlay
            if spec == 'natsuki mouth':
                cur_buf.extend([OP['OP_SHOW_OVL'], OVL_MAP['ovl_n_moving_mouth'], xf, zorder & 0xFF])
            elif any(spec.startswith(c + ' ') for c in ('sayori', 'natsuki', 'yuri', 'monika')):
                ch_map = {'sayori': OP['CH_SAYORI'], 'natsuki': OP['CH_NATSUKI'], 'yuri': OP['CH_YURI'], 'monika': OP['CH_MONIKA']}
                ch = ch_map[spec.split()[0]]
                if spec.split()[0] == spec:
                    # e.g. `show sayori at s11` (keep current pose, change transform)
                    cur_buf.extend([OP['OP_SHOW_CHAR'], ch])
                    cur_buf.extend(struct.pack('<H', 0)) # __keep__
                    cur_buf.extend([xf, zorder & 0xFF])
                elif spec in POSE_MAP:
                    cur_buf.extend([OP['OP_SHOW_CHAR'], ch])
                    cur_buf.extend(struct.pack('<H', POSE_MAP[spec]))
                    cur_buf.extend([xf, zorder & 0xFF])
                else:
                    raise ValueError(f"Unknown char pose: {spec!r}")
            elif spec in ('sayori', 'natsuki', 'yuri', 'monika'):
                ch_map = {'sayori': OP['CH_SAYORI'], 'natsuki': OP['CH_NATSUKI'], 'yuri': OP['CH_YURI'], 'monika': OP['CH_MONIKA']}
                cur_buf.extend([OP['OP_SHOW_CHAR'], ch_map[spec]])
                cur_buf.extend(struct.pack('<H', 0))
                cur_buf.extend([xf, zorder & 0xFF])
            else:
                # Overlays & special visuals
                ovl_key = spec
                if 's_kill_early.png' in expr: ovl_key = 'ovl_s_kill_early'
                elif 'menu_art_m_ghost' in expr: ovl_key = 'menu_art_m_ghost'
                elif 'poem_dismiss' in expr: ovl_key = 'ovl_poem_dismiss'
                elif 'Now everyone can be happy' in expr: ovl_key = 'ovl_sayori_end_text'
                elif 'Solid("#440000")' in expr or 'Solid("ff0000")' in expr: ovl_key = 'ovl_dark_overlay'
                elif ovl_key.startswith('splash_warning'): ovl_key = 'splash_warning'
                elif ovl_key in ('yuri_half2', 'veins', 'y_glitch_head', 'noface1', 'noface2', 'natsuki_ghost_blood'): ovl_key = 'ovl_' + ovl_key
                elif ovl_key == 'bg glitch':
                    cur_buf.extend([OP['OP_SCENE'], 254, 0])
                    continue
                elif ovl_key == 'bg eyes': ovl_key = 'bg_eyes'
                elif ovl_key == 'bg eyes_move': ovl_key = 'bg_eyes_move'
                elif ovl_key == 'bg club_day': ovl_key = 'bg_club_day'
                elif ovl_key.startswith('bg '):
                    bname = SCENE_ALIAS.get(ovl_key, ovl_key.replace('bg ', ''))
                    if bname in BG_MAP:
                        cur_buf.extend([OP['OP_SCENE'], BG_MAP[bname], 0])
                        continue
                    raise ValueError(f"Unknown show bg: {ovl_key!r}")
                elif ovl_key in ('s_kill', 's_kill2', 'noise', 'vignette', 'blood', 'blood_eye', 'blood_eye2',
                                 'n_blackeyes', 'n_eye', 'n_moving_mouth', 'n_rects_ghost1', 'n_rects_ghost2',
                                 'n_rects_ghost3', 'n_rects_ghost4', 'n_rects_ghost5',
                                 'glitch_color', 'glitch_color2', 'm_rectstatic', 'm_rectstatic2', 'm_rectstatic3',
                                 'room_mask', 'room_mask2', 'mask_2', 'mask_3', 'end', 'paper_glitch',
                                 'fake_exception', 'fake_exception2', 'exception_bg',
                                 'splash_glitch', 'splash_glitch2', 'splash_glitch_m', 'splash_glitch_n', 'splash_glitch_y',
                                 's_kill_bg_zoom', 's_kill_bg2_zoom', 's_kill2_zoom',
                                 'monika_body_glitch1', 'monika_body_glitch2', 'room_glitch', 'monika_scare'):
                    ovl_key = 'ovl_' + ovl_key
                elif ovl_key == 's_kill_zoom': ovl_key = 'ovl_s_kill_zoom'
                elif ovl_key == 'monika_bg_highlight': ovl_key = 'monika_bg_hl'
                elif ovl_key == 'monika_room_highlight': ovl_key = 'monika_room_hl'
                elif ovl_key == 'y_kill':
                    # Handled via OP_SHOW_OVL ovl_y_kill_1b etc. dynamically in VM!
                    cur_buf.extend([OP['OP_SPECIAL'], OP['SPEC_YURIKILL_RELOAD_BUMP']])
                    continue
                elif ovl_key == 'white': ovl_key = 'ovl_white_flash'
                elif ovl_key == 'black': ovl_key = 'ovl_black_50'
                elif ovl_key in ('dark', 'darkred'): ovl_key = 'ovl_dark_overlay'
                elif ovl_key == 'yuripupils': ovl_key = 'ovl_yuripupils'
                elif ovl_key == 'bg eyes': ovl_key = 'bg_eyes'
                elif ovl_key == 'bg eyes_move': ovl_key = 'bg_eyes_move'
                elif ovl_key == 'bg club_day': ovl_key = 'bg_club_day'
                elif ovl_key == 'y_cg2_bg':
                    # Animated bg1/bg2
                    ovl_key = 'y_cg2_bg2'
                elif ovl_key in ('monika_bg', 'monika_room', 's_kill_bg', 'splash_glitch2', 'splash-glitch2'):
                    b_id = BG_MAP[ovl_key.replace('-', '_')]
                    cur_buf.extend([OP['OP_SCENE'], b_id, 0])
                    continue
                elif ovl_key == 'intro':
                    cur_buf.extend([OP['OP_SCENE'], BG_MAP['splash'], 0])
                    continue
                elif ovl_key == 'y_cg2_dust1' or ovl_key.startswith('y_cg2_dust'):
                    continue
                elif ovl_key in ('console_bg', 'console_caret', 'console_text', 'console_history'):
                    continue
                if ovl_key not in OVL_MAP:
                    raise ValueError(f"Unknown show overlay: {spec!r} (key={ovl_key!r})")
                cur_buf.extend([OP['OP_SHOW_OVL'], OVL_MAP[ovl_key], xf, zorder & 0xFF])
        elif t == 'Hide':
            im = s.imspec
            spec = ' '.join(str(x) for x in im[0]) if im and im[0] else ''
            ch_map = {'sayori': OP['CH_SAYORI'], 'natsuki': OP['CH_NATSUKI'], 'yuri': OP['CH_YURI'], 'monika': OP['CH_MONIKA']}
            if spec in ch_map:
                cur_buf.extend([OP['OP_HIDE_CHAR'], ch_map[spec], OP['XF_THIDE']])
            else:
                # Hide overlay
                ovl_key = spec
                if ovl_key in ('noise', 'vignette', 'blood', 'blood_eye', 'blood_eye2', 'n_blackeyes', 'n_eye',
                               'n_moving_mouth', 'n_rects_ghost1', 'n_rects_ghost2', 'n_rects_ghost3',
                               'n_rects_ghost4', 'n_rects_ghost5', 'glitch_color', 'glitch_color2',
                               'm_rectstatic', 'm_rectstatic2', 'm_rectstatic3', 'room_mask', 'room_mask2',
                               'mask_2', 'mask_3', 'end', 'paper_glitch', 'fake_exception', 'fake_exception2',
                               'exception_bg', 'splash_glitch', 'splash_glitch2', 'splash_glitch_m',
                               'splash_glitch_n', 'splash_glitch_y', 'monika_body_glitch1', 'monika_body_glitch2',
                               'room_glitch', 'monika_scare', 's_kill_zoom'):
                    ovl_key = 'ovl_' + ovl_key
                elif ovl_key == 's_kill': ovl_key = 'ovl_s_kill'
                elif ovl_key == 's_kill2': ovl_key = 'ovl_s_kill2'
                elif ovl_key == 's_kill_bg': ovl_key = 's_kill_bg2'
                elif ovl_key == 'monika_bg_highlight': ovl_key = 'monika_bg_hl'
                elif ovl_key == 'monika_room_highlight': ovl_key = 'monika_room_hl'
                elif ovl_key in ('white',): ovl_key = 'ovl_white_flash'
                elif ovl_key in ('black',): ovl_key = 'ovl_black_50'
                elif ovl_key in ('dark', 'darkred'): ovl_key = 'ovl_dark_overlay'
                elif ovl_key in ('poem_dismiss',): ovl_key = 'ovl_poem_dismiss'
                elif ovl_key in ('intro', 'splash-glitch2', 'splash_glitch2', 'splash_warning'):
                    cur_buf.extend([OP['OP_SCENE'], 255, 2]) # restore white bg
                    continue
                elif ovl_key in ('nm',): ovl_key = 'ovl_n_moving_mouth'
                elif ovl_key in ('yuri_half2', 'veins', 'y_glitch_head', 'noface1', 'noface2', 'natsuki_ghost_blood'): ovl_key = 'ovl_' + ovl_key
                elif ovl_key in ('mbg', 'rg1', 'rg2', 'b2', 'rm', 'rm2', 'ctext', 'chistory', 'console_bg', 'console_caret'):
                    cur_buf.extend([OP['OP_HIDE_OVL'], 0]) # 0 = clear temp overlays
                    continue
                elif ovl_key == 'yuripupils': ovl_key = 'ovl_yuripupils'
                elif ovl_key in ('bg eyes', 'bg eyes_move'): ovl_key = 'bg_eyes'
                cur_buf.extend([OP['OP_HIDE_OVL'], OVL_MAP.get(ovl_key, 0)])
        elif t == 'With':
            cur_buf.extend([OP['OP_WITH'], parse_transition(s.expr)])
        elif t == 'ShowLayer':
            atl_txt = []
            if getattr(s, 'atl', None): da.dump_atl(s.atl, atl_txt, 0)
            at_l = [str(x) for x in getattr(s, 'at_list', [])]
            joined = ' '.join(at_l + atl_txt)
            lfx = OP['LFX_NONE']
            if 'rotate 8' in joined: lfx = OP['LFX_TILT_SLOW']
            elif 'layerflicker' in joined: lfx = OP['LFX_FLICKER']
            elif 'dizzy' in joined: lfx = OP['LFX_DIZZY']
            elif 'rewind' in joined: lfx = OP['LFX_REWIND']
            elif 'heartbeat' in joined: lfx = OP['LFX_HEARTBEAT']
            elif 'easein_elastic' in joined: lfx = OP['LFX_POUND_1']
            elif 'linear 8 zoom 2.0' in joined: lfx = OP['LFX_MSCARE_ZOOM']
            elif 'menu_clicked' in joined: lfx = OP['LFX_MENU_ZOOM']
            cur_buf.extend([OP['OP_SHOWLAYER'], lfx])
        elif t == 'If':
            end_jumps = []
            for idx, (cond, blk2) in enumerate(s.entries):
                if str(cond) != 'True':
                    cur_buf.append(OP['OP_JZ_LOCAL'])
                    cur_buf.extend(compile_cond_str(str(cond)))
                    fix_pos = len(cur_buf); cur_buf.extend([0, 0])
                    compile_stmt_list(blk2, False, allow_split=False)
                    if idx < len(s.entries) - 1:
                        cur_buf.append(OP['OP_JMP_LOCAL'])
                        end_jumps.append(len(cur_buf)); cur_buf.extend([0, 0])
                    struct.pack_into('<H', cur_buf, fix_pos, len(cur_buf))
                else:
                    compile_stmt_list(blk2, False, allow_split=False)
            for ej in end_jumps:
                struct.pack_into('<H', cur_buf, ej, len(cur_buf))
        elif t == 'While':
            loop_start = len(cur_buf)
            cur_buf.append(OP['OP_JZ_LOCAL'])
            cur_buf.extend(compile_cond_str(str(s.condition)))
            fix_end = len(cur_buf); cur_buf.extend([0, 0])
            compile_stmt_list(s.block, False, allow_split=False)
            cur_buf.append(OP['OP_JMP_LOCAL'])
            cur_buf.extend(struct.pack('<H', loop_start))
            struct.pack_into('<H', cur_buf, fix_end, len(cur_buf))
        elif t == 'Menu':
            # Extract caption (blk is None) + options
            caption = None
            opts = []
            for lbl, cond, blk2 in s.items:
                if blk2 is None:
                    caption = lbl
                else:
                    opts.append((lbl, cond, blk2))
            if caption:
                txt, flags = encode_text(caption)
                cur_buf.extend([OP['OP_SAY'], OP['CH_NARRATOR'], flags | OP['SAY_FLAG_FAST']])
                cur_buf.extend(txt)
            cur_buf.extend([OP['OP_MENU'], 0, len(opts)])
            opt_fixups = []
            for lbl, cond, blk2 in opts:
                if cond and str(cond) != 'True':
                    cur_buf.append(1)
                    cur_buf.extend(compile_cond_str(str(cond)))
                else:
                    cur_buf.append(0)
                pos = len(cur_buf); cur_buf.extend([0, 0])
                opt_fixups.append((pos, blk2))
                txt, _ = encode_text(lbl)
                cur_buf.extend(txt)
            end_jumps = []
            for pos, blk2 in opt_fixups:
                struct.pack_into('<H', cur_buf, pos, len(cur_buf))
                compile_stmt_list(blk2, False, allow_split=False)
                cur_buf.append(OP['OP_JMP_LOCAL'])
                end_jumps.append(len(cur_buf)); cur_buf.extend([0, 0])
            for ej in end_jumps:
                struct.pack_into('<H', cur_buf, ej, len(cur_buf))
        elif t == 'UserStatement':
            line = getattr(s, 'line', '').strip()
            if line.startswith('pause'):
                arg = line[5:].strip()
                if not arg: cs = 0
                elif arg == 'pause_length': cs = 400
                else: cs = max(1, int(round(float(arg) * 100)))
                cur_buf.append(OP['OP_PAUSE']); cur_buf.extend(struct.pack('<H', cs))
            elif line.startswith('window '):
                mode = 0 if 'hide' in line else (1 if 'show' in line else 2)
                cur_buf.extend([OP['OP_WINDOW'], mode])
            elif line.startswith('play music') or line.startswith('queue music'):
                cur_buf.extend([OP['OP_BGM'], hash(line) & 0xFF])
            elif line.startswith('stop music'):
                cur_buf.extend([OP['OP_BGM'], 0])
            elif line.startswith('play sound'):
                cur_buf.extend([OP['OP_SFX'], hash(line) & 0xFF])
            elif line.startswith('stop sound'):
                cur_buf.extend([OP['OP_SFX'], 0])
            elif line.startswith('show screen tear'):
                cur_buf.extend([OP['OP_TEAR'], 1, 16, 0, 40])
            elif line.startswith('hide screen tear'):
                cur_buf.extend([OP['OP_TEAR'], 0, 0, 0, 0])
            elif line.startswith('show screen invert'):
                cur_buf.extend([OP['OP_INVERT'], 15, 0, 30, 0])
            elif line.startswith('show screen fake_skip_indicator'):
                cur_buf.extend([OP['OP_SHOW_OVL'], OVL_MAP['ovl_fake_skip'], OP['XF_CENTER'], 100])
            elif line.startswith('hide screen fake_skip_indicator'):
                cur_buf.extend([OP['OP_HIDE_OVL'], OVL_MAP['ovl_fake_skip']])
            elif line.startswith('call screen dialog('):
                m = re.search(r'dialog\("(.*?)"', line)
                msg = m.group(1) if m else ''
                txt, _ = encode_text(msg)
                cur_buf.extend([OP['OP_DIALOG'], 0, 0, 0])
                cur_buf.extend(txt)
            elif line.startswith('call screen confirm('):
                m = re.search(r'confirm\("(.*?)"', line)
                msg = m.group(1) if m else ''
                txt, _ = encode_text(msg)
                # Returns bool in V_RET_VAL!
                cur_buf.extend([OP['OP_DIALOG'], 1, 0, 0])
                cur_buf.extend(txt)
            else:
                pass # ignore hide screen quick_menu / main_menu / poem
        elif t in ('Python', 'EarlyPython'):
            src = da.get_pycode_src(getattr(s, 'code', None)).strip()
            compile_python_block(src)
        else:
            raise ValueError(f"Unhandled AST statement: {t}")

def compile_python_block(src):
    if not src: return
    # Multi-line known complex blocks first!
    if 'process_list' in src or 'config.mouse =' in src or '_old_game_menu_screen' in src or 'renpy.music.play' in src or 'renpy.music.stop' in src or 'audio.' in src or 'renpy.game.preferences' in src:
        return # Ignore OS process / audio stream details safely
    if 'renpy.file("../characters/monika.chr")' in src and 'Please stop playing with my heart' in src:
        cur_buf.extend([OP['OP_SPECIAL'], OP['SPEC_PLAYTHROUGH4_CHECK']]); return
    if 'renpy.call_screen("dialog"' in src:
        m = re.search(r'dialog",\s*"([^"]+)"', src)
        if m:
            txt, _ = encode_text(m.group(1))
            cur_buf.extend([OP['OP_DIALOG'], 0, 0, 0]); cur_buf.extend(txt)
        return
    if 'report_exception' in src:
        cur_buf.extend([OP['OP_SPECIAL'], OP['SPEC_REPORT_EXC']]); return
    if 'persistent.special_poems = [0,0,0]' in src:
        cur_buf.extend([OP['OP_SPECIAL'], OP['SPEC_INIT_SPECIAL_POEMS']]); return
    if 's_kill_early = None' in src:
        cur_buf.extend([OP['OP_FILE_OP'], 3, 0]) # restore_relevant + check sayori.chr -> s_kill_early
        return
    if 'renpy.file("../characters/monika.chr")' in src and 'ch0_kill' in src:
        cur_buf.extend([OP['OP_JNZ_LOCAL'], OP['EX_HAS_FILE'], OP['VFILE_MONIKA_CHR'], OP['EX_END']])
        fp = len(cur_buf); cur_buf.extend([0, 0])
        cur_buf.append(OP['OP_JUMP_LBL']); cur_buf.extend(struct.pack('<H', LABEL_MAP['ch0_kill']))
        struct.pack_into('<H', cur_buf, fp, len(cur_buf))
        return
    if 'persistent.monikatopics' in src and 'range(1,57)' in src:
        cur_buf.append(OP['OP_CH30_PICK_TOPIC']); return
    if 'del _history_list[-37:]' in src:
        cur_buf.extend([OP['OP_HISTORY'], 2, 0]); return
    if 'm.add_history' in src:
        cur_buf.extend([OP['OP_HISTORY'], 3, 0]); return
    if 'hxppy thxughts.png' in src and 'try:' in src:
        cur_buf.extend([OP['OP_FILE_OP'], 4, OP['VFILE_HXPPY']]); return
    if 'CAN YOU HEAR ME.txt' in src and 'try:' in src:
        cur_buf.extend([OP['OP_FILE_OP'], 4, OP['VFILE_CAN_YOU_HEAR_ME']]); return
    if 'iiiiiiiiiiiiiiii' in src and 'try:' in src:
        cur_buf.extend([OP['OP_FILE_OP'], 4, OP['VFILE_IIII']]); return
    if 'have a nice weekend!' in src and 'try:' in src:
        cur_buf.extend([OP['OP_FILE_OP'], 4, OP['VFILE_WEEKEND']]); return
    if 'os.remove' in src and 'have a nice weekend!' in src:
        cur_buf.extend([OP['OP_FILE_OP'], 5, OP['VFILE_WEEKEND']]); return
    if 'renpy.display_menu' in src:
        if 'rigged_choice' in src:
            cur_buf.extend([OP['OP_MENU'], 1, 3,
                0, 0, 0, *b'Natsuki.\x00',
                0, 0, 0, *b'Yuri.\x00',
                0, 0, 0, *b'Monika.\x00'])
            return
        cur_buf.extend([OP['OP_SPECIAL'], OP['SPEC_MENU_CLICK']])
        return
    if 'unlink_persistent' in src:
        cur_buf.extend([OP['OP_SPECIAL'], OP['SPEC_RESET_ALL_DATA']]); return
    if 'firstrun =' in src or 'if not firstrun:' in src:
        return # Handled on startup before VM splashscreen
    if 'consolehistory.insert' in src:
        return

    # Process line-by-line simple statements!
    for raw_line in src.splitlines():
        l = raw_line.strip()
        if not l or l.startswith('#') or l.startswith(('try:', 'except:', 'else:', 'if "_old_')): continue
        if l == 'pass' or l.startswith(('starttime =', 'config.skipping', 'config.window', 'config.main_menu', 'mouse_visible', 'm.display_args', 'm.what_args', 'renpy.block', 'renpy.context', 'main_menu =', '_in_replay', 'renpy.pop_call', 'stream_list =', 'audiostart =', 'audio.', 'musicpos =', 'currentpos =', 'basedir =', 'ad =', '_dismiss_pause', 'persistent.oldversion', 'srf =', 'timeleft =', 'renpy.show(', 'renpy.hide(')):
            continue
        if l.startswith('_window_hide'):
            cur_buf.extend([OP['OP_WINDOW'], 0]); continue
        if l.startswith('_window_show'):
            cur_buf.extend([OP['OP_WINDOW'], 1]); continue
        if l == 'consolehistory = []':
            cur_buf.extend([OP['OP_CONSOLE'], 3, 0, 0]); continue
        if l == 'persistent.monikatopics = []':
            continue
        if l == 'renpy.save_persistent()':
            cur_buf.extend([OP['OP_SPECIAL'], OP['SPEC_SAVE_PERSISTENT']]); continue
        if l == 'renpy.quit()':
            cur_buf.extend([OP['OP_SPECIAL'], OP['SPEC_QUIT']]); continue
        if 'renpy.utter_restart' in l or 'renpy.full_restart' in l:
            cur_buf.extend([OP['OP_SPECIAL'], OP['SPEC_RESTART_SPLASH']]); continue
        if l == 'restore_all_characters()':
            cur_buf.extend([OP['OP_FILE_OP'], 2, 0]); continue
        if l == 'restore_relevant_characters()':
            cur_buf.extend([OP['OP_FILE_OP'], 3, 0]); continue
        if l == 'delete_all_saves()':
            cur_buf.extend([OP['OP_FILE_OP'], 6, 0]); continue
        if l.startswith('delete_character('):
            ch_n = re.search(r'"([^"]+)"', l).group(1)
            fid = {'monika': OP['VFILE_MONIKA_CHR'], 'sayori': OP['VFILE_SAYORI_CHR'], 'natsuki': OP['VFILE_NATSUKI_CHR'], 'yuri': OP['VFILE_YURI_CHR']}[ch_n]
            cur_buf.extend([OP['OP_FILE_OP'], 0, fid]); continue
        if l.startswith('pause('):
            arg = l[6:-1].strip()
            if not arg: cs = 0
            elif 'datetime' in arg:
                m_s = re.match(r'([0-9.]+)', arg)
                cs = int(round(float(m_s.group(1)) * 100)) if m_s else 100
            else:
                cs = max(1, int(round(float(arg) * 100)))
            cur_buf.append(OP['OP_PAUSE']); cur_buf.extend(struct.pack('<H', cs)); continue
        if l == '_history_list.pop()':
            cur_buf.extend([OP['OP_HISTORY'], 0, 0]); continue
        if l.startswith('_history_list[-1].what = '):
            val = ast.literal_eval(l.split('=', 1)[1].strip())
            txt, _ = encode_text(val)
            cur_buf.extend([OP['OP_HISTORY'], 1]); cur_buf.extend(txt); continue
        if l.startswith('style.say_dialogue ='):
            ed = 1 if 'edited' in l else 0
            mk = 1 if 'monika' in l else 0
            cur_buf.extend([OP['OP_SET_VAR'], OP['V_STYLE_EDITED'], OP['EX_CONST_I16'], ed, 0, OP['EX_END']])
            cur_buf.extend([OP['OP_SET_VAR'], OP['V_STYLE_MONIKA'], OP['EX_CONST_I16'], mk, 0, OP['EX_END']])
            continue
        if l.startswith('style.say_window ='):
            mk = 1 if 'monika' in l else 0
            cur_buf.extend([OP['OP_SET_VAR'], OP['V_STYLE_WIN_MONIKA'], OP['EX_CONST_I16'], mk, 0, OP['EX_END']])
            continue
        if 'glitchtext(' in l:
            dst = STR_VARS[l.split('=')[0].strip()]
            m = re.search(r'glitchtext\((.+)\)', l)
            arg = m.group(1)
            if 'randint' in arg:
                lo, hi = [int(x) for x in re.findall(r'\d+', arg)]
            else:
                lo = hi = int(arg)
            cur_buf.extend([OP['OP_GLITCHTEXT'], dst, lo, hi]); continue
        if l.startswith('splash_message = renpy.random.choice'):
            cur_buf.extend([OP['OP_SET_STR'], OP['STR_SPLASH_MSG'], 3, 0]); continue # 3 = random Act 2 splash!
        if l.startswith('splash_message = splash_message_default'):
            cur_buf.extend([OP['OP_SET_STR'], OP['STR_SPLASH_MSG'], 0])
            cur_buf.extend(b"This game is not suitable for children\nor those who are easily disturbed.\x00"); continue
        if l.startswith('ch2_winner = poemwinner'):
            cur_buf.extend([OP['OP_SET_STR'], OP['STR_CH2_WINNER'], 4, 1]); continue # copy capitalized poemwinner[1]
        if l.startswith('ch4_name = ch4_scene.capitalize'):
            cur_buf.extend([OP['OP_SET_STR'], OP['STR_CH4_NAME'], 5, 0]); continue
        if l.startswith('nextscene = '):
            m_pw = re.search(r'poemwinner\[(\d+)\]', l)
            pw_idx = int(m_pw.group(1)) if m_pw else 0
            # Match specific targets BEFORE general substrings ('_s_end' before '_s_', '_ch22' before '_exclusive2_', etc.)
            if 'yuri_exclusive2_' in l and '_ch22' in l:
                cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 8, 0])
            elif '_exclusive2_' in l:
                cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 7, pw_idx])
            elif '_exclusive_' in l:
                cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 6, pw_idx])
            elif '_m_start' in l: cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 12, 0])
            elif '_s_end' in l: cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 13, 0])
            elif '_n_end' in l: cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 14, 0])
            elif '_y_end' in l: cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 15, 0])
            elif '_m_end' in l: cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 16, 0])
            elif '_s_' in l: cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 9, 0])
            elif '_n_' in l: cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 10, 0])
            elif '_y_' in l: cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 11, 0])
            elif 'm2_yuri_' in l: cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 18, 0])
            elif 'm2_' in l: cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 19, pw_idx])
            elif 'm_' in l and 'm2_' not in l: cur_buf.extend([OP['OP_SET_STR'], OP['STR_NEXTSCENE'], 17, pw_idx])
            continue
        if l.startswith('if all('):
            cur_buf.extend([OP['OP_SET_VAR'], OP['V_CLEARALL'], OP['EX_ALL_CLEAR'], OP['EX_END']]); continue
        # Assignment / Augmented Assignment
        if '+=' in l:
            lhs, rhs = [x.strip() for x in l.split('+=', 1)]
            vid = INT_VARS[lhs]
            if lhs == 'ac':
                # Stored as x2!
                val = int(round(float(rhs) * 2))
                cur_buf.extend([OP['OP_ADD_VAR'], vid, OP['EX_CONST_I16'], val & 0xFF, (val >> 8) & 0xFF, OP['EX_END']])
            else:
                cur_buf.extend([OP['OP_ADD_VAR'], vid])
                cur_buf.extend(compile_expr_node(ast.parse(rhs, mode='eval').body))
            continue
        if '=' in l and not any(op in l for op in ('==', '!=', '<=', '>=')):
            lhs, rhs = [x.strip() for x in l.split('=', 1)]
            if lhs.startswith('persistent.yuri_kill') and rhs.isdigit():
                iv = int(rhs)
                cur_buf.extend([OP['OP_SET_VAR'], OP['V_YURI_KILL'], OP['EX_CONST_I16'], iv & 0xFF, (iv >> 8) & 0xFF, OP['EX_END']])
                continue
            if lhs in STR_VARS:
                sid = STR_VARS[lhs]
                if rhs in STR_VARS:
                    cur_buf.extend([OP['OP_SET_STR'], sid, 1, STR_VARS[rhs]])
                else:
                    val = ast.literal_eval(rhs) if rhs not in ('None',) else ''
                    cur_buf.extend([OP['OP_SET_STR'], sid, 0])
                    cur_buf.extend(str(val).encode('ascii') + b'\x00')
                continue
            if lhs in INT_VARS:
                vid = INT_VARS[lhs]
                if lhs == 'ac':
                    iv = int(round(float(rhs) * 2))
                    cur_buf.extend([OP['OP_SET_VAR'], vid, OP['EX_CONST_I16'], iv & 0xFF, (iv >> 8) & 0xFF, OP['EX_END']])
                elif lhs == 'persistent.anticheat':
                    cur_buf.extend([OP['OP_SET_VAR'], vid, OP['EX_RAND_INT'], 100, 0, 232, 3, OP['EX_END']]) # 100..1000
                elif rhs == 'persistent.anticheat':
                    cur_buf.extend([OP['OP_SET_VAR'], vid, OP['EX_VAR'], OP['V_P_ANTICHEAT'], OP['EX_END']])
                else:
                    cur_buf.extend([OP['OP_SET_VAR'], vid])
                    cur_buf.extend(compile_expr_node(ast.parse(rhs, mode='eval').body))
                continue
            if '[' in lhs:
                arr_n, idx_s = lhs.split('[', 1)
                idx_s = idx_s.rstrip(']')
                aid = ARR_VARS[arr_n.strip()]
                if arr_n.strip() == 'poemwinner':
                    val = ast.literal_eval(rhs)
                    wid = {'sayori': 0, 'natsuki': 1, 'yuri': 2}[val]
                    cur_buf.extend([OP['OP_SET_ARR'], aid])
                    cur_buf.extend(compile_expr_node(ast.parse(idx_s, mode='eval').body))
                    cur_buf.extend([OP['EX_CONST_I16'], wid, 0, OP['EX_END']])
                else:
                    cur_buf.extend([OP['OP_SET_ARR'], aid])
                    cur_buf.extend(compile_expr_node(ast.parse(idx_s, mode='eval').body))
                    cur_buf.extend(compile_expr_node(ast.parse(rhs, mode='eval').body))
                continue
        raise ValueError(f"Unhandled Python line: {l!r} in {src!r}")

print("Compiling all script ASTs...", flush=True)
for fn, stmts in all_asts:
    compile_stmt_list(stmts, False, allow_split=True)
flush_block()

# Compress script blocks with ZX7
CACHE_DIR = os.path.join(out_dir, 'zx_cache')
os.makedirs(CACHE_DIR, exist_ok=True)
def zx7_comp(raw):
    with tempfile.NamedTemporaryFile(delete=False, suffix='.bin') as f:
        f.write(raw); p = f.name
    out = p + '.zx7'
    subprocess.run([convbin, '-j', 'bin', '-k', 'bin', '-c', 'zx7', '-l', '0', '-i', p, '-o', out], check=True)
    d = open(out, 'rb').read()
    os.remove(p); os.remove(out)
    return d

scr_dir = os.path.join(out_dir, 'script_blocks')
os.makedirs(scr_dir, exist_ok=True)
for f in os.listdir(scr_dir): os.remove(os.path.join(scr_dir, f))

print(f"Generated {len(blocks)} script blocks (raw={sum(len(b) for b in blocks)} bytes), compressing...", flush=True)
with concurrent.futures.ThreadPoolExecutor(max_workers=12) as ex:
    comp_blocks = list(ex.map(zx7_comp, blocks))

for i, cb in enumerate(comp_blocks):
    with open(os.path.join(scr_dir, f'{i:04d}.bin'), 'wb') as f:
        f.write(cb)

total_scr = sum(len(b) for b in comp_blocks)
print(f"TOTAL COMPRESSED SCRIPTS: {total_scr} bytes ({total_scr/1024:.1f} KB) across {len(blocks)} blocks")

# Save script metadata JSON for final AppVar packing
scr_meta = {
    'label_names': LABEL_NAMES,
    'label_locs': {k: label_locs[k] for k in LABEL_NAMES},
    'bg_list': BG_LIST,
    'ovl_list': OVL_LIST,
    'pose_names': POSE_NAMES,
    'all_poses': ALL_POSES,
    'poems': POEMS,
    'poemwords': poemwords,
    'block_sizes': [(len(comp_blocks[i]), len(blocks[i])) for i in range(len(blocks))],
}
with open(os.path.join(out_dir, 'scripts_meta.json'), 'w') as f:
    json.dump(scr_meta, f)

# Generate src/script_ids.h
with open(os.path.join(src_dir, 'script_ids.h'), 'w') as f:
    f.write('#ifndef SCRIPT_IDS_H\n#define SCRIPT_IDS_H\n\n')
    for i, ln in enumerate(LABEL_NAMES):
        if not ln.startswith('__'):
            f.write(f'#define LBL_{ln} {i}\n')
    f.write('\n')
    for i, bn in enumerate(BG_LIST):
        f.write(f'#define BG_{bn.upper()} {i}\n')
    f.write('\n')
    for i, on in enumerate(OVL_LIST):
        safe = re.sub(r'[^A-Za-z0-9_]', '_', on).upper()
        f.write(f'#define OVL_{safe} {i}\n')
    f.write('\n#endif\n')
print("Generated src/script_ids.h cleanly!")
