#ifndef GFX_ENGINE_H
#define GFX_ENGINE_H

#include <stdint.h>
#include "asset_types.h"
#include "vm_opcodes.h"

/* Fixed master palette indices (0..23) matching tools/build_assets.py */
#define COL_TRANSP       0
#define COL_BLACK        1
#define COL_WHITE        2
#define COL_TB_FILL      3
#define COL_TB_BORDER    4
#define COL_PINK         5
#define COL_DEEP_PINK    6
#define COL_DLG_TEXT     7
#define COL_TB_AA_MID    8
#define COL_TB_AA_SOFT   9
#define COL_NB_AA_MID   10
#define COL_NB_AA_SOFT  11
#define COL_CONSOLE_BG  12
#define COL_CONSOLE_GRN 13
#define COL_GRAY        14
#define COL_LGRAY       15
#define COL_BLOOD       16
#define COL_DARK_BLOOD  17
#define COL_BSOD_BLUE   18
#define COL_PAPER       19
#define COL_PAPER_MID   20
#define COL_PAPER_SOFT  21
#define COL_DARK_MID    22
#define COL_DARK_SOFT   23

/* Font glyph style palettes (4 entries: transp, soft, mid, core) */
extern const uint8_t PAL4_TB_DARK[4];
extern const uint8_t PAL4_NB_WHITE[4];
extern const uint8_t PAL4_PAPER_INK[4];
extern const uint8_t PAL4_PAPER_EDITED[4];
extern const uint8_t PAL4_DARK_WHITE[4];
extern const uint8_t PAL4_DARK_RED[4];
extern const uint8_t PAL4_CONSOLE[4];
extern const uint8_t PAL4_MENU_PINK[4];
extern const uint8_t PAL4_MUTED[4];

#define MAX_ACTIVE_OVLS 8

typedef struct {
    uint8_t active;
    uint16_t pose_id;
    uint8_t transform_id;
    int8_t zorder;
    int16_t x_off;
    int16_t y_off;
    uint8_t hop_timer;
} CharSlot;

typedef struct {
    uint8_t active;
    uint8_t ovl_id;
    uint8_t transform_id;
    int8_t zorder;
} OvlSlot;

typedef struct {
    uint8_t bg_id;       /* 255 = solid, 254 = glitch static */
    uint8_t bg_solid_col;
    CharSlot chars[4];   /* 0=sayori, 1=monika, 2=natsuki, 3=yuri */
    OvlSlot ovls[MAX_ACTIVE_OVLS];
    uint8_t tear_on;
    uint8_t tear_strips;
    uint8_t tear_min;
    uint8_t tear_max;
    uint8_t layer_fx;
    uint8_t window_visible;
    uint8_t quick_menu_visible;
    uint8_t style_edited;
    uint8_t style_monika;
    uint8_t style_win_monika;
    uint8_t ac_x2;       /* Yuri Act 2 eye blood alpha level */
    uint8_t console_visible;
    char console_cmd[64];
    char console_hist[3][48];
} SceneState;

extern SceneState g_scene;
extern uint8_t sprite_buf[16384];
extern DdlcIdxHeader *idx_hdr;
extern uint8_t g_last_fade_black;

/* Input helpers using keypadc (returns edge-triggered + repeat helpers) */
void input_poll(void);
uint8_t input_pressed(uint8_t group, uint8_t mask);
uint8_t input_held(uint8_t group, uint8_t mask);
uint8_t input_any_confirm(void);
void input_wait_release(void);
void input_wait_any_key(void);

/* AppVar initialization & Flash pointers */
int gfx_init_appvars(void);
void gfx_refresh_appvar_ptrs(void);
void gfx_restore_after_gc(void);
void gfx_shutdown(void);

const AssetEntry *gfx_get_asset(uint16_t id);
const void *gfx_get_blob_ptr(uint16_t asset_id);
void gfx_decompress_asset(uint16_t asset_id, void *dst);
const uint8_t *gfx_get_script_block_ptr(uint8_t block_id, uint16_t *out_comp_size);
const LabelLoc *gfx_get_label_loc(uint16_t label_id);

uint8_t gfx_get_pose_pieces(uint16_t pose_id, uint16_t *out_aids);
uint8_t gfx_get_ovl_pieces(uint8_t ovl_id, uint16_t *out_aids);
uint8_t gfx_get_gui_pieces(uint8_t gui_id, uint16_t *out_aids);
void gfx_get_poem(uint8_t poem_id, uint8_t *out_author, uint8_t *out_flags,
                  const char **out_title, const char **out_text);
uint16_t gfx_get_poemword_count(void);
void gfx_get_poemword(uint16_t idx, uint8_t *s, uint8_t *n, uint8_t *y, const char **word);

/* Palette & low-level drawing (always draws to active draw buffer, default gfx_screen) */
void gfx_apply_bg_palette(uint8_t bg_id);
void gfx_palette_set_scale(uint8_t scale_0_to_255);
void gfx_palette_fade_out(uint8_t frames);
void gfx_palette_fade_in(uint8_t frames);
void gfx_flash_color(uint8_t col_idx, uint8_t frames);
void gfx_do_invert(uint16_t delay_cs, uint16_t dur_cs);

void gfx_draw_round_rect(int16_t x, int16_t y, int16_t w, int16_t h,
                         uint8_t fill_col, uint8_t border_col);
void gfx_draw_sprite_chunks(const uint16_t *aids, uint8_t count, int16_t ox, int16_t oy);
void gfx_draw_gui(uint8_t gui_id, int16_t x, int16_t y);
void gfx_draw_gui_offset(uint8_t gui_id, int16_t ox, int16_t oy);
void gfx_draw_pose_at(uint16_t pose_id, int16_t ax, int16_t ay);

/* Scene composition (to gfx_vbuffer) & transitions (to gfx_vram) */
void gfx_scene_reset(void);
void gfx_scene_set_char(uint8_t ch_id, uint16_t pose_id, uint8_t xf, int8_t zorder);
void gfx_scene_hide_char(uint8_t ch_id, uint8_t xf);
void gfx_scene_show_ovl(uint8_t ovl_id, uint8_t xf, int8_t zorder);
void gfx_scene_hide_ovl(uint8_t ovl_id);
void gfx_render_scene(void);
void gfx_present_scene(uint8_t trans_id);
void gfx_restore_from_buffer(void);
void gfx_apply_tear_to_vram(void);
void gfx_draw_console(void);
void gfx_tick_effects(uint8_t frame);

/* Text & Dialogue Box */
uint8_t font_get_height(uint8_t font_id);
uint8_t font_char_width(uint8_t font_id, uint8_t ch);
uint16_t font_measure_str(uint8_t font_id, const char *s);
void font_draw_char(uint8_t font_id, uint8_t ch, int16_t x, int16_t y, const uint8_t pal4[4]);
void font_draw_str(uint8_t font_id, const char *s, int16_t x, int16_t y, const uint8_t pal4[4]);
void font_draw_str_centered(uint8_t font_id, const char *s, int16_t cx, int16_t y, const uint8_t pal4[4]);

void gfx_draw_textbox(uint8_t is_monika, uint8_t is_edited, const char *who_name,
                      uint8_t quick_menu_on, uint8_t skip_on, uint8_t auto_on);
void gfx_draw_quickbar(uint8_t skip_on, uint8_t auto_on);
void gfx_draw_bsod(void);
void gfx_draw_fake_exception(uint8_t is_two);
void gfx_draw_sayori_end_text(void);

#endif
