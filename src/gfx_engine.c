#include "gfx_engine.h"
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

const uint8_t PAL4_TB_DARK[4]     = { 0, COL_TB_AA_SOFT, COL_TB_AA_MID, COL_DLG_TEXT };
const uint8_t PAL4_NB_WHITE[4]    = { 0, COL_NB_AA_SOFT, COL_NB_AA_MID, COL_WHITE };
const uint8_t PAL4_PAPER_INK[4]   = { 0, COL_PAPER_SOFT, COL_PAPER_MID, COL_BLACK };
const uint8_t PAL4_PAPER_EDITED[4]= { 0, COL_PAPER_SOFT, COL_BLOOD,     COL_BLACK };
const uint8_t PAL4_DARK_WHITE[4]  = { 0, COL_DARK_SOFT,  COL_DARK_MID,  COL_WHITE };
const uint8_t PAL4_DARK_RED[4]    = { 0, COL_DARK_BLOOD, COL_BLOOD,     COL_WHITE };
const uint8_t PAL4_CONSOLE[4]     = { 0, COL_CONSOLE_BG, COL_CONSOLE_GRN, COL_CONSOLE_GRN };
const uint8_t PAL4_MENU_PINK[4]   = { 0, COL_TB_AA_SOFT, COL_TB_AA_MID, COL_BLACK };
const uint8_t PAL4_MUTED[4]       = { 0, COL_PAPER_SOFT, COL_LGRAY,     COL_GRAY };

SceneState g_scene;
uint8_t sprite_buf[16384];
DdlcIdxHeader *idx_hdr = NULL;
uint8_t g_last_fade_black = 0;

/* Flash Pointers (no copies kept in RAM!) */
static const uint8_t *p_idx = NULL;
static const uint8_t *p_fnt = NULL;
static const uint8_t *p_met = NULL;
static const uint8_t *p_gfx[MAX_GFX_APPVARS];
static const uint8_t *p_scr[MAX_SCR_APPVARS];

static const uint16_t *idx_master_pal = NULL;
static const uint16_t *idx_bg_pals = NULL;
static const AssetEntry *idx_assets = NULL;
static const ScriptBlockEntry *idx_blocks = NULL;
static const LabelLoc *idx_labels = NULL;

static const DdlcFontHeader *fnt_hdr = NULL;
static const DdlcMetHeader *met_hdr = NULL;

/* Palette caches for instant smooth fades & inverts (512B RAM) */
static uint16_t cur_bg_pal[128];
static uint16_t work_pal[256];
static uint8_t cur_pal_bg_id = 255;

/* Keypad state */
static uint8_t kb_prev[8];
static uint8_t kb_curr[8];

/* -------------------------------------------------------------------------
 * Input Handling
 * ------------------------------------------------------------------------- */
void input_poll(void) {
    uint8_t i;
    memcpy(kb_prev, kb_curr, 8);
    kb_Scan();
    for (i = 0; i < 8; i++) {
        kb_curr[i] = ((volatile uint8_t *)0xF50010)[i * 2];
    }
}

uint8_t input_pressed(uint8_t group, uint8_t mask) {
    return (kb_curr[group] & mask) && !(kb_prev[group] & mask);
}

uint8_t input_held(uint8_t group, uint8_t mask) {
    return (kb_curr[group] & mask) ? 1 : 0;
}

uint8_t input_any_confirm(void) {
    return input_pressed(1, kb_2nd) || input_pressed(6, kb_Enter);
}

void input_wait_release(void) {
    uint8_t i;
    uint8_t down;
    do {
        input_poll();
        down = 0;
        for (i = 1; i <= 7; i++) {
            if (kb_curr[i]) { down = 1; break; }
        }
        msleep(15);
    } while (down);
}

void input_wait_any_key(void) {
    input_wait_release();
    while (1) {
        uint8_t i;
        input_poll();
        for (i = 1; i <= 7; i++) {
            if (kb_curr[i] & ~kb_prev[i]) return;
        }
        msleep(15);
    }
}

/* -------------------------------------------------------------------------
 * AppVar Management & Error Display
 * ------------------------------------------------------------------------- */
static void show_missing_appvar_screen(const char *missing_name) {
    gfx_SetDrawScreen();
    gfx_FillScreen(1);
    gfx_SetTextFGColor(2);
    gfx_SetTextBGColor(1);
    gfx_SetTextScale(1, 1);
    gfx_PrintStringXY("DDLC CE - Missing AppVar Error!", 20, 40);
    gfx_PrintStringXY("Could not open required AppVar:", 20, 70);
    gfx_SetTextFGColor(5);
    gfx_PrintStringXY(missing_name, 30, 90);
    gfx_SetTextFGColor(2);
    gfx_PrintStringXY("Please send DDLC.8xp and ALL DDLC*.8xv", 20, 125);
    gfx_PrintStringXY("files from bin/ via TI Connect CE.", 20, 140);
    gfx_PrintStringXY("Press any key to exit...", 20, 190);
    input_wait_any_key();
}

static const uint8_t *open_ro_ptr(const char *name) {
    uint8_t h = ti_Open(name, "r");
    const uint8_t *ptr = NULL;
    if (!h) return NULL;
    ptr = (const uint8_t *)ti_GetDataPtr(h);
    ti_Close(h);
    return ptr;
}

void gfx_refresh_appvar_ptrs(void) {
    uint8_t i;
    char name[10];

    p_idx = open_ro_ptr("DDLCIDX");
    p_fnt = open_ro_ptr("DDLCFNT");
    p_met = open_ro_ptr("DDLCMET");
    if (!p_idx || !p_fnt || !p_met) return;

    idx_hdr = (DdlcIdxHeader *)p_idx;
    idx_master_pal = (const uint16_t *)(p_idx + sizeof(DdlcIdxHeader));
    idx_bg_pals    = idx_master_pal + 128;
    idx_assets     = (const AssetEntry *)(idx_bg_pals + ((uint32_t)idx_hdr->num_bgs * 128));
    idx_blocks     = (const ScriptBlockEntry *)(idx_assets + idx_hdr->num_assets);
    idx_labels     = (const LabelLoc *)(idx_blocks + idx_hdr->num_blocks);

    fnt_hdr = (const DdlcFontHeader *)p_fnt;
    met_hdr = (const DdlcMetHeader *)p_met;

    for (i = 0; i < idx_hdr->num_scr_appvars && i < MAX_SCR_APPVARS; i++) {
        sprintf(name, "DDLCS%02u", i);
        p_scr[i] = open_ro_ptr(name);
    }
    for (i = 0; i < idx_hdr->num_gfx_appvars && i < MAX_GFX_APPVARS; i++) {
        sprintf(name, "DDLCG%02u", i);
        p_gfx[i] = open_ro_ptr(name);
    }
}

void gfx_restore_after_gc(void) {
    gfx_Begin();
    gfx_SetPalette(idx_master_pal, 256, 0);
    if (cur_pal_bg_id < idx_hdr->num_bgs) {
        gfx_SetPalette(cur_bg_pal, 256, 128);
    }
    gfx_SetTransparentColor(COL_TRANSP);
    gfx_SetDrawBuffer();
    gfx_render_scene();
    gfx_SetDrawScreen();
    gfx_BlitBuffer();
}

int gfx_init_appvars(void) {
    uint8_t i;
    char name[10];

    memset(kb_prev, 0, sizeof(kb_prev));
    memset(kb_curr, 0, sizeof(kb_curr));

    gfx_Begin();
    gfx_SetTransparentColor(COL_TRANSP);
    /* Set minimal temp palette for error display */
    work_pal[0] = 0x7C1F;
    work_pal[1] = 0x0000;
    work_pal[2] = 0x7FFF;
    work_pal[5] = 0x79D6;
    gfx_SetPalette(work_pal, 16, 0);

    p_idx = open_ro_ptr("DDLCIDX");
    if (!p_idx) { show_missing_appvar_screen("DDLCIDX"); gfx_End(); return -1; }
    p_fnt = open_ro_ptr("DDLCFNT");
    if (!p_fnt) { show_missing_appvar_screen("DDLCFNT"); gfx_End(); return -1; }
    p_met = open_ro_ptr("DDLCMET");
    if (!p_met) { show_missing_appvar_screen("DDLCMET"); gfx_End(); return -1; }

    gfx_refresh_appvar_ptrs();
    if (memcmp(idx_hdr->magic, "DIDX", 4) != 0) {
        show_missing_appvar_screen("DDLCIDX (bad)");
        gfx_End();
        return -1;
    }

    for (i = 0; i < idx_hdr->num_scr_appvars; i++) {
        if (!p_scr[i]) {
            sprintf(name, "DDLCS%02u", i);
            show_missing_appvar_screen(name);
            gfx_End();
            return -1;
        }
    }
    for (i = 0; i < idx_hdr->num_gfx_appvars; i++) {
        if (!p_gfx[i]) {
            sprintf(name, "DDLCG%02u", i);
            show_missing_appvar_screen(name);
            gfx_End();
            return -1;
        }
    }

    gfx_SetPalette(idx_master_pal, 256, 0);
    memcpy(work_pal, idx_master_pal, 256);
    memset(cur_bg_pal, 0, 256);
    gfx_SetPalette(cur_bg_pal, 256, 128);
    cur_pal_bg_id = 255;

    gfx_scene_reset();
    return 0;
}

void gfx_shutdown(void) {
    gfx_End();
}

const AssetEntry *gfx_get_asset(uint16_t id) {
    return &idx_assets[id];
}

const void *gfx_get_blob_ptr(uint16_t asset_id) {
    const AssetEntry *ae = &idx_assets[asset_id];
    return p_gfx[ae->appvar_idx] + ae->offset;
}

void gfx_decompress_asset(uint16_t asset_id, void *dst) {
    const AssetEntry *ae = &idx_assets[asset_id];
    const void *src = p_gfx[ae->appvar_idx] + ae->offset;
    if (ae->flags & 1) {
        zx0_Decompress(dst, src);
    } else {
        zx7_Decompress(dst, src);
    }
}

const uint8_t *gfx_get_script_block_ptr(uint8_t block_id, uint16_t *out_comp_size) {
    const ScriptBlockEntry *be = &idx_blocks[block_id];
    if (out_comp_size) *out_comp_size = be->comp_size;
    return p_scr[be->scr_appvar_idx] + be->offset;
}

const LabelLoc *gfx_get_label_loc(uint16_t label_id) {
    return &idx_labels[label_id];
}

/* -------------------------------------------------------------------------
 * DDLCMET Accessors
 * ------------------------------------------------------------------------- */
uint8_t gfx_get_pose_pieces(uint16_t pose_id, uint16_t *out_aids) {
    const uint16_t *offs = (const uint16_t *)(p_met + met_hdr->pose_offsets_off);
    const uint8_t *p = p_met + offs[pose_id];
    uint8_t cnt = *p++;
    uint8_t i;
    if (cnt > MAX_POSE_PIECES) cnt = MAX_POSE_PIECES;
    for (i = 0; i < cnt; i++) {
        out_aids[i] = (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
        p += 2;
    }
    return cnt;
}

uint8_t gfx_get_ovl_pieces(uint8_t ovl_id, uint16_t *out_aids) {
    const uint16_t *offs = (const uint16_t *)(p_met + met_hdr->ovl_offsets_off);
    const uint8_t *p = p_met + offs[ovl_id];
    uint8_t cnt = *p++;
    uint8_t i;
    if (cnt > MAX_OVL_CHUNKS) cnt = MAX_OVL_CHUNKS;
    for (i = 0; i < cnt; i++) {
        out_aids[i] = (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
        p += 2;
    }
    return cnt;
}

uint8_t gfx_get_gui_pieces(uint8_t gui_id, uint16_t *out_aids) {
    const uint16_t *offs = (const uint16_t *)(p_met + met_hdr->gui_offsets_off + 2);
    const uint8_t *p = p_met + offs[gui_id];
    uint8_t cnt = *p++;
    uint8_t i;
    if (cnt > MAX_OVL_CHUNKS) cnt = MAX_OVL_CHUNKS;
    for (i = 0; i < cnt; i++) {
        out_aids[i] = (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
        p += 2;
    }
    return cnt;
}

void gfx_get_poem(uint8_t poem_id, uint8_t *out_author, uint8_t *out_flags,
                  const char **out_title, const char **out_text) {
    const uint16_t *offs = (const uint16_t *)(p_met + met_hdr->poem_offsets_off);
    const uint8_t *p = p_met + offs[poem_id];
    const char *title;
    *out_author = *p++;
    *out_flags = *p++;
    title = (const char *)p;
    *out_title = title;
    *out_text = title + strlen(title) + 1;
}

uint16_t gfx_get_poemword_count(void) {
    const uint8_t *p = p_met + met_hdr->poemwords_off;
    return (uint16_t)(p[0] | ((uint16_t)p[1] << 8));
}

void gfx_get_poemword(uint16_t idx, uint8_t *s, uint8_t *n, uint8_t *y, const char **word) {
    const uint8_t *p = p_met + met_hdr->poemwords_off + 2;
    uint16_t i;
    for (i = 0; i < idx; i++) {
        p += 3;
        while (*p++) ;
    }
    *s = *p++;
    *n = *p++;
    *y = *p++;
    *word = (const char *)p;
}

/* -------------------------------------------------------------------------
 * Palette Control & Hardware Fades
 * ------------------------------------------------------------------------- */
void gfx_apply_bg_palette(uint8_t bg_id) {
    if (bg_id < idx_hdr->num_bgs) {
        cur_pal_bg_id = bg_id;
        memcpy(cur_bg_pal, idx_bg_pals + ((uint32_t)bg_id * 128), 256);
        if (!g_last_fade_black) {
            gfx_SetPalette(cur_bg_pal, 256, 128);
        }
    }
}

void gfx_palette_set_scale(uint8_t scale) {
    uint16_t i;
    const uint16_t *src = idx_master_pal;
    for (i = 0; i < 256; i++) {
        uint16_t c = (i < 128) ? src[i] : cur_bg_pal[i - 128];
        uint16_t r = (((c >> 10) & 31) * scale) >> 8;
        uint16_t g = (((c >> 5)  & 31) * scale) >> 8;
        uint16_t b = ((c & 31) * scale) >> 8;
        work_pal[i] = (r << 10) | (g << 5) | b;
    }
    gfx_SetPalette(work_pal, 512, 0);
}

void gfx_palette_fade_out(uint8_t frames) {
    uint8_t f;
    if (frames == 0) frames = 1;
    for (f = 1; f <= frames; f++) {
        uint8_t scale = (uint8_t)(255 - ((uint16_t)f * 255 / frames));
        gfx_palette_set_scale(scale);
        msleep(16);
    }
    g_last_fade_black = 1;
}

void gfx_palette_fade_in(uint8_t frames) {
    uint8_t f;
    if (frames == 0) frames = 1;
    for (f = 1; f <= frames; f++) {
        uint8_t scale = (uint8_t)((uint16_t)f * 255 / frames);
        gfx_palette_set_scale(scale);
        msleep(16);
    }
    gfx_SetPalette(idx_master_pal, 256, 0);
    if (cur_pal_bg_id < idx_hdr->num_bgs) {
        gfx_SetPalette(cur_bg_pal, 256, 128);
    }
    g_last_fade_black = 0;
}

void gfx_flash_color(uint8_t col_idx, uint8_t frames) {
    uint16_t flash_c = idx_master_pal[col_idx];
    uint16_t i;
    for (i = 0; i < 256; i++) work_pal[i] = flash_c;
    gfx_SetPalette(work_pal, 512, 0);
    while (frames--) msleep(16);
    gfx_SetPalette(idx_master_pal, 256, 0);
    if (cur_pal_bg_id < idx_hdr->num_bgs) {
        gfx_SetPalette(cur_bg_pal, 256, 128);
    }
    g_last_fade_black = 0;
}

void gfx_do_invert(uint16_t delay_cs, uint16_t dur_cs) {
    uint16_t i;
    if (delay_cs) msleep(delay_cs * 10);
    for (i = 0; i < 256; i++) {
        uint16_t c = (i < 128) ? idx_master_pal[i] : cur_bg_pal[i - 128];
        work_pal[i] = c ^ 0x7FFF;
    }
    gfx_SetPalette(work_pal, 512, 0);
    msleep(dur_cs ? dur_cs * 10 : 250);
    gfx_SetPalette(idx_master_pal, 256, 0);
    if (cur_pal_bg_id < idx_hdr->num_bgs) {
        gfx_SetPalette(cur_bg_pal, 256, 128);
    }
}

/* -------------------------------------------------------------------------
 * Shape & Sprite Helpers
 * ------------------------------------------------------------------------- */
void gfx_draw_round_rect(int16_t x, int16_t y, int16_t w, int16_t h,
                         uint8_t fill_col, uint8_t border_col) {
    if (w < 6 || h < 6) return;
    /* Interior rounded fill */
    gfx_SetColor(fill_col);
    gfx_FillRectangle(x + 2, y + 1, w - 4, h - 2);
    gfx_FillRectangle(x + 1, y + 2, w - 2, h - 4);
    /* Outer 2px border with rounded corners */
    gfx_SetColor(border_col);
    gfx_FillRectangle(x + 2, y, w - 4, 2);
    gfx_FillRectangle(x + 2, y + h - 2, w - 4, 2);
    gfx_FillRectangle(x, y + 2, 2, h - 4);
    gfx_FillRectangle(x + w - 2, y + 2, 2, h - 4);
    /* Corner anti-steps */
    gfx_SetPixel(x + 1, y + 1);
    gfx_SetPixel(x + w - 2, y + 1);
    gfx_SetPixel(x + 1, y + h - 2);
    gfx_SetPixel(x + w - 2, y + h - 2);
}

static void draw_sprite_2x(const gfx_sprite_t *spr, int16_t ox, int16_t oy) {
    uint8_t y, x;
    uint8_t sw = spr->width, sh = spr->height;
    const uint8_t *p = spr->data;
    for (y = 0; y < sh; y++) {
        int16_t dy = oy + (int16_t)y * 2;
        if (dy < -1 || dy >= 240) { p += sw; continue; }
        for (x = 0; x < sw; x++) {
            uint8_t c = *p++;
            if (c) {
                int16_t dx = ox + (int16_t)x * 2;
                if (dx >= -1 && dx < 320) {
                    gfx_SetColor(c);
                    gfx_FillRectangle(dx, dy, 2, 2);
                }
            }
        }
    }
}

void gfx_draw_sprite_chunks(const uint16_t *aids, uint8_t count, int16_t ox, int16_t oy) {
    uint8_t i;
    gfx_sprite_t *spr = (gfx_sprite_t *)sprite_buf;
    for (i = 0; i < count; i++) {
        const AssetEntry *ae = gfx_get_asset(aids[i]);
        int16_t dx = ox + (int16_t)ae->dx;
        int16_t dy = oy + (int16_t)ae->dy;
        if (dx >= 320 || dy >= 240 || dx + (int16_t)ae->w <= 0 || dy + (int16_t)ae->h <= 0) {
            continue;
        }
        gfx_decompress_asset(aids[i], sprite_buf);
        gfx_TransparentSprite(spr, dx, dy);
    }
}

void gfx_draw_gui(uint8_t gui_id, int16_t x, int16_t y) {
    uint16_t aids[MAX_OVL_CHUNKS];
    uint8_t cnt = gfx_get_gui_pieces(gui_id, aids);
    if (!cnt) return;
    /* Adjust so top-left of GUI sprite lands at (x, y) */
    gfx_draw_sprite_chunks(aids, cnt, x - (int16_t)gfx_get_asset(aids[0])->dx,
                           y - (int16_t)gfx_get_asset(aids[0])->dy);
}

void gfx_draw_gui_offset(uint8_t gui_id, int16_t ox, int16_t oy) {
    uint16_t aids[MAX_OVL_CHUNKS];
    uint8_t cnt = gfx_get_gui_pieces(gui_id, aids);
    if (cnt) gfx_draw_sprite_chunks(aids, cnt, ox, oy);
}

/* -------------------------------------------------------------------------
 * Transform & Layer Positioning
 * ------------------------------------------------------------------------- */
static void get_transform_anchor(uint8_t xf, int16_t *x_out, int16_t *y_out, uint8_t *is_zoom) {
    int16_t x = 160, y = 240;
    *is_zoom = 0;

    if (xf <= XF_L44) {
        uint8_t grp = xf / 10;
        uint8_t pos = xf % 10;
        /* Columns 11, 21, 22, 31, 32, 33, 41, 42, 43, 44 mapped cleanly onto 320px */
        static const int16_t x_tbl[10] = {
            160,            /* 11 */
            80,  240,       /* 21, 22 */
            50,  160, 270,  /* 31, 32, 33 */
            42,  120, 200, 278 /* 41, 42, 43, 44 */
        };
        x = x_tbl[pos];
        if (grp == 1 || grp == 5) y = 236; /* f*, hf* */
        else if (grp == 3) y = 246;        /* s* */
    } else {
        switch (xf) {
            case XF_FACE:     x = 160; y = 240; *is_zoom = 1; break;
            case XF_FACE_LOW: x = 160; y = 265; *is_zoom = 1; break;
            case XF_SINK:     x = 160; y = 268; break;
            case XF_HOP:      x = 160; y = 234; break;
            case XF_DIP:      x = 160; y = 247; break;
            case XF_N_CG2_ZOOM: x = 0; y = 0; *is_zoom = 1; break;
            default:          x = 160; y = 240; break;
        }
    }
    *x_out = x;
    *y_out = y;
}

/* -------------------------------------------------------------------------
 * Scene Composition -> gfx_vbuffer
 * ------------------------------------------------------------------------- */
void gfx_scene_reset(void) {
    memset(&g_scene, 0, sizeof(g_scene));
    g_scene.bg_id = 255;
    g_scene.bg_solid_col = COL_BLACK;
    g_scene.window_visible = 1;
    g_scene.quick_menu_visible = 1;
}

void gfx_scene_set_char(uint8_t ch_id, uint16_t pose_id, uint8_t xf, int8_t zorder) {
    uint8_t slot;
    uint8_t was_active;
    if (ch_id < CH_SAYORI || ch_id > CH_YURI) return;
    slot = ch_id - CH_SAYORI;
    was_active = g_scene.chars[slot].active;
    g_scene.chars[slot].active = 1;
    if (pose_id != 0) g_scene.chars[slot].pose_id = pose_id;
    if (xf == XF_KEEP) {
        if (!was_active) g_scene.chars[slot].transform_id = XF_CENTER;
    } else {
        g_scene.chars[slot].transform_id = xf;
    }
    if (zorder == -127) {
        if (!was_active) g_scene.chars[slot].zorder = 2;
    } else {
        g_scene.chars[slot].zorder = zorder;
    }
    g_scene.chars[slot].x_off = 0;
    g_scene.chars[slot].y_off = 0;
    g_scene.chars[slot].hop_timer = 0;
    if (xf == XF_HOP || (xf >= XF_H11 && xf <= XF_HF44)) {
        g_scene.chars[slot].hop_timer = 1;
        g_scene.chars[slot].y_off = -7;
    } else if (xf == XF_DIP || (xf >= XF_D11 && xf <= XF_D44)) {
        g_scene.chars[slot].hop_timer = 2;
        g_scene.chars[slot].y_off = 7;
    } else if (xf == XF_PANIC) {
        g_scene.chars[slot].hop_timer = 2;
        g_scene.chars[slot].y_off = 5;
    }
}

void gfx_scene_hide_char(uint8_t ch_id, uint8_t xf) {
    (void)xf;
    if (ch_id < CH_SAYORI || ch_id > CH_YURI) return;
    g_scene.chars[ch_id - CH_SAYORI].active = 0;
}

void gfx_scene_show_ovl(uint8_t ovl_id, uint8_t xf, int8_t zorder) {
    uint8_t i;
    int8_t free_idx = -1;
    if (xf == XF_KEEP) xf = XF_CENTER;
    if (zorder == -127) zorder = 2;
    for (i = 0; i < MAX_ACTIVE_OVLS; i++) {
        if (g_scene.ovls[i].active && g_scene.ovls[i].ovl_id == ovl_id) {
            g_scene.ovls[i].transform_id = xf;
            g_scene.ovls[i].zorder = zorder;
            return;
        }
        if (!g_scene.ovls[i].active && free_idx < 0) free_idx = (int8_t)i;
    }
    if (free_idx >= 0) {
        g_scene.ovls[free_idx].active = 1;
        g_scene.ovls[free_idx].ovl_id = ovl_id;
        g_scene.ovls[free_idx].transform_id = xf;
        g_scene.ovls[free_idx].zorder = zorder;
    }
}

void gfx_scene_hide_ovl(uint8_t ovl_id) {
    uint8_t i;
    for (i = 0; i < MAX_ACTIVE_OVLS; i++) {
        if (ovl_id == 0 || g_scene.ovls[i].ovl_id == ovl_id) {
            g_scene.ovls[i].active = 0;
        }
    }
}

static void draw_glitch_static_rect(int16_t rx, int16_t ry, int16_t rw, int16_t rh, uint8_t color_glitch) {
    int16_t y;
    for (y = ry; y < ry + rh; y += 4) {
        int16_t sx = rx;
        while (sx < rx + rw) {
            int16_t bw = 4 + (int16_t)(rand() % 18);
            if (sx + bw > rx + rw) bw = rx + rw - sx;
            if (color_glitch) {
                static const uint8_t gc[6] = { COL_BLACK, COL_WHITE, COL_PINK, COL_BLOOD, COL_CONSOLE_GRN, COL_BSOD_BLUE };
                gfx_SetColor(gc[rand() % 6]);
            } else {
                uint8_t c = (rand() & 3);
                gfx_SetColor(c == 0 ? COL_BLACK : (c == 1 ? COL_CONSOLE_BG : (c == 2 ? COL_GRAY : COL_LGRAY)));
            }
            gfx_FillRectangle(sx, y, bw, 4);
            sx += bw;
        }
    }
}

static void draw_procedural_ovl(uint8_t ovl_id) {
    switch (ovl_id) {
        case OVL_OVL_NOISE: {
            uint8_t i;
            for (i = 0; i < 90; i++) {
                gfx_SetColor((i & 1) ? COL_BLACK : COL_GRAY);
                gfx_FillRectangle(rand() % 312, rand() % 236, 2 + (rand() % 8), 1);
            }
            break;
        }
        case OVL_OVL_VIGNETTE: {
            gfx_SetColor(COL_BLACK);
            gfx_FillRectangle(0, 0, 320, 12);
            gfx_FillRectangle(0, 228, 320, 12);
            gfx_FillRectangle(0, 0, 14, 240);
            gfx_FillRectangle(306, 0, 14, 240);
            break;
        }
        case OVL_OVL_BLOOD:
        case OVL_OVL_VEINS: {
            uint8_t i;
            gfx_SetColor(COL_DARK_BLOOD);
            for (i = 0; i < 16; i++) {
                int16_t x = (rand() % 310);
                gfx_FillRectangle(x, 0, 2 + (rand() % 4), 10 + (rand() % 45));
            }
            gfx_SetColor(COL_BLOOD);
            for (i = 0; i < 10; i++) {
                gfx_FillRectangle(rand() % 315, rand() % 230, 3 + (rand() % 10), 2 + (rand() % 6));
            }
            break;
        }
        case OVL_OVL_BLOOD_EYE:
        case OVL_OVL_BLOOD_EYE2: {
            /* Simulated translucent red tint border for Act 2 Yuri eye closeups */
            if (g_scene.ac_x2 > 4) {
                uint8_t d, h = (uint8_t)(g_scene.ac_x2 / 2 + 4);
                gfx_SetColor(COL_BLOOD);
                gfx_FillRectangle(0, 0, 320, h / 2);
                gfx_FillRectangle(0, 240 - h / 2, 320, h / 2);
                for (d = 0; d < g_scene.ac_x2; d++) {
                    gfx_SetPixel(rand() % 320, rand() % 240);
                }
            }
            break;
        }
        case OVL_OVL_N_RECTS_GHOST1:
        case OVL_OVL_N_RECTS_GHOST2:
        case OVL_OVL_N_RECTS_GHOST3:
        case OVL_OVL_N_RECTS_GHOST4:
        case OVL_OVL_N_RECTS_GHOST5: {
            uint8_t r = (uint8_t)(ovl_id - OVL_OVL_N_RECTS_GHOST1 + 1);
            gfx_SetColor(COL_BLACK);
            gfx_FillRectangle(142, 72, 16, 12);
            gfx_FillRectangle(165, 72, 16, 12);
            if (r >= 2) gfx_FillRectangle(148, 96, 22, 10);
            if (r >= 4) draw_glitch_static_rect(136, 68, 48, 42, 0);
            break;
        }
        case OVL_OVL_GLITCH_COLOR:
        case OVL_OVL_GLITCH_COLOR2:
            draw_glitch_static_rect(0, 0, 320, 240, 1);
            break;
        case OVL_OVL_M_RECTSTATIC:
        case OVL_OVL_M_RECTSTATIC2:
        case OVL_OVL_M_RECTSTATIC3: {
            uint8_t i;
            for (i = 0; i < 6; i++) {
                draw_glitch_static_rect(rand() % 240, rand() % 200, 30 + (rand() % 80), 10 + (rand() % 30), 0);
            }
            break;
        }
        case OVL_OVL_WHITE_FLASH: {
            uint16_t y, x;
            gfx_SetColor(COL_WHITE);
            for (y = 0; y < 240; y += 2) {
                for (x = (y & 2) ? 0 : 1; x < 320; x += 2) gfx_SetPixel(x, y);
            }
            break;
        }
        case OVL_OVL_DARK_OVERLAY:
        case OVL_OVL_BLACK_50: {
            uint16_t y, x;
            gfx_SetColor(COL_BLACK);
            for (y = 0; y < 240; y += 2) {
                for (x = (y & 2) ? 1 : 0; x < 320; x += 2) gfx_SetPixel(x, y);
            }
            break;
        }
        case OVL_OVL_FAKE_EXCEPTION:
            gfx_draw_fake_exception(0);
            break;
        case OVL_OVL_FAKE_EXCEPTION2:
            gfx_draw_fake_exception(1);
            break;
        case OVL_OVL_EXCEPTION_BG:
            gfx_FillScreen(COL_LGRAY);
            break;
        case OVL_OVL_SAYORI_END_TEXT:
            gfx_draw_sayori_end_text();
            break;
        case OVL_OVL_POEM_DISMISS:
            gfx_draw_round_rect(100, 210, 120, 20, COL_TB_FILL, COL_PINK);
            font_draw_str_centered(FONT_SMALL, "[2nd / Enter] Continue", 160, 214, PAL4_TB_DARK);
            break;
        case OVL_OVL_FAKE_SKIP:
            font_draw_str(FONT_SMALL, "Skipping >>", 10, 8, PAL4_DARK_WHITE);
            break;
        case OVL_OVL_PAPER_GLITCH:
            draw_glitch_static_rect(40, 20, 240, 200, 0);
            break;
        case OVL_SPLASH_WARNING:
            gfx_FillScreen(COL_WHITE);
            font_draw_str_centered(FONT_NAME, "This game is not suitable for children", 160, 96, PAL4_MENU_PINK);
            font_draw_str_centered(FONT_NAME, "or those who are easily disturbed.", 160, 114, PAL4_MENU_PINK);
            break;
        case OVL_OVL_SPLASH_GLITCH_M:
            gfx_draw_gui(GUI_MENU_ART_M_GHOST, 110, 40);
            break;
        case OVL_OVL_SPLASH_GLITCH_N:
            gfx_draw_gui(GUI_MENU_ART_N_GHOST, 90, 50);
            break;
        case OVL_OVL_SPLASH_GLITCH_Y:
            gfx_draw_gui(GUI_MENU_ART_Y_GHOST, 95, 45);
            break;
        case OVL_OVL_ROOM_MASK:
        case OVL_OVL_ROOM_MASK2:
        case OVL_OVL_MASK_2:
        case OVL_OVL_MASK_3:
            /* Space classroom window cutout frame */
            gfx_SetColor(COL_BLACK);
            gfx_FillRectangle(0, 0, 320, 14);
            gfx_FillRectangle(0, 226, 320, 14);
            break;
        default:
            break;
    }
}

static void draw_fullscreen_bg_ovl(uint8_t bg_id) {
    gfx_apply_bg_palette(bg_id);
    gfx_decompress_asset((uint16_t)bg_id, &gfx_vbuffer[0][0]);
}

static void draw_pose_anchored(uint16_t pose_id, int16_t ax, int16_t ay, uint8_t is_zoom, uint8_t xf_id) {
    uint16_t aids[MAX_POSE_PIECES];
    uint8_t cnt, i;
    int16_t ox, oy;
    uint16_t min_dx = 999, max_xw = 0, max_yh = 0;

    if (pose_id == 0) return;
    cnt = gfx_get_pose_pieces(pose_id, aids);
    if (!cnt) return;

    for (i = 0; i < cnt; i++) {
        const AssetEntry *ae = gfx_get_asset(aids[i]);
        uint16_t xw = ae->dx + ae->w;
        uint16_t yh = ae->dy + ae->h;
        if (ae->dx < min_dx) min_dx = ae->dx;
        if (xw > max_xw) max_xw = xw;
        if (yh > max_yh) max_yh = yh;
    }

    if (max_xw > 240) {
        ox = 0;
        oy = 0;
    } else if (min_dx == 0 && max_xw < 230) {
        ox = ax - (int16_t)(max_xw / 2);
        oy = ay - (int16_t)max_yh;
    } else if (is_zoom) {
        ox = ax - 240;
        oy = (xf_id == XF_FACE_LOW) ? -45 : -78;
    } else {
        ox = ax - 120;
        oy = ay - 240;
    }

    if (is_zoom && max_xw <= 240) {
        gfx_sprite_t *spr = (gfx_sprite_t *)sprite_buf;
        for (i = 0; i < cnt; i++) {
            const AssetEntry *ae = gfx_get_asset(aids[i]);
            gfx_decompress_asset(aids[i], sprite_buf);
            draw_sprite_2x(spr, ox + (int16_t)ae->dx * 2, oy + (int16_t)ae->dy * 2);
        }
    } else {
        gfx_draw_sprite_chunks(aids, cnt, ox, oy);
    }
}

void gfx_draw_pose_at(uint16_t pose_id, int16_t ax, int16_t ay) {
    draw_pose_anchored(pose_id, ax, ay, 0, XF_CENTER);
}

static void draw_char_slot(const CharSlot *cs) {
    uint8_t is_zoom = 0;
    int16_t ax, ay;
    if (!cs->active || cs->pose_id == 0) return;
    get_transform_anchor(cs->transform_id, &ax, &ay, &is_zoom);
    draw_pose_anchored(cs->pose_id, ax + cs->x_off, ay + cs->y_off, is_zoom, cs->transform_id);
}

static void draw_ovl_slot(const OvlSlot *os) {
    uint16_t aids[MAX_OVL_CHUNKS];
    uint8_t cnt;
    int16_t ox = 0, oy = 0;
    uint8_t id = os->ovl_id;

    if (!os->active || id == 0) return;

    if (id >= OVL_POEM_SPECIAL1 && id <= OVL_POEM_SPECIAL6) {
        draw_fullscreen_bg_ovl((uint8_t)(BG_POEM_SPECIAL1 + (id - OVL_POEM_SPECIAL1)));
        return;
    }
    if (id == OVL_POEM_SPECIAL7A || id == OVL_POEM_SPECIAL7B) {
        draw_fullscreen_bg_ovl(BG_POEM_SPECIAL7A);
        return;
    }
    if (id >= OVL_POEM_SPECIAL8 && id <= OVL_POEM_SPECIAL11) {
        draw_fullscreen_bg_ovl((uint8_t)(BG_POEM_SPECIAL8 + (id - OVL_POEM_SPECIAL8)));
        return;
    }
    if (id == OVL_POEM_END) { draw_fullscreen_bg_ovl(BG_POEM_END); return; }
    if (id == OVL_BG_CLUB_DAY) { draw_fullscreen_bg_ovl(BG_CLUB_DAY); return; }
    if (id == OVL_BG_EYES || id == OVL_BG_EYES_MOVE || id == OVL_OVL_YURI_EYES_BG || id == OVL_OVL_YURIPUPILS) {
        draw_fullscreen_bg_ovl(BG_EYES);
        return;
    }
    if (id == OVL_OVL_ROOM_GLITCH) { draw_fullscreen_bg_ovl(BG_ROOM_GLITCH); return; }
    if (id == OVL_OVL_MONIKA_SCARE) { draw_fullscreen_bg_ovl(BG_MONIKA_SCARE); return; }
    if (id == OVL_OVL_SPLASH_GLITCH) { draw_fullscreen_bg_ovl(BG_SPLASH_GLITCH); return; }
    if (id == OVL_OVL_SPLASH_GLITCH2 || id == OVL_OVL_SPLASH_GLITCH2_BG) {
        draw_fullscreen_bg_ovl(BG_SPLASH_GLITCH2);
        return;
    }
    if (id == OVL_OVL_S_KILL_BG_ZOOM || id == OVL_OVL_S_KILL_BG2_ZOOM) {
        draw_fullscreen_bg_ovl(BG_S_KILL_BG);
        return;
    }

    if (id == OVL_OVL_NOFACE1) {
        /* Tile 85x79 noface1 across entire 320x240 screen */
        cnt = gfx_get_ovl_pieces(id, aids);
        if (cnt) {
            int16_t ty, tx;
            gfx_sprite_t *spr = (gfx_sprite_t *)sprite_buf;
            gfx_decompress_asset(aids[0], sprite_buf);
            for (ty = 0; ty < 240; ty += spr->height) {
                for (tx = 0; tx < 320; tx += spr->width) {
                    gfx_TransparentSprite(spr, tx, ty);
                }
            }
        }
        return;
    }
    if (id == OVL_OVL_NOFACE2) {
        cnt = gfx_get_ovl_pieces(id, aids);
        if (cnt) gfx_draw_sprite_chunks(aids, cnt, 242, 79);
        return;
    }
    if (id == OVL_OVL_N_MOVING_MOUTH) {
        cnt = gfx_get_ovl_pieces(id, aids);
        if (cnt) gfx_draw_sprite_chunks(aids, cnt, 145, 96);
        return;
    }
    if (id == OVL_OVL_NATSUKI_GHOST_BLOOD) {
        cnt = gfx_get_ovl_pieces(id, aids);
        if (cnt) gfx_draw_sprite_chunks(aids, cnt, 145, 102);
        return;
    }
    if (id == OVL_OVL_N_EYE) {
        cnt = gfx_get_ovl_pieces(id, aids);
        if (cnt) gfx_draw_sprite_chunks(aids, cnt, 142, 74);
        return;
    }
    if (id == OVL_OVL_Y_GLITCH_HEAD) {
        cnt = gfx_get_ovl_pieces(id, aids);
        if (cnt) gfx_draw_sprite_chunks(aids, cnt, 127, 22);
        return;
    }
    if (id == OVL_OVL_N_BLACKEYES || id == OVL_OVL_YURI_HALF2 ||
        id == OVL_OVL_MONIKA_BODY_GLITCH1 || id == OVL_OVL_MONIKA_BODY_GLITCH2) {
        cnt = gfx_get_ovl_pieces(id, aids);
        if (cnt) {
            int16_t ax, ay;
            uint8_t zoom = 0;
            get_transform_anchor(os->transform_id, &ax, &ay, &zoom);
            if (id == OVL_OVL_MONIKA_BODY_GLITCH1 || id == OVL_OVL_MONIKA_BODY_GLITCH2) {
                gfx_draw_sprite_chunks(aids, cnt, ax - 80, 0);
            } else {
                gfx_draw_sprite_chunks(aids, cnt, ax - 120, ay - 240);
            }
        }
        return;
    }
    if (id == OVL_OVL_END) {
        cnt = gfx_get_ovl_pieces(id, aids);
        /* gui/end.png was 448x252 scaled; center nicely on 320x240 */
        if (cnt) gfx_draw_sprite_chunks(aids, cnt, -64, -6);
        return;
    }
    if (id == OVL_OVL_S_KILL || id == OVL_OVL_S_KILL2 || id == OVL_OVL_S_KILL_ZOOM || id == OVL_OVL_S_KILL2_ZOOM) {
        cnt = gfx_get_ovl_pieces(id, aids);
        if (cnt) {
            if (id == OVL_OVL_S_KILL_ZOOM || id == OVL_OVL_S_KILL2_ZOOM) {
                gfx_sprite_t *spr = (gfx_sprite_t *)sprite_buf;
                uint8_t i;
                for (i = 0; i < cnt; i++) {
                    const AssetEntry *ae = gfx_get_asset(aids[i]);
                    gfx_decompress_asset(aids[i], sprite_buf);
                    draw_sprite_2x(spr, 75 + (int16_t)(ae->dx - gfx_get_asset(aids[0])->dx) * 2,
                                   -40 + (int16_t)(ae->dy - gfx_get_asset(aids[0])->dy) * 2);
                }
            } else {
                gfx_draw_sprite_chunks(aids, cnt, 110, 8);
            }
        }
        return;
    }
    if (id == OVL_OVL_S_KILL_EARLY) {
        cnt = gfx_get_ovl_pieces(id, aids);
        if (cnt) gfx_draw_sprite_chunks(aids, cnt, 92, 0);
        return;
    }
    if (id == OVL_MENU_ART_M_GHOST) {
        cnt = gfx_get_ovl_pieces(id, aids);
        if (cnt) gfx_draw_sprite_chunks(aids, cnt, 140, 20);
        return;
    }

    cnt = gfx_get_ovl_pieces(id, aids);
    if (cnt > 0) {
        if (os->transform_id == XF_N_CG2_ZOOM) {
            uint8_t i;
            gfx_sprite_t *spr = (gfx_sprite_t *)sprite_buf;
            for (i = 0; i < cnt; i++) {
                const AssetEntry *ae = gfx_get_asset(aids[i]);
                gfx_decompress_asset(aids[i], sprite_buf);
                draw_sprite_2x(spr, (int16_t)ae->dx * 2 - 40, (int16_t)ae->dy * 2 - 20);
            }
        } else {
            gfx_draw_sprite_chunks(aids, cnt, ox, oy);
        }
    } else {
        draw_procedural_ovl(id);
    }
}

void gfx_render_scene(void) {
    typedef struct { uint8_t kind; uint8_t idx; int8_t z; } ZItem;
    ZItem items[4 + MAX_ACTIVE_OVLS];
    uint8_t n = 0, i, j;

    gfx_SetDrawBuffer();

    /* 1. Draw Background directly into 76,800-byte gfx_vbuffer */
    if (g_scene.bg_id == 255) {
        gfx_FillScreen(g_scene.bg_solid_col);
    } else if (g_scene.bg_id == 254) {
        draw_glitch_static_rect(0, 0, 320, 240, 1);
    } else if (g_scene.bg_id < idx_hdr->num_bgs) {
        gfx_apply_bg_palette(g_scene.bg_id);
        gfx_decompress_asset((uint16_t)g_scene.bg_id, &gfx_vbuffer[0][0]);
    } else {
        gfx_FillScreen(COL_BLACK);
    }

    /* 2. Collect active characters and overlays sorted by zorder */
    for (i = 0; i < 4; i++) {
        if (g_scene.chars[i].active) {
            items[n].kind = 0;
            items[n].idx = i;
            items[n].z = g_scene.chars[i].zorder;
            n++;
        }
    }
    for (i = 0; i < MAX_ACTIVE_OVLS; i++) {
        if (g_scene.ovls[i].active) {
            items[n].kind = 1;
            items[n].idx = i;
            items[n].z = g_scene.ovls[i].zorder;
            n++;
        }
    }

    for (i = 1; i < n; i++) {
        ZItem key = items[i];
        j = i;
        while (j > 0 && items[j - 1].z > key.z) {
            items[j] = items[j - 1];
            j--;
        }
        items[j] = key;
    }

    for (i = 0; i < n; i++) {
        if (items[i].kind == 0) {
            draw_char_slot(&g_scene.chars[items[i].idx]);
        } else {
            draw_ovl_slot(&g_scene.ovls[items[i].idx]);
        }
    }

    gfx_SetDrawScreen();
}

void gfx_apply_tear_to_vram(void) {
    uint8_t s;
    if (!g_scene.tear_on) return;
    for (s = 0; s < g_scene.tear_strips; s++) {
        int16_t sy = (int16_t)(s * 240 / g_scene.tear_strips);
        int16_t sh = (int16_t)((s + 1) * 240 / g_scene.tear_strips) - sy;
        int16_t off = (int16_t)g_scene.tear_min + (int16_t)(rand() % (g_scene.tear_max - g_scene.tear_min + 1));
        if (rand() & 1) off = -off;
        if (off > 0 && off < 320) {
            gfx_CopyRectangle(gfx_buffer, gfx_screen, 0, sy, off, sy, 320 - off, sh);
        } else if (off < 0 && -off < 320) {
            gfx_CopyRectangle(gfx_buffer, gfx_screen, -off, sy, 0, sy, 320 + off, sh);
        }
    }
}

void gfx_draw_console(void) {
    uint8_t i;
    if (!g_scene.console_visible) return;
    gfx_SetDrawScreen();
    gfx_SetColor(COL_CONSOLE_BG);
    gfx_FillRectangle(0, 0, 185, 86);
    gfx_SetColor(COL_GRAY);
    gfx_Rectangle(0, 0, 185, 86);
    font_draw_str(FONT_MONO, ">", 4, 4, PAL4_CONSOLE);
    font_draw_str(FONT_MONO, g_scene.console_cmd, 14, 4, PAL4_CONSOLE);
    for (i = 0; i < 3; i++) {
        if (g_scene.console_hist[i][0]) {
            font_draw_str(FONT_MONO, g_scene.console_hist[i], 6, 22 + i * 19, PAL4_CONSOLE);
        }
    }
}

void gfx_restore_from_buffer(void) {
    gfx_SetDrawScreen();
    gfx_BlitBuffer();
    if (g_scene.tear_on) gfx_apply_tear_to_vram();
    if (g_scene.console_visible) gfx_draw_console();
}

void gfx_present_scene(uint8_t trans_id) {
    gfx_render_scene();
    gfx_SetDrawScreen();

    switch (trans_id) {
        case TR_NONE:
            if (g_last_fade_black) {
                gfx_BlitBuffer();
                gfx_palette_fade_in(1);
            } else {
                gfx_BlitBuffer();
            }
            break;

        case TR_DISSOLVE_SCENE_FULL:
        case TR_DISSOLVE_SCENE_HALF: {
            uint8_t fr = (trans_id == TR_DISSOLVE_SCENE_FULL) ? 18 : 12;
            if (!g_last_fade_black) gfx_palette_fade_out(fr);
            gfx_BlitBuffer();
            gfx_palette_fade_in(fr);
            break;
        }

        case TR_TRUEBLACK:
            if (!g_last_fade_black) gfx_palette_fade_out(16);
            gfx_BlitBuffer();
            gfx_palette_set_scale(0);
            g_last_fade_black = 1;
            break;

        case TR_WIPELEFT:
        case TR_WIPELEFT_SCENE: {
            int16_t x;
            if (g_last_fade_black) {
                gfx_BlitBuffer();
                gfx_palette_fade_in(12);
                break;
            }
            for (x = 304; x >= 0; x -= 16) {
                gfx_CopyRectangle(gfx_buffer, gfx_screen, x, 0, x, 0, 16, 240);
                msleep(12);
            }
            break;
        }

        case TR_IMAGE_WIPE_4: {
            int16_t x;
            if (g_last_fade_black) gfx_palette_fade_in(1);
            for (x = 0; x < 320; x += 20) {
                gfx_CopyRectangle(gfx_buffer, gfx_screen, x, 0, x, 0, 20, 240);
                msleep(16);
            }
            break;
        }

        case TR_CLOSE_EYES: {
            int16_t h;
            gfx_SetColor(COL_BLACK);
            for (h = 12; h <= 120; h += 12) {
                gfx_FillRectangle(0, 0, 320, h);
                gfx_FillRectangle(0, 240 - h, 320, h);
                msleep(16);
            }
            gfx_BlitBuffer();
            break;
        }

        case TR_OPEN_EYES: {
            int16_t h;
            gfx_palette_set_scale(255);
            g_last_fade_black = 0;
            for (h = 108; h >= 0; h -= 12) {
                gfx_CopyRectangle(gfx_buffer, gfx_screen, 0, h, 0, h, 320, 240 - 2 * h);
                msleep(16);
            }
            gfx_BlitBuffer();
            break;
        }

        default: {
            /* Fast ordered-line / dither dissolve for characters & CG layers */
            uint8_t pass;
            if (g_last_fade_black) {
                gfx_BlitBuffer();
                gfx_palette_fade_in(8);
                break;
            }
            for (pass = 0; pass < 4; pass++) {
                uint16_t y;
                for (y = pass; y < 240; y += 4) {
                    memcpy(&gfx_vram[y * 320], &gfx_vbuffer[y][0], 320);
                }
                msleep(trans_id == TR_DISSOLVE_SLOW ? 45 : (trans_id == TR_DISSOLVE_MED ? 24 : 14));
            }
            break;
        }
    }

    if (g_scene.tear_on) gfx_apply_tear_to_vram();
    if (g_scene.console_visible) gfx_draw_console();

    /* Complete one-shot hop/dip bounce so characters land cleanly back at ground level */
    {
        uint8_t i, need_land = 0;
        for (i = 0; i < 4; i++) {
            if (g_scene.chars[i].active && g_scene.chars[i].hop_timer) {
                g_scene.chars[i].hop_timer = 0;
                g_scene.chars[i].y_off = 0;
                need_land = 1;
            }
        }
        if (need_land && !g_last_fade_black) {
            msleep(105);
            gfx_render_scene();
            gfx_SetDrawScreen();
            gfx_BlitBuffer();
            if (g_scene.tear_on) gfx_apply_tear_to_vram();
            if (g_scene.console_visible) gfx_draw_console();
        }
    }
}

void gfx_tick_effects(uint8_t frame) {
    if (g_scene.tear_on && (frame & 1)) {
        gfx_BlitLines(gfx_buffer, 0, 174);
        gfx_apply_tear_to_vram();
    }
    if (g_scene.layer_fx == LFX_FLICKER && (frame % 7 == 0)) {
        gfx_palette_set_scale((rand() & 1) ? 180 : 255);
    } else if (g_scene.layer_fx == LFX_HEARTBEAT && (frame % 18 == 0)) {
        gfx_palette_set_scale(215);
        msleep(40);
        gfx_palette_set_scale(255);
    }
}

/* -------------------------------------------------------------------------
 * 2-Bit Proportional Font Renderer
 * Format per font: u8 height, u8 num_glyphs,
 *   num_glyphs * { u8 adv, u8 w, u16 data_off }, pixel bytes...
 * ------------------------------------------------------------------------- */
static const uint8_t *get_font_base(uint8_t font_id) {
    if (font_id >= FONT_COUNT) font_id = FONT_DLG;
    return p_fnt + fnt_hdr->font_offsets[font_id];
}

uint8_t font_get_height(uint8_t font_id) {
    return get_font_base(font_id)[0];
}

static const uint8_t *get_glyph(uint8_t font_id, uint8_t ch, uint8_t *adv, uint8_t *gw, uint8_t *gh) {
    const uint8_t *fb = get_font_base(font_id);
    uint8_t h = fb[0];
    uint8_t n = fb[1];
    uint8_t idx = (ch >= 32) ? (ch - 32) : 0;
    const uint8_t *g;
    if (idx >= n) idx = '?' - 32;
    g = fb + 2 + ((uint16_t)idx * 4);
    *adv = g[0];
    *gw = g[1];
    *gh = h;
    return fb + (g[2] | ((uint16_t)g[3] << 8));
}

uint8_t font_char_width(uint8_t font_id, uint8_t ch) {
    const uint8_t *fb = get_font_base(font_id);
    uint8_t n = fb[1];
    uint8_t idx = (ch >= 32) ? (ch - 32) : 0;
    if (idx >= n) idx = '?' - 32;
    return fb[2 + (uint16_t)idx * 4];
}

uint16_t font_measure_str(uint8_t font_id, const char *s) {
    uint16_t w = 0;
    while (*s && *s != '\n') {
        w += font_char_width(font_id, (uint8_t)*s++);
    }
    return w;
}

void font_draw_char(uint8_t font_id, uint8_t ch, int16_t x, int16_t y, const uint8_t pal4[4]) {
    uint8_t adv, gw, gh, stride, r, c;
    const uint8_t *px;
    if (ch < 32) return;
    px = get_glyph(font_id, ch, &adv, &gw, &gh);
    if (gw == 0) return;
    stride = (uint8_t)((gw + 3) >> 2);
    for (r = 0; r < gh; r++) {
        int16_t py = y + r;
        const uint8_t *row = px + ((uint16_t)r * stride);
        if (py < 0 || py >= 240) continue;
        for (c = 0; c < gw; c++) {
            uint8_t v = (row[c >> 2] >> (6 - ((c & 3) << 1))) & 3;
            if (v) {
                int16_t pxx = x + c;
                if (pxx >= 0 && pxx < 320) {
                    gfx_SetColor(pal4[v]);
                    gfx_SetPixel(pxx, py);
                }
            }
        }
    }
}

void font_draw_str(uint8_t font_id, const char *s, int16_t x, int16_t y, const uint8_t pal4[4]) {
    int16_t cx = x, cy = y;
    uint8_t lh = font_get_height(font_id);
    while (*s) {
        uint8_t ch = (uint8_t)*s++;
        if (ch == '\n') {
            cx = x;
            cy += lh;
        } else {
            font_draw_char(font_id, ch, cx, cy, pal4);
            cx += font_char_width(font_id, ch);
        }
    }
}

void font_draw_str_centered(uint8_t font_id, const char *s, int16_t cx, int16_t y, const uint8_t pal4[4]) {
    uint16_t w = font_measure_str(font_id, s);
    font_draw_str(font_id, s, cx - (int16_t)(w / 2), y, pal4);
}

/* -------------------------------------------------------------------------
 * Authentic DDLC UI Screens & Textbox
 * ------------------------------------------------------------------------- */
void gfx_draw_quickbar(uint8_t skip_on, uint8_t auto_on) {
    static const char *labels[5] = { "Hist", "Skip", "Auto", "Save", "Files" };
    uint8_t i;
    for (i = 0; i < 5; i++) {
        int16_t bx = 8 + (int16_t)i * 62;
        uint8_t act = (i == 1 && skip_on) || (i == 2 && auto_on);
        gfx_SetColor(act ? COL_PINK : COL_DEEP_PINK);
        gfx_FillRectangle(bx, 226, 56, 12);
        gfx_SetColor(COL_WHITE);
        gfx_Rectangle(bx, 226, 56, 12);
        font_draw_str_centered(FONT_SMALL, labels[i], bx + 28, 226, PAL4_DARK_WHITE);
    }
}

void gfx_draw_textbox(uint8_t is_monika, uint8_t is_edited, const char *who_name,
                      uint8_t quick_menu_on, uint8_t skip_on, uint8_t auto_on) {
    uint8_t fill = is_monika ? COL_BLACK : (is_edited ? COL_TB_FILL : COL_TB_FILL);
    uint8_t bord = is_monika ? COL_PINK : COL_TB_BORDER;
    (void)is_edited;

    gfx_SetDrawScreen();
    /* Main rounded dialogue box (y=176..225 on 320x240) */
    gfx_draw_round_rect(8, 174, 304, 52, fill, bord);
    if (!is_monika) {
        /* Subtle DDLC pink polka-dot strip along bottom inside edge */
        int16_t dx;
        gfx_SetColor(COL_TB_BORDER);
        for (dx = 16; dx < 306; dx += 12) {
            gfx_FillRectangle(dx, 220, 2, 2);
            gfx_FillRectangle(dx + 6, 215, 2, 2);
        }
    }

    if (who_name && who_name[0]) {
        uint16_t nw = font_measure_str(FONT_NAME, who_name) + 18;
        if (nw < 64) nw = 64;
        if (nw > 140) nw = 140;
        gfx_draw_round_rect(14, 158, (int16_t)nw, 19,
                            is_monika ? COL_BLACK : COL_PINK,
                            is_monika ? COL_PINK : COL_WHITE);
        font_draw_str_centered(FONT_NAME, who_name, 14 + (int16_t)(nw / 2), 160, PAL4_NB_WHITE);
    }

    if (quick_menu_on) {
        gfx_draw_quickbar(skip_on, auto_on);
    }
}

void gfx_draw_bsod(void) {
    gfx_SetDrawScreen();
    gfx_FillScreen(COL_BSOD_BLUE);
    font_draw_str(FONT_NAME, ":(", 22, 26, PAL4_DARK_WHITE);
    font_draw_str(FONT_SMALL,
        "Your TI-83 Premium CE ran into a problem\nand needs to restart. We're just collecting\nsome error info, and then we'll restart for\nyou.\n\n100% complete\n\nStop code: DOKI_MONIKA_EXCEPTION",
        22, 58, PAL4_DARK_WHITE);
}

void gfx_draw_fake_exception(uint8_t is_two) {
    gfx_FillScreen(COL_LGRAY);
    gfx_SetColor(COL_BLACK);
    gfx_Rectangle(6, 6, 308, 228);
    font_draw_str(FONT_NAME, is_two ? "An exception has occurred." : "I'm sorry, an uncaught exception occurred.", 14, 14, PAL4_MENU_PINK);
    font_draw_str(FONT_MONO,
        is_two
        ? "File \"game/script-ch22.rpy\", line 118\nSee traceback.txt for details.\nEnd of traceback."
        : "File \"game/script-ch21.rpy\", line 662\n  n_name: 'Natsuki'\nNameError: name 'monika' is not defined\n\nPlease close your eyes.",
        14, 42, PAL4_MENU_PINK);
}

void gfx_draw_sayori_end_text(void) {
    gfx_draw_round_rect(26, 20, 268, 42, COL_BLACK, COL_WHITE);
    font_draw_str_centered(FONT_POEM, "Now everyone can be happy.", 160, 32, PAL4_DARK_WHITE);
}
