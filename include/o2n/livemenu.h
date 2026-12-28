#pragma once

/*
 * The in-game menu (plus and minus together): a quality row over the option
 * groups that game.ini's quality lines name, all of them live.
 *
 *   live = @<option> 0x<offset> 0x<value>
 *       while the option is on, that word of the cave's data page
 *       (o2n/patch.h) holds the value; cave code reads it each time.
 *   quality = <name> <option> ...
 *       one step of the menu's first row: the choices it makes. The groups
 *       of these options are the menu's other rows, in the first line's order;
 *       then those of live lines no quality names, which no quality changes.
 *
 * Words of the page: 0x000 to 0x7ff are the frozen view's (92-offcam-edges),
 * 0x800 is the menu's own (1: the game gets no buttons), 0x804 on are for the
 * profile, and from 0xf00 on the runtime reads them itself.
 *
 * Pure: no switch.h, so the tests build it (tests/test_livemenu.py).
 */

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "o2n/config.h"

#define O2N_LIVE_OPEN 0x800u /* the page's word that keeps the buttons from the game */
#define O2N_LIVE_FIRST 0x804u
#define O2N_LIVE_SCALE 0x804u /* the 3D's share of its size */
#define O2N_LIVE_AUTO 1u      /* as that word's value: o2n_auto_res picks the share */
#define O2N_LIVE_HALF 2u      /* the smallest share, with half the pixels across worked out */
#define O2N_LIVE_HALF_FULL 3u /* the whole size, with half the pixels across worked out */
#define O2N_LIVE_RISE 4u      /* as O2N_LIVE_AUTO, never under the smallest share whole */
#define O2N_LIVE_RISE_640 5u  /* the same, never under 640x360: for a television */
#define O2N_LIVE_HIDE 0xf00u /* gpu_hide_pieces' limit, 0 off */
#define O2N_LIVE_SMOOTH 0xf04u /* a made picture between every two frames (nvn_framegen.c) */
#define O2N_LIVE_LEAN 0xf08u /* a float: how soon plants thin out far away (o2n_nvn_set_lean) */
#define O2N_LIVE_SMOOTH_CAP 0xf0cu /* refreshes a made picture stays at least: 1 (60 a second), 2 (30) */
#define O2N_LIVE_SHARP 0xf14u /* the picture on its way to the screen: 0 as it is, 1 sharper, 2 more */
#define O2N_LIVE_RATE 0xf10u /* from the profile's code: frames a second the game moved by last */

/* HidNpadButton_*, the ones the menu takes. */
#define O2N_MENU_A (1ull << 0)
#define O2N_MENU_B (1ull << 1)
#define O2N_MENU_PLUS (1ull << 10)
#define O2N_MENU_MINUS (1ull << 11)
#define O2N_MENU_LEFT ((1ull << 12) | (1ull << 16))
#define O2N_MENU_UP ((1ull << 13) | (1ull << 17))
#define O2N_MENU_RIGHT ((1ull << 14) | (1ull << 18))
#define O2N_MENU_DOWN ((1ull << 15) | (1ull << 19))
#define O2N_MENU_REPEAT_MS 220u

#define O2N_MENU_ITEMS (O2N_MENU_ROWS + O2N_MENU_PART_MAX + 2u)

typedef struct {
    bool open, closing; /* closing: shut, the game waits for the buttons' release */
    bool combo;         /* plus and minus are still down */
    bool dock;          /* the choices shown are the dock's */
    uint32_t sel;       /* 0 the quality row, then the groups */
    uint64_t last;      /* the buttons of the step before */
    uint64_t moved_ms;
} O2nMenu;

enum { O2N_MENU_NOTHING, O2N_MENU_REDRAW, O2N_MENU_CHANGED };

/* The first option of each row's group: the quality lines' groups, then the
   mod lines' (*live of them are quality's; live may be NULL); returns how many (0: no menu). */
uint32_t o2n_menu_rows(const O2nGameInfo *gi, uint8_t rows[O2N_MENU_ROWS], uint32_t *live);
/* The quality whose every choice cfg makes, or -1 (the player's own mix). */
int o2n_menu_quality(const O2nGameInfo *gi, const O2nConfig *cfg);
bool o2n_menu_choose(const O2nGameInfo *gi, O2nConfig *cfg, uint32_t option);
bool o2n_menu_set_quality(const O2nGameInfo *gi, O2nConfig *cfg, uint32_t q);
/* One step with the buttons held now; O2N_MENU_CHANGED: cfg changed. */
int o2n_menu_step(O2nMenu *m, const O2nGameInfo *gi, O2nConfig *cfg, uint64_t buttons,
                  uint64_t now_ms);
/* The share of the 3D's size picked from the GPU's time: up while a frame at
   the next step should still fit, down after a few that do not. */
#define O2N_AUTO_STEPS 7u /* step 0: as O2N_LIVE_HALF; the last two only with low */
typedef struct {
    uint32_t step;
    uint32_t skip;            /* frames still made at the size before */
    uint32_t n, sum_us, over; /* the frames looked at since */
    uint32_t wait, since;     /* frames before a step up; frames since the last one */
    uint32_t low;             /* the lowest step; over 0, frames count more than size */
} O2nAutoRes;
/* One frame's GPU time; returns the share to use (a float's bits). */
uint32_t o2n_auto_res(O2nAutoRes *a, uint32_t gpu_us);
/* Whether a frame made with half the pixels leaves the time for all of them (a
   pause, the equipment screen): whole after AUTO_LOOK light frames, half again
   after three heavy ones. */
typedef struct {
    bool whole;
    uint32_t skip, n, sum_us, over, wait, since;
} O2nWholeFit;
bool o2n_whole_fits(O2nWholeFit *w, uint32_t gpu_us);
/* O2N_LIVE_AUTO or a rising one is on. */
bool o2n_menu_auto(const O2nGameInfo *gi, const O2nConfig *cfg);
/* O2nAutoRes low of the rising choice that is on, else 0. */
uint32_t o2n_menu_rise(const O2nGameInfo *gi, const O2nConfig *cfg);
/* The choice with O2N_LIVE_HALF is on. */
bool o2n_menu_half(const O2nGameInfo *gi, const O2nConfig *cfg);
/* The one with O2N_LIVE_HALF_FULL is. */
bool o2n_menu_half_full(const O2nGameInfo *gi, const O2nConfig *cfg);
/* Some choice may ask for half the pixels. */
bool o2n_menu_may_half(const O2nGameInfo *gi);
/* The words the page is to hold: page is O2N_CAVE_DATA_BYTES long. Offsets no
   live line that is on names keep what they had. */
void o2n_menu_words(const O2nGameInfo *gi, const O2nConfig *cfg, volatile uint32_t *page);
/* What the menu shows, UTF-8: the quality row, then each part's title (head)
   and its rows. */
typedef struct {
    bool head, less, more;
    bool dim; /* does nothing as things are */
    char name[24], value[24];
} O2nMenuItem;
typedef struct {
    bool dock;
    char fps[24];
    uint32_t n, sel; /* sel: an index into item */
    O2nMenuItem item[O2N_MENU_ITEMS];
} O2nMenuView;
void o2n_menu_view(const O2nMenu *m, const O2nGameInfo *gi, const O2nConfig *cfg, uint32_t fps10,
                   uint32_t shown10, O2nMenuView *v);
/* The menu's file: "<option>" a line. Unknown names and other rows' options
   are passed over. */
size_t o2n_menu_save_text(const O2nGameInfo *gi, const O2nConfig *cfg, char *out, size_t outsz);
bool o2n_menu_load_text(const O2nGameInfo *gi, O2nConfig *cfg, const char *text);
/* The same for the live rows alone (the dock's own file) and for the mod lines' alone. */
size_t o2n_menu_save_live(const O2nGameInfo *gi, const O2nConfig *cfg, char *out, size_t outsz);
size_t o2n_menu_save_mods(const O2nGameInfo *gi, const O2nConfig *cfg, char *out, size_t outsz);
bool o2n_menu_load_live(const O2nGameInfo *gi, O2nConfig *cfg, const char *text);
