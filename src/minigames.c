#include "minigames.h"
#include "gfx_engine.h"
#include "vm.h"
#include "script_ids.h"

#include <graphx.h>
#include <keypadc.h>
#include <sys/timers.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

/* -------------------------------------------------------------------------
 * Shared Modal Dialog Box (OK / Yes-No)
 * ------------------------------------------------------------------------- */
void ui_show_dialog(uint8_t is_confirm, const char *text, int16_t *out_ret) {
    uint8_t sel = 0;
    char lines[6][48];
    uint8_t nlines = 0;
    const char *p = text;

    while (*p && nlines < 6) {
        uint8_t li = 0;
        while (*p && *p != '\n' && li < 42) {
            if (*p == ' ' && li > 30) { p++; break; }
            lines[nlines][li++] = *p++;
        }
        if (*p == '\n') p++;
        lines[nlines][li] = 0;
        nlines++;
    }

    while (1) {
        int16_t bh = 58 + (int16_t)nlines * 14;
        int16_t by = 120 - bh / 2;
        uint8_t i;

        gfx_restore_from_buffer();
        gfx_SetDrawScreen();
        gfx_draw_round_rect(28, by, 264, bh, COL_TB_FILL, COL_PINK);
        for (i = 0; i < nlines; i++) {
            font_draw_str_centered(FONT_DLG, lines[i], 160, by + 12 + i * 14, PAL4_TB_DARK);
        }

        if (is_confirm) {
            gfx_draw_round_rect(64, by + bh - 28, 76, 20,
                                sel == 0 ? COL_TB_BORDER : COL_WHITE, COL_PINK);
            font_draw_str_centered(FONT_NAME, "Yes", 102, by + bh - 26, PAL4_TB_DARK);

            gfx_draw_round_rect(180, by + bh - 28, 76, 20,
                                sel == 1 ? COL_TB_BORDER : COL_WHITE, COL_PINK);
            font_draw_str_centered(FONT_NAME, "No", 218, by + bh - 26, PAL4_TB_DARK);
        } else {
            gfx_draw_round_rect(120, by + bh - 28, 80, 20, COL_TB_BORDER, COL_PINK);
            font_draw_str_centered(FONT_NAME, "OK", 160, by + bh - 26, PAL4_TB_DARK);
        }

        input_wait_release();
        while (1) {
            input_poll();
            if (is_confirm && (input_pressed(7, kb_Left) || input_pressed(7, kb_Right))) {
                sel ^= 1;
                break;
            }
            if (input_any_confirm()) {
                if (out_ret) *out_ret = is_confirm ? (sel == 0 ? 1 : 0) : 1;
                return;
            }
            if (is_confirm && input_pressed(6, kb_Clear)) {
                if (out_ret) *out_ret = 0;
                return;
            }
            msleep(16);
        }
    }
}

/* -------------------------------------------------------------------------
 * Player Name Entry Screen (On-Calc ABC Grid)
 * ------------------------------------------------------------------------- */
void ui_show_name_entry(char *out_name, uint8_t max_len) {
    static const char *const ROWS_UP[4] = {
        "ABCDEFGHIJ",
        "KLMNOPQRST",
        "UVWXYZ0123",
        "456789_- !"
    };
    static const char *const ROWS_LO[4] = {
        "abcdefghij",
        "klmnopqrst",
        "uvwxyz0123",
        "456789_- !"
    };
    uint8_t cur_r = 0, cur_c = 0, upper = 1;
    uint8_t len = (uint8_t)strlen(out_name);
    if (len > max_len) { len = max_len; out_name[len] = 0; }

    gfx_SetDrawBuffer();
    gfx_apply_bg_palette(BG_MENU_BG);
    gfx_decompress_asset(BG_MENU_BG, &gfx_vbuffer[0][0]);
    gfx_SetDrawScreen();
    gfx_BlitBuffer();

    while (1) {
        uint8_t r, c;
        gfx_BlitBuffer();
        gfx_draw_round_rect(22, 20, 276, 202, COL_TB_FILL, COL_PINK);
        font_draw_str_centered(FONT_NAME, "Please enter your name", 160, 28, PAL4_MENU_PINK);

        /* Input box */
        gfx_draw_round_rect(54, 50, 212, 22, COL_WHITE, COL_DEEP_PINK);
        font_draw_str_centered(FONT_NAME, out_name[0] ? out_name : "_", 160, 53, PAL4_TB_DARK);

        /* Character grid (10x4 + bottom OK/Shift/Del row) */
        for (r = 0; r < 4; r++) {
            const char *row = upper ? ROWS_UP[r] : ROWS_LO[r];
            for (c = 0; c < 10; c++) {
                int16_t kx = 36 + (int16_t)c * 25;
                int16_t ky = 82 + (int16_t)r * 24;
                uint8_t act = (r == cur_r && c == cur_c);
                char chs[2];
                chs[0] = row[c]; chs[1] = 0;
                gfx_draw_round_rect(kx, ky, 22, 20, act ? COL_PINK : COL_WHITE,
                                    act ? COL_DEEP_PINK : COL_TB_BORDER);
                font_draw_str_centered(FONT_DLG, chs, kx + 11, ky + 3,
                                       act ? PAL4_DARK_WHITE : PAL4_TB_DARK);
            }
        }

        /* Row 4: Shift, Backspace, OK */
        {
            const char *btns[3] = { upper ? "abc" : "ABC", "Del", "OK" };
            int16_t bxs[3] = { 36, 118, 200 };
            for (c = 0; c < 3; c++) {
                uint8_t act = (cur_r == 4 && (cur_c / 4 == c || (c == 2 && cur_c >= 6)));
                gfx_draw_round_rect(bxs[c], 182, 84, 24,
                                    act ? COL_PINK : (c == 2 ? COL_TB_BORDER : COL_WHITE),
                                    COL_DEEP_PINK);
                font_draw_str_centered(FONT_NAME, btns[c], bxs[c] + 42, 186,
                                       act ? PAL4_DARK_WHITE : PAL4_TB_DARK);
            }
        }
        font_draw_str_centered(FONT_SMALL, "[Alpha] Case  [Del] Back  [2nd] Select", 160, 210, PAL4_MENU_PINK);

        input_wait_release();
        while (1) {
            input_poll();
            if (input_pressed(7, kb_Up))    { cur_r = (cur_r == 0) ? 4 : cur_r - 1; break; }
            if (input_pressed(7, kb_Down))  { cur_r = (uint8_t)((cur_r + 1) % 5); break; }
            if (input_pressed(7, kb_Left))  { cur_c = (cur_c == 0) ? 9 : cur_c - 1; break; }
            if (input_pressed(7, kb_Right)) { cur_c = (uint8_t)((cur_c + 1) % 10); break; }
            if (input_pressed(2, kb_Alpha)) { upper = !upper; break; }
            if (input_pressed(1, kb_Del)) {
                if (len > 0) out_name[--len] = 0;
                break;
            }
            if (input_any_confirm()) {
                if (cur_r < 4) {
                    const char *row = upper ? ROWS_UP[cur_r] : ROWS_LO[cur_r];
                    char ch = row[cur_c];
                    if (ch == '!' && upper) { upper = 0; } /* helper */
                    if (len < max_len) {
                        out_name[len++] = ch;
                        out_name[len] = 0;
                        if (len == 1 && ch != ' ') upper = 0;
                    }
                    break;
                } else {
                    if (cur_c < 3) { upper = !upper; break; }
                    else if (cur_c < 7) { if (len > 0) out_name[--len] = 0; break; }
                    else {
                        if (len == 0) strcpy(out_name, "Player");
                        return;
                    }
                }
            }
            if (input_pressed(6, kb_Clear)) {
                if (len == 0) strcpy(out_name, "Player");
                return;
            }
            msleep(16);
        }
    }
}

/* -------------------------------------------------------------------------
 * Poem Minigame (20 Words, Hopping Stickers, Glitch Easter Eggs)
 * ------------------------------------------------------------------------- */
static void draw_poem_round(uint8_t round, const uint16_t *picks, uint8_t sel,
                            uint8_t pt, uint8_t ch, uint8_t glitch_slot,
                            uint8_t hop_girl, int8_t hop_dy) {
    char hdr[24];
    uint8_t i;

    gfx_BlitBuffer();

    /* Progress indicator at top right of notebook */
    sprintf(hdr, "%u/20", round);
    font_draw_str(FONT_POEM, hdr, 252, 16, PAL4_PAPER_INK);

    /* Girl stickers at bottom of notebook (only picked girl jumps during hop!) */
    if (pt == 0) {
        int8_t sdy = (hop_girl == 0) ? hop_dy : 0;
        int8_t ndy = (hop_girl == 1) ? hop_dy : 0;
        int8_t ydy = (hop_girl == 2) ? hop_dy : 0;
        gfx_draw_gui(hop_girl == 0 ? GUI_S_STICKER_2 : GUI_S_STICKER_1, 24, 170 + sdy);
        gfx_draw_gui(hop_girl == 1 ? GUI_N_STICKER_2 : GUI_N_STICKER_1, 82, 172 + ndy);
        gfx_draw_gui(hop_girl == 2 ? GUI_Y_STICKER_2 : GUI_Y_STICKER_1, 140, 170 + ydy);
    } else if (pt == 2) {
        int8_t ndy = (hop_girl == 1) ? hop_dy : 0;
        int8_t ydy = (hop_girl == 2) ? hop_dy : 0;
        gfx_draw_gui(hop_girl == 1 ? GUI_N_STICKER_2 : GUI_N_STICKER_1, 62, 172 + ndy);
        if (glitch_slot != 255) {
            gfx_draw_gui(GUI_Y_STICKER_1_BROKEN, 128, 160);
        } else if (ch >= 2 && (rand() % 6) == 0) {
            gfx_draw_gui(GUI_Y_STICKER_2G, 128, 170);
        } else if (ch >= 2) {
            gfx_draw_gui(hop_girl == 2 ? GUI_Y_STICKER_CUT_2 : GUI_Y_STICKER_CUT_1,
                         128, 170 + ydy);
        } else {
            gfx_draw_gui(hop_girl == 2 ? GUI_Y_STICKER_2 : GUI_Y_STICKER_1,
                         128, 170 + ydy);
        }
        if ((rand() % 9) == 0) {
            gfx_draw_gui(GUI_M_STICKER_1, 224, 188);
        }
    } else {
        int8_t mdy = (hop_girl == 3) ? hop_dy : 0;
        gfx_draw_gui(hop_girl == 3 ? GUI_M_STICKER_2 : GUI_M_STICKER_1, 135, 172 + mdy);
    }

    /* Draw 2 columns x 5 words */
    for (i = 0; i < 10; i++) {
        uint8_t ws, wn, wy;
        const char *wstr;
        int16_t wx = (i < 5) ? 48 : 174;
        int16_t wy_pos = 40 + (int16_t)(i % 5) * 24;
        uint8_t act = (i == sel);
        char gbuf[12];

        gfx_get_poemword(picks[i], &ws, &wn, &wy, &wstr);
        if (pt == 3) {
            wstr = "Monika";
        } else if (i == glitch_slot) {
            uint8_t k;
            for (k = 0; k < 7; k++) gbuf[k] = (char)(128 + (rand() % 64));
            gbuf[7] = 0;
            wstr = gbuf;
        }

        if (act) {
            gfx_draw_round_rect(wx - 8, wy_pos - 2, 114, 20, COL_TB_FILL, COL_PINK);
        }
        font_draw_str((i == glitch_slot) ? FONT_EDITED : FONT_POEM,
                      wstr, wx, wy_pos, PAL4_PAPER_INK);
    }
}

void ui_poem_game(uint8_t transition) {
    uint8_t round = 0;
    uint16_t s_tot = 0, n_tot = 0, y_tot = 0;
    uint16_t total_words = gfx_get_poemword_count();
    uint8_t ch = (uint8_t)(g_vm.vars[V_CHAPTER] > 0 ? g_vm.vars[V_CHAPTER] : 1);
    uint8_t pt = g_save.playthrough;
    uint8_t bg = (pt == 3) ? BG_NOTEBOOK_GLITCH : BG_NOTEBOOK;

    uint16_t picks[10];
    uint8_t glitch_slot = 255;
    uint8_t sel = 0;

    if (transition) gfx_palette_fade_out(10);
    gfx_SetDrawBuffer();
    gfx_apply_bg_palette(bg);
    gfx_decompress_asset(bg, &gfx_vbuffer[0][0]);
    gfx_SetDrawScreen();
    gfx_BlitBuffer();
    if (transition) gfx_palette_fade_in(10);

    for (round = 1; round <= 20; round++) {
        uint8_t i, ok, picked_girl = 0;
        uint16_t drawn = 0;

        /* Pick 10 distinct random words */
        while (drawn < 10) {
            uint16_t cand = (uint16_t)(rand() % total_words);
            ok = 1;
            for (i = 0; i < drawn; i++) {
                if (picks[i] == cand) { ok = 0; break; }
            }
            if (ok) picks[drawn++] = cand;
        }
        glitch_slot = (pt == 2 && (rand() % 40) == 0) ? (uint8_t)(rand() % 10) : 255;

        while (1) {
            draw_poem_round(round, picks, sel, pt, ch, glitch_slot, 255, 0);

            input_wait_release();
            while (1) {
                input_poll();
                if (input_pressed(7, kb_Up))   { sel = (sel == 0) ? 9 : sel - 1; break; }
                if (input_pressed(7, kb_Down)) { sel = (uint8_t)((sel + 1) % 10); break; }
                if (input_pressed(7, kb_Left) || input_pressed(7, kb_Right)) {
                    sel = (uint8_t)((sel + 5) % 10);
                    break;
                }
                if (input_any_confirm()) {
                    uint8_t ws, wn, wy;
                    const char *wstr;
                    gfx_get_poemword(picks[sel], &ws, &wn, &wy, &wstr);
                    s_tot += ws;
                    n_tot += wn;
                    y_tot += wy;
                    if (round == 1 && strcmp(g_vm.str_vars[STR_CH1_CHOICE], "natsuki") == 0) n_tot += 5;
                    if (round == 1 && strcmp(g_vm.str_vars[STR_CH1_CHOICE], "yuri") == 0) y_tot += 5;
                    if (round == 1 && strcmp(g_vm.str_vars[STR_CH1_CHOICE], "sayori") == 0) s_tot += 5;

                    if (pt == 3) picked_girl = 3;
                    else if (pt == 2) picked_girl = (wy >= wn) ? 2 : 1;
                    else picked_girl = (ws >= wn && ws >= wy) ? 0 : (wn >= wy ? 1 : 2);
                    goto picked;
                }
                msleep(16);
            }
        }
picked:
        /* Momentary hop up & settle back down cleanly */
        draw_poem_round(round, picks, sel, pt, ch, glitch_slot, picked_girl, -14);
        msleep(105);
        draw_poem_round(round, picks, sel, pt, ch, glitch_slot, picked_girl, -5);
        msleep(55);
    }

    /* Final appeal & poemwinner calculations matching script-poemgame.rpy */
    if (pt == 0) {
        uint8_t idx = (ch >= 1 && ch <= 3) ? (ch - 1) : 0;
        uint8_t w = (s_tot >= n_tot && s_tot >= y_tot) ? 0 : (n_tot >= y_tot ? 1 : 2);
        g_vm.arrays[ARR_POEMWINNER][idx] = w;
        g_vm.arrays[ARR_S_POEMAPPEAL][idx] = (s_tot >= 45) ? 1 : (s_tot < 29 ? -1 : 0);
        g_vm.arrays[ARR_N_POEMAPPEAL][idx] = (n_tot >= 45) ? 1 : (n_tot < 29 ? -1 : 0);
        g_vm.arrays[ARR_Y_POEMAPPEAL][idx] = (y_tot >= 45) ? 1 : (y_tot < 29 ? -1 : 0);
        g_vm.vars[w == 0 ? V_S_APPEAL : (w == 1 ? V_N_APPEAL : V_Y_APPEAL)] += 1;
        if (w == 0 && s_tot >= 45) g_vm.arrays[ARR_S_POEMAPPEAL][idx] = 1;
    } else if (pt == 2) {
        uint8_t idx = (ch >= 1 && ch <= 3) ? (ch - 1) : 0;
        uint8_t w = (y_tot >= n_tot) ? 2 : 1;
        if (ch >= 2) w = 2; /* Act 2 Day 2/3 always favors Yuri in Ren'Py */
        g_vm.arrays[ARR_POEMWINNER][idx] = w;
        g_vm.arrays[ARR_N_POEMAPPEAL][idx] = (n_tot >= 45) ? 1 : (n_tot < 29 ? -1 : 0);
        g_vm.arrays[ARR_Y_POEMAPPEAL][idx] = (y_tot >= 45) ? 1 : (y_tot < 29 ? -1 : 0);
        g_vm.vars[w == 1 ? V_N_APPEAL : V_Y_APPEAL] += 1;

        /* 1/6 Act 2 eyes easter egg */
        if (!g_save.seen_eyes && (rand() % 6) == 0) {
            g_save.seen_eyes = 1;
            g_vm.vars[V_SEEN_EYES] = 1;
            vm_save_persistent();
            gfx_SetDrawBuffer();
            gfx_apply_bg_palette(BG_EYES);
            gfx_decompress_asset(BG_EYES, &gfx_vbuffer[0][0]);
            gfx_SetDrawScreen();
            gfx_BlitBuffer();
            msleep(900);
        }
    } else {
        g_vm.vars[V_M_APPEAL] += 1;
    }

    if (transition) gfx_palette_fade_out(10);
}

/* -------------------------------------------------------------------------
 * Poem Viewer (showpoem) with Scrollable Multi-Page Wrapping
 * ------------------------------------------------------------------------- */
void ui_show_poem(uint8_t poem_id, uint8_t paper_id, uint16_t pose_id, uint8_t flags) {
    uint8_t author = 0, pflags = 0;
    const char *title = "", *text = "";
    char full_text[1500];
    uint16_t line_offs[96];
    uint8_t line_fonts[96];
    uint8_t nlines = 0;
    uint16_t i = 0;
    uint8_t top = 0;
    uint8_t cur_font;
    uint8_t bg;
    const uint8_t *pal;
    (void)flags;

    gfx_get_poem(poem_id, &author, &pflags, &title, &text);
    bg = (paper_id == 1) ? BG_POEM_Y1_BG : (paper_id == 2 ? BG_POEM_Y2_BG : BG_POEM_BG);
    cur_font = (paper_id == 2 || (pflags & 2)) ? FONT_EDITED : FONT_POEM;
    pal = (paper_id == 2) ? PAL4_PAPER_EDITED : PAL4_PAPER_INK;

    snprintf(full_text, sizeof(full_text), "%s\n\n%s", title, text);

    /* Pre-wrap full poem into visual line index array */
    while (full_text[i] && nlines < 95) {
        uint16_t start = i;
        uint16_t last_sp = 0xFFFF;
        int16_t w = 0;
        line_offs[nlines] = start;
        line_fonts[nlines] = cur_font;
        while (full_text[i] && full_text[i] != '\n') {
            uint8_t c = (uint8_t)full_text[i];
            if (c == ' ') last_sp = i;
            w += font_char_width(cur_font, c);
            if (w > 224) {
                if (last_sp != 0xFFFF && last_sp > start) {
                    i = last_sp + 1;
                }
                break;
            }
            i++;
        }
        if (full_text[i] == '\n') i++;
        nlines++;
    }
    line_offs[nlines] = (uint16_t)strlen(full_text);

    gfx_SetDrawBuffer();
    gfx_apply_bg_palette(bg);
    gfx_decompress_asset(bg, &gfx_vbuffer[0][0]);
    if (pose_id != 0) {
        gfx_draw_pose_at(pose_id, 260, 240);
    }

    while (1) {
        uint8_t row;
        gfx_SetDrawScreen();
        gfx_BlitBuffer();

        for (row = 0; row < 12 && top + row < nlines; row++) {
            uint16_t s = line_offs[top + row];
            uint16_t e = line_offs[top + row + 1];
            int16_t x = 32, y = 16 + (int16_t)row * 16;
            while (s < e) {
                uint8_t c = (uint8_t)full_text[s++];
                if (c == '\n') break;
                if (c >= 32) {
                    font_draw_char(line_fonts[top + row], c, x, y, pal);
                    x += font_char_width(line_fonts[top + row], c);
                }
            }
        }

        gfx_draw_round_rect(34, 218, 252, 18, COL_TB_FILL, COL_PINK);
        font_draw_str_centered(FONT_SMALL,
            nlines > 12 ? "[Up/Dn] Scroll    [2nd / Enter] Finish" : "[2nd / Enter] Continue",
            160, 220, PAL4_TB_DARK);

        input_wait_release();
        while (1) {
            input_poll();
            if (input_pressed(7, kb_Up) && top > 0) { top--; break; }
            if (input_pressed(7, kb_Down) && top + 12 < nlines) { top++; break; }
            if (input_any_confirm()) {
                gfx_render_scene();
                gfx_present_scene(TR_DISSOLVE_FAST);
                return;
            }
            msleep(16);
        }
    }
}

/* -------------------------------------------------------------------------
 * Dialogue History Viewer
 * ------------------------------------------------------------------------- */
void ui_history_viewer(void) {
    uint8_t scroll = 0;
    if (g_hist_count == 0) {
        ui_show_dialog(0, "Dialogue history is empty.", NULL);
        return;
    }
    while (1) {
        uint8_t vis = (g_hist_count > 6) ? 6 : g_hist_count;
        uint8_t i;
        gfx_SetDrawScreen();
        gfx_FillScreen(COL_PAPER);
        gfx_draw_round_rect(8, 6, 304, 228, COL_TB_FILL, COL_PINK);
        font_draw_str_centered(FONT_NAME, "Dialogue History", 160, 10, PAL4_MENU_PINK);

        for (i = 0; i < vis; i++) {
            uint8_t rev = (uint8_t)(scroll + i);
            uint8_t idx = (uint8_t)((g_hist_head + HIST_CAP - 1 - rev) % HIST_CAP);
            int16_t y = 32 + (int16_t)i * 30;
            const HistEntry *e = &g_hist[idx];
            gfx_SetColor(COL_WHITE);
            gfx_FillRectangle(16, y, 288, 27);
            if (e->who[0]) font_draw_str(FONT_SMALL, e->who, 20, y + 1, PAL4_MENU_PINK);
            font_draw_str(FONT_SMALL, e->text, 20, y + 13, PAL4_TB_DARK);
        }

        font_draw_str_centered(FONT_SMALL, "[Up/Dn] Scroll   [Clear/2nd] Close", 160, 218, PAL4_MENU_PINK);

        input_wait_release();
        while (1) {
            input_poll();
            if (input_pressed(7, kb_Up) && scroll + 6 < g_hist_count) { scroll++; break; }
            if (input_pressed(7, kb_Down) && scroll > 0) { scroll--; break; }
            if (input_any_confirm() || input_pressed(6, kb_Clear) || input_pressed(1, kb_Yequ)) {
                return;
            }
            msleep(16);
        }
    }
}

/* -------------------------------------------------------------------------
 * Virtual [Files] Explorer (characters .chr, hxppy thxughts, .txt secrets)
 * ------------------------------------------------------------------------- */
uint8_t ui_virtual_files(uint8_t allow_delete_effects) {
    static const char *const NAMES[8] = {
        "characters/monika.chr",
        "characters/sayori.chr",
        "characters/natsuki.chr",
        "characters/yuri.chr",
        "hxppy thxughts.png",
        "CAN YOU HEAR ME.txt",
        "iiiiiiiiiiiiii...txt",
        "have a nice weekend!"
    };
    static const uint8_t FIDS[8] = {
        VFILE_MONIKA_CHR, VFILE_SAYORI_CHR, VFILE_NATSUKI_CHR, VFILE_YURI_CHR,
        VFILE_HXPPY, VFILE_CAN_YOU_HEAR_ME, VFILE_IIII, VFILE_WEEKEND
    };
    uint8_t sel = 0;

    (void)allow_delete_effects;

    while (1) {
        uint8_t i;
        gfx_SetDrawScreen();
        gfx_FillScreen(COL_PAPER);
        gfx_draw_round_rect(10, 6, 300, 228, COL_TB_FILL, COL_PINK);
        font_draw_str_centered(FONT_NAME, "DDLC Virtual File System", 160, 10, PAL4_MENU_PINK);

        for (i = 0; i < 8; i++) {
            int16_t y = 32 + (int16_t)i * 19;
            uint8_t exists = g_save.vfiles_present[FIDS[i]];
            uint8_t act = (i == sel);
            gfx_draw_round_rect(22, y, 276, 17,
                                act ? COL_TB_BORDER : COL_WHITE,
                                act ? COL_DEEP_PINK : COL_TB_BORDER);
            font_draw_str(FONT_SMALL, NAMES[i], 28, y + 2,
                          exists ? PAL4_TB_DARK : PAL4_MUTED);
            font_draw_str(FONT_SMALL, exists ? (i < 4 ? "142 KB" : "Open") : "Missing",
                          236, y + 2, exists ? PAL4_MENU_PINK : PAL4_MUTED);
        }

        /* Dedicated Reset button */
        gfx_draw_round_rect(90, 187, 140, 22,
                            sel == 8 ? COL_PINK : COL_WHITE,
                            COL_DEEP_PINK);
        font_draw_str_centered(FONT_NAME, "reset", 160, 190,
                               sel == 8 ? PAL4_NB_WHITE : PAL4_MENU_PINK);

        font_draw_str_centered(FONT_SMALL, "[2nd] Open/Reset   [Del] Delete   [Clear] Back", 160, 214, PAL4_MENU_PINK);

        input_wait_release();
        while (1) {
            input_poll();
            if (input_pressed(7, kb_Up))   { sel = (sel == 0) ? 8 : sel - 1; break; }
            if (input_pressed(7, kb_Down)) { sel = (uint8_t)((sel + 1) % 9); break; }
            if (input_pressed(6, kb_Clear) || input_pressed(1, kb_Graph)) return 0;

            if (sel < 8 && input_pressed(1, kb_Del)) {
                uint8_t fid = FIDS[sel];
                if (g_save.vfiles_present[fid]) {
                    int16_t conf = 0;
                    char msg[64];
                    sprintf(msg, "Delete %s permanently?", NAMES[sel]);
                    ui_show_dialog(1, msg, &conf);
                    if (conf) {
                        g_save.vfiles_present[fid] = 0;
                        vm_save_persistent();
                        if (fid == VFILE_MONIKA_CHR && g_save.playthrough == 3) {
                            ui_show_dialog(0, "monika.chr deleted.", NULL);
                            return 0;
                        }
                    }
                }
                break;
            }

            if (input_any_confirm()) {
                if (sel == 8) {
                    int16_t conf = 0;
                    ui_show_dialog(1, "Reset ALL data & restart\nthe entire game?", &conf);
                    if (conf) {
                        vm_reset_all_data();
                        g_hist_head = 0;
                        g_hist_count = 0;
                        g_vm.restart_splash = 1;
                        g_vm.running = 0;
                        gfx_palette_fade_out(10);
                        return 1;
                    }
                    break;
                }
                {
                    uint8_t fid = FIDS[sel];
                    if (!g_save.vfiles_present[fid]) {
                        ui_show_dialog(0, "File does not exist or was deleted.", NULL);
                    } else if (fid == VFILE_HXPPY) {
                        gfx_SetDrawBuffer();
                        gfx_apply_bg_palette(BG_HXPPY);
                        gfx_decompress_asset(BG_HXPPY, &gfx_vbuffer[0][0]);
                        gfx_SetDrawScreen();
                        gfx_BlitBuffer();
                        input_wait_any_key();
                        if (g_vm.running) {
                            gfx_render_scene();
                            gfx_SetDrawScreen();
                        }
                    } else if (fid == VFILE_CAN_YOU_HEAR_ME) {
                        ui_show_dialog(0,
                            "There's a little devil inside all of us.\nBeneath their attention I flicker and\nrealign, praying for everyone else to stop.", NULL);
                    } else if (fid == VFILE_IIII) {
                        ui_show_dialog(0,
                            "I'm going to vomit.\nIf she pushes me any closer to the edge\nI can't wait until it's just us.", NULL);
                    } else if (fid == VFILE_WEEKEND) {
                        ui_show_dialog(0,
                            "have a nice weekend!\n(Decoded character payload: 16 KB)", NULL);
                    } else {
                        int16_t conf = 0;
                        char msg[64];
                        sprintf(msg, "%s: Character File.\nDelete it?", NAMES[sel]);
                        ui_show_dialog(1, msg, &conf);
                        if (conf) {
                            g_save.vfiles_present[fid] = 0;
                            vm_save_persistent();
                            if (fid == VFILE_MONIKA_CHR && g_save.playthrough == 3) return 0;
                        }
                    }
                }
                break;
            }
            msleep(16);
        }
    }
}

/* -------------------------------------------------------------------------
 * Pause / Save / Load Overlay
 * ------------------------------------------------------------------------- */
void ui_pause_menu(uint8_t *out_quit_to_menu) {
    uint8_t sel = 0;
    *out_quit_to_menu = 0;

    while (1) {
        uint8_t i;
        static const char *const EXTRA[3] = { "Resume Game", "Virtual [Files]", "Main Menu" };
        gfx_SetDrawScreen();
        gfx_draw_round_rect(26, 20, 268, 200, COL_TB_FILL, COL_PINK);
        font_draw_str_centered(FONT_NAME, "Literature Club Menu", 160, 28, PAL4_MENU_PINK);

        for (i = 0; i < 3; i++) {
            int16_t y = 52 + (int16_t)i * 26;
            char line[48];
            uint8_t act = (sel == i);
            if (g_save.slots[i].used) {
                sprintf(line, "Slot %u: Act %u Day %u [Save/Load]", i + 1,
                        g_save.slots[i].playthrough == 0 ? 1 : g_save.slots[i].playthrough,
                        g_save.slots[i].chapter);
            } else {
                sprintf(line, "Slot %u: Empty [2nd to Save]", i + 1);
            }
            gfx_draw_round_rect(42, y, 236, 22, act ? COL_TB_BORDER : COL_WHITE, COL_PINK);
            font_draw_str_centered(FONT_SMALL, line, 160, y + 4, PAL4_TB_DARK);
        }

        for (i = 0; i < 3; i++) {
            int16_t y = 136 + (int16_t)i * 24;
            uint8_t act = (sel == 3 + i);
            gfx_draw_round_rect(64, y, 192, 20, act ? COL_TB_BORDER : COL_WHITE, COL_PINK);
            font_draw_str_centered(FONT_DLG, EXTRA[i], 160, y + 2, PAL4_TB_DARK);
        }

        input_wait_release();
        while (1) {
            input_poll();
            if (input_pressed(7, kb_Up))   { sel = (sel == 0) ? 5 : sel - 1; break; }
            if (input_pressed(7, kb_Down)) { sel = (uint8_t)((sel + 1) % 6); break; }
            if (input_pressed(6, kb_Clear)) return;
            if (input_any_confirm()) {
                if (sel < 3) {
                    if (g_save.playthrough == 3) {
                        ui_show_dialog(0, "There's no point in saving anymore.\nI'm already right here with you.", NULL);
                        return;
                    }
                    if (!g_save.slots[sel].used) {
                        vm_save_slot(sel);
                        ui_show_dialog(0, "Saved cleanly!", NULL);
                    } else {
                        int16_t load_it = 0;
                        ui_show_dialog(1, "Yes = Load this slot / No = Overwrite", &load_it);
                        if (load_it) {
                            vm_load_slot(sel);
                            return;
                        } else {
                            vm_save_slot(sel);
                            ui_show_dialog(0, "Slot overwritten!", NULL);
                        }
                    }
                    break;
                } else if (sel == 3) {
                    return;
                } else if (sel == 4) {
                    if (ui_virtual_files(1)) {
                        *out_quit_to_menu = 2;
                        return;
                    }
                    break;
                } else {
                    *out_quit_to_menu = 1;
                    return;
                }
            }
            msleep(16);
        }
    }
}

/* -------------------------------------------------------------------------
 * Sayori Early Kill Screen (when deleting sayori.chr before New Game)
 * ------------------------------------------------------------------------- */
void ui_sayori_kill_early_screen(void) {
    gfx_SetDrawBuffer();
    gfx_FillScreen(COL_WHITE);
    gfx_draw_gui(GUI_S_KILL_EARLY, 95, 0);
    gfx_SetDrawScreen();
    gfx_BlitBuffer();
    msleep(2500);
    gfx_draw_round_rect(54, 178, 212, 36, COL_WHITE, COL_BLACK);
    font_draw_str_centered(FONT_EDITED, "Now everyone can be happy.", 160, 188, PAL4_PAPER_INK);
    input_wait_any_key();
}

/* -------------------------------------------------------------------------
 * Authentic DDLC Main Menu (Act 1 / Act 2 s_break / Ghost Menu / Act 3/4)
 * ------------------------------------------------------------------------- */
static void render_main_menu_backdrop(uint8_t is_ghost, uint8_t pt) {
    gfx_SetDrawBuffer();
    if (is_ghost) {
        gfx_FillScreen(COL_LGRAY);
        gfx_draw_gui(GUI_MENU_ART_S_GHOST, 95, 16);
        gfx_draw_gui(GUI_MENU_ART_N_GHOST, 155, 28);
        gfx_draw_gui(GUI_MENU_ART_Y_GHOST, 205, 12);
        gfx_draw_gui(GUI_MENU_ART_M_GHOST, 130, 80);
    } else {
        gfx_apply_bg_palette(BG_MENU_BG);
        gfx_decompress_asset(BG_MENU_BG, &gfx_vbuffer[0][0]);
        /* Left white/pink DDLC menu sidebar */
        gfx_SetColor(COL_WHITE);
        gfx_FillRectangle(0, 0, 102, 240);
        gfx_SetColor(COL_PINK);
        gfx_FillRectangle(102, 0, 3, 240);
        gfx_draw_gui(GUI_LOGO, 11, 8);

        if (pt == 3) {
            gfx_draw_gui(GUI_MENU_ART_M, 135, 36);
        } else {
            gfx_draw_gui((pt == 1 || pt == 2) ? GUI_MENU_ART_S_BREAK : GUI_MENU_ART_S, 116, 18);
            gfx_draw_gui(GUI_MENU_ART_N, 178, 30);
            gfx_draw_gui(GUI_MENU_ART_Y, 224, 14);
            if (pt != 4) gfx_draw_gui(GUI_MENU_ART_M, 150, 74);
        }
    }
    gfx_SetDrawScreen();
}

uint8_t ui_main_menu(uint8_t is_postcredits, uint8_t *out_loaded_slot) {
    uint8_t sel = 0;
    uint8_t pt = g_save.playthrough;
    uint8_t is_ghost = 0;
    (void)is_postcredits;

    if (pt == 2 && !g_save.seen_ghost_menu && (rand() % 64) == 0) {
        is_ghost = 1;
        g_save.seen_ghost_menu = 1;
        vm_save_persistent();
    }

    render_main_menu_backdrop(is_ghost, pt);
    gfx_BlitBuffer();
    gfx_palette_fade_in(14);

    while (1) {
        static const char *const ITEMS[4] = { "New Game", "Load Game", "Files", "Quit" };
        uint8_t i;
        gfx_BlitBuffer();
        for (i = 0; i < 4; i++) {
            int16_t y = 114 + (int16_t)i * 26;
            const char *txt = (i == 0 && pt == 3) ? "Just Monika" : ITEMS[i];
            if (is_ghost && i == 0) txt = "END";
            gfx_draw_round_rect(10, y, 82, 22,
                                sel == i ? COL_PINK : COL_TB_FILL, COL_DEEP_PINK);
            font_draw_str_centered(FONT_NAME, txt, 51, y + 3,
                                   sel == i ? PAL4_NB_WHITE : PAL4_MENU_PINK);
        }

        input_wait_release();
        while (1) {
            input_poll();
            if (input_pressed(7, kb_Up))   { sel = (sel == 0) ? 3 : sel - 1; break; }
            if (input_pressed(7, kb_Down)) { sel = (uint8_t)((sel + 1) % 4); break; }
            if (input_any_confirm()) {
                if (sel == 0) {
                    return MENU_ACTION_NEW_GAME;
                } else if (sel == 1) {
                    uint8_t s = 0, any = 0;
                    for (s = 0; s < 3; s++) if (g_save.slots[s].used) any = 1;
                    if (!any) {
                        ui_show_dialog(0, "No saved games found.", NULL);
                        break;
                    }
                    s = 0;
                    while (1) {
                        uint8_t k;
                        gfx_BlitBuffer();
                        gfx_draw_round_rect(36, 48, 248, 144, COL_TB_FILL, COL_PINK);
                        font_draw_str_centered(FONT_NAME, "Load Saved Game", 160, 56, PAL4_MENU_PINK);
                        for (k = 0; k < 3; k++) {
                            char lbuf[48];
                            int16_t ly = 82 + (int16_t)k * 28;
                            if (g_save.slots[k].used) {
                                sprintf(lbuf, "Slot %u: Act %u Day %u", k + 1,
                                        g_save.slots[k].playthrough == 0 ? 1 : g_save.slots[k].playthrough,
                                        g_save.slots[k].chapter);
                            } else {
                                sprintf(lbuf, "Slot %u: Empty", k + 1);
                            }
                            gfx_draw_round_rect(52, ly, 216, 22, s == k ? COL_TB_BORDER : COL_WHITE, COL_PINK);
                            font_draw_str_centered(FONT_SMALL, lbuf, 160, ly + 4, PAL4_TB_DARK);
                        }
                        font_draw_str_centered(FONT_SMALL, "[Up/Dn] Choose  [2nd] Load  [Clear] Back", 160, 172, PAL4_MENU_PINK);
                        input_wait_release();
                        while (1) {
                            input_poll();
                            if (input_pressed(7, kb_Up))   { s = (s == 0) ? 2 : s - 1; break; }
                            if (input_pressed(7, kb_Down)) { s = (uint8_t)((s + 1) % 3); break; }
                            if (input_pressed(6, kb_Clear)) goto close_load;
                            if (input_any_confirm()) {
                                if (g_save.slots[s].used) {
                                    *out_loaded_slot = s;
                                    return MENU_ACTION_LOAD_SLOT;
                                }
                                break;
                            }
                            msleep(16);
                        }
                    }
close_load:
                    break;
                } else if (sel == 2) {
                    if (ui_virtual_files(0)) return MENU_ACTION_RESET;
                    render_main_menu_backdrop(is_ghost, pt);
                    break;
                } else {
                    return MENU_ACTION_QUIT;
                }
            }
            msleep(16);
        }
    }
}

/* -------------------------------------------------------------------------
 * Act 4 Ending Credits ("Your Reality" + Final Letter + Poem End)
 * ------------------------------------------------------------------------- */
void ui_act4_credits(void) {
    static const char *const LYRICS[12] = {
        "Every day, I imagine a future where I can be with you",
        "In my hand is a pen that will write a poem of me and you",
        "The ink flows down into a dark puddle",
        "Just move your hand - write the way into his heart!",
        "But in this world of infinite choices",
        "What will it take just to find that special day?",
        "Have I found everybody a fun assignment to do today?",
        "When you're here, everything that we do is fun for them anyway",
        "When I can't even read my own feelings",
        "What good are words when a smile says it all?",
        "And if I don't know how to love you...",
        "I'll leave you be."
    };
    uint8_t i, all_clear = 1;

    gfx_palette_fade_out(14);
    for (i = 0; i < 12; i++) {
        gfx_SetDrawScreen();
        gfx_FillScreen(COL_BLACK);
        font_draw_str_centered(FONT_NAME, "~ Your Reality ~", 160, 22, PAL4_NB_WHITE);
        font_draw_str_centered(FONT_DLG, LYRICS[i], 160, 108, PAL4_DARK_WHITE);
        gfx_palette_set_scale(255);
        msleep(2200);
        input_poll();
        if (input_any_confirm()) break;
    }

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

    strcpy(g_save.autoload, "postcredits_loop");
    g_save.playthrough = 4;
    vm_save_persistent();
}
