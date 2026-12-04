#ifndef VM_OPCODES_H
#define VM_OPCODES_H

#include <stdint.h>

/* =========================================================================
 * DDLC-CE Bytecode Opcodes & Engine IDs
 * ========================================================================= */

enum {
    OP_NOP = 0,
    OP_END,               /* end execution / return to menu */
    OP_RET,               /* return from call */
    OP_JMP_LOCAL,         /* u16 offset within current block */
    OP_JZ_LOCAL,          /* [expr...] u16 offset if false */
    OP_JNZ_LOCAL,         /* [expr...] u16 offset if true */
    OP_CALL_LBL,          /* u16 label_id */
    OP_JUMP_LBL,          /* u16 label_id */
    OP_CALL_EXPR,         /* u8 dyn_id */
    OP_JUMP_EXPR,         /* u8 dyn_id */

    OP_SET_VAR,           /* u8 var_id, [expr...] */
    OP_ADD_VAR,           /* u8 var_id, [expr...] */
    OP_SET_ARR,           /* u8 arr_id, [idx_expr...], [val_expr...] */
    OP_SET_STR,           /* u8 str_id, u8 mode (0=inline str, 1=var_copy, 2=glitch_fixed), ... */

    OP_SAY,               /* u8 who_id, u8 flags, cstr text */
    OP_MENU,              /* u8 flags, u8 count, { u8 has_cond, [expr...], u16 target_off, cstr text } * count */
    OP_DIALOG,            /* u8 is_confirm, u16 false_off, cstr text */

    OP_SCENE,             /* u8 bg_id (or 255=solid color index in u8 arg), u8 solid_col */
    OP_SHOW_CHAR,         /* u8 ch_id, u16 pose_id, u8 transform_id, int8_t zorder */
    OP_HIDE_CHAR,         /* u8 ch_id, u8 transform_id */
    OP_SHOW_OVL,          /* u8 ovl_id, u8 transform_id, int8_t zorder */
    OP_HIDE_OVL,          /* u8 ovl_id */
    OP_WITH,              /* u8 trans_id */
    OP_SHOWLAYER,         /* u8 layer_fx_id */

    OP_PAUSE,             /* u16 centisec (0 = wait for key) */
    OP_WINDOW,            /* u8 mode (0=hide, 1=show, 2=auto) */
    OP_TEAR,              /* u8 on, u8 strips, u8 min_off, u8 max_off */
    OP_INVERT,            /* u16 delay_cs, u16 dur_cs */

    OP_SHOWPOEM,          /* u8 poem_id, u8 paper_id, u16 pose_id, u8 flags */
    OP_POEMGAME,          /* u8 transition */
    OP_CONSOLE,           /* u8 mode (0=update, 1=update_old, 2=hide, 3=clear), cstr cmd, cstr hist */
    OP_HISTORY,           /* u8 op (0=pop, 1=replace_last, 2=pop37, 3=yuri2_flood, 4=clear), [cstr] */
    OP_FILE_OP,           /* u8 op (0=del_chr, 1=rest_chr, 2=rest_all, 3=rest_rel, 4=write_file, 5=del_file, 6=del_saves), u8 arg */
    OP_GLITCHTEXT,        /* u8 dst_str_id, u8 min_len, u8 max_len */
    OP_CH30_PICK_TOPIC,   /* picks random unseen topic -> persistent.current_monikatopic */
    OP_BGM,               /* u8 track_id */
    OP_SFX,               /* u8 sfx_id */
    OP_SPECIAL            /* u8 spec_id */
};

/* Dynamic Call/Jump IDs */
enum {
    DYN_NEXTSCENE = 0,
    DYN_CH30_TOPIC,
    DYN_CH30_RELOAD,
    DYN_CH4_EXCLUSIVE,
    DYN_SPECIAL_POEM_0,
    DYN_SPECIAL_POEM_1,
    DYN_SPECIAL_POEM_2,
    DYN_AUTOLOAD
};

/* Expression Bytecodes (stack machine, 16-bit signed ints & string IDs) */
enum {
    EX_END = 0,
    EX_CONST_I16,         /* int16_t val */
    EX_VAR,               /* u8 var_id */
    EX_ARR,               /* u8 arr_id, [idx expr...] */
    EX_STR_EQ_LIT,        /* u8 str_id, cstr lit */
    EX_STR_NE_LIT,        /* u8 str_id, cstr lit */
    EX_STR_EMPTY,         /* u8 str_id */
    EX_ARR_STR_EQ,        /* u8 arr_id, u8 idx, cstr lit */
    EX_ARR_STR_NE,        /* u8 arr_id, u8 idx, cstr lit */
    EX_RAND_INT,          /* int16_t lo, int16_t hi */
    EX_HAS_FILE,          /* u8 file_id */
    EX_ALL_CLEAR,         /* true if all persistent.clear[0..9] */
    EX_NOT,
    EX_AND,
    EX_OR,
    EX_EQ,
    EX_NE,
    EX_LT,
    EX_LE,
    EX_GT,
    EX_GE,
    EX_ADD,
    EX_SUB,
    EX_IS_BGM,            /* u8 track_id */
    EX_IS_BGM_PLAYING,    /* bool */
    EX_CH30_MONIKA_MISSING,
    EX_TOPICS_EMPTY,
    EX_ALWAYS_FALSE,      /* e.g. config.developer, renpy.macintosh, stream_list */
    EX_ALWAYS_TRUE
};

/* Integer Variables */
enum {
    V_PLAYTHROUGH = 0,
    V_CHAPTER,
    V_FIRST_RUN,
    V_ANTICHEAT,
    V_P_ANTICHEAT,
    V_YURI_KILL,
    V_SEEN_EYES,
    V_SEEN_STICKER,
    V_GHOST_MENU,
    V_SEEN_GHOST_MENU,
    V_SEEN_EYES_CH,
    V_CLEARALL,
    V_FIRST_LOAD,
    V_FIRST_POEM,
    V_SEEN_COLORS_POEM,
    V_MONIKA_BACK,
    V_MONIKA_RELOAD,
    V_MONIKA_KILL,
    V_CURRENT_TOPIC,
    V_TRIED_SKIP,
    V_DELETED_SAVES,
    V_IN_SAYORI_KILL,
    V_IN_YURI_KILL,
    V_ALLOW_SKIPPING,
    V_QUICK_MENU,
    V_FAINT_EFFECT,
    V_N_APPEAL,
    V_S_APPEAL,
    V_Y_APPEAL,
    V_M_APPEAL,
    V_POEMSREAD,
    V_N_EXCL_WATCHED,
    V_Y_EXCL_WATCHED,
    V_Y_GAVE,
    V_Y_RANAWAY,
    V_N_READPOEM,
    V_S_READPOEM,
    V_Y_READPOEM,
    V_M_READPOEM,
    V_N_READ3,
    V_Y_READ3,
    V_N_POEMEARLY,
    V_HELP_SAYORI,
    V_HELP_MONIKA,
    V_SAYORI_CONFESS,
    V_NATSUKI_23,
    V_SKIP_POEM,
    V_SKIP_TRANSITION,
    V_AC_X2,              /* Yuri Act 2 eye alpha numerator * 2 (0..80) */
    V_AD,
    V_MENU_CLICKED,
    V_WAITTIME,
    V_S_KILL_EARLY,
    V_STYLE_EDITED,
    V_STYLE_MONIKA,
    V_STYLE_WIN_MONIKA,
    V_RET_VAL,            /* _return */
    V_PAUSE_LEN,          /* pause_length (centisec) */
    V_COUNT
};

/* Array Variables */
enum {
    ARR_N_POEMAPPEAL = 0, /* [3] */
    ARR_S_POEMAPPEAL,     /* [3] */
    ARR_Y_POEMAPPEAL,     /* [3] */
    ARR_M_POEMAPPEAL,     /* [3] */
    ARR_POEMWINNER,       /* [3] string IDs: "sayori","natsuki","yuri" */
    ARR_SPECIAL_POEMS,    /* [3] 1..11 */
    ARR_CLEAR             /* [10] */
};

/* String Variables */
enum {
    STR_PLAYER = 0,
    STR_S_NAME,
    STR_M_NAME,
    STR_N_NAME,
    STR_Y_NAME,
    STR_CH1_CHOICE,
    STR_CH2_WINNER,
    STR_CH4_SCENE,
    STR_CH4_NAME,
    STR_NEXTSCENE,
    STR_POEMOPINION,
    STR_PT,
    STR_GTEXT,
    STR_NTEXT,
    STR_MENUTEXT,
    STR_SPLASH_MSG,
    STR_UNFAIRTO,
    STR_CURRENTNAME,
    STR_MADECHOICE,
    STR_AUTOLOAD,
    STR_COUNT
};

/* Characters */
enum {
    CH_NARRATOR = 0,
    CH_MC,
    CH_SAYORI,
    CH_MONIKA,
    CH_NATSUKI,
    CH_YURI,
    CH_NY,
    CH_COUNT
};

/* Say Flags */
#define SAY_FLAG_FAST    0x01
#define SAY_FLAG_NW      0x02
#define SAY_FLAG_EDITED  0x04
#define SAY_FLAG_MONIKA  0x08

/* Virtual Files IDs */
enum {
    VFILE_MONIKA_CHR = 0,
    VFILE_SAYORI_CHR,
    VFILE_NATSUKI_CHR,
    VFILE_YURI_CHR,
    VFILE_HXPPY,
    VFILE_CAN_YOU_HEAR_ME,
    VFILE_IIII,
    VFILE_WEEKEND,
    VFILE_FIRSTRUN,
    VFILE_COUNT
};

/* Transitions */
enum {
    TR_NONE = 0,
    TR_DISSOLVE_FAST,     /* 0.25s */
    TR_DISSOLVE_MED,      /* 0.5-0.75s */
    TR_DISSOLVE_SLOW,     /* 1.0-2.0s */
    TR_DISSOLVE_SCENE_FULL,
    TR_DISSOLVE_SCENE_HALF,
    TR_WIPELEFT,
    TR_WIPELEFT_SCENE,
    TR_TRUEBLACK,
    TR_CLOSE_EYES,
    TR_OPEN_EYES,
    TR_IMAGE_WIPE_4
};

/* Transforms / Positions */
enum {
    XF_T11 = 0, XF_T21, XF_T22, XF_T31, XF_T32, XF_T33, XF_T41, XF_T42, XF_T43, XF_T44,
    XF_F11, XF_F21, XF_F22, XF_F31, XF_F32, XF_F33, XF_F41, XF_F42, XF_F43, XF_F44,
    XF_I11, XF_I21, XF_I22, XF_I31, XF_I32, XF_I33, XF_I41, XF_I42, XF_I43, XF_I44,
    XF_S11, XF_S21, XF_S22, XF_S31, XF_S32, XF_S33, XF_S41, XF_S42, XF_S43, XF_S44,
    XF_H11, XF_H21, XF_H22, XF_H31, XF_H32, XF_H33, XF_H41, XF_H42, XF_H43, XF_H44,
    XF_HF11, XF_HF21, XF_HF22, XF_HF31, XF_HF32, XF_HF33, XF_HF41, XF_HF42, XF_HF43, XF_HF44,
    XF_D11, XF_D21, XF_D22, XF_D31, XF_D32, XF_D33, XF_D41, XF_D42, XF_D43, XF_D44,
    XF_L11, XF_L21, XF_L22, XF_L31, XF_L32, XF_L33, XF_L41, XF_L42, XF_L43, XF_L44,
    XF_THIDE, XF_LHIDE, XF_FACE, XF_FACE_LOW, XF_SINK, XF_HOP, XF_DIP, XF_PANIC,
    XF_CGFADE, XF_WIGGLE, XF_WIGGLE_LOOP, XF_N_CG2_ZOOM,
    XF_CENTER,
    XF_KEEP = 0xFF
};

/* Layer Effects */
enum {
    LFX_NONE = 0,
    LFX_TILT_SLOW,
    LFX_FLICKER,
    LFX_DIZZY,
    LFX_REWIND,
    LFX_HEARTBEAT,
    LFX_POUND_1,
    LFX_POUND_2,
    LFX_MSCARE_ZOOM,
    LFX_MENU_ZOOM
};

/* Special Actions */
enum {
    SPEC_SAVE_PERSISTENT = 0,
    SPEC_RESTART_SPLASH,
    SPEC_QUIT,
    SPEC_REPORT_EXC,
    SPEC_INIT_SPECIAL_POEMS,
    SPEC_ANTICHEAT_CHECK,
    SPEC_ANTICHEAT_FAIL,
    SPEC_CH30_RELOAD_CHECK,
    SPEC_CH30_NOSKIP_HOOK,
    SPEC_YURIKILL_RELOAD_BUMP,
    SPEC_MENU_CLICK,
    SPEC_POEM_INIT_SPLASH,
    SPEC_RESET_ALL_DATA,
    SPEC_STOP_SKIP,
    SPEC_S_KILL_EARLY_SCREEN,
    SPEC_FAKE_EXCEPTION,
    SPEC_SHOW_END_CARD,
    SPEC_ACT4_CREDITS,
    SPEC_PLAYTHROUGH4_CHECK
};

#endif
