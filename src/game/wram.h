// Named WRAM locations used by the native game modules (reverse-engineered from the ROM).
#pragma once
#include "snes.h"

static inline uint8_t ram8(uint32_t a) { return g_wram[a]; }
static inline uint16_t ram16(uint32_t a) { return g_wram[a] | (g_wram[a + 1] << 8); }
static inline void ram8_set(uint32_t a, uint8_t v) { g_wram[a] = v; }

// ---- joypad (filled by the NMI handler at 00:A0F2 from $4218/$4219)
#define RAM_PAD_NEW 0x00A9 // 16-bit: buttons newly pressed this frame (SNES bit layout)

// ---- text window (dialogue box drawn into sprite graphics by the text engine)
#define RAM_TEXTWIN_Y 0x0443 // 16-bit: window top, screen pixels
#define RAM_TEXTWIN_X 0x0445 // 16-bit: window left, screen pixels
// current text window (used by the choice prompt to place its marker, see 00:EA2A)
#define RAM_TEXT_ORG_COL 0x1236  // window origin, in cells
#define RAM_TEXT_ORG_ROW 0x1237
#define RAM_TEXT_MARGIN_COL 0x123B // text margin inside the window, in cells
#define RAM_TEXT_MARGIN_ROW 0x123C
#define RAM_TEXT_WINDOW_KIND 0x124F // 2 = background-layer window, 7 = sprite text box

// ---- text engine choice prompt ("1. ... 2. ... 3. ...", "Male  Female", ...)
#define RAM_CHOICE_COL 0x0020    // cursor column (text cells)
#define RAM_CHOICE_ROW 0x0021    // cursor row
#define RAM_CHOICE_DCOL 0x0022   // requested cursor movement this frame
#define RAM_CHOICE_DROW 0x0023
#define RAM_CHOICE_INDEX 0x0026  // index of the option under the cursor
#define RAM_CHOICE_MAXCOL 0x123D // last column of the choice grid
#define RAM_CHOICE_FLAGS 0x126E  // bit7: left/right exit the prompt, bit6: select exits
#define RAM_CHOICE_RESULT 0x1271 // result: index, |$80 cancelled, |$40/$20 left/right, |$60 select
#define RAM_CHOICE_COUNT 0x1272  // number of options
#define RAM_CHOICE_TABLE 0x1273  // per option: row byte, column byte

// ---- text engine number prompt ("How many would you like to buy?  01", loop at 00:DD22)
#define RAM_NUMBER_STEP 0x0000  // change to apply (signed 8-bit); on exit: nonzero = cancelled
#define RAM_NUMBER_VALUE 0x0002 // amount shown (1..max)
#define RAM_NUMBER_MAX 0x0020   // largest amount allowed

// ---- world map cursor (the sword / hand pointer on the Mode 7 map)
#define RAM_MAPCUR_SPEED 0x14DD // movement acceleration counter
#define RAM_MAPCUR_X 0x14DE     // 16-bit: screen x of the cursor tip (kept in 8..231 by 00:B282)
#define RAM_MAPCUR_Y 0x14E0     // 16-bit: screen y of the cursor tip (kept in 8..199)
#define RAM_MAPCUR_LASTDX 0x14DB // last movement direction (for acceleration)
#define RAM_MAPCUR_LASTDY 0x14DC
#define RAM_MAP_BUSY 0x00CE      // non-zero while the map is animating (no commands taken)

// ---- widget menus (icon bars, unit windows, ... on the map screens)
// A table of on-screen widgets; the d-pad moves focus to the nearest widget in that direction.
#define RAM_WIDGET_FIRST 0x004A  // 16-bit: first widget index in use
#define RAM_WIDGET_END 0x0424    // 16-bit: one past the last widget index in use
#define RAM_WIDGET_X 0x0426      // per widget: screen x (8-bit)
#define RAM_WIDGET_Y 0x0446      // per widget: screen y (8-bit), $FF = empty slot
#define RAM_WIDGET_KIND 0x04B2   // per widget: kind / action id ($FF for plain slots, e.g. units)
#define RAM_WIDGET_FOCUS 0x0474  // 16-bit: focused widget
#define WIDGET_SLOTS 32
#define RAM_UNIT_WINDOW_ENEMY 0x0473 // non-zero: the unit window last built is an enemy unit's (02:F372)
// Unit picker (02:AEE1): what each panel shows. Entry $0350 + $1777 + widget: a unit id (< $F0), or $F0 + n for
// page n of the stock list (ADD CHARACTER with more characters than fit on one panel), $FD..$FF for nothing.
#define RAM_PANEL_ITEM 0x0350
#define RAM_PANEL_BASE 0x1777    // 8-bit: offset of the shown panels in that table
#define RAM_STOCK 0x0F35         // stock list: character ids, $FF ends it
#define STOCK_PAGE_SIZE 22       // characters on one stock page (2 columns of 11 rows)

// ---- battle: command bar (tarot card / attack plan / retreat / ...), opened with A in battle
#define RAM_BATTLE_CMD_SEL 0x07A2    // selected command slot (0..4)
#define RAM_BATTLE_CMD_X0 0x0460     // screen x of slot 0 (slots are 16 pixels apart)
#define RAM_BATTLE_CMD_HANDX 0x0461  // screen x of the pointing hand
#define RAM_BATTLE_CMD_AVAIL 0x0F932 // availability bits ($7E:F932): see battle_menu.c
#define BATTLE_CMD_SLOTS 5
#define BATTLE_CMD_Y 111             // icons occupy y 111..126
