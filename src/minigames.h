#ifndef MINIGAMES_H
#define MINIGAMES_H

#include <stdint.h>

enum {
    MENU_ACTION_NEW_GAME = 0,
    MENU_ACTION_LOAD_SLOT,
    MENU_ACTION_QUIT,
    MENU_ACTION_RESET
};

void ui_show_name_entry(char *out_name, uint8_t max_len);
uint8_t ui_main_menu(uint8_t is_postcredits, uint8_t *out_loaded_slot);
void ui_poem_game(uint8_t transition);
void ui_show_poem(uint8_t poem_id, uint8_t paper_id, uint16_t pose_id, uint8_t flags);
void ui_show_dialog(uint8_t is_confirm, const char *text, int16_t *out_ret);
void ui_pause_menu(uint8_t *out_quit_to_menu);
void ui_history_viewer(void);
uint8_t ui_virtual_files(uint8_t allow_delete_effects);
void ui_act4_credits(void);
void ui_sayori_kill_early_screen(void);

#endif
