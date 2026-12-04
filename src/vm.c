#include "vm.h"
#include "minigames.h"
#include "script_ids.h"

#include <graphx.h>
#include <compression.h>
#include <fileioc.h>
#include <keypadc.h>
#include <sys/timers.h>
#include <sys/util.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

DdlcSaveFile g_save;
VmState g_vm;
HistEntry g_hist[HIST_CAP];
uint8_t g_hist_head = 0;
uint8_t g_hist_count = 0;
uint8_t script_buf[16384];

/* Random Act 2 Splash Messages */
static const char *const ACT2_SPLASHES[12] = {
    "You are my sunshine,\nMy only sunshine",
    "I missed you.",
    "Play with me",
    "It's just a game, mostly.",
    "This game is not suitable for children\nor those who are easily disturbed?",
    "sdfasdklfgsdfgsgohdp",
    "null",
    "I have granted kids to hell",
    "PM died for this.",
    "It was only partially your fault.",
    "This game is not suitable for children\nor those who are easily disturbed.",
    "Don't forget to backup Monika's character file."
};

/* -------------------------------------------------------------------------
 * Persistent / Save / Virtual File Management
 * ------------------------------------------------------------------------- */
void vm_init_defaults(void) {
    memset(&g_save, 0, sizeof(g_save));
    memcpy(g_save.magic, SAVE_MAGIC, 4);
    g_save.version = SAVE_VERSION;
    strcpy(g_save.playername, "Player");
    g_save.yuri_kill = 0;
    vm_restore_all_characters();
}

void vm_load_persistent(void) {
    uint8_t h = ti_Open(SAVE_APPVAR_NAME, "r");
    if (!h) {
        vm_init_defaults();
        return;
    }
    if (ti_Read(&g_save, sizeof(g_save), 1, h) != 1 ||
        memcmp(g_save.magic, SAVE_MAGIC, 4) != 0 ||
        g_save.version != SAVE_VERSION) {
        ti_Close(h);
        vm_init_defaults();
        return;
    }
    ti_Close(h);
}

void vm_save_persistent(void) {
    uint8_t h = ti_Open(SAVE_APPVAR_NAME, "w");
    if (!h) return;
    ti_Write(&g_save, sizeof(g_save), 1, h);
    ti_SetArchiveStatus(1, h);
    ti_Close(h);
    gfx_refresh_appvar_ptrs();
}

void vm_reset_all_data(void) {
    ti_Delete(SAVE_APPVAR_NAME);
    vm_init_defaults();
    vm_save_persistent();
    gfx_refresh_appvar_ptrs();
}

void vm_delete_all_saves(void) {
    uint8_t i;
    for (i = 0; i < 3; i++) {
        memset(&g_save.slots[i], 0, sizeof(SaveSlot));
    }
    vm_save_persistent();
}

void vm_restore_all_characters(void) {
    g_save.vfiles_present[VFILE_MONIKA_CHR] = 1;
    g_save.vfiles_present[VFILE_SAYORI_CHR] = 1;
    g_save.vfiles_present[VFILE_NATSUKI_CHR] = 1;
    g_save.vfiles_present[VFILE_YURI_CHR] = 1;
}

void vm_restore_relevant_characters(void) {
    g_save.vfiles_present[VFILE_MONIKA_CHR] = (g_save.playthrough <= 2) ? 1 : 0;
    g_save.vfiles_present[VFILE_SAYORI_CHR] = (g_save.playthrough == 0 || g_save.playthrough == 4) ? 1 : 0;
    g_save.vfiles_present[VFILE_NATSUKI_CHR] = (g_save.playthrough <= 2 || g_save.playthrough == 4) ? 1 : 0;
    g_save.vfiles_present[VFILE_YURI_CHR] = (g_save.playthrough <= 2 || g_save.playthrough == 4) ? 1 : 0;
}

void vm_file_op(uint8_t op, uint8_t arg) {
    switch (op) {
        case 0: /* del_chr */
            if (arg < VFILE_COUNT) g_save.vfiles_present[arg] = 0;
            break;
        case 1: /* rest_chr */
            if (arg < VFILE_COUNT) g_save.vfiles_present[arg] = 1;
            break;
        case 2: /* rest_all */
            vm_restore_all_characters();
            break;
        case 3: /* rest_rel + early sayori check */
            vm_restore_relevant_characters();
            g_vm.vars[V_S_KILL_EARLY] = 0;
            if (g_save.playthrough == 0 && !g_save.vfiles_present[VFILE_SAYORI_CHR]) {
                g_vm.vars[V_S_KILL_EARLY] = 1;
            }
            break;
        case 4: /* write_file */
            if (arg < VFILE_COUNT) g_save.vfiles_present[arg] = 1;
            break;
        case 5: /* del_file */
            if (arg < VFILE_COUNT) g_save.vfiles_present[arg] = 0;
            break;
        case 6: /* del_saves */
            vm_delete_all_saves();
            break;
        default:
            break;
    }
    vm_save_persistent();
}

void vm_sync_from_persistent(void) {
    uint8_t i;
    g_vm.vars[V_PLAYTHROUGH]      = g_save.playthrough;
    g_vm.vars[V_FIRST_RUN]        = g_save.first_run;
    g_vm.vars[V_P_ANTICHEAT]      = g_save.anticheat;
    g_vm.vars[V_YURI_KILL]        = g_save.yuri_kill;
    g_vm.vars[V_SEEN_EYES]        = g_save.seen_eyes;
    g_vm.vars[V_SEEN_STICKER]     = g_save.seen_sticker;
    g_vm.vars[V_GHOST_MENU]       = g_save.ghost_menu;
    g_vm.vars[V_SEEN_GHOST_MENU]  = g_save.seen_ghost_menu;
    g_vm.vars[V_CLEARALL]         = g_save.clearall;
    g_vm.vars[V_FIRST_LOAD]       = g_save.first_load;
    g_vm.vars[V_FIRST_POEM]       = g_save.first_poem;
    g_vm.vars[V_SEEN_COLORS_POEM] = g_save.seen_colors_poem;
    g_vm.vars[V_MONIKA_BACK]      = g_save.monika_back;
    g_vm.vars[V_MONIKA_RELOAD]    = g_save.monika_reload;
    g_vm.vars[V_MONIKA_KILL]      = g_save.monika_kill;
    g_vm.vars[V_CURRENT_TOPIC]    = g_save.current_topic;
    g_vm.vars[V_TRIED_SKIP]       = g_save.tried_skip;
    g_vm.vars[V_DELETED_SAVES]    = g_save.deleted_saves;

    strcpy(g_vm.str_vars[STR_PLAYER], g_save.playername);
    strcpy(g_vm.str_vars[STR_AUTOLOAD], g_save.autoload);
    for (i = 0; i < 3; i++) {
        /* ARR_SPECIAL_POEMS accessed directly from g_save when needed */
    }
}

void vm_sync_to_persistent(void) {
    g_save.playthrough      = (uint8_t)g_vm.vars[V_PLAYTHROUGH];
    g_save.first_run        = (uint8_t)g_vm.vars[V_FIRST_RUN];
    g_save.anticheat        = g_vm.vars[V_P_ANTICHEAT];
    g_save.yuri_kill        = g_vm.vars[V_YURI_KILL];
    g_save.seen_eyes        = (uint8_t)g_vm.vars[V_SEEN_EYES];
    g_save.seen_sticker     = (uint8_t)g_vm.vars[V_SEEN_STICKER];
    g_save.ghost_menu       = (uint8_t)g_vm.vars[V_GHOST_MENU];
    g_save.seen_ghost_menu  = (uint8_t)g_vm.vars[V_SEEN_GHOST_MENU];
    g_save.clearall         = (uint8_t)g_vm.vars[V_CLEARALL];
    g_save.first_load       = (uint8_t)g_vm.vars[V_FIRST_LOAD];
    g_save.first_poem       = (uint8_t)g_vm.vars[V_FIRST_POEM];
    g_save.seen_colors_poem = (uint8_t)g_vm.vars[V_SEEN_COLORS_POEM];
    g_save.monika_back      = (uint8_t)g_vm.vars[V_MONIKA_BACK];
    g_save.monika_reload    = (uint8_t)g_vm.vars[V_MONIKA_RELOAD];
    g_save.monika_kill      = (uint8_t)g_vm.vars[V_MONIKA_KILL];
    g_save.current_topic    = (uint8_t)g_vm.vars[V_CURRENT_TOPIC];
    g_save.tried_skip       = (uint8_t)g_vm.vars[V_TRIED_SKIP];
    g_save.deleted_saves    = (uint8_t)g_vm.vars[V_DELETED_SAVES];
    strncpy(g_save.autoload, g_vm.str_vars[STR_AUTOLOAD], 23);
    g_save.autoload[23] = 0;
}

static void vm_switch_block(uint8_t blk) {
    uint16_t sz;
    const uint8_t *src = gfx_get_script_block_ptr(blk, &sz);
    (void)sz;
    zx7_Decompress(script_buf, src);
    g_vm.block_id = blk;
}

int vm_save_slot(uint8_t slot) {
    SaveSlot *sl;
    uint8_t i;
    if (slot >= 3) return -1;
    vm_sync_to_persistent();
    sl = &g_save.slots[slot];
    sl->used = 1;
    sl->anticheat = g_vm.vars[V_ANTICHEAT];
    sl->playthrough = g_save.playthrough;
    sl->chapter = (uint8_t)g_vm.vars[V_CHAPTER];
    sl->block_id = g_vm.block_id;
    sl->pc_offset = g_vm.pc;
    sl->sp = g_vm.sp;
    memcpy(sl->call_stack, g_vm.call_stack, sizeof(g_vm.call_stack));
    memcpy(sl->vars, g_vm.vars, sizeof(g_vm.vars));
    memcpy(sl->arrays, g_vm.arrays, sizeof(g_vm.arrays));
    for (i = 0; i < 8; i++) {
        static const uint8_t str_map[8] = {
            STR_CH1_CHOICE, STR_CH2_WINNER, STR_CH4_SCENE, STR_CH4_NAME,
            STR_NEXTSCENE, STR_POEMOPINION, STR_PT, STR_UNFAIRTO
        };
        strncpy(sl->str_vars[i], g_vm.str_vars[str_map[i]], 19);
        sl->str_vars[i][19] = 0;
    }
    sl->bg_id = g_scene.bg_id;
    sl->bg_solid_col = g_scene.bg_solid_col;
    sl->layer_fx = g_scene.layer_fx;
    sl->style_edited = g_scene.style_edited;
    sl->style_monika = g_scene.style_monika;
    sl->style_win_monika = g_scene.style_win_monika;
    sl->bgm_track = g_vm.bgm_track;
    for (i = 0; i < 4; i++) {
        sl->chars[i].active = g_scene.chars[i].active;
        sl->chars[i].pose_id = g_scene.chars[i].pose_id;
        sl->chars[i].transform_id = g_scene.chars[i].transform_id;
        sl->chars[i].zorder = g_scene.chars[i].zorder;
    }
    for (i = 0; i < MAX_ACTIVE_OVLS; i++) {
        sl->ovls[i].active = g_scene.ovls[i].active;
        sl->ovls[i].ovl_id = g_scene.ovls[i].ovl_id;
        sl->ovls[i].transform_id = g_scene.ovls[i].transform_id;
        sl->ovls[i].zorder = g_scene.ovls[i].zorder;
    }
    vm_save_persistent();
    return 0;
}

int vm_load_slot(uint8_t slot) {
    const SaveSlot *sl;
    uint8_t i;
    if (slot >= 3 || !g_save.slots[slot].used) return -1;
    sl = &g_save.slots[slot];

    /* Anticheat tamper check matching Ren'Py after_load */
    if (g_save.playthrough == 2 && sl->anticheat != g_save.anticheat) {
        vm_start_at_label(LBL_after_load);
        return 0;
    }

    memset(&g_vm, 0, sizeof(g_vm));
    g_vm.running = 1;
    g_vm.sp = sl->sp;
    memcpy(g_vm.call_stack, sl->call_stack, sizeof(g_vm.call_stack));
    memcpy(g_vm.vars, sl->vars, sizeof(g_vm.vars));
    memcpy(g_vm.arrays, sl->arrays, sizeof(g_vm.arrays));
    vm_sync_from_persistent();

    strcpy(g_vm.str_vars[STR_S_NAME], "Sayori");
    strcpy(g_vm.str_vars[STR_M_NAME], "Monika");
    strcpy(g_vm.str_vars[STR_N_NAME], "Natsuki");
    strcpy(g_vm.str_vars[STR_Y_NAME], "Yuri");
    for (i = 0; i < 8; i++) {
        static const uint8_t str_map[8] = {
            STR_CH1_CHOICE, STR_CH2_WINNER, STR_CH4_SCENE, STR_CH4_NAME,
            STR_NEXTSCENE, STR_POEMOPINION, STR_PT, STR_UNFAIRTO
        };
        strcpy(g_vm.str_vars[str_map[i]], sl->str_vars[i]);
    }

    gfx_scene_reset();
    g_scene.bg_id = sl->bg_id;
    g_scene.bg_solid_col = sl->bg_solid_col;
    g_scene.layer_fx = sl->layer_fx;
    g_scene.style_edited = sl->style_edited;
    g_scene.style_monika = sl->style_monika;
    g_scene.style_win_monika = sl->style_win_monika;
    g_vm.bgm_track = sl->bgm_track;
    for (i = 0; i < 4; i++) {
        g_scene.chars[i].active = sl->chars[i].active;
        g_scene.chars[i].pose_id = sl->chars[i].pose_id;
        g_scene.chars[i].transform_id = sl->chars[i].transform_id;
        g_scene.chars[i].zorder = sl->chars[i].zorder;
    }
    for (i = 0; i < MAX_ACTIVE_OVLS; i++) {
        g_scene.ovls[i].active = sl->ovls[i].active;
        g_scene.ovls[i].ovl_id = sl->ovls[i].ovl_id;
        g_scene.ovls[i].transform_id = sl->ovls[i].transform_id;
        g_scene.ovls[i].zorder = sl->ovls[i].zorder;
    }

    g_last_fade_black = 0;
    vm_switch_block(sl->block_id);
    g_vm.pc = sl->pc_offset;
    gfx_present_scene(TR_DISSOLVE_SCENE_HALF);
    return 0;
}

/* -------------------------------------------------------------------------
 * Helpers: Jumps, Expressions, String Substitution, History
 * ------------------------------------------------------------------------- */
static uint16_t read_u16(uint16_t *p) {
    uint16_t v = (uint16_t)script_buf[*p] | ((uint16_t)script_buf[*p + 1] << 8);
    *p += 2;
    return v;
}

static const char *read_cstr(uint16_t *p) {
    const char *s = (const char *)&script_buf[*p];
    *p += (uint16_t)(strlen(s) + 1);
    return s;
}

static uint8_t ch30_all_topics_seen(void) {
    uint8_t t;
    for (t = 1; t <= 56; t++) {
        if (t == 26) continue;
        if (!(g_save.monika_topics_seen[t >> 3] & (1 << (t & 7)))) return 0;
    }
    return 1;
}

static void vm_pick_ch30_topic(void) {
    uint8_t avail[56], cnt = 0, t;
    for (t = 1; t <= 56; t++) {
        if (t == 26) continue;
        if (!(g_save.monika_topics_seen[t >> 3] & (1 << (t & 7)))) {
            avail[cnt++] = t;
        }
    }
    if (cnt == 0) {
        memset(g_save.monika_topics_seen, 0, sizeof(g_save.monika_topics_seen));
        for (t = 1; t <= 56; t++) {
            if (t != 26) avail[cnt++] = t;
        }
    }
    t = avail[rand() % cnt];
    g_save.monika_topics_seen[t >> 3] |= (1 << (t & 7));
    g_vm.vars[V_CURRENT_TOPIC] = t;
    g_save.current_topic = t;
    vm_save_persistent();
}

static int16_t eval_expr(uint16_t *p) {
    int16_t st[24];
    uint8_t sp = 0;

    while (1) {
        uint8_t op = script_buf[(*p)++];
        switch (op) {
            case EX_END:
                return sp ? st[0] : 0;
            case EX_CONST_I16: {
                int16_t v = (int16_t)read_u16(p);
                st[sp++] = v;
                break;
            }
            case EX_VAR: {
                uint8_t vid = script_buf[(*p)++];
                st[sp++] = (vid < V_COUNT) ? g_vm.vars[vid] : 0;
                break;
            }
            case EX_ARR: {
                uint8_t aid = script_buf[(*p)++];
                int16_t idx = eval_expr(p);
                int16_t val = 0;
                if (aid <= ARR_POEMWINNER && idx >= 0 && idx < 3) {
                    val = g_vm.arrays[aid][idx];
                } else if (aid == ARR_SPECIAL_POEMS && idx >= 0 && idx < 3) {
                    val = g_save.special_poems[idx];
                } else if (aid == ARR_CLEAR && idx >= 0 && idx < 10) {
                    val = g_save.clear[idx];
                }
                st[sp++] = val;
                break;
            }
            case EX_STR_EQ_LIT:
            case EX_STR_NE_LIT: {
                uint8_t sid = script_buf[(*p)++];
                const char *lit = read_cstr(p);
                uint8_t eq = (sid < STR_COUNT && strcmp(g_vm.str_vars[sid], lit) == 0);
                st[sp++] = (op == EX_STR_EQ_LIT) ? eq : !eq;
                break;
            }
            case EX_STR_EMPTY: {
                uint8_t sid = script_buf[(*p)++];
                st[sp++] = (sid >= STR_COUNT || g_vm.str_vars[sid][0] == 0) ? 1 : 0;
                break;
            }
            case EX_ARR_STR_EQ:
            case EX_ARR_STR_NE: {
                uint8_t aid = script_buf[(*p)++];
                uint8_t idx = script_buf[(*p)++];
                const char *lit = read_cstr(p);
                uint8_t want = (strcmp(lit, "sayori") == 0) ? 0 :
                               (strcmp(lit, "natsuki") == 0) ? 1 :
                               (strcmp(lit, "yuri") == 0) ? 2 : 255;
                uint8_t eq = (aid == ARR_POEMWINNER && idx < 3 && g_vm.arrays[aid][idx] == want);
                st[sp++] = (op == EX_ARR_STR_EQ) ? eq : !eq;
                break;
            }
            case EX_RAND_INT: {
                int16_t lo = (int16_t)read_u16(p);
                int16_t hi = (int16_t)read_u16(p);
                if (hi <= lo) st[sp++] = lo;
                else st[sp++] = (int16_t)(lo + (rand() % (hi - lo + 1)));
                break;
            }
            case EX_HAS_FILE: {
                uint8_t fid = script_buf[(*p)++];
                st[sp++] = (fid < VFILE_COUNT) ? g_save.vfiles_present[fid] : 0;
                break;
            }
            case EX_ALL_CLEAR: {
                uint8_t i, ok = 1;
                for (i = 0; i < 10; i++) {
                    if (!g_save.clear[i]) { ok = 0; break; }
                }
                st[sp++] = ok;
                break;
            }
            case EX_NOT: st[sp - 1] = !st[sp - 1]; break;
            case EX_AND: { int16_t b = st[--sp]; st[sp - 1] = (st[sp - 1] && b) ? 1 : 0; break; }
            case EX_OR:  { int16_t b = st[--sp]; st[sp - 1] = (st[sp - 1] || b) ? 1 : 0; break; }
            case EX_EQ:  { int16_t b = st[--sp]; st[sp - 1] = (st[sp - 1] == b); break; }
            case EX_NE:  { int16_t b = st[--sp]; st[sp - 1] = (st[sp - 1] != b); break; }
            case EX_LT:  { int16_t b = st[--sp]; st[sp - 1] = (st[sp - 1] <  b); break; }
            case EX_LE:  { int16_t b = st[--sp]; st[sp - 1] = (st[sp - 1] <= b); break; }
            case EX_GT:  { int16_t b = st[--sp]; st[sp - 1] = (st[sp - 1] >  b); break; }
            case EX_GE:  { int16_t b = st[--sp]; st[sp - 1] = (st[sp - 1] >= b); break; }
            case EX_ADD: { int16_t b = st[--sp]; st[sp - 1] += b; break; }
            case EX_SUB: { int16_t b = st[--sp]; st[sp - 1] -= b; break; }
            case EX_IS_BGM: {
                uint8_t tid = script_buf[(*p)++];
                st[sp++] = (g_vm.bgm_track == tid);
                break;
            }
            case EX_IS_BGM_PLAYING:
                st[sp++] = (g_vm.bgm_track != 0);
                break;
            case EX_CH30_MONIKA_MISSING:
                st[sp++] = !g_save.vfiles_present[VFILE_MONIKA_CHR];
                break;
            case EX_TOPICS_EMPTY:
                st[sp++] = ch30_all_topics_seen();
                break;
            case EX_ALWAYS_FALSE:
                st[sp++] = 0;
                break;
            case EX_ALWAYS_TRUE:
                st[sp++] = 1;
                break;
            default:
                st[sp++] = 0;
                break;
        }
    }
}

static void generate_glitch_text(char *dst, uint8_t len) {
    uint8_t i;
    if (len > 80) len = 80;
    for (i = 0; i < len; i++) {
        dst[i] = (char)(128 + (rand() % 64));
    }
    dst[len] = 0;
}

static void compute_nextscene_str(uint8_t mode, uint8_t arg) {
    static const char *const wnames[3] = { "sayori", "natsuki", "yuri" };
    char *out = g_vm.str_vars[STR_NEXTSCENE];
    const char *pt = g_vm.str_vars[STR_PT];
    int16_t ch = g_vm.vars[V_CHAPTER];
    const char *op = g_vm.str_vars[STR_POEMOPINION];
    uint8_t w = (arg < 3) ? (uint8_t)g_vm.arrays[ARR_POEMWINNER][arg] : 0;
    int16_t app = 1;

    if (w > 2) w = 0;
    app = g_vm.vars[w == 0 ? V_S_APPEAL : (w == 1 ? V_N_APPEAL : V_Y_APPEAL)];
    if (app < 1) app = 1;
    if (app > 3) app = 3;

    switch (mode) {
        case 6:  sprintf(out, "%s_exclusive_%d", wnames[w], app); break;
        case 7:  sprintf(out, "%s_exclusive2_%d", wnames[w], app); break;
        case 8:  sprintf(out, "yuri_exclusive2_%d_ch22", g_vm.vars[V_Y_APPEAL] < 1 ? 1 : g_vm.vars[V_Y_APPEAL]); break;
        case 9:  sprintf(out, "ch%s%d_s_%s", pt, ch, op[0] ? op : "good"); break;
        case 10: sprintf(out, "ch%s%d_n_%s", pt, ch, op[0] ? op : "good"); break;
        case 11: sprintf(out, "ch%s%d_y_%s", pt, ch, op[0] ? op : "good"); break;
        case 12: sprintf(out, "ch%s%d_m_start", pt, ch); break;
        case 13: sprintf(out, "ch%s%d_s_end", pt, ch); break;
        case 14: sprintf(out, "ch%s%d_n_end", pt, ch); break;
        case 15: sprintf(out, "ch%s%d_y_end", pt, ch); break;
        case 16: sprintf(out, "ch%s%d_m_end", pt, ch); break;
        case 17: sprintf(out, "m_%s_%d", wnames[w], app); break;
        case 18: sprintf(out, "m2_yuri_%d", g_vm.vars[V_Y_APPEAL] < 1 ? 1 : (g_vm.vars[V_Y_APPEAL] > 3 ? 3 : g_vm.vars[V_Y_APPEAL])); break;
        case 19: sprintf(out, "m2_%s_%d", wnames[w], app); break;
        default: out[0] = 0; break;
    }
}

static uint16_t resolve_nextscene_label(const char *s) {
    typedef struct { const char *name; uint16_t id; } LblMap;
    static const LblMap tbl[] = {
        {"sayori_exclusive_1", LBL_sayori_exclusive_1},
        {"sayori_exclusive_2", LBL_sayori_exclusive_2},
        {"natsuki_exclusive_1", LBL_natsuki_exclusive_1},
        {"natsuki_exclusive_2", LBL_natsuki_exclusive_2},
        {"natsuki_exclusive2_1", LBL_natsuki_exclusive2_1},
        {"yuri_exclusive_1", LBL_yuri_exclusive_1},
        {"yuri_exclusive_2", LBL_yuri_exclusive_2},
        {"yuri_exclusive2_1", LBL_yuri_exclusive2_1},
        {"yuri_exclusive2_2", LBL_yuri_exclusive2_2},
        {"yuri_exclusive2_1_ch22", LBL_yuri_exclusive2_1_ch22},
        {"yuri_exclusive2_2_ch22", LBL_yuri_exclusive2_2_ch22},
        {"ch1_s_good", LBL_ch1_s_good}, {"ch1_s_med", LBL_ch1_s_med}, {"ch1_s_bad", LBL_ch1_s_bad}, {"ch1_s_end", LBL_ch1_s_end},
        {"ch1_n_good", LBL_ch1_n_good}, {"ch1_n_med", LBL_ch1_n_med}, {"ch1_n_bad", LBL_ch1_n_bad}, {"ch1_n_end", LBL_ch1_n_end},
        {"ch1_y_good", LBL_ch1_y_good}, {"ch1_y_med", LBL_ch1_y_med}, {"ch1_y_bad", LBL_ch1_y_bad}, {"ch1_y_end", LBL_ch1_y_end},
        {"ch1_m_start", LBL_ch1_m_start}, {"ch1_m_end", LBL_ch1_m_end},
        {"ch2_s_good", LBL_ch2_s_good}, {"ch2_s_med", LBL_ch2_s_med}, {"ch2_s_bad", LBL_ch2_s_bad}, {"ch2_s_end", LBL_ch2_s_end},
        {"ch2_n_good", LBL_ch2_n_good}, {"ch2_n_med", LBL_ch2_n_med}, {"ch2_n_bad", LBL_ch2_n_bad}, {"ch2_n_end", LBL_ch2_n_end},
        {"ch2_y_good", LBL_ch2_y_good}, {"ch2_y_med", LBL_ch2_y_med}, {"ch2_y_bad", LBL_ch2_y_bad}, {"ch2_y_end", LBL_ch2_y_end},
        {"ch2_m_start", LBL_ch2_m_start}, {"ch2_m_end", LBL_ch2_m_end},
        {"ch3_s_good", LBL_ch3_s_good}, {"ch3_s_med", LBL_ch3_s_med}, {"ch3_s_bad", LBL_ch3_s_bad}, {"ch3_s_end", LBL_ch3_s_end},
        {"ch3_n_good", LBL_ch3_n_good}, {"ch3_n_med", LBL_ch3_n_med}, {"ch3_n_bad", LBL_ch3_n_bad}, {"ch3_n_end", LBL_ch3_n_end},
        {"ch3_y_good", LBL_ch3_y_good}, {"ch3_y_med", LBL_ch3_y_med}, {"ch3_y_bad", LBL_ch3_y_bad}, {"ch3_y_end", LBL_ch3_y_end},
        {"ch3_m_start", LBL_ch3_m_start}, {"ch3_m_end", LBL_ch3_m_end},
        {"ch21_n_good", LBL_ch21_n_good}, {"ch21_n_med", LBL_ch21_n_med}, {"ch21_n_bad", LBL_ch21_n_bad}, {"ch21_n_end", LBL_ch21_n_end},
        {"ch21_y_good", LBL_ch21_y_good}, {"ch21_y_med", LBL_ch21_y_med}, {"ch21_y_bad", LBL_ch21_y_bad}, {"ch21_y_end", LBL_ch21_y_end},
        {"ch21_m_start", LBL_ch21_m_start}, {"ch21_m_end", LBL_ch21_m_end},
        {"ch22_n_good", LBL_ch22_n_med}, {"ch22_n_med", LBL_ch22_n_med}, {"ch22_n_bad", LBL_ch22_n_bad}, {"ch22_n_end", LBL_ch22_n_end},
        {"ch22_y_good", LBL_ch22_y_good}, {"ch22_y_med", LBL_ch22_y_med}, {"ch22_y_bad", LBL_ch22_y_bad}, {"ch22_y_end", LBL_ch22_y_end},
        {"ch22_m_start", LBL_ch22_m_start}, {"ch22_m_end", LBL_ch22_m_end},
        {"ch23_n_good", LBL_ch23_n_good}, {"ch23_n_med", LBL_ch23_n_med}, {"ch23_n_bad", LBL_ch23_n_bad}, {"ch23_n_end", LBL_ch23_n_end},
        {"ch23_y_good", LBL_ch23_y_good}, {"ch23_y_med", LBL_ch23_y_med}, {"ch23_y_bad", LBL_ch23_y_bad}, {"ch23_y_end", LBL_ch23_y_end},
        {"ch23_m_start", LBL_ch23_m_start}, {"ch23_m_end", LBL_ch23_m_end},
        {"m_sayori_1", LBL_m_sayori_1}, {"m_sayori_2", LBL_m_sayori_2}, {"m_sayori_3", LBL_m_sayori_3},
        {"m_natsuki_1", LBL_m_natsuki_1}, {"m_natsuki_2", LBL_m_natsuki_2}, {"m_natsuki_3", LBL_m_natsuki_3},
        {"m_yuri_1", LBL_m_yuri_1}, {"m_yuri_2", LBL_m_yuri_2}, {"m_yuri_3", LBL_m_yuri_3},
        {"m2_natsuki_1", LBL_m2_natsuki_1}, {"m2_yuri_1", LBL_m2_yuri_1}, {"m2_yuri_2", LBL_m2_yuri_2}, {"m2_yuri_3", LBL_m2_yuri_3},
        {"ch30_main", LBL_ch30_main}, {"ch30_main2", LBL_ch30_main2},
        {"ch30_postpoem", LBL_ch30_postpoem}, {"ch30_autoload", LBL_ch30_autoload},
        {"ch30_end", LBL_ch30_end}, {"ch30_end_2", LBL_ch30_end_2},
        {"yuri_kill_1", LBL_yuri_kill_1}, {"yuri_kill_2", LBL_yuri_kill_2}, {"yuri_kill_3", LBL_yuri_kill_3},
        {"after_load", LBL_after_load}, {"start", LBL_start},
        {NULL, 0}
    };
    uint16_t i;
    for (i = 0; tbl[i].name; i++) {
        if (strcmp(s, tbl[i].name) == 0) return tbl[i].id;
    }
    return LBL_start;
}

static uint16_t resolve_ch30_topic_label(int16_t topic) {
    static const uint16_t ch30_tbl[57] = {
        LBL_ch30_1,  LBL_ch30_1,  LBL_ch30_2,  LBL_ch30_3,  LBL_ch30_4,  LBL_ch30_5,  LBL_ch30_6,  LBL_ch30_7,  LBL_ch30_8,
        LBL_ch30_9,  LBL_ch30_10, LBL_ch30_11, LBL_ch30_12, LBL_ch30_13, LBL_ch30_14, LBL_ch30_15, LBL_ch30_16, LBL_ch30_17,
        LBL_ch30_18, LBL_ch30_19, LBL_ch30_20, LBL_ch30_21, LBL_ch30_22, LBL_ch30_23, LBL_ch30_24, LBL_ch30_25, LBL_ch30_27,
        LBL_ch30_27, LBL_ch30_28, LBL_ch30_29, LBL_ch30_30, LBL_ch30_31, LBL_ch30_32, LBL_ch30_33, LBL_ch30_34, LBL_ch30_35,
        LBL_ch30_36, LBL_ch30_37, LBL_ch30_38, LBL_ch30_39, LBL_ch30_40, LBL_ch30_41, LBL_ch30_42, LBL_ch30_43, LBL_ch30_44,
        LBL_ch30_45, LBL_ch30_46, LBL_ch30_47, LBL_ch30_48, LBL_ch30_49, LBL_ch30_50, LBL_ch30_51, LBL_ch30_52, LBL_ch30_53,
        LBL_ch30_54, LBL_ch30_55, LBL_ch30_56
    };
    if (topic < 1 || topic > 56) return LBL_ch30_1;
    return ch30_tbl[topic];
}

static uint16_t resolve_dyn_label(uint8_t dyn_id) {
    switch (dyn_id) {
        case DYN_NEXTSCENE:
            return resolve_nextscene_label(g_vm.str_vars[STR_NEXTSCENE]);
        case DYN_CH30_TOPIC:
            return resolve_ch30_topic_label(g_vm.vars[V_CURRENT_TOPIC]);
        case DYN_CH30_RELOAD: {
            static const uint16_t rel[5] = {
                LBL_ch30_reload_0, LBL_ch30_reload_1, LBL_ch30_reload_2, LBL_ch30_reload_3, LBL_ch30_reload_4
            };
            int16_t r = g_vm.vars[V_MONIKA_RELOAD];
            if (r < 0) r = 0;
            if (r > 4) r = 4;
            return rel[r];
        }
        case DYN_CH4_EXCLUSIVE:
            return (strcmp(g_vm.str_vars[STR_CH4_SCENE], "natsuki") == 0)
                   ? LBL_ch4_exclusive_natsuki : LBL_ch4_exclusive_yuri;
        case DYN_SPECIAL_POEM_0:
        case DYN_SPECIAL_POEM_1:
        case DYN_SPECIAL_POEM_2: {
            static const uint16_t sp_tbl[12] = {
                LBL_poem_special_1, LBL_poem_special_1, LBL_poem_special_2, LBL_poem_special_3,
                LBL_poem_special_4, LBL_poem_special_5, LBL_poem_special_6, LBL_poem_special_7,
                LBL_poem_special_8, LBL_poem_special_9, LBL_poem_special_10, LBL_poem_special_11
            };
            uint8_t p = g_save.special_poems[dyn_id - DYN_SPECIAL_POEM_0];
            if (p > 11) p = 1;
            return sp_tbl[p];
        }
        case DYN_AUTOLOAD:
            if (!g_save.autoload[0]) return LBL_start;
            return resolve_nextscene_label(g_save.autoload);
        default:
            return LBL_start;
    }
}

void vm_start_at_label(uint16_t lbl_id) {
    const LabelLoc *loc = gfx_get_label_loc(lbl_id);
    memset(&g_vm, 0, sizeof(g_vm));
    g_vm.running = 1;
    g_vm.vars[V_ALLOW_SKIPPING] = 1;
    g_vm.vars[V_QUICK_MENU] = 1;
    g_vm.vars[V_PAUSE_LEN] = 400;
    vm_sync_from_persistent();
    strcpy(g_vm.str_vars[STR_S_NAME], "Sayori");
    strcpy(g_vm.str_vars[STR_M_NAME], "Monika");
    strcpy(g_vm.str_vars[STR_N_NAME], "Natsuki");
    strcpy(g_vm.str_vars[STR_Y_NAME], "Yuri");
    strcpy(g_vm.str_vars[STR_CH4_SCENE], "yuri");
    strcpy(g_vm.str_vars[STR_CH4_NAME], "Yuri");
    strcpy(g_vm.str_vars[STR_SPLASH_MSG], ACT2_SPLASHES[10]);

    if (loc->block_id != g_vm.block_id || script_buf[0] == 0) {
        vm_switch_block(loc->block_id);
    }
    g_vm.pc = loc->offset;
}

static void jump_to_label(uint16_t lbl_id) {
    const LabelLoc *loc = gfx_get_label_loc(lbl_id);
    if (loc->block_id != g_vm.block_id) {
        vm_switch_block(loc->block_id);
    }
    g_vm.pc = loc->offset;
}

static void call_label(uint16_t lbl_id) {
    if (g_vm.sp < CALL_STACK_MAX) {
        g_vm.call_stack[g_vm.sp].block_id = g_vm.block_id;
        g_vm.call_stack[g_vm.sp].offset = g_vm.pc;
        g_vm.sp++;
    }
    jump_to_label(lbl_id);
}

const char *vm_get_char_name(uint8_t ch_id) {
    switch (ch_id) {
        case CH_MC:     return g_vm.str_vars[STR_PLAYER];
        case CH_SAYORI: return g_vm.str_vars[STR_S_NAME];
        case CH_MONIKA: return g_vm.str_vars[STR_M_NAME];
        case CH_NATSUKI:return g_vm.str_vars[STR_N_NAME];
        case CH_YURI:   return g_vm.str_vars[STR_Y_NAME];
        case CH_NY:     return "Natsuki & Yuri";
        default:        return "";
    }
}

void vm_expand_text(const char *raw, char *out, uint16_t out_sz) {
    uint16_t oi = 0;
    while (*raw && oi + 1 < out_sz) {
        uint8_t c = (uint8_t)*raw++;
        if (c == 1) {
            uint8_t vc = (uint8_t)*raw++;
            char num[16];
            const char *ins = "";
            if (vc > 0) vc--;
            if (vc < STR_COUNT) ins = g_vm.str_vars[vc];
            else if (vc == 20) { sprintf(num, "%d", g_save.yuri_kill); ins = num; }
            else if (vc == 21) ins = g_save.playername;
            else if (vc == 22) ins = "ti83ce:/ddlc";
            while (*ins && oi + 1 < out_sz) out[oi++] = *ins++;
        } else if (c == 2 || c == 3) {
            out[oi++] = (char)c;
        } else if (c == 4 || c == 5 || c == 6 || c == 7) {
            uint8_t arg = (uint8_t)*raw++;
            if (oi + 2 < out_sz) {
                out[oi++] = (char)c;
                out[oi++] = (char)arg;
            }
        } else {
            out[oi++] = (char)c;
        }
    }
    out[oi] = 0;
}

void vm_push_history(const char *who, const char *raw_expanded) {
    HistEntry *e = &g_hist[g_hist_head];
    uint16_t i = 0, oi = 0;
    strncpy(e->who, who ? who : "", 15);
    e->who[15] = 0;
    while (raw_expanded[i] && oi < 94) {
        uint8_t c = (uint8_t)raw_expanded[i++];
        if (c == 2 || c == 3) continue;
        if (c == 4 || c == 5 || c == 6 || c == 7) { if (raw_expanded[i]) i++; continue; }
        e->text[oi++] = (c == '\n') ? ' ' : (char)c;
    }
    e->text[oi] = 0;
    g_hist_head = (uint8_t)((g_hist_head + 1) % HIST_CAP);
    if (g_hist_count < HIST_CAP) g_hist_count++;
}

static void vm_pop_history(uint8_t cnt) {
    while (cnt-- && g_hist_count > 0) {
        g_hist_head = (uint8_t)((g_hist_head + HIST_CAP - 1) % HIST_CAP);
        g_hist_count--;
    }
}

/* -------------------------------------------------------------------------
 * Dialogue Box Renderer + Typewriter + Pagination + Hotkeys
 * ------------------------------------------------------------------------- */
static void vm_run_say(uint8_t who_id, uint8_t flags, const char *raw) {
    char expanded[448];
    const char *who_name = vm_get_char_name(who_id);
    uint8_t is_monika = (uint8_t)(g_scene.style_win_monika || g_scene.style_monika || (flags & SAY_FLAG_MONIKA));
    uint8_t is_edited = (uint8_t)(g_scene.style_edited || (flags & SAY_FLAG_EDITED));
    uint8_t qm = (uint8_t)g_vm.vars[V_QUICK_MENU];
    uint16_t pos = 0;
    uint16_t len;

    vm_expand_text(raw, expanded, sizeof(expanded));
    vm_push_history(who_name, expanded);

    g_scene.window_visible = 1;
    len = (uint16_t)strlen(expanded);

    while (pos < len || pos == 0) {
        uint16_t page_start_pos = pos;
        int16_t cx = 18, cy = 179;
        uint8_t font = is_edited ? FONT_EDITED : FONT_DLG;
        const uint8_t *pal = is_monika ? PAL4_DARK_WHITE : (is_edited ? PAL4_PAPER_EDITED : PAL4_TB_DARK);
        uint8_t cps = 35;
        uint8_t skip_typing = (flags & SAY_FLAG_FAST) || g_vm.skip_mode;
        uint8_t line_cnt = 0;
        uint8_t page_full = 0;
        uint8_t frame = 0;
        uint8_t win_hidden = 0;

redraw_loop:
        pos = page_start_pos;
        cx = 18;
        cy = 179;
        font = is_edited ? FONT_EDITED : FONT_DLG;
        pal = is_monika ? PAL4_DARK_WHITE : (is_edited ? PAL4_PAPER_EDITED : PAL4_TB_DARK);
        line_cnt = 0;
        page_full = 0;

        gfx_restore_from_buffer();
        gfx_draw_textbox(is_monika, is_edited, who_name, qm, g_vm.skip_mode, g_vm.auto_mode);

        while (expanded[pos] && !page_full) {
            uint8_t c = (uint8_t)expanded[pos];
            if (c == 2) { if (!is_edited) font = FONT_DLG_I; pos++; continue; }
            if (c == 3) { if (!is_edited) font = FONT_DLG; pos++; continue; }
            if (c == 4) { uint8_t v = (uint8_t)expanded[pos + 1]; cps = (v == 255) ? 35 : v; pos += 2; continue; }
            if (c == 5) { cx += (int16_t)((uint8_t)expanded[pos + 1]) * 4; pos += 2; continue; }
            if (c == 6) {
                uint8_t wcs = (uint8_t)expanded[pos + 1];
                pos += 2;
                if (!skip_typing && wcs) msleep(wcs * 10);
                continue;
            }
            if (c == 7) {
                uint8_t ci = (uint8_t)expanded[pos + 1];
                pal = (ci >= 2) ? (is_monika ? PAL4_DARK_RED : PAL4_PAPER_EDITED) : (is_monika ? PAL4_DARK_WHITE : PAL4_TB_DARK);
                pos += 2;
                continue;
            }
            if (c == '\n') {
                pos++;
                cx = 18;
                cy += 13;
                line_cnt++;
                if (line_cnt >= 3) { page_full = 1; break; }
                continue;
            }

            /* Word-wrap lookahead at word starts */
            if (c != ' ') {
                uint16_t ww = 0, ti = pos;
                while (expanded[ti] && (uint8_t)expanded[ti] > 32) {
                    ww += font_char_width(font, (uint8_t)expanded[ti]);
                    ti++;
                }
                if (cx > 18 && cx + (int16_t)ww > 300) {
                    cx = 18;
                    cy += 13;
                    line_cnt++;
                    if (line_cnt >= 3) { page_full = 1; break; }
                }
            }

            /* Skip leading spaces after wrap */
            if (cx == 18 && c == ' ') { pos++; continue; }

            font_draw_char(font, c, cx, cy + (is_edited && c >= 128 ? (rand() % 3) - 1 : 0), pal);
            cx += font_char_width(font, c);
            pos++;

            if (!skip_typing) {
                input_poll();
                if (input_any_confirm()) {
                    skip_typing = 1;
                } else {
                    msleep(cps >= 60 ? 6 : (cps <= 15 ? 36 : 16));
                }
            }
        }

        if (len == 0) pos = 1;

        /* Prompt indicator when page finishes */
        if (!(flags & SAY_FLAG_NW) || page_full) {
            if (!g_vm.skip_mode) {
                font_draw_str(FONT_SMALL, page_full ? "v" : ">", 296, 211, is_monika ? PAL4_DARK_RED : PAL4_MENU_PINK);
            }
        }

        if ((flags & SAY_FLAG_NW) && !page_full) {
            msleep(80);
            break;
        }

        /* Wait for user advance (or Skip / Auto + Hotkeys) */
        if (g_vm.skip_mode) {
            input_poll();
            if (input_any_confirm() || input_pressed(1, kb_Window) || input_pressed(6, kb_Clear)) {
                g_vm.skip_mode = 0;
            } else {
                msleep(45);
                continue;
            }
        }

        while (1) {
            input_poll();
            frame++;
            gfx_tick_effects(frame);

            if (input_pressed(2, kb_Alpha) || input_pressed(3, kb_GraphVar)) {
                win_hidden = !win_hidden;
                if (win_hidden) {
                    gfx_restore_from_buffer();
                } else {
                    goto redraw_page;
                }
            }

            if (win_hidden) {
                if (input_any_confirm()) {
                    win_hidden = 0;
                    goto redraw_page;
                }
                msleep(20);
                continue;
            }

            if (input_any_confirm()) {
                goto page_done;
            }
            if (input_pressed(1, kb_Yequ) && qm) {
                ui_history_viewer();
                goto redraw_page;
            }
            if (input_pressed(1, kb_Window) && qm) {
                if (!g_vm.vars[V_ALLOW_SKIPPING] && g_save.playthrough == 3 && !g_save.tried_skip) {
                    call_label(LBL_ch30_noskip);
                    return;
                }
                if (g_vm.vars[V_ALLOW_SKIPPING]) {
                    g_vm.skip_mode = 1;
                    g_vm.auto_mode = 0;
                    goto page_done;
                }
            }
            if (input_pressed(1, kb_Zoom) && qm) {
                g_vm.auto_mode = !g_vm.auto_mode;
                gfx_draw_quickbar(g_vm.skip_mode, g_vm.auto_mode);
            }
            if ((input_pressed(1, kb_Trace) && qm) || input_pressed(6, kb_Clear)) {
                uint8_t quit_m = 0;
                ui_pause_menu(&quit_m);
                if (quit_m == 2) {
                    g_vm.restart_splash = 1;
                    g_vm.running = 0;
                    return;
                }
                if (quit_m) {
                    g_vm.quit_to_menu = 1;
                    g_vm.running = 0;
                    return;
                }
                if (!g_vm.running) return;
                goto redraw_page;
            }
            if (input_pressed(1, kb_Graph) && qm) {
                if (ui_virtual_files(1)) {
                    g_vm.restart_splash = 1;
                    g_vm.running = 0;
                    return;
                }
                goto redraw_page;
            }

            if (g_vm.auto_mode && frame >= 110) {
                goto page_done;
            }
            msleep(20);
        }

redraw_page:
        skip_typing = 1;
        goto redraw_loop;
page_done:
        ;
    }
}

/* -------------------------------------------------------------------------
 * OP_MENU & Rigged Monika Choice
 * ------------------------------------------------------------------------- */
static void vm_run_menu(uint8_t flags, uint8_t count) {
    struct { uint8_t vis; uint16_t off; char text[64]; } opts[8];
    uint8_t i, vis_idx[8], vcnt = 0, sel = 0;

    if (count > 8) count = 8;
    for (i = 0; i < count; i++) {
        uint8_t has_cond = script_buf[g_vm.pc++];
        uint8_t ok = 1;
        if (has_cond) {
            ok = eval_expr(&g_vm.pc) ? 1 : 0;
        }
        opts[i].off = read_u16(&g_vm.pc);
        opts[i].vis = ok;
        vm_expand_text(read_cstr(&g_vm.pc), opts[i].text, sizeof(opts[i].text));
        if (ok) vis_idx[vcnt++] = i;
    }

    if (vcnt == 0) return;
    g_vm.skip_mode = 0;

    while (1) {
        int16_t y0 = 120 - (int16_t)vcnt * 13;
        gfx_restore_from_buffer();
        for (i = 0; i < vcnt; i++) {
            int16_t y = y0 + (int16_t)i * 26;
            uint8_t act = (i == sel);
            /* Rigged Act 2 choice highlights Monika when hovered */
            const char *lbl = opts[vis_idx[i]].text;
            if ((flags & 1) && act) lbl = "Monika.";
            gfx_draw_round_rect(45, y, 230, 22,
                                act ? COL_TB_BORDER : COL_TB_FILL,
                                act ? COL_DEEP_PINK : COL_PINK);
            font_draw_str_centered(FONT_DLG, lbl, 160, y + 4, PAL4_TB_DARK);
        }

        input_wait_release();
        while (1) {
            input_poll();
            if (input_pressed(7, kb_Up)) {
                sel = (sel == 0) ? (vcnt - 1) : (sel - 1);
                if (flags & 1) sel = 2; /* Cursor gets dragged to Monika! */
                break;
            }
            if (input_pressed(7, kb_Down)) {
                sel = (uint8_t)((sel + 1) % vcnt);
                if (flags & 1) sel = 2;
                break;
            }
            if (input_any_confirm()) {
                if (flags & 1) {
                    strcpy(g_vm.str_vars[STR_MADECHOICE], sel == 2 ? "monika" : "natsuki");
                } else {
                    g_vm.pc = opts[vis_idx[sel]].off;
                }
                return;
            }
            if (input_pressed(6, kb_Clear) || input_pressed(1, kb_Trace)) {
                uint8_t qm = 0;
                ui_pause_menu(&qm);
                if (qm) { g_vm.quit_to_menu = 1; g_vm.running = 0; return; }
                break;
            }
            msleep(16);
        }
    }
}

/* -------------------------------------------------------------------------
 * Console Renderer Updates
 * ------------------------------------------------------------------------- */
static void vm_console_op(uint8_t mode, const char *cmd, const char *hist) {
    if (mode == 2) {
        g_scene.console_visible = 0;
        gfx_restore_from_buffer();
        return;
    }
    if (mode == 3) {
        memset(g_scene.console_hist, 0, sizeof(g_scene.console_hist));
        g_scene.console_cmd[0] = 0;
        return;
    }
    g_scene.console_visible = 1;
    strncpy(g_scene.console_cmd, cmd, 63);
    g_scene.console_cmd[63] = 0;
    if (hist[0]) {
        memmove(g_scene.console_hist[1], g_scene.console_hist[0], sizeof(g_scene.console_hist[0]) * 2);
        strncpy(g_scene.console_hist[0], hist, 47);
        g_scene.console_hist[0][47] = 0;
    }
    gfx_draw_console();
}

/* -------------------------------------------------------------------------
 * Special Action Implementations
 * ------------------------------------------------------------------------- */
static void vm_handle_special(uint8_t sid) {
    switch (sid) {
        case SPEC_SAVE_PERSISTENT:
            vm_sync_to_persistent();
            vm_save_persistent();
            break;
        case SPEC_RESTART_SPLASH:
            vm_sync_to_persistent();
            vm_save_persistent();
            g_vm.restart_splash = 1;
            g_vm.running = 0;
            break;
        case SPEC_QUIT:
            vm_sync_to_persistent();
            vm_save_persistent();
            g_vm.quit_to_menu = 1;
            g_vm.running = 0;
            break;
        case SPEC_INIT_SPECIAL_POEMS: {
            uint8_t p1 = (uint8_t)(1 + (rand() % 11));
            uint8_t p2 = (uint8_t)(1 + (rand() % 11));
            uint8_t p3 = (uint8_t)(1 + (rand() % 11));
            while (p2 == p1) p2 = (uint8_t)(1 + (rand() % 11));
            while (p3 == p1 || p3 == p2) p3 = (uint8_t)(1 + (rand() % 11));
            g_save.special_poems[0] = p1;
            g_save.special_poems[1] = p2;
            g_save.special_poems[2] = p3;
            vm_save_persistent();
            break;
        }
        case SPEC_ANTICHEAT_FAIL:
            jump_to_label(LBL_after_load);
            break;
        case SPEC_YURIKILL_RELOAD_BUMP: {
            static const uint8_t yovls[9] = {
                0, OVL_Y_KILL_1B, OVL_Y_KILL_1C,
                OVL_Y_KILL_2A, OVL_Y_KILL_2B, OVL_Y_KILL_2C,
                OVL_Y_KILL_3A, OVL_Y_KILL_3B, OVL_Y_KILL_3C
            };
            int16_t step;
            g_save.yuri_kill += 320;
            g_vm.vars[V_YURI_KILL] = g_save.yuri_kill;
            step = g_save.yuri_kill / 320;
            if (step > 8) step = 8;
            if (step > 0) gfx_scene_show_ovl(yovls[step], XF_CENTER, 3);
            vm_save_persistent();
            break;
        }
        case SPEC_RESET_ALL_DATA:
            vm_reset_all_data();
            g_vm.restart_splash = 1;
            g_vm.running = 0;
            break;
        case SPEC_STOP_SKIP:
            g_vm.skip_mode = 0;
            break;
        case SPEC_S_KILL_EARLY_SCREEN:
            ui_sayori_kill_early_screen();
            g_vm.quit_to_menu = 1;
            g_vm.running = 0;
            break;
        case SPEC_FAKE_EXCEPTION:
            gfx_scene_show_ovl(OVL_OVL_FAKE_EXCEPTION, XF_CENTER, 10);
            gfx_present_scene(TR_NONE);
            break;
        case SPEC_ACT4_CREDITS:
            ui_act4_credits();
            g_vm.running = 0;
            break;
        case SPEC_PLAYTHROUGH4_CHECK:
            if (!g_save.monika_back && g_save.vfiles_present[VFILE_MONIKA_CHR]) {
                int16_t dummy = 0;
                ui_show_dialog(0, "Please stop playing with my heart.\nI don't want to come back.", &dummy);
                g_save.monika_back = 1;
                g_vm.vars[V_MONIKA_BACK] = 1;
                vm_save_persistent();
            }
            break;
        default:
            break;
    }
}

/* -------------------------------------------------------------------------
 * Main Bytecode Execution Loop
 * ------------------------------------------------------------------------- */
void vm_run(void) {
    g_vm.pending_trans = 0xFF;

    while (g_vm.running) {
        uint8_t op = script_buf[g_vm.pc++];

        switch (op) {
            case OP_NOP:
                break;
            case OP_END:
                g_vm.running = 0;
                break;
            case OP_RET:
                if (g_vm.sp > 0) {
                    g_vm.sp--;
                    if (g_vm.call_stack[g_vm.sp].block_id != g_vm.block_id) {
                        vm_switch_block(g_vm.call_stack[g_vm.sp].block_id);
                    }
                    g_vm.pc = g_vm.call_stack[g_vm.sp].offset;
                } else {
                    g_vm.running = 0;
                }
                break;
            case OP_JMP_LOCAL:
                g_vm.pc = read_u16(&g_vm.pc);
                break;
            case OP_JZ_LOCAL: {
                int16_t v = eval_expr(&g_vm.pc);
                uint16_t off = read_u16(&g_vm.pc);
                if (!v) g_vm.pc = off;
                break;
            }
            case OP_JNZ_LOCAL: {
                int16_t v = eval_expr(&g_vm.pc);
                uint16_t off = read_u16(&g_vm.pc);
                if (v) g_vm.pc = off;
                break;
            }
            case OP_CALL_LBL: {
                uint16_t lid = read_u16(&g_vm.pc);
                call_label(lid);
                break;
            }
            case OP_JUMP_LBL: {
                uint16_t lid = read_u16(&g_vm.pc);
                jump_to_label(lid);
                break;
            }
            case OP_CALL_EXPR: {
                uint8_t dyn = script_buf[g_vm.pc++];
                call_label(resolve_dyn_label(dyn));
                break;
            }
            case OP_JUMP_EXPR: {
                uint8_t dyn = script_buf[g_vm.pc++];
                jump_to_label(resolve_dyn_label(dyn));
                break;
            }
            case OP_SET_VAR: {
                uint8_t vid = script_buf[g_vm.pc++];
                int16_t val = eval_expr(&g_vm.pc);
                if (vid < V_COUNT) g_vm.vars[vid] = val;
                if (vid == V_STYLE_EDITED) g_scene.style_edited = (uint8_t)val;
                if (vid == V_STYLE_MONIKA) g_scene.style_monika = (uint8_t)val;
                if (vid == V_STYLE_WIN_MONIKA) g_scene.style_win_monika = (uint8_t)val;
                if (vid == V_AC_X2) g_scene.ac_x2 = (uint8_t)val;
                if (vid == V_PLAYTHROUGH) g_save.playthrough = (uint8_t)val;
                if (vid == V_MONIKA_RELOAD) g_save.monika_reload = (uint8_t)val;
                if (vid == V_P_ANTICHEAT) g_save.anticheat = val;
                if (vid == V_YURI_KILL) g_save.yuri_kill = val;
                break;
            }
            case OP_ADD_VAR: {
                uint8_t vid = script_buf[g_vm.pc++];
                int16_t val = eval_expr(&g_vm.pc);
                if (vid < V_COUNT) g_vm.vars[vid] += val;
                if (vid == V_AC_X2) g_scene.ac_x2 = (uint8_t)g_vm.vars[V_AC_X2];
                break;
            }
            case OP_SET_ARR: {
                uint8_t aid = script_buf[g_vm.pc++];
                int16_t idx = eval_expr(&g_vm.pc);
                int16_t val = eval_expr(&g_vm.pc);
                if (aid <= ARR_POEMWINNER && idx >= 0 && idx < 3) {
                    g_vm.arrays[aid][idx] = val;
                } else if (aid == ARR_CLEAR && idx >= 0 && idx < 10) {
                    g_save.clear[idx] = (uint8_t)val;
                }
                break;
            }
            case OP_SET_STR: {
                uint8_t sid = script_buf[g_vm.pc++];
                uint8_t mode = script_buf[g_vm.pc++];
                if (mode == 0) {
                    const char *lit = read_cstr(&g_vm.pc);
                    if (sid < STR_COUNT) {
                        strncpy(g_vm.str_vars[sid], lit, 95);
                        g_vm.str_vars[sid][95] = 0;
                    }
                    if (sid == STR_AUTOLOAD) {
                        strncpy(g_save.autoload, lit, 23);
                        g_save.autoload[23] = 0;
                    }
                } else if (mode == 1) {
                    uint8_t src = script_buf[g_vm.pc++];
                    if (sid < STR_COUNT && src < STR_COUNT) {
                        strcpy(g_vm.str_vars[sid], g_vm.str_vars[src]);
                    }
                } else if (mode == 3) {
                    uint8_t dummy = script_buf[g_vm.pc++];
                    (void)dummy;
                    strcpy(g_vm.str_vars[STR_SPLASH_MSG], ACT2_SPLASHES[rand() % 12]);
                } else if (mode == 4) {
                    static const char *const capw[3] = { "Sayori", "Natsuki", "Yuri" };
                    uint8_t idx = script_buf[g_vm.pc++];
                    int16_t w = (idx < 3) ? g_vm.arrays[ARR_POEMWINNER][idx] : 0;
                    if (w < 0 || w > 2) w = 0;
                    strcpy(g_vm.str_vars[sid], capw[w]);
                } else if (mode == 5) {
                    uint8_t dummy = script_buf[g_vm.pc++];
                    (void)dummy;
                    strcpy(g_vm.str_vars[STR_CH4_NAME],
                           strcmp(g_vm.str_vars[STR_CH4_SCENE], "natsuki") == 0 ? "Natsuki" : "Yuri");
                } else if (mode >= 6 && mode <= 19) {
                    uint8_t arg = script_buf[g_vm.pc++];
                    compute_nextscene_str(mode, arg);
                }
                break;
            }
            case OP_SAY: {
                uint8_t who = script_buf[g_vm.pc++];
                uint8_t flags = script_buf[g_vm.pc++];
                const char *txt = read_cstr(&g_vm.pc);
                if (g_vm.pending_trans != 0xFF) {
                    gfx_present_scene(g_vm.pending_trans);
                    g_vm.pending_trans = 0xFF;
                }
                vm_run_say(who, flags, txt);
                break;
            }
            case OP_MENU: {
                uint8_t flags = script_buf[g_vm.pc++];
                uint8_t cnt = script_buf[g_vm.pc++];
                if (g_vm.pending_trans != 0xFF) {
                    gfx_present_scene(g_vm.pending_trans);
                    g_vm.pending_trans = 0xFF;
                }
                vm_run_menu(flags, cnt);
                break;
            }
            case OP_DIALOG: {
                uint8_t is_conf = script_buf[g_vm.pc++];
                uint16_t foff = read_u16(&g_vm.pc);
                const char *txt = read_cstr(&g_vm.pc);
                (void)foff;
                if (g_vm.pending_trans != 0xFF) {
                    gfx_present_scene(g_vm.pending_trans);
                    g_vm.pending_trans = 0xFF;
                }
                ui_show_dialog(is_conf, txt, &g_vm.vars[V_RET_VAL]);
                gfx_restore_from_buffer();
                break;
            }
            case OP_SCENE: {
                uint8_t bg = script_buf[g_vm.pc++];
                uint8_t scol = script_buf[g_vm.pc++];
                uint8_t i;
                for (i = 0; i < 4; i++) g_scene.chars[i].active = 0;
                for (i = 0; i < MAX_ACTIVE_OVLS; i++) g_scene.ovls[i].active = 0;
                g_scene.bg_id = bg;
                g_scene.bg_solid_col = scol;
                g_vm.pending_trans = TR_NONE;
                break;
            }
            case OP_SHOW_CHAR: {
                uint8_t ch = script_buf[g_vm.pc++];
                uint16_t pid = read_u16(&g_vm.pc);
                uint8_t xf = script_buf[g_vm.pc++];
                int8_t z = (int8_t)script_buf[g_vm.pc++];
                gfx_scene_set_char(ch, pid, xf, z);
                g_vm.pending_trans = TR_NONE;
                break;
            }
            case OP_HIDE_CHAR: {
                uint8_t ch = script_buf[g_vm.pc++];
                uint8_t xf = script_buf[g_vm.pc++];
                gfx_scene_hide_char(ch, xf);
                g_vm.pending_trans = TR_NONE;
                break;
            }
            case OP_SHOW_OVL: {
                uint8_t oid = script_buf[g_vm.pc++];
                uint8_t xf = script_buf[g_vm.pc++];
                int8_t z = (int8_t)script_buf[g_vm.pc++];
                gfx_scene_show_ovl(oid, xf, z);
                g_vm.pending_trans = TR_NONE;
                break;
            }
            case OP_HIDE_OVL: {
                uint8_t oid = script_buf[g_vm.pc++];
                gfx_scene_hide_ovl(oid);
                g_vm.pending_trans = TR_NONE;
                break;
            }
            case OP_WITH: {
                uint8_t tr = script_buf[g_vm.pc++];
                gfx_present_scene(g_vm.skip_mode ? TR_NONE : tr);
                g_vm.pending_trans = 0xFF;
                break;
            }
            case OP_SHOWLAYER: {
                uint8_t fx = script_buf[g_vm.pc++];
                g_scene.layer_fx = fx;
                if (fx == LFX_MSCARE_ZOOM) {
                    gfx_flash_color(COL_WHITE, 4);
                } else if (fx == LFX_POUND_1 || fx == LFX_POUND_2) {
                    gfx_flash_color(COL_BLOOD, 3);
                }
                break;
            }
            case OP_PAUSE: {
                uint16_t cs = read_u16(&g_vm.pc);
                if (g_vm.pending_trans != 0xFF) {
                    gfx_present_scene(g_vm.pending_trans);
                    g_vm.pending_trans = 0xFF;
                }
                if (cs == 0) {
                    /* Used for Act 3 ch30_waitloop idle with Files shortcut! */
                    uint16_t elapsed = 0;
                    while (elapsed < 450) {
                        input_poll();
                        if (input_any_confirm()) break;
                        if (input_pressed(1, kb_Graph)) {
                            if (ui_virtual_files(1)) {
                                g_vm.restart_splash = 1;
                                g_vm.running = 0;
                                return;
                            }
                            gfx_restore_from_buffer();
                            if (!g_save.vfiles_present[VFILE_MONIKA_CHR]) break;
                        }
                        if (input_pressed(1, kb_Trace) || input_pressed(6, kb_Clear)) {
                            uint8_t qm = 0;
                            ui_pause_menu(&qm);
                            if (qm == 2) { g_vm.restart_splash = 1; g_vm.running = 0; return; }
                            if (qm) { g_vm.quit_to_menu = 1; g_vm.running = 0; return; }
                            gfx_restore_from_buffer();
                        }
                        msleep(20);
                        elapsed++;
                    }
                } else if (!g_vm.skip_mode) {
                    uint32_t ms = (uint32_t)cs * 10;
                    while (ms > 0) {
                        uint16_t step = (ms > 20) ? 20 : (uint16_t)ms;
                        msleep(step);
                        ms -= step;
                        input_poll();
                        if (input_any_confirm() && cs > 40) break;
                    }
                }
                break;
            }
            case OP_WINDOW: {
                uint8_t mode = script_buf[g_vm.pc++];
                if (g_vm.pending_trans != 0xFF) {
                    gfx_present_scene(g_vm.pending_trans);
                    g_vm.pending_trans = 0xFF;
                }
                g_scene.window_visible = (mode != 0);
                if (mode == 0) gfx_restore_from_buffer();
                break;
            }
            case OP_TEAR: {
                g_scene.tear_on = script_buf[g_vm.pc++];
                g_scene.tear_strips = script_buf[g_vm.pc++];
                g_scene.tear_min = script_buf[g_vm.pc++];
                g_scene.tear_max = script_buf[g_vm.pc++];
                gfx_restore_from_buffer();
                break;
            }
            case OP_INVERT: {
                uint16_t del = read_u16(&g_vm.pc);
                uint16_t dur = read_u16(&g_vm.pc);
                if (g_vm.pending_trans != 0xFF) {
                    gfx_present_scene(g_vm.pending_trans);
                    g_vm.pending_trans = 0xFF;
                }
                gfx_do_invert(del, dur);
                break;
            }
            case OP_SHOWPOEM: {
                uint8_t pid = script_buf[g_vm.pc++];
                uint8_t paper = script_buf[g_vm.pc++];
                uint16_t pose = read_u16(&g_vm.pc);
                uint8_t flags = script_buf[g_vm.pc++];
                g_vm.skip_mode = 0;
                ui_show_poem(pid, paper, pose, flags);
                g_vm.pending_trans = 0xFF;
                break;
            }
            case OP_POEMGAME: {
                uint8_t tr = script_buf[g_vm.pc++];
                g_vm.skip_mode = 0;
                ui_poem_game(tr);
                g_vm.pending_trans = 0xFF;
                break;
            }
            case OP_CONSOLE: {
                uint8_t mode = script_buf[g_vm.pc++];
                const char *cmd = read_cstr(&g_vm.pc);
                const char *hist = read_cstr(&g_vm.pc);
                if (g_vm.pending_trans != 0xFF) {
                    gfx_present_scene(g_vm.pending_trans);
                    g_vm.pending_trans = 0xFF;
                }
                vm_console_op(mode, cmd, hist);
                break;
            }
            case OP_HISTORY: {
                uint8_t hop = script_buf[g_vm.pc++];
                if (hop == 0) {
                    vm_pop_history(1);
                } else if (hop == 1) {
                    const char *rep = read_cstr(&g_vm.pc);
                    vm_pop_history(1);
                    vm_push_history("", rep);
                } else if (hop == 2) {
                    vm_pop_history(37);
                } else if (hop == 3) {
                    vm_push_history("Monika", "I can't wait until it's just the two of us.");
                } else if (hop == 4) {
                    g_hist_count = 0;
                    g_hist_head = 0;
                }
                break;
            }
            case OP_FILE_OP: {
                uint8_t fop = script_buf[g_vm.pc++];
                uint8_t arg = script_buf[g_vm.pc++];
                vm_file_op(fop, arg);
                break;
            }
            case OP_GLITCHTEXT: {
                uint8_t sid = script_buf[g_vm.pc++];
                uint8_t lo = script_buf[g_vm.pc++];
                uint8_t hi = script_buf[g_vm.pc++];
                uint8_t len = (hi > lo) ? (uint8_t)(lo + (rand() % (hi - lo + 1))) : lo;
                if (sid < STR_COUNT) generate_glitch_text(g_vm.str_vars[sid], len);
                break;
            }
            case OP_CH30_PICK_TOPIC:
                vm_pick_ch30_topic();
                break;
            case OP_BGM:
                g_vm.bgm_track = script_buf[g_vm.pc++];
                break;
            case OP_SFX:
                g_vm.sfx_id = script_buf[g_vm.pc++];
                break;
            case OP_SPECIAL:
                vm_handle_special(script_buf[g_vm.pc++]);
                break;
            default:
                g_vm.running = 0;
                break;
        }
    }
}
