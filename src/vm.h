#ifndef VM_H
#define VM_H

#include <stdint.h>
#include "vm_opcodes.h"
#include "gfx_engine.h"

#define SAVE_APPVAR_NAME "DDLCSAVE"
#define SAVE_MAGIC "DSAV"
#define SAVE_VERSION 1

#define CALL_STACK_MAX 12
#define HIST_CAP 40

typedef struct __attribute__((packed)) {
    uint8_t block_id;
    uint16_t offset;
} CallFrame;

typedef struct __attribute__((packed)) {
    uint8_t used;
    int16_t anticheat;
    uint8_t playthrough;
    uint8_t chapter;
    uint8_t block_id;
    uint16_t pc_offset;
    uint8_t sp;
    CallFrame call_stack[CALL_STACK_MAX];
    int16_t vars[V_COUNT];
    int16_t arrays[5][3]; /* N/S/Y/M_POEMAPPEAL, POEMWINNER */
    char str_vars[8][20]; /* ch1_choice, ch2_winner, ch4_scene, ch4_name, nextscene, poemopinion, pt, unfairto */
    uint8_t bg_id;
    uint8_t bg_solid_col;
    uint8_t layer_fx;
    uint8_t style_edited;
    uint8_t style_monika;
    uint8_t style_win_monika;
    uint8_t bgm_track;
    struct {
        uint8_t active;
        uint16_t pose_id;
        uint8_t transform_id;
        int8_t zorder;
    } chars[4];
    struct {
        uint8_t active;
        uint8_t ovl_id;
        uint8_t transform_id;
        int8_t zorder;
    } ovls[MAX_ACTIVE_OVLS];
} SaveSlot;

typedef struct __attribute__((packed)) {
    char magic[4];
    uint8_t version;
    uint8_t playthrough;
    uint8_t first_run;
    char playername[16];
    int16_t anticheat;
    int16_t yuri_kill;
    uint8_t seen_eyes;
    uint8_t seen_sticker;
    uint8_t ghost_menu;
    uint8_t seen_ghost_menu;
    uint8_t clearall;
    uint8_t first_load;
    uint8_t first_poem;
    uint8_t seen_colors_poem;
    uint8_t monika_back;
    uint8_t monika_reload;
    uint8_t monika_kill;
    uint8_t current_topic;
    uint8_t tried_skip;
    uint8_t deleted_saves;
    uint8_t clear[10];
    uint8_t special_poems[3];
    char autoload[24];
    uint8_t monika_topics_seen[8];
    uint8_t vfiles_present[VFILE_COUNT];
    SaveSlot slots[3];
} DdlcSaveFile;

typedef struct {
    uint8_t running;
    uint8_t quit_to_menu;
    uint8_t restart_splash;
    uint8_t block_id;
    uint16_t pc;
    uint8_t sp;
    CallFrame call_stack[CALL_STACK_MAX];
    int16_t vars[V_COUNT];
    int16_t arrays[5][3];
    char str_vars[STR_COUNT][96];
    uint8_t bgm_track;
    uint8_t sfx_id;
    uint8_t skip_mode;
    uint8_t auto_mode;
    uint8_t pending_trans;
} VmState;

typedef struct {
    char who[16];
    char text[96];
} HistEntry;

extern DdlcSaveFile g_save;
extern VmState g_vm;
extern HistEntry g_hist[HIST_CAP];
extern uint8_t g_hist_head;
extern uint8_t g_hist_count;
extern uint8_t script_buf[16384];

/* Persistent & Save management */
void vm_init_defaults(void);
void vm_load_persistent(void);
void vm_save_persistent(void);
void vm_reset_all_data(void);
int  vm_save_slot(uint8_t slot);
int  vm_load_slot(uint8_t slot);
void vm_delete_all_saves(void);

/* Virtual Character & Creepy Files */
void vm_restore_relevant_characters(void);
void vm_restore_all_characters(void);
void vm_file_op(uint8_t op, uint8_t arg);

/* Execution */
void vm_sync_from_persistent(void);
void vm_sync_to_persistent(void);
void vm_start_at_label(uint16_t lbl_id);
void vm_run(void);

/* Text & History helpers */
void vm_expand_text(const char *raw, char *out, uint16_t out_sz);
void vm_push_history(const char *who, const char *raw_expanded);
const char *vm_get_char_name(uint8_t ch_id);

#endif
