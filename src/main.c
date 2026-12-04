#include "gfx_engine.h"
#include "vm.h"
#include "minigames.h"
#include "script_ids.h"

#include <graphx.h>
#include <fileioc.h>
#include <sys/rtc.h>
#include <sys/timers.h>
#include <string.h>
#include <stdlib.h>

static void run_first_launch_setup(void) {
    int16_t agreed = 0;

    gfx_SetDrawBuffer();
    gfx_apply_bg_palette(BG_SPLASH);
    gfx_decompress_asset(BG_SPLASH, &gfx_vbuffer[0][0]);
    gfx_SetDrawScreen();
    gfx_BlitBuffer();
    gfx_palette_fade_in(14);
    msleep(1200);
    gfx_palette_fade_out(14);

    /* Content warning / Terms of Service (tos + tos2) */
    gfx_SetDrawBuffer();
    gfx_apply_bg_palette(BG_TOS);
    gfx_decompress_asset(BG_TOS, &gfx_vbuffer[0][0]);
    gfx_SetDrawScreen();
    gfx_BlitBuffer();
    gfx_palette_fade_in(14);
    input_wait_any_key();

    gfx_SetDrawBuffer();
    gfx_apply_bg_palette(BG_TOS2);
    gfx_decompress_asset(BG_TOS2, &gfx_vbuffer[0][0]);
    gfx_SetDrawScreen();
    gfx_BlitBuffer();
    input_wait_any_key();

    ui_show_dialog(1,
        "By playing Doki Doki Literature Club,\nyou agree that you are at least 13 years\nof age and consent to psychological horror.",
        &agreed);
    if (!agreed) {
        return;
    }

    ui_show_name_entry(g_save.playername, 12);
    g_save.first_run = 1;
    vm_restore_all_characters();
    vm_save_persistent();
}

static uint8_t handle_postcredits_boot(void) {
    uint8_t i, all_clear = 1;
    int16_t reset_it = 0;
    for (i = 0; i < 10; i++) {
        if (!g_save.clear[i]) { all_clear = 0; break; }
    }
    gfx_SetDrawBuffer();
    gfx_apply_bg_palette(all_clear ? BG_POEM_END_CLEARALL : BG_POEM_END);
    gfx_decompress_asset(all_clear ? BG_POEM_END_CLEARALL : BG_POEM_END, &gfx_vbuffer[0][0]);
    gfx_SetDrawScreen();
    gfx_BlitBuffer();
    gfx_palette_fade_in(16);
    input_wait_any_key();

    ui_show_dialog(1,
        "There is nothing left to play.\nReset persistent data to start over?",
        &reset_it);
    if (reset_it) {
        vm_reset_all_data();
        return 1;
    }
    return 0;
}

int main(void) {
    srand(rtc_Time());
    ti_SetGCBehavior(gfx_End, gfx_restore_after_gc);

    if (gfx_init_appvars() < 0) {
        return 1;
    }
    vm_load_persistent();

    while (1) {
        if (!g_save.first_run) {
            run_first_launch_setup();
            if (!g_save.first_run) break;
        }

        if (strcmp(g_save.autoload, "postcredits_loop") == 0) {
            if (handle_postcredits_boot()) {
                continue;
            }
            break;
        }

        /* Run DDLC startup splashscreen / autoload / yuri_kill / ch30_main */
        gfx_scene_reset();
        g_last_fade_black = 0;
        vm_start_at_label(LBL_splashscreen);
        vm_run();

        if (g_vm.restart_splash) {
            continue;
        }

        /* Enter Main Menu Loop */
        while (1) {
            uint8_t slot = 0;
            uint8_t act = ui_main_menu(g_save.playthrough == 4, &slot);

            if (act == MENU_ACTION_QUIT) {
                goto clean_exit;
            } else if (act == MENU_ACTION_RESET) {
                break;
            } else if (act == MENU_ACTION_LOAD_SLOT) {
                if (vm_load_slot(slot) == 0) {
                    vm_run();
                    if (g_vm.restart_splash) break;
                    if (strcmp(g_save.autoload, "postcredits_loop") == 0) break;
                }
            } else {
                gfx_scene_reset();
                g_last_fade_black = 0;
                if (g_save.playthrough == 3) {
                    vm_start_at_label(LBL_ch30_main);
                } else {
                    vm_start_at_label(LBL_start);
                }
                vm_run();
                if (g_vm.restart_splash) break;
                if (strcmp(g_save.autoload, "postcredits_loop") == 0) break;
            }
        }
    }

clean_exit:
    gfx_shutdown();
    return 0;
}
