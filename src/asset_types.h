#ifndef ASSET_TYPES_H
#define ASSET_TYPES_H

#include <stdint.h>

#define MAX_GFX_APPVARS 48
#define MAX_SCR_APPVARS 8
#define MAX_OVL_CHUNKS  12
#define MAX_POSE_PIECES 12

typedef struct __attribute__((packed)) {
    char magic[4];       /* "DIDX" */
    uint16_t num_assets;
    uint16_t num_poses;
    uint16_t num_ovls;
    uint16_t num_labels;
    uint16_t num_blocks;
    uint16_t num_poems;
    uint16_t num_poemwords;
    uint16_t num_bgs;
    uint8_t num_gfx_appvars;
    uint8_t num_scr_appvars;
} DdlcIdxHeader;

typedef struct __attribute__((packed)) {
    uint8_t appvar_idx;
    uint8_t flags;       /* bit0 = is_zx0 */
    uint16_t offset;
    uint16_t comp_size;
    uint8_t w;           /* 0 for 320x240 BG (w=320) */
    uint8_t h;
    uint16_t dx;
    uint16_t dy;
} AssetEntry; /* 12 bytes */

typedef struct __attribute__((packed)) {
    uint8_t scr_appvar_idx;
    uint8_t flags;
    uint16_t offset;
    uint16_t comp_size;
} ScriptBlockEntry; /* 6 bytes */

typedef struct __attribute__((packed)) {
    uint8_t block_id;
    uint16_t offset;
} LabelLoc; /* 3 bytes */

/* DDLCFNT header: 7 x uint32_t offsets into DDLCFNT data */
typedef struct __attribute__((packed)) {
    char magic[4];       /* "DFNT" */
    uint16_t font_offsets[7];
} DdlcFontHeader;

/* DDLCMET header: offsets into DDLCMET data */
typedef struct __attribute__((packed)) {
    char magic[4];       /* "DMET" */
    uint16_t pose_offsets_off;  /* num_poses * uint16_t -> count + asset_id[count] */
    uint16_t ovl_offsets_off;   /* num_ovls * uint16_t -> count + asset_id[count] */
    uint16_t poem_offsets_off;  /* num_poems * uint16_t -> author(1), flags(1), title\0, text\0 */
    uint16_t poemwords_off;     /* count(u16) + [s(u8), n(u8), y(u8), word\0]... */
    uint16_t gui_offsets_off;   /* num_gui(u16) + gui_idx offsets -> count + asset_id[count] */
} DdlcMetHeader;

enum {
    FONT_DLG = 0,
    FONT_DLG_I,
    FONT_NAME,
    FONT_SMALL,
    FONT_POEM,
    FONT_EDITED,
    FONT_MONO,
    FONT_COUNT
};

enum {
    GUI_LOGO = 0,
    GUI_END,
    GUI_MENU_ART_M,
    GUI_MENU_ART_M_GHOST,
    GUI_MENU_ART_N,
    GUI_MENU_ART_N_GHOST,
    GUI_MENU_ART_S,
    GUI_MENU_ART_S_BREAK,
    GUI_MENU_ART_S_GHOST,
    GUI_MENU_ART_Y,
    GUI_MENU_ART_Y_GHOST,
    GUI_S_STICKER_1,
    GUI_S_STICKER_2,
    GUI_N_STICKER_1,
    GUI_N_STICKER_2,
    GUI_Y_STICKER_1,
    GUI_Y_STICKER_2,
    GUI_Y_STICKER_CUT_1,
    GUI_Y_STICKER_CUT_2,
    GUI_Y_STICKER_2G,
    GUI_Y_STICKER_1_BROKEN,
    GUI_M_STICKER_1,
    GUI_M_STICKER_2,
    GUI_S_KILL,
    GUI_S_KILL2,
    GUI_S_KILL_EARLY,
    GUI_BLOOD_DROP,
    GUI_COUNT
};

#endif
