/*
 * RESCHANG - DOS Resolution / Mode Changer
 * https://github.com/rajeevt2001/Dos-Resolution-Changer
 *
 * Copyright (c) 2025-2026 rajeevt2001
 * Released under the MIT License (see LICENSE).
 *
 * Build: Turbo C++ 3.0, small model:  tcc reschang.cpp
 */

#include <io.h>
#include <conio.h>
#include <dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <bios.h>
#include <ctype.h>

/* --- Macros & Constants --- */
#define VIDEO_INT 0x10
#define MOUSE_INT 0x33
#define VIDEO_ADDRESS 0xB800
#define CURSOR_CHAR 0x0D
#define RESCHANG_VERSION "2.1"

// Colors come from the theme (Settings > Graphics, same scheme as PAL)
unsigned char clr_normal();
unsigned char clr_hilite();
unsigned char clr_crit();
unsigned char clr_error();
unsigned char clr_dim();
#define CLR_NORMAL clr_normal()
#define CLR_HILITE clr_hilite()
#define CLR_SELECT 0x87   // needs bright backgrounds (blink off)
#define CLR_CRIT   clr_crit()
#define CLR_ERROR  clr_error()
#define CLR_DIM    clr_dim()

// Theme settings, saved in RESCHANG.CFG (defaults = PAL's defaults)
int setting_hover_effects = 1;
int setting_color = 1;
int setting_ext_ascii = 1;    // 1 = box drawing characters, 0 = plain ASCII (ANSI)
int setting_bg_color = 0;
int setting_fg_color = 7;
int setting_sel_color = 1;
int setting_crit_color = 4;

unsigned char make_color(int bg, int fg) {
    return (unsigned char)((bg << 4) | fg);
}

unsigned char clr_normal() {
    if (!setting_color) {
        int bg = (setting_bg_color == 7) ? 7 : 0;
        return make_color(bg, (bg == 7) ? 0 : 7);
    }
    return make_color(setting_bg_color, setting_fg_color);
}

unsigned char clr_hilite() {
    if (!setting_color) return (setting_bg_color == 7) ? make_color(0, 7) : make_color(7, 0);
    return make_color(setting_sel_color, (setting_sel_color == 7) ? 0 : 15);
}

unsigned char clr_crit() {
    if (!setting_color) return (setting_bg_color == 7) ? make_color(0, 7) : make_color(7, 0);
    return make_color(setting_crit_color, (setting_crit_color == 7) ? 0 : 15);
}

unsigned char clr_error() {
    return setting_color ? make_color(setting_bg_color, 12) : clr_normal();
}

unsigned char clr_dim() {
    return setting_color ? make_color(setting_bg_color, 8) : clr_normal();
}

// ANSI mode: replace the extended ASCII drawing characters with plain ones
unsigned char map_char(unsigned char ch) {
    if (setting_ext_ascii) return ch;
    switch (ch) {
        case 0xDA: case 0xBF: case 0xC0: case 0xD9:
        case 0xC2: case 0xC1: case 0xC3: case 0xB4: case 0xC5: return '+';
        case 0xC4: return '-';
        case 0xB3: return '|';
        case 0x1E: case 0x18: return '^';
        case 0x1F: case 0x19: return 'v';
        case 0x1B: return '<';
        case 0x1A: return '>';
        case 0xB0: return ':';
        case 0xDB: return '#';
        case 0xFB: return 'V';    // check mark
        case 0x07: return '*';    // radio bullet
        default: return ch;
    }
}

char cfg_path[80] = "RESCHANG.CFG";

// Keep the settings next to the EXE (argv[0] is the full path on DOS 3+)
void set_cfg_path(const char* exe) {
    char* dot;
    if (!exe || !exe[0] || strlen(exe) >= sizeof(cfg_path)) return;
    strcpy(cfg_path, exe);
    dot = strrchr(cfg_path, '.');
    if (dot && !strchr(dot, '\\')) strcpy(dot, ".CFG");
    else strcpy(cfg_path, "RESCHANG.CFG");
}

// Settings are written over the existing file in place, always the same size: no temporary file,
// no renames, no deletes, no emptying (fopen "w" does that), and nothing at all when nothing
// changed. Every extra change of a folder was a chance for the 486's root folder damage.
static int SaveInPlace(const char* path, const char far* text, unsigned size) {
    char part[64];
    int h, same = 1;
    unsigned at, n, got, i;
    long len = 0;
    if (_dos_open(path, 2, &h)) {                       // (2 = read and write)
        if (_dos_creat(path, 0, &h)) return 0;          // Only the first save creates it
        same = 0;
    } else {
        len = filelength(h);
        if (len != size) same = 0;
        for (at = 0; same && at < size; at += n) {
            n = size - at > sizeof(part) ? sizeof(part) : size - at;
            if (_dos_read(h, part, n, &got) || got != n) { same = 0; break; }
            for (i = 0; i < n; i++) if (part[i] != text[at + i]) same = 0;
        }
    }
    int ok = 1;
    if (!same) {
        lseek(h, 0L, 0);
        ok = !_dos_write(h, (void far*)text, size, &got) && got == size;
        memset(part, ' ', sizeof(part));                // A longer old file: blank the rest
        for (len -= size; ok && len > 0; len -= n) {
            n = len > sizeof(part) ? sizeof(part) : (unsigned)len;
            ok = !_dos_write(h, part, n, &got) && got == n;
        }
    }
    if (_dos_close(h)) ok = 0;
    return ok;
}

#define CFG_SIZE 40

void save_config() {
    char t[CFG_SIZE + 1];
    int n = sprintf(t, "%d %d %d %d %d %d %d",
                    setting_hover_effects, setting_color, setting_ext_ascii,
                    setting_bg_color, setting_fg_color, setting_sel_color, setting_crit_color);
    memset(t + n, ' ', CFG_SIZE - n);
    t[CFG_SIZE - 2] = '\r'; t[CFG_SIZE - 1] = '\n';
    SaveInPlace(cfg_path, t, CFG_SIZE);
}

void load_config() {
    int v[7], i;
    FILE* f = fopen(cfg_path, "r");
    if (!f) return;
    if (fscanf(f, "%d %d %d %d %d %d %d", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6]) == 7) {
        for (i = 0; i < 7; i++) if (v[i] < 0 || v[i] > 7) v[i] = 0;   // damaged file: ignore
        setting_hover_effects = v[0] != 0;
        setting_color = v[1] != 0;
        setting_ext_ascii = v[2] != 0;
        setting_bg_color = v[3];
        setting_fg_color = (v[4] == v[3]) ? ((v[3] == 7) ? 0 : 7) : v[4];
        setting_sel_color = v[5];
        setting_crit_color = v[6];
    }
    fclose(f);
}

// Main page layout
#define BTN_ROW 4         // Graphics Mode / Text Mode buttons (3 rows high)
#define GFX_BTN_COL 2     // box spans cols 2..18
#define TXT_BTN_COL 21    // box spans cols 21..33
#define LB_LEFT 2         // mode list box
#define NARROW (SCREEN_COLS < 80)   // 40 column mode: no preview, buttons under the list
#define LB_RIGHT (NARROW ? SCREEN_COLS - 3 : 42)
#define LB_TOP 8
#define ITEM_COL 3
#define ITEM_W (LB_RIGHT - ITEM_COL - 1)
#define SB_COL (LB_RIGHT - 1)     // list box scrollbar
#define PV_W 24           // preview box inner width
#define PV_MAX_H 10       // preview box max inner height
#define PV_CENTER_ROW 9

// Settings page layout: tab bar on row 3, like PAL's settings page
#define TAB_ROW 3
#define TAB_DISPLAY 0
#define TAB_GRAPHICS 1
#define TAB_OTHER 2
#define TAB_COUNT 3

#define CONFIRM_SECONDS 15
#define DBLCLICK_TICKS 9  // BIOS ticks (18.2 per second)

#define MAX_MODES 96
#define MAX_CARD_MODES 128

// Hover targets
#define HOVER_NONE 0
#define HOVER_SETTINGS 1
#define HOVER_CLOSE 2
#define HOVER_GFX_BTN 3
#define HOVER_TEXT_BTN 4
#define HOVER_BACK 5
#define HOVER_APPLY 6
#define HOVER_TRY 7
#define HOVER_TAB 8         // HOVER_TAB + tab number
#define HOVER_CTRL 20       // HOVER_CTRL + Graphics tab control id

// Graphics tab controls
#define CTL_HOVER_OFF 1
#define CTL_HOVER_ON 2
#define CTL_COLOR 3
#define CTL_ANSI 4
#define CTL_EXT_ASCII 5
#define CTL_THEME 10        // CTL_THEME + row * 5 + option (rows BG/FG/Sel/Crit)
#define THEME_ROW 17        // screen row of the first theme line

// Mode 3 variants made with fonts / scan lines (pseudo mode numbers)
#define MODE_80X28 0x1111     // 400 lines, 8x14 font
#define MODE_80X30 0x1130     // 480 lines (mode 12h vertical timing), 8x16 font
#define MODE_80X43 0x1143     // 350 lines, 8x8 font
#define MODE_80X50 0x1112     // 400 lines, 8x8 font
// The same with letters 8 dots wide (640 dots across instead of 720), and a tall one
#define MODE_SQ25  0x1180     // 640x400: 80x25, 8x16 font (square dots on a 16:10 screen)
#define MODE_SQ30  0x1181     // 640x480: 80x30, 8x16 font (square dots on a 4:3 screen)
#define MODE_SQ34  0x1182     // 640x476: 80x34, 8x14 font (4:3)
#define MODE_TALL34 0x1183    // 720x544: 80x34, 9x16 font (4:3)
#define MODE_WIDE28 0x1184    // 720x448: 80x28, 9x16 font (16:10)
#define MODE_WIDE23 0x1185    // 640x368: 80x23, 8x16 font (16:9)

// Mode availability
#define MODE_OK 0
#define MODE_MISSING 1      // the video card says it cannot do this mode
#define MODE_OTHER_CHIP 2   // chipset-specific mode meant for another card

typedef struct {
    int mode_value;
    int width;      // pixels, or columns for text modes
    int height;     // pixels, or rows for text modes
    int cell_h;     // text modes: font height; 0 for graphics modes
    int bpp;        // graphics modes: bits per pixel
    int status;
    const char* note;
} ModeInfo;

int is_mode3_variant(int mode_value) {
    return mode_value == MODE_80X28 || mode_value == MODE_80X30 ||
           mode_value == MODE_80X43 || mode_value == MODE_80X50 ||
           (mode_value >= MODE_SQ25 && mode_value <= MODE_WIDE23);
}

static const ModeInfo vga_graphics[] = {
    {0x04, 320, 200, 0, 2, MODE_OK, NULL},
    {0x06, 640, 200, 0, 1, MODE_OK, NULL},
    {0x0D, 320, 200, 0, 4, MODE_OK, NULL},
    {0x0E, 640, 200, 0, 4, MODE_OK, NULL},
    {0x0F, 640, 350, 0, 1, MODE_OK, "mono (EGA)"},
    {0x10, 640, 350, 0, 4, MODE_OK, NULL},
    {0x11, 640, 480, 0, 1, MODE_OK, NULL},
    {0x12, 640, 480, 0, 4, MODE_OK, NULL},
    {0x13, 320, 200, 0, 8, MODE_OK, NULL}
};

static const ModeInfo vga_text[] = {
    {0x00, 40, 25, 16, 0, MODE_OK, "16 colors"},
    {0x01, 40, 25, 16, 0, MODE_OK, "16c (alt.)"},
    {0x02, 80, 25, 16, 0, MODE_OK, "16 colors"},
    {0x03, 80, 25, 16, 0, MODE_OK, "16c (def.)"},
    {0x07, 80, 25, 16, 0, MODE_OK, "mono"},
    {MODE_80X28, 80, 28, 14, 0, MODE_OK, "8x14 font"},
    {MODE_80X30, 80, 30, 16, 0, MODE_OK, "720x480"},
    {MODE_80X43, 80, 43, 8, 0, MODE_OK, "8x8 font"},
    {MODE_80X50, 80, 50, 8, 0, MODE_OK, "8x8 font"},
    {MODE_WIDE23, 80, 23, 16, 0, MODE_OK, "640x368"},
    {MODE_SQ25, 80, 25, 16, 0, MODE_OK, "640x400"},
    {MODE_SQ34, 80, 34, 14, 0, MODE_OK, "640x476"},
    {MODE_SQ30, 80, 30, 16, 0, MODE_OK, "640x480"},
    {MODE_WIDE28, 80, 28, 16, 0, MODE_OK, "720x448"},
    {MODE_TALL34, 80, 34, 16, 0, MODE_OK, "720x544"}
};

// Standard VESA 1.2 modes: always listed, greyed out if the card lacks them
static const ModeInfo vesa_standard[] = {
    {0x100,  640,  400, 0,  8, MODE_OK, NULL},
    {0x101,  640,  480, 0,  8, MODE_OK, NULL},
    {0x102,  800,  600, 0,  4, MODE_OK, NULL},
    {0x103,  800,  600, 0,  8, MODE_OK, NULL},
    {0x104, 1024,  768, 0,  4, MODE_OK, NULL},
    {0x105, 1024,  768, 0,  8, MODE_OK, NULL},
    {0x106, 1280, 1024, 0,  4, MODE_OK, NULL},
    {0x107, 1280, 1024, 0,  8, MODE_OK, NULL},
    {0x10D,  320,  200, 0, 15, MODE_OK, NULL},
    {0x10E,  320,  200, 0, 16, MODE_OK, NULL},
    {0x10F,  320,  200, 0, 24, MODE_OK, NULL},
    {0x110,  640,  480, 0, 15, MODE_OK, NULL},
    {0x111,  640,  480, 0, 16, MODE_OK, NULL},
    {0x112,  640,  480, 0, 24, MODE_OK, NULL},
    {0x113,  800,  600, 0, 15, MODE_OK, NULL},
    {0x114,  800,  600, 0, 16, MODE_OK, NULL},
    {0x115,  800,  600, 0, 24, MODE_OK, NULL},
    {0x116, 1024,  768, 0, 15, MODE_OK, NULL},
    {0x117, 1024,  768, 0, 16, MODE_OK, NULL},
    {0x118, 1024,  768, 0, 24, MODE_OK, NULL},
    {0x119, 1280, 1024, 0, 15, MODE_OK, NULL},
    {0x11A, 1280, 1024, 0, 16, MODE_OK, NULL},
    {0x11B, 1280, 1024, 0, 24, MODE_OK, NULL},
    {0x108,   80,   60, 8, 0, MODE_OK, "VESA"},
    {0x109,  132,   25, 16, 0, MODE_OK, "VESA"},
    {0x10A,  132,   43, 8, 0, MODE_OK, "VESA"},
    {0x10B,  132,   50, 8, 0, MODE_OK, "VESA"},
    {0x10C,  132,   60, 8, 0, MODE_OK, "VESA"}
};

// Chipset-specific text modes (note starts with the chip name)
static const ModeInfo oem_text[] = {
    {0x24, 132, 28, 14, 0, MODE_OK, "Tseng"},
    {0x50,  80, 30, 16, 0, MODE_OK, "Trident"},
    {0x51,  80, 43, 11, 0, MODE_OK, "Trident"},
    {0x52,  80, 60,  8, 0, MODE_OK, "Trident"},
    {0x53, 132, 25, 14, 0, MODE_OK, "Trident 8x14"},
    {0x54, 132, 30, 16, 0, MODE_OK, "Trident 8x16"},
    {0x55, 132, 43, 11, 0, MODE_OK, "Trident 8x11"},
    {0x56, 132, 60,  8, 0, MODE_OK, "Trident 8x8"},
    {0x57, 132, 25, 14, 0, MODE_OK, "Trident 9x14"},
    {0x58, 132, 30, 16, 0, MODE_OK, "Trident 9x16"},
    {0x59, 132, 43, 11, 0, MODE_OK, "Trident 9x11"},
    {0x5A, 132, 60,  8, 0, MODE_OK, "Trident 9x8"}
};

// 16-color EGA/VGA palette as RGB, for test patterns in direct color modes
static const unsigned char ega_rgb[16][3] = {
    {0, 0, 0}, {0, 0, 170}, {0, 170, 0}, {0, 170, 170},
    {170, 0, 0}, {170, 0, 170}, {170, 85, 0}, {170, 170, 170},
    {85, 85, 85}, {85, 85, 255}, {85, 255, 85}, {85, 255, 255},
    {255, 85, 85}, {255, 85, 255}, {255, 255, 85}, {255, 255, 255}
};

//**globals

int SCREEN_COLS = 80;
int SCREEN_ROWS = 25;
int font_height = 16;
int video_mode = 3;
int ui_mode_value = 3;    // how to get back to the mode the UI runs in
int has_vga = 1;          // VGA BIOS present (scan line selection, 80x30/43/50)
const char* refuse_reason = NULL;  // why set_mode_value() last failed, if known

int mouse_installed = 0;
int mouse_wheel = 0;      // driver supports the CuteMouse wheel API
int wheel_delta = 0;
int use_software_cursor = 0;
int software_cursor_visible = 0;
int mouse_x = 0;
int mouse_y = 0;
int mouse_left = 0;
int saved_mouse_x = -1;
int saved_mouse_y = -1;
unsigned char saved_char = ' ';
unsigned char saved_attr = CLR_NORMAL;

int current_page = 0;     // 0 = mode select, 1 = settings
int settings_tab = TAB_DISPLAY;

// Settings tabs: label and the column of the divider on each side
static const char* tab_labels[TAB_COUNT] = {" Display ", " Graphics ", " Other "};
static const int tab_left[TAB_COUNT] = {0, 10, 21};
static const int tab_right[TAB_COUNT] = {10, 21, 29};
int is_graphics = 1;      // which list is shown
int sel = 0;              // selected entry in that list
int top_item = 0;         // first visible list entry
int hover_item = -1;      // entry under the mouse, or -1
int hover_id = HOVER_NONE;
int kb_nav = 0;           // keyboard moved last: ignore a resting mouse
int dirty = 1;            // dynamic parts need a redraw
char status_msg[80] = "";
unsigned char status_color = CLR_NORMAL;

ModeInfo gfx_list[MAX_MODES];
ModeInfo text_list[MAX_MODES];
int gfx_count = 0;
int text_count = 0;

// VESA BIOS information
int vesa_version = 0;
long vesa_mem_kb = 0;
char vesa_oem[48] = "";
int card_modes[MAX_CARD_MODES];
int card_count = 0;
unsigned char vbe_info[512];
unsigned char mode_info[256];

// Graphics test pattern state
int gx_w, gx_h, gx_bpp;
int gx_direct = 0;        // pixel value is RGB, not a palette index
int gx_banked = 0;        // write video memory directly (else BIOS pixels)
int gx_bytespp = 1;
unsigned gx_pitch = 0;
unsigned gx_seg = 0xA000;
long gx_gran = 65536L;
int gx_win = 0;
int gx_bank = 0;
int gx_rs, gx_rp, gx_gs, gx_gp, gx_bs, gx_bp;
int gx_fh = 16;
unsigned char far* gx_font;

unsigned char mouse_arrow[16] = {
    0x00, 0x00, 0x80, 0xC0, 0xE0, 0xF0, 0xF8, 0xFC, 0xFE, 0xFF,
    0xFF, 0xF8, 0xEC, 0xCC, 0x86, 0x02
};

unsigned char mouse_arrow88[8] = {
    0x00, 0x80, 0xE0, 0xF8, 0xFE, 0xFF, 0xEC, 0x86
};

/* --- Screen Helpers --- */
void set_char(int r, int c, unsigned char ch, unsigned char color) {
    unsigned char far* vram = (unsigned char far*)MK_FP(VIDEO_ADDRESS, 0x0000);
    int offset = (r * SCREEN_COLS + c) * 2;
    vram[offset] = map_char(ch);
    vram[offset + 1] = color;
}

void print_str(int r, int c, const char* str, unsigned char color) {
    int i = 0;
    while (str[i] != '\0' && (c + i) < SCREEN_COLS - 1) {
        set_char(r, c + i, str[i], color);
        i++;
    }
}

// Print str and pad with spaces to exactly 'width' cells
void print_field(int r, int c, const char* str, int width, unsigned char color) {
    int i, len = strlen(str);
    for (i = 0; i < width && (c + i) < SCREEN_COLS; i++) {
        set_char(r, c + i, (i < len) ? str[i] : ' ', color);
    }
}

void fill_area(int r1, int c1, int r2, int c2, unsigned char color) {
    int r, c;
    for (r = r1; r <= r2; r++) {
        for (c = c1; c <= c2; c++) set_char(r, c, ' ', color);
    }
}

void draw_box(int r1, int c1, int r2, int c2, unsigned char color) {
    int r, c;
    set_char(r1, c1, 0xDA, color); // upper left corner
    set_char(r1, c2, 0xBF, color); // upper right corner
    set_char(r2, c1, 0xC0, color); // lower left corner
    set_char(r2, c2, 0xD9, color); // lower right corner
    for (c = c1 + 1; c < c2; c++) {
        set_char(r1, c, 0xC4, color);
        set_char(r2, c, 0xC4, color);
    }
    for (r = r1 + 1; r < r2; r++) {
        set_char(r, c1, 0xB3, color);
        set_char(r, c2, 0xB3, color);
    }
}

// Boxed push button: 3 rows high, label padded by one space each side
void draw_button(int r, int c, const char* label, unsigned char color) {
    int w = strlen(label) + 2;
    draw_box(r, c, r + 2, c + w + 1, CLR_NORMAL);
    set_char(r + 1, c + 1, ' ', color);
    print_str(r + 1, c + 2, label, color);
    set_char(r + 1, c + w, ' ', color);
}

int in_button(int x, int y, int r, int c, const char* label) {
    return y >= r && y <= r + 2 && x >= c && x <= c + (int)strlen(label) + 3;
}

void hide_text_cursor() {
    union REGS regs;
    regs.h.ah = 0x01;   // Set cursor shape
    regs.h.ch = 0x20;   // bit 5 = disable cursor
    regs.h.cl = 0x00;
    int86(VIDEO_INT, &regs, &regs);
}

void show_text_cursor() {
    union REGS regs;
    regs.h.ah = 0x01;
    regs.h.ch = font_height - 3; // underline cursor for the current font
    regs.h.cl = font_height - 2;
    int86(VIDEO_INT, &regs, &regs);
}

// INT 10h AX=1003h: bright backgrounds instead of blinking (on = 1)
void enable_bright_backgrounds(int on) {
    union REGS regs;
    regs.x.ax = 0x1003;
    regs.h.bl = on ? 0x00 : 0x01;
    int86(VIDEO_INT, &regs, &regs);
}

unsigned long bios_ticks() {
    return *(unsigned long far*)MK_FP(0x40, 0x6C);
}

// Seconds left of the confirm countdown that started at 'start'
int seconds_left(unsigned long start) {
    unsigned long now = bios_ticks();
    unsigned long elapsed = (now >= start) ? now - start : now + 0x1800B0L - start;
    return CONFIRM_SECONDS - (int)(elapsed * 10 / 182);
}

void detect_screen() {
    union REGS regs;

    // 1. Try VESA Get Current Video Mode (AX=4F03h)
    regs.x.ax = 0x4F03;
    int86(VIDEO_INT, &regs, &regs);

    if (regs.x.ax == 0x004F) {
        video_mode = regs.x.bx & 0x3FFF; // Mask off linear framebuffer bits
    } else {
        // 2. Fallback to Standard VGA Get Mode (AH=0Fh)
        regs.h.ah = 0x0F;
        int86(VIDEO_INT, &regs, &regs);
        video_mode = regs.h.al & 0x7F; // Mask off bit 7 (clear RAM flag)
    }

    regs.h.ah = 0x0F;
    int86(VIDEO_INT, &regs, &regs);
    SCREEN_COLS = regs.h.ah;

    // Font height from the BIOS data area at 0040:0085
    font_height = *(unsigned short far*)MK_FP(0x40, 0x85);
    if (font_height == 0) font_height = 16;

    // rows from BIOS data area
    SCREEN_ROWS = (*(unsigned char far*)MK_FP(0x40, 0x84)) + 1;
    if (SCREEN_ROWS < 10) SCREEN_ROWS = 25;
}

// The value to pass to set_mode_value() to get the current mode back
int current_mode_value() {
    if (video_mode == 3 && has_vga) {
        outportb(0x3C4, 0x01);              // sequencer: letters 8 dots wide?
        int eight = inportb(0x3C5) & 0x01;
        if (SCREEN_ROWS == 34) return (font_height == 14) ? MODE_SQ34 : MODE_TALL34;
        if (SCREEN_ROWS == 23) return MODE_WIDE23;
        if (SCREEN_ROWS == 28 && font_height == 16) return MODE_WIDE28;
        if (eight && SCREEN_ROWS == 25) return MODE_SQ25;
        if (eight && SCREEN_ROWS == 30) return MODE_SQ30;
    }
    if (video_mode == 3 && SCREEN_ROWS == 28) return MODE_80X28;
    if (video_mode == 3 && SCREEN_ROWS == 30) return MODE_80X30;
    if (video_mode == 3 && SCREEN_ROWS == 43) return MODE_80X43;
    if (video_mode == 3 && SCREEN_ROWS == 50) return MODE_80X50;
    return video_mode;
}

/* --- VESA BIOS --- */
// INT 10h AX=4F00h: VESA version, adapter name, video memory and mode list
void get_vesa_info() {
    struct REGPACK reg;
    memset(&reg, 0, sizeof(reg)); // no stale values in unused registers
    int i;

    reg.r_ax = 0x4F00;
    reg.r_es = FP_SEG(vbe_info);
    reg.r_di = FP_OFF(vbe_info);
    intr(VIDEO_INT, &reg);

    if (reg.r_ax != 0x004F || memcmp(vbe_info, "VESA", 4) != 0) {
        vesa_version = 0;
        return;
    }
    vesa_version = vbe_info[4] | (vbe_info[5] << 8);
    vesa_mem_kb = (long)(vbe_info[18] | (vbe_info[19] << 8)) * 64;

    // The OEM name is a far pointer into the video BIOS
    char far* oem = (char far*)MK_FP(vbe_info[8] | (vbe_info[9] << 8),
                                     vbe_info[6] | (vbe_info[7] << 8));
    for (i = 0; i < (int)sizeof(vesa_oem) - 1 && oem[i] != '\0'; i++) {
        vesa_oem[i] = oem[i];
    }
    vesa_oem[i] = '\0';

    // Mode numbers the card offers, terminated by 0xFFFF
    unsigned far* list = (unsigned far*)MK_FP(vbe_info[16] | (vbe_info[17] << 8),
                                              vbe_info[14] | (vbe_info[15] << 8));
    for (i = 0; i < MAX_CARD_MODES && list[i] != 0xFFFF; i++) {
        card_modes[i] = list[i];
    }
    card_count = i;
}

// INT 10h AX=4F01h: fill mode_info for a VESA mode
int get_mode_info(int mode) {
    struct REGPACK reg;
    memset(&reg, 0, sizeof(reg)); // no stale values in unused registers
    reg.r_ax = 0x4F01;
    reg.r_cx = mode;
    reg.r_es = FP_SEG(mode_info);
    reg.r_di = FP_OFF(mode_info);
    intr(VIDEO_INT, &reg);
    return reg.r_ax == 0x004F;
}

unsigned mode_attributes() {
    return mode_info[0] | (mode_info[1] << 8);
}

// Copy resolution and depth from mode_info into m
void apply_mode_info(ModeInfo* m) {
    m->width = mode_info[18] | (mode_info[19] << 8);
    m->height = mode_info[20] | (mode_info[21] << 8);
    if (mode_attributes() & 0x10) {
        m->cell_h = 0;
        m->bpp = mode_info[25];
        if (m->bpp == 16 && mode_info[33] == 5) m->bpp = 15; // 5:5:5 reported as 16
    } else {
        m->cell_h = mode_info[23] ? mode_info[23] : 16;
        m->bpp = 0;
    }
}

int card_has_mode(int mode) {
    int i;
    for (i = 0; i < card_count; i++) {
        if (card_modes[i] == mode) return 1;
    }
    return 0;
}

int is_standard_vesa(int mode) {
    int i;
    for (i = 0; i < (int)(sizeof(vesa_standard) / sizeof(vesa_standard[0])); i++) {
        if (vesa_standard[i].mode_value == mode) return 1;
    }
    return 0;
}

int vga_present() {
    union REGS regs;
    regs.x.ax = 0x1A00;     // Read display combination code (VGA only)
    int86(VIDEO_INT, &regs, &regs);
    return regs.h.al == 0x1A;
}

/* --- Mode Lists --- */
void add_mode(const ModeInfo* m) {
    if (m->cell_h) {
        if (text_count < MAX_MODES) text_list[text_count++] = *m;
    } else {
        if (gfx_count < MAX_MODES) gfx_list[gfx_count++] = *m;
    }
}

int mode_order(const ModeInfo* a, const ModeInfo* b) {
    if (a->width != b->width) return a->width - b->width;
    if (a->height != b->height) return a->height - b->height;
    if (a->bpp != b->bpp) return a->bpp - b->bpp;
    return a->mode_value - b->mode_value;
}

// Insertion sort of list[from..count-1] by resolution, then depth
void sort_modes(ModeInfo* list, int from, int count) {
    int i, j;
    ModeInfo t;
    for (i = from + 1; i < count; i++) {
        t = list[i];
        for (j = i - 1; j >= from && mode_order(&list[j], &t) > 0; j--) list[j + 1] = list[j];
        list[j + 1] = t;
    }
}

void build_mode_lists() {
    int i, gfx_vesa, text_vesa, vga = has_vga = vga_present();
    ModeInfo m;
    char chip[48];

    gfx_count = text_count = 0;

    // --- Standard VGA modes ---
    for (i = 0; i < (int)(sizeof(vga_graphics) / sizeof(vga_graphics[0])); i++) {
        m = vga_graphics[i];
        if (!vga && m.mode_value >= 0x11) m.status = MODE_MISSING;  // VGA-only modes
        add_mode(&m);
    }
    for (i = 0; i < (int)(sizeof(vga_text) / sizeof(vga_text[0])); i++) {
        m = vga_text[i];
        // These need VGA scan line control; never reprogram an EGA (fixed frequency) monitor
        if (!vga && (m.mode_value == MODE_80X50 || m.mode_value == MODE_80X30 ||
                     m.mode_value == MODE_80X43 ||
                     m.mode_value >= MODE_SQ25)) m.status = MODE_MISSING;
        add_mode(&m);
    }

    // --- VESA modes: the standard numbers, then whatever else the card has ---
    gfx_vesa = gfx_count;
    text_vesa = text_count;
    for (i = 0; i < (int)(sizeof(vesa_standard) / sizeof(vesa_standard[0])); i++) {
        m = vesa_standard[i];
        m.status = MODE_MISSING;
        if (card_has_mode(m.mode_value) && get_mode_info(m.mode_value)) {
            if (mode_attributes() & 0x01) m.status = MODE_OK;
            if (mode_attributes() & 0x02) apply_mode_info(&m);
        }
        add_mode(&m);
    }
    for (i = 0; i < card_count; i++) {
        if (is_standard_vesa(card_modes[i]) || card_modes[i] < 0x14) continue;
        if (!get_mode_info(card_modes[i])) continue;
        if ((mode_attributes() & 0x03) != 0x03) continue; // unsupported or no details
        m.mode_value = card_modes[i];
        m.status = MODE_OK;
        apply_mode_info(&m);
        m.note = m.cell_h ? "VESA" : NULL;
        add_mode(&m);
    }
    sort_modes(gfx_list, gfx_vesa, gfx_count);
    sort_modes(text_list, text_vesa, text_count);

    // --- Chipset-specific text modes, greyed out on other chipsets ---
    strcpy(chip, vesa_oem);
    strupr(chip);
    for (i = 0; i < (int)(sizeof(oem_text) / sizeof(oem_text[0])); i++) {
        m = oem_text[i];
        if (strncmp(m.note, "Tseng", 5) == 0) {
            if (!strstr(chip, "TSENG") && !strstr(chip, "ET4000")) m.status = MODE_OTHER_CHIP;
        } else if (!strstr(chip, "TRIDENT")) {
            m.status = MODE_OTHER_CHIP;
        }
        add_mode(&m);
    }
}

const char* color_name(int bpp) {
    switch (bpp) {
        case 1: return "2 colors";
        case 2: return "4 colors";
        case 4: return "16 colors";
        case 8: return "256 colors";
        case 15: return "32K colors";
        case 16: return "64K colors";
        default: return "16M colors";
    }
}

void mode_label(const ModeInfo* m, char* buf) {
    // The font tricks are really mode 3 with another font
    int shown = is_mode3_variant(m->mode_value) ? 0x03 : m->mode_value;
    if (m->width == 0) {        // tried by number, size not known yet
        sprintf(buf, "Mode 0x%02X", shown);
    } else if (m->mode_value >= MODE_SQ25 && m->mode_value <= MODE_WIDE23 && m->cell_h) {
        sprintf(buf, "(custom) %dx%d, %s", m->width, m->height, m->note ? m->note : "");
    } else if (m->cell_h) {
        sprintf(buf, "Mode 0x%02X: %dx%d, %s", shown, m->width, m->height, m->note ? m->note : "VESA");
    } else {
        sprintf(buf, "Mode 0x%02X: %dx%d, %s", shown, m->width, m->height,
                m->note ? m->note : color_name(m->bpp));
    }
}

ModeInfo* list_modes() {
    return is_graphics ? gfx_list : text_list;
}

int list_count() {
    return is_graphics ? gfx_count : text_count;
}

// 1-9 then A-Z select the first 35 entries
char hotkey_char(int i) {
    if (i < 9) return '1' + i;
    if (i < 35) return 'A' + i - 9;
    return ' ';
}

// VGA Graphics Controller register (port 3CEh)
unsigned char gc_read(int index) {
    outportb(0x3CE, index);
    return inportb(0x3CF);
}

// Hardware check: text mode (GC 6 bit 0 clear) mapped at B800 (bits 2-3 = 11)
int hw_color_text() {
    unsigned char misc = gc_read(6);
    return !(misc & 0x01) && ((misc >> 2) & 0x03) == 0x03;
}

// The UI writes straight to B800 text memory, so it needs a color text mode
int is_ui_mode() {
    int i, text_mode = (video_mode == 0x02 || video_mode == 0x03);
    for (i = 0; i < text_count && !text_mode; i++) {
        if (text_list[i].mode_value == video_mode && video_mode != 0x07) text_mode = 1;
    }
    if (!text_mode) text_mode = hw_color_text();  // e.g. an OEM mode tried by number
    return text_mode && SCREEN_COLS >= 40 && SCREEN_ROWS >= 25;
}

// Fill in a mode tried by number from what the BIOS just set up
void describe_current_mode(ModeInfo* m) {
    int cols = *(unsigned far*)MK_FP(0x40, 0x4A);
    int rows = *(unsigned char far*)MK_FP(0x40, 0x84) + 1;
    int cell = *(unsigned far*)MK_FP(0x40, 0x85);
    if (cell == 0) cell = 16;
    if (rows < 10) rows = 25;

    if (!(gc_read(6) & 0x01)) {             // text mode
        m->width = cols;
        m->height = rows;
        m->cell_h = cell;
        m->bpp = 0;
        m->note = "custom";
    } else {                                // graphics: the BIOS keeps a text grid for TTY output
        m->width = cols * 8;
        m->height = rows * cell;
        // The grid can round the height down (800x600 -> 37 rows of 16 = 592),
        // so prefer the CRTC's vertical display end (CR12 + overflow bits in CR07)
        outportb(0x3D4, 0x07); unsigned char ovf = inportb(0x3D5);
        outportb(0x3D4, 0x09); unsigned char msl = inportb(0x3D5);
        outportb(0x3D4, 0x12); unsigned char vde = inportb(0x3D5);
        int lines = (vde | ((ovf & 0x02) << 7) | ((ovf & 0x40) << 3)) + 1;
        lines /= (msl & 0x1F) + 1;          // scan line doubling (200-line modes)
        if (msl & 0x80) lines /= 2;         // double scan bit
        if (lines >= m->height && lines <= m->height + cell) m->height = lines;
        m->cell_h = 0;
        m->bpp = (gc_read(5) & 0x40) ? 8 : 4; // GC 5 bit 6 = 256 color shift mode
        m->note = NULL;
    }
}

void wait_vsync() {
    while ((inportb(0x3DA) & 0x08));
    while (!(inportb(0x3DA) & 0x08));
}

/* --- Mouse Cursor Glyph --- */
void load_cursor_glyph() {
    struct REGPACK reg;
    memset(&reg, 0, sizeof(reg)); // no stale values in unused registers
    if (font_height > 16) return;
    reg.r_ax = 0x1100;
    reg.r_bx = font_height << 8;
    reg.r_cx = 1;
    reg.r_dx = CURSOR_CHAR;
    if (font_height <= 8) {
        reg.r_es = FP_SEG(mouse_arrow88);
        reg.r_bp = FP_OFF(mouse_arrow88);
    } else {
        reg.r_es = FP_SEG(mouse_arrow);
        reg.r_bp = FP_OFF(mouse_arrow);
    }
    intr(VIDEO_INT, &reg);
}

// Put the ROM glyph back for CURSOR_CHAR before returning to DOS
void restore_cursor_glyph() {
    struct REGPACK reg;
    memset(&reg, 0, sizeof(reg)); // no stale values in unused registers
    int rom_font;

    if (font_height == 16) rom_font = 6;
    else if (font_height == 14) rom_font = 2;
    else if (font_height == 8) rom_font = 3;
    else return;

    reg.r_ax = 0x1130;          // Get font information
    reg.r_bx = rom_font << 8;
    intr(VIDEO_INT, &reg);

    reg.r_bp += CURSOR_CHAR * font_height;
    reg.r_ax = 0x1100;          // Load user font (ES:BP already points at it)
    reg.r_bx = font_height << 8;
    reg.r_cx = 1;
    reg.r_dx = CURSOR_CHAR;
    intr(VIDEO_INT, &reg);
}

/* --- Mouse Driver --- */
void show_mouse() {
    if (!mouse_installed) return;

    if (!use_software_cursor) {
        union REGS regs;
        regs.x.ax = 0x0001;
        int86(MOUSE_INT, &regs, &regs);
    }

    // Draw the software cursor and save what's underneath
    if (use_software_cursor && !software_cursor_visible) {
        unsigned char far* vram = (unsigned char far*)MK_FP(VIDEO_ADDRESS, 0x0000);
        if (mouse_y < SCREEN_ROWS && mouse_x < SCREEN_COLS) {
            int offset = (mouse_y * SCREEN_COLS + mouse_x) * 2;
            saved_char = vram[offset];
            saved_attr = vram[offset + 1];
            vram[offset] = CURSOR_CHAR;
            vram[offset + 1] = (saved_attr & 0xF0) | 0x0F; // Keep background, white arrow
        }
        saved_mouse_x = mouse_x;
        saved_mouse_y = mouse_y;
        software_cursor_visible = 1;
    }
}

void hide_mouse() {
    if (!mouse_installed) return;

    if (!use_software_cursor) {
        union REGS regs;
        regs.x.ax = 0x0002;
        int86(MOUSE_INT, &regs, &regs);
    }

    // Restore what was under the software cursor
    if (use_software_cursor && software_cursor_visible) {
        unsigned char far* vram = (unsigned char far*)MK_FP(VIDEO_ADDRESS, 0x0000);
        if (saved_mouse_y < SCREEN_ROWS && saved_mouse_x < SCREEN_COLS) {
            int offset = (saved_mouse_y * SCREEN_COLS + saved_mouse_x) * 2;
            vram[offset] = saved_char;
            vram[offset + 1] = saved_attr;
        }
        software_cursor_visible = 0;
    }
}

int init_mouse() {
    union REGS regs;
    regs.x.ax = 0x0000;
    int86(MOUSE_INT, &regs, &regs);

    // If AX is 0xFFFF, a mouse driver is installed and working
    if (regs.x.ax == 0xFFFF) {
        mouse_installed = 1;
        software_cursor_visible = 0;

        regs.x.ax = 0x000A;     // Text cursor: our arrow glyph, keep background
        regs.x.bx = 0x0000;
        regs.x.cx = 0xF000;
        regs.x.dx = 0x0F00 | CURSOR_CHAR;
        int86(MOUSE_INT, &regs, &regs);

        regs.x.ax = 0x0011;     // CuteMouse wheel API check: AX = 'WM'
        int86(MOUSE_INT, &regs, &regs);
        mouse_wheel = (regs.x.ax == 0x574D);

        show_mouse(); // reset leaves the cursor hidden
        return 1;
    }

    mouse_installed = 0;
    return 0;
}

void set_mouse_range(int cols, int rows) {
    if (!mouse_installed) return;

    union REGS regs;

    int max_x = (cols <= 80) ? 639 : (cols * 8 - 1);
    int max_y = (cols <= 80) ? ((rows * 8) - 1) : (rows * font_height - 1);

    regs.x.ax = 0x0007;
    regs.x.cx = 0;
    regs.x.dx = max_x;
    int86(MOUSE_INT, &regs, &regs);

    regs.x.ax = 0x0008;
    regs.x.cx = 0;
    regs.x.dx = max_y;
    int86(MOUSE_INT, &regs, &regs);
}

void update_mouse() {
    if (!mouse_installed) return;

    union REGS regs;
    regs.x.ax = 0x0003;
    int86(MOUSE_INT, &regs, &regs);

    int divisor_y = (SCREEN_COLS > 80) ? font_height : 8;
    int new_x = regs.x.cx / (SCREEN_COLS <= 40 ? 16 : 8);
    int new_y = regs.x.dx / divisor_y;

    if (use_software_cursor && software_cursor_visible) {
        if (new_x != mouse_x || new_y != mouse_y) {
            hide_mouse();
            mouse_x = new_x;
            mouse_y = new_y;
            show_mouse();
        }
    } else {
        mouse_x = new_x;
        mouse_y = new_y;
    }

    mouse_left = (regs.x.bx & 1);
    if (mouse_wheel) wheel_delta += (signed char)regs.h.bh;
}

/* --- List Box --- */
int lb_bottom() {
    return SCREEN_ROWS - (NARROW ? 8 : 6);
}

// Top row of the Try Mode / Apply buttons
int btn_row() {
    return SCREEN_ROWS - 7;
}

int visible_rows() {
    return lb_bottom() - LB_TOP - 1;
}

int apply_btn_col() {
    return SCREEN_COLS - 3 - 8; // "Apply" box is 9 wide, right aligned
}

int try_btn_col() {
    return apply_btn_col() - 13; // "Try Mode" box is 12 wide, left of Apply
}

// Which list entry is at screen cell (x, y), or -1
int item_at(int x, int y) {
    int i = top_item + (y - LB_TOP - 1);
    if (y <= LB_TOP || y >= lb_bottom()) return -1;
    if (x < ITEM_COL || x >= ITEM_COL + ITEM_W) return -1;
    return (i < list_count()) ? i : -1;
}

void scroll_to(int top) {
    int max_top = list_count() - visible_rows();
    if (max_top < 0) max_top = 0;
    if (top > max_top) top = max_top;
    if (top < 0) top = 0;
    if (top != top_item) {
        top_item = top;
        dirty = 1;
    }
}

void ensure_visible() {
    if (sel < top_item) scroll_to(sel);
    else if (sel >= top_item + visible_rows()) scroll_to(sel - visible_rows() + 1);
    else scroll_to(top_item); // re-clamp after a screen size change
}

// Row of the scrollbar thumb, between the two arrow rows
int thumb_row() {
    int track = visible_rows() - 2;
    int max_top = list_count() - visible_rows();
    return LB_TOP + 2 + (int)((long)top_item * (track - 1) / max_top);
}

/* --- Settings > Graphics Tab --- */
// Theme option columns, as on PAL's settings page: Black, White, Blue, Green, Red
static const int opt_x1_wide[5] = {27, 38, 49, 59, 70};
static const int opt_x2_wide[5] = {35, 46, 56, 67, 76};
// 40 columns: "BG Blk( ) ..." items 6 wide, 1 apart, from column 5
static const int opt_x1_narrow[5] = {5, 12, 19, 26, 33};
static const int opt_x2_narrow[5] = {10, 17, 24, 31, 38};
#define opt_x1 (NARROW ? opt_x1_narrow : opt_x1_wide)
#define opt_x2 (NARROW ? opt_x2_narrow : opt_x2_wide)

int theme_rows() {
    return setting_color ? 4 : 2;   // Selection and Critical need color
}

// Which control is at screen cell (x, y), or 0
int gfx_control_at(int x, int y) {
    int r, o;
    if (y == 7 && x >= 4 && x <= 10) return CTL_HOVER_OFF;
    if (y == 8 && x >= 4 && x <= 10) return CTL_HOVER_ON;
    if (y == 10 && x >= 2 && x <= 17) return CTL_COLOR;
    if (y == 13 && x >= 4 && x <= 25) return CTL_ANSI;
    if (y == 14 && x >= 4 && x <= 26) return CTL_EXT_ASCII;
    r = y - THEME_ROW;
    if (r < 0 || r >= theme_rows()) return 0;
    for (o = 0; o < (setting_color ? 5 : 2); o++) {
        if (x >= opt_x1[o] && x <= opt_x2[o]) return CTL_THEME + r * 5 + o;
    }
    return 0;
}

unsigned char ctl_color(int id) {
    return (hover_id == HOVER_CTRL + id) ? CLR_HILITE : CLR_NORMAL;
}

void draw_graphics_tab() {
    static const char* row_names[4] = {
        "Background Color(BG)", "Foreground Color(FG)",
        "Selection  Color(BG)", "Critical   Color(BG)"
    };
    static const char* opt_names[5] = {"Black", "White", "Blue", "Green", "Red"};
    int vals[4], r, o, x, val, mark;
    char buf[40];

    // Without color, BG/FG show as black or white
    vals[0] = setting_color ? setting_bg_color : ((setting_bg_color == 7) ? 7 : 0);
    vals[1] = setting_color ? setting_fg_color : ((vals[0] == 7) ? 0 : 7);
    vals[2] = setting_sel_color;
    vals[3] = setting_crit_color;

    print_str(6, 2, "Hover Effects:", CLR_NORMAL);
    sprintf(buf, "(%c) Off", setting_hover_effects ? ' ' : 0x07);
    print_str(7, 4, buf, ctl_color(CTL_HOVER_OFF));
    sprintf(buf, "(%c) On ", setting_hover_effects ? 0x07 : ' ');
    print_str(8, 4, buf, ctl_color(CTL_HOVER_ON));

    sprintf(buf, "Enable Color [%c]", setting_color ? 0xFB : ' ');
    print_str(10, 2, buf, ctl_color(CTL_COLOR));

    print_str(12, 2, "ANSI vs Extended ASCII Mode:", CLR_NORMAL);
    sprintf(buf, "(%c) Standard ANSI Mode", setting_ext_ascii ? ' ' : 0x07);
    print_str(13, 4, buf, ctl_color(CTL_ANSI));
    sprintf(buf, "(%c) Extended ASCII Mode", setting_ext_ascii ? 0x07 : ' ');
    print_str(14, 4, buf, ctl_color(CTL_EXT_ASCII));

    if (NARROW) {
        static const char* short_rows[4] = {"BG", "FG", "SL", "CR"};
        static const char* short_opts[5] = {"Blk", "Wht", "Blu", "Grn", "Red"};
        print_str(16, 2, "Theme: SL=selection CR=critical", CLR_NORMAL);
        for (r = 0; r < theme_rows(); r++) {
            val = vals[r];
            print_field(THEME_ROW + r, 2, short_rows[r], 3, CLR_NORMAL);
            for (o = 0; o < 5; o++) {
                if (o >= (setting_color ? 5 : 2)) {
                    print_field(THEME_ROW + r, opt_x1[o], "", 7, CLR_NORMAL);
                    continue;
                }
                if (o == 0) mark = (val == 0);
                else if (o == 1) mark = (val == 7);
                else mark = (val != 0 && val != 7 && (val & (1 << (o - 2))));
                if (o < 2) sprintf(buf, "%s(%c)", short_opts[o], mark ? 0x07 : ' ');
                else sprintf(buf, "%s[%c]", short_opts[o], mark ? 0xFB : ' ');
                print_str(THEME_ROW + r, opt_x1[o], buf, ctl_color(CTL_THEME + r * 5 + o));
            }
        }
        return;
    }

    print_str(16, 2, "Theme Settings:", CLR_NORMAL);
    for (r = 0; r < theme_rows(); r++) {
        val = vals[r];
        sprintf(buf, "  %s - ", row_names[r]);
        print_str(THEME_ROW + r, 2, buf, CLR_NORMAL);
        x = opt_x1[0];
        for (o = 0; o < (setting_color ? 5 : 2); o++) {
            if (o > 0) { print_str(THEME_ROW + r, x, ", ", CLR_NORMAL); x += 2; }
            if (o == 0) mark = (val == 0);
            else if (o == 1) mark = (val == 7);
            else mark = (val != 0 && val != 7 && (val & (1 << (o - 2))));
            if (o < 2) sprintf(buf, "%s (%c)", opt_names[o], mark ? 0x07 : ' ');
            else sprintf(buf, "%s [%c]", opt_names[o], mark ? 0xFB : ' ');
            print_str(THEME_ROW + r, x, buf, ctl_color(CTL_THEME + r * 5 + o));
            x += strlen(buf);
        }
    }
}

// Divider left of the Back tab (in 40 columns it shares the last tab's divider)
int back_col() {
    return SCREEN_COLS - 1 - (NARROW ? 10 : 8);
}

// In 40 columns list labels drop their 'Mode ' prefix to fit
const char* short_label(const char* label) {
    return (NARROW && !strncmp(label, "Mode ", 5)) ? label + 5 : label;
}

int hover_at(int x, int y) {
    int right = SCREEN_COLS - 1;
    if (y == 1) {
        if (x >= 1 && x <= 10) return HOVER_SETTINGS;
        if (x >= right - 3 && x <= right - 1) return HOVER_CLOSE;
        return HOVER_NONE;
    }
    if (current_page == 0) {
        if (in_button(x, y, BTN_ROW, GFX_BTN_COL, "Graphics Mode")) return HOVER_GFX_BTN;
        if (in_button(x, y, BTN_ROW, TXT_BTN_COL, "Text Mode")) return HOVER_TEXT_BTN;
        if (in_button(x, y, btn_row(), apply_btn_col(), "Apply")) return HOVER_APPLY;
        if (in_button(x, y, btn_row(), try_btn_col(), "Try Mode")) return HOVER_TRY;
    } else {
        int t;
        if (settings_tab == TAB_GRAPHICS && (t = gfx_control_at(x, y)) != 0) return HOVER_CTRL + t;
        if (y != TAB_ROW) return HOVER_NONE;
        for (t = 0; t < TAB_COUNT; t++) {
            if (x > tab_left[t] && x < tab_right[t]) return HOVER_TAB + t;
        }
        if (x > back_col() && x < SCREEN_COLS - 1) return HOVER_BACK;
    }
    return HOVER_NONE;
}

void set_status(const char* msg, unsigned char color) {
    strncpy(status_msg, msg, sizeof(status_msg) - 1);
    status_msg[sizeof(status_msg) - 1] = '\0';
    status_color = color;
    dirty = 1;
}

/* --- Drawing --- */
void draw_frame_ui() {
    int c;
    int right = SCREEN_COLS - 1;
    int bottom = SCREEN_ROWS - 1;

    fill_area(0, 0, bottom, right, CLR_NORMAL);
    draw_box(0, 0, bottom, right, CLR_NORMAL);

    // --- Title bar: Settings | title | X ---
    for (c = 1; c < right; c++) set_char(2, c, 0xC4, CLR_NORMAL);
    set_char(2, 0, 0xC3, CLR_NORMAL);
    set_char(2, right, 0xB4, CLR_NORMAL);

    set_char(0, 11, 0xC2, CLR_NORMAL);
    set_char(1, 11, 0xB3, CLR_NORMAL);
    set_char(2, 11, 0xC1, CLR_NORMAL);
    set_char(0, right - 4, 0xC2, CLR_NORMAL);
    set_char(1, right - 4, 0xB3, CLR_NORMAL);
    set_char(2, right - 4, 0xC1, CLR_NORMAL);

    print_str(1, 13, NARROW ? "Mode Changer v" RESCHANG_VERSION
                            : "Dos Resolution/Mode Changer v" RESCHANG_VERSION, CLR_NORMAL);

    if (current_page == 0) {
        print_str(3, 2, "Mode Select:", CLR_NORMAL);
        draw_box(LB_TOP, LB_LEFT, lb_bottom(), LB_RIGHT, CLR_NORMAL);
        return;
    }

    // --- Settings page: tab bar ---
    int t, back = back_col();
    int sep = TAB_ROW + 1;

    for (c = 1; c < right; c++) set_char(sep, c, 0xC4, CLR_NORMAL);
    set_char(sep, 0, 0xC3, CLR_NORMAL);
    set_char(sep, right, 0xB4, CLR_NORMAL);

    // Dividers join the title bar line above and the separator below
    for (t = 0; t < TAB_COUNT; t++) {
        c = tab_right[t];
        set_char(TAB_ROW - 1, c, 0xC2, CLR_NORMAL);
        set_char(TAB_ROW, c, 0xB3, CLR_NORMAL);
        set_char(sep, c, 0xC1, CLR_NORMAL);
    }
    set_char(TAB_ROW - 1, back, 0xC2, CLR_NORMAL);
    set_char(TAB_ROW, back, 0xB3, CLR_NORMAL);
    set_char(sep, back, 0xC1, CLR_NORMAL);

    // The active tab opens into the page below it
    for (c = tab_left[settings_tab] + 1; c < tab_right[settings_tab]; c++) set_char(sep, c, ' ', CLR_NORMAL);
    set_char(sep, tab_left[settings_tab], (settings_tab == 0) ? 0xB3 : 0xD9, CLR_NORMAL);
    set_char(sep, tab_right[settings_tab], 0xC0, CLR_NORMAL);

    // --- Tab contents (Graphics is drawn by draw_dynamic for its hover effects) ---
    char buf[80];
    if (settings_tab == TAB_OTHER) {
        sprintf(buf, NARROW ? "Mouse : %s%s" : "Mouse driver  : %s%s",
                mouse_installed ? "installed" : "not found",
                mouse_wheel ? (NARROW ? ", wheel" : ", wheel supported") : "");
        print_str(6, 2, buf, CLR_NORMAL);
        return;
    }
    if (settings_tab != TAB_DISPLAY) return;

    if (NARROW) {
        sprintf(buf, "Mode  : 0x%02X, %dx%d, 8x%d font",
                video_mode, SCREEN_COLS, SCREEN_ROWS, font_height);
        print_str(6, 2, buf, CLR_NORMAL);
        if (vesa_version) {
            sprintf(buf, "VESA  : %d.%d, %d modes",
                    vesa_version >> 8, vesa_version & 0xFF, card_count);
            print_str(7, 2, buf, CLR_NORMAL);
            sprintf(buf, "Card  : %.28s", vesa_oem);
            print_str(8, 2, buf, CLR_NORMAL);
            sprintf(buf, "Memory: %ld KB", vesa_mem_kb);
            print_str(9, 2, buf, CLR_NORMAL);
        } else {
            print_str(7, 2, "VESA  : not available", CLR_NORMAL);
        }
        return;
    }

    sprintf(buf, "Current mode  : 0x%02X, %d x %d text, 8x%d font",
            video_mode, SCREEN_COLS, SCREEN_ROWS, font_height);
    print_str(6, 2, buf, CLR_NORMAL);

    if (vesa_version) {
        sprintf(buf, "VESA BIOS     : %d.%d, %d modes offered",
                vesa_version >> 8, vesa_version & 0xFF, card_count);
        print_str(7, 2, buf, CLR_NORMAL);
        sprintf(buf, "Adapter       : %.50s", vesa_oem);
        print_str(8, 2, buf, CLR_NORMAL);
        sprintf(buf, "Video memory  : %ld KB", vesa_mem_kb);
        print_str(9, 2, buf, CLR_NORMAL);
    } else {
        print_str(7, 2, "VESA BIOS     : not available (VESA modes greyed out)", CLR_NORMAL);
    }
}

// Monitor-style preview of a mode: box shaped like its aspect ratio
void draw_preview(const ModeInfo* m) {
    char buf[40];
    int px_w, px_h, inner_h, top, left, center;
    int a, b, g;

    // Anchor to the right edge so it stays put on wide (132 col) screens
    left = SCREEN_COLS - 3 - (PV_W + 1);
    center = left + 1 + PV_W / 2;
    fill_area(3, LB_RIGHT + 1, lb_bottom() - 2, SCREEN_COLS - 2, CLR_NORMAL);

    if (m->cell_h) {            // text mode: approximate pixel size of the grid
        px_w = m->width * (m->mode_value >= MODE_TALL34 && m->mode_value <= MODE_WIDE28 ? 9 : 8);
        px_h = m->height * m->cell_h;
    } else {
        px_w = m->width;
        px_h = m->height;
    }

    // Character cells are about twice as tall as wide, so halve the height
    inner_h = (int)(((long)PV_W * px_h + px_w) / (2L * px_w));
    if (inner_h < 2) inner_h = 2;
    if (inner_h > PV_MAX_H) inner_h = PV_MAX_H;

    top = PV_CENTER_ROW - (inner_h + 2) / 2;
    draw_box(top, left, top + inner_h + 1, left + PV_W + 1, CLR_NORMAL);

    sprintf(buf, "%dx%d", m->width, m->height);
    print_str(top + 1 + (inner_h - 1) / 2, center - strlen(buf) / 2, buf, CLR_NORMAL);

    // Aspect ratio and depth below the box
    if (m->cell_h) {
        sprintf(buf, "Text, %dx%d font", m->mode_value >= MODE_TALL34 && m->mode_value <= MODE_WIDE28 ? 9 : 8, m->cell_h);
        print_str(top + inner_h + 3, center - strlen(buf) / 2, buf, CLR_NORMAL);
        return;
    }

    a = m->width; b = m->height;
    while (b) { g = a % b; a = b; b = g; }   // gcd ends up in a
    g = a;
    a = m->width / g;
    b = m->height / g;
    if (a == 8 && b == 5) sprintf(buf, "16:10");
    else if (a <= 21 && b <= 21) sprintf(buf, "%d:%d", a, b);
    else sprintf(buf, "%d.%02d:1", m->width / m->height,
                 (int)((long)(m->width % m->height) * 100 / m->height));
    print_str(top + inner_h + 3, center - strlen(buf) / 2, buf, CLR_NORMAL);

    sprintf(buf, "%d-bit color", m->bpp);
    print_str(top + inner_h + 4, center - strlen(buf) / 2, buf, CLR_DIM);
}

void draw_list() {
    int i, r;
    ModeInfo* modes = list_modes();
    int count = list_count();
    int vis = visible_rows();
    char buf[80], label[60];

    for (r = 0; r < vis; r++) {
        i = top_item + r;
        if (i >= count) {
            print_field(LB_TOP + 1 + r, ITEM_COL, "", ITEM_W, CLR_NORMAL);
            continue;
        }
        unsigned char color = (modes[i].status == MODE_OK) ? CLR_NORMAL : CLR_DIM;
        if (i == hover_item) color = CLR_HILITE;
        else if (i == sel) color = CLR_SELECT;
        mode_label(&modes[i], label);
        sprintf(buf, " %c%c %s", hotkey_char(i), (i < 35) ? '.' : ' ', short_label(label));
        print_field(LB_TOP + 1 + r, ITEM_COL, buf, ITEM_W, color);
    }

    // --- Scrollbar: only when the list does not fit ---
    for (r = 0; r < vis; r++) set_char(LB_TOP + 1 + r, SB_COL, ' ', CLR_NORMAL);
    if (count > vis) {
        set_char(LB_TOP + 1, SB_COL, 0x1E, CLR_NORMAL);
        set_char(lb_bottom() - 1, SB_COL, 0x1F, CLR_NORMAL);
        for (r = LB_TOP + 2; r < lb_bottom() - 1; r++) set_char(r, SB_COL, 0xB0, CLR_DIM);
        set_char(thumb_row(), SB_COL, 0xDB, CLR_NORMAL);
    }
}

void draw_dynamic() {
    int right = SCREEN_COLS - 1;
    char buf[100], label[60];

    // --- Title bar buttons ---
    print_str(1, 1, " Settings ", (current_page == 1 || hover_id == HOVER_SETTINGS) ? CLR_HILITE : CLR_NORMAL);
    print_str(1, right - 3, " X ", (hover_id == HOVER_CLOSE) ? CLR_CRIT : CLR_NORMAL);

    if (current_page == 1) {
        int t;
        for (t = 0; t < TAB_COUNT; t++) {
            int lit = (t == settings_tab || hover_id == HOVER_TAB + t);
            print_str(TAB_ROW, tab_left[t] + 1, tab_labels[t], lit ? CLR_HILITE : CLR_NORMAL);
        }
        print_str(TAB_ROW, back_col() + 1, "\x1B Back ", (hover_id == HOVER_BACK) ? CLR_CRIT : CLR_NORMAL);
        if (settings_tab == TAB_GRAPHICS) draw_graphics_tab();
        return;
    }

    draw_button(BTN_ROW, GFX_BTN_COL, "Graphics Mode",
                (is_graphics || hover_id == HOVER_GFX_BTN) ? CLR_HILITE : CLR_NORMAL);
    draw_button(BTN_ROW, TXT_BTN_COL, "Text Mode",
                (!is_graphics || hover_id == HOVER_TEXT_BTN) ? CLR_HILITE : CLR_NORMAL);

    draw_list();

    const ModeInfo* m = &list_modes()[sel];
    if (!NARROW) draw_preview(m);

    unsigned char apply_color = CLR_NORMAL;
    if (m->status == MODE_MISSING) apply_color = CLR_DIM;
    else if (hover_id == HOVER_APPLY) apply_color = CLR_HILITE;
    draw_button(btn_row(), apply_btn_col(), "Apply", apply_color);
    draw_button(btn_row(), try_btn_col(), "Try Mode",
                (hover_id == HOVER_TRY) ? CLR_HILITE : CLR_NORMAL);

    // --- Selected mode and status/hint lines ---
    mode_label(m, label);
    if (NARROW) {
        if (m->status == MODE_MISSING) sprintf(buf, "%s - not supported", short_label(label));
        else if (m->status == MODE_OTHER_CHIP) sprintf(buf, "%s - other cards", short_label(label));
        else sprintf(buf, "Selected: %s", short_label(label));
    }
    else if (m->status == MODE_MISSING) sprintf(buf, "Selected: %s - not supported by this card", label);
    else if (m->status == MODE_OTHER_CHIP) sprintf(buf, "Selected: %s - for other cards, may fail", label);
    else sprintf(buf, "Selected: %s", label);
    print_field(SCREEN_ROWS - 4, 2, buf, SCREEN_COLS - 4, CLR_NORMAL);

    if (status_msg[0]) {
        print_field(SCREEN_ROWS - 3, 2, status_msg, SCREEN_COLS - 4, status_color);
    } else {
        print_field(SCREEN_ROWS - 3, 2, NARROW
                    ? "Enter:apply Tab:list F2:set F3:try"
                    : "Dbl-click/Enter: apply  Tab: Gfx/Text  F2: settings  F3: try mode  Esc: quit",
                    SCREEN_COLS - 4, CLR_DIM);
    }
}

void redraw_all() {
    hide_mouse();
    draw_frame_ui();
    draw_dynamic();
    show_mouse();
    dirty = 0;
}

void redraw_dynamic() {
    hide_mouse();
    draw_dynamic();
    show_mouse();
    dirty = 0;
}

// (Re)initialise the text screen, cursor glyph and mouse for the UI
void setup_ui() {
    use_software_cursor = !(SCREEN_COLS == 80 && SCREEN_ROWS == 25);
    load_cursor_glyph();
    enable_bright_backgrounds(1);
    hide_text_cursor();
    init_mouse();
    set_mouse_range(SCREEN_COLS, SCREEN_ROWS);
    ensure_visible();
    redraw_all();
}

void show_page(int page) {
    current_page = page;
    hover_id = HOVER_NONE;
    hover_item = -1;
    redraw_all();
}

void show_tab(int tab) {
    settings_tab = tab;
    redraw_all();
}

void click_control(int id) {
    if (id == CTL_HOVER_OFF) setting_hover_effects = 0;
    else if (id == CTL_HOVER_ON) setting_hover_effects = 1;
    else if (id == CTL_ANSI) setting_ext_ascii = 0;
    else if (id == CTL_EXT_ASCII) setting_ext_ascii = 1;
    else if (id == CTL_COLOR) {
        setting_color = !setting_color;
        if (!setting_color) {           // back to black on white or white on black
            setting_bg_color = (setting_bg_color == 7) ? 7 : 0;
            setting_fg_color = (setting_bg_color == 7) ? 0 : 7;
        }
    } else if (id >= CTL_THEME) {
        int r = (id - CTL_THEME) / 5, o = (id - CTL_THEME) % 5;
        int* v = (r == 0) ? &setting_bg_color : (r == 1) ? &setting_fg_color :
                 (r == 2) ? &setting_sel_color : &setting_crit_color;
        if (o == 0) *v = 0;
        else if (o == 1) *v = 7;
        else if (setting_color) *v ^= 1 << (o - 2);     // Blue, Green, Red bits
        // Never let text and background become the same color
        if (r == 0 && setting_bg_color == setting_fg_color) setting_fg_color = (setting_bg_color == 7) ? 0 : 7;
        if (r == 1 && setting_bg_color == setting_fg_color) setting_bg_color = (setting_fg_color == 7) ? 0 : 7;
    }
    save_config();
    hover_id = HOVER_NONE;      // the layout may change (color rows)
    redraw_all();
}

void switch_list(int graphics) {
    if (is_graphics == graphics) return;
    is_graphics = graphics;
    sel = 0;
    top_item = 0;
    hover_item = -1;
    set_status("", CLR_NORMAL);
}

void quit_program() {
    union REGS regs;

    hide_mouse();
    restore_cursor_glyph();
    enable_bright_backgrounds(0);
    fill_area(0, 0, SCREEN_ROWS - 1, SCREEN_COLS - 1, CLR_NORMAL);
    show_text_cursor();

    regs.h.ah = 0x02;   // Cursor to top left
    regs.h.bh = 0x00;
    regs.x.dx = 0x0000;
    int86(VIDEO_INT, &regs, &regs);
    exit(0);
}

/* --- Mode Changing --- */
void set_standard_mode(int mode_value) {
    union REGS regs;
    regs.h.ah = 0x00;
    regs.h.al = mode_value;
    int86(VIDEO_INT, &regs, &regs);
}

// INT 10h AH=12h BL=30h: scan lines for the next text mode set (VGA only).
// The setting sticks in the BIOS, so every text mode set picks its own.
int select_scan_lines(int lines) {
    union REGS regs;
    if (!has_vga) return 0;
    regs.h.ah = 0x12;
    regs.h.bl = 0x30;
    regs.h.al = (lines == 200) ? 0 : (lines == 350) ? 1 : 2;
    int86(VIDEO_INT, &regs, &regs);
    return regs.h.al == 0x12;
}

unsigned char crtc_read(int index) {
    outportb(0x3D4, index);
    return inportb(0x3D5);
}

void crtc_write(int index, unsigned char value) {
    outportb(0x3D4, index);
    outportb(0x3D5, value);
}

int standard_text_timing() {
    if (crtc_read(0x06) != 0xBF || crtc_read(0x07) != 0x1F ||
        crtc_read(0x12) != 0x8F || crtc_read(0x09) != 0x4F) {
        refuse_reason = "80x25 is not standard VGA here, not attempted";
        return 0;
    }
    return 1;
}

// Turn standard 80x25 (400 lines, 70 Hz) into 80x30 (480 lines, 60 Hz).
// Only the vertical registers change, to the values of standard mode 12h,
// so the monitor sees the normal 640x480 VGA timing. The horizontal
// timing (31.5 kHz, the part that can stress a CRT) is left alone.
// sync: 0xC0 = 480 line polarity, 0x40 = 400 line polarity
int program_lines(const unsigned char vt[][2], int count, int text_rows, unsigned char sync) {
    int i;

    // Only touch a card whose mode 3 has the standard VGA values
    if (!standard_text_timing()) return 0;

    crtc_write(0x11, crtc_read(0x11) & 0x7F);              // unlock CR0-7
    outportb(0x3C2, (inportb(0x3CC) & 0x3F) | sync);
    for (i = 0; i < count; i++) crtc_write(vt[i][0], vt[i][1]);

    for (i = 0; i < count; i++) {
        if (crtc_read(vt[i][0]) != vt[i][1]) {
            refuse_reason = "card rejected the new line timing";
            return 0;
        }
    }

    *(unsigned char far*)MK_FP(0x40, 0x84) = text_rows - 1; // rows - 1
    *(unsigned far*)MK_FP(0x40, 0x4C) = 80 * text_rows * 2; // page size
    return 1;
}

int program_480_lines() {
    static const unsigned char vt[7][2] = {
        {0x06, 0x0B},   // vertical total
        {0x07, 0x3E},   // overflow
        {0x10, 0xEA},   // vertical retrace start
        {0x11, 0x8C},   // vertical retrace end (also re-locks CR0-7)
        {0x12, 0xDF},   // vertical display end: 479
        {0x15, 0xE7},   // vertical blank start
        {0x16, 0x04}    // vertical blank end
    };
    return program_lines(vt, 7, 30, 0xC0);
}

// 80x34 with the normal 9x16 letters: 544 lines of 576, 55 Hz.
// The line rate stays at 31.5 kHz; the picture rate is close to that of
// the standard 800x600 at 56 Hz.
int program_544_lines() {
    static const unsigned char vt[8][2] = {
        {0x06, 0x3E},   // vertical total: 576 lines
        {0x07, 0xF0},   // overflow: bit 9 of total, retrace start, display end
        {0x09, 0x6F},   // 16 line letters + bit 9 of blank start
        {0x10, 0x28},   // vertical retrace start: 552
        {0x11, 0x8A},   // vertical retrace end: 554 (also re-locks CR0-7)
        {0x12, 0x1F},   // vertical display end: 543
        {0x15, 0x24},   // vertical blank start: 548
        {0x16, 0x38}    // vertical blank end: 568
    };
    return program_lines(vt, 8, 34, 0xC0);
}

// 80x28 with the normal 9x16 letters: 448 lines in the standard 480 line
// timing (525 lines, 60 Hz). The retrace comes 16 lines earlier than usual,
// so the empty lines are half above and half below the picture.
int program_448_lines() {
    static const unsigned char vt[7][2] = {
        {0x06, 0x0B},   // vertical total: 525 lines
        {0x07, 0x3E},   // overflow
        {0x10, 0xDA},   // vertical retrace start: 474
        {0x11, 0x8C},   // vertical retrace end: 476 (also re-locks CR0-7)
        {0x12, 0xBF},   // vertical display end: 447
        {0x15, 0xD7},   // vertical blank start: 471
        {0x16, 0xF4}    // vertical blank end: 500
    };
    return program_lines(vt, 7, 28, 0xC0);
}

// 80x23 with 16 line letters: 368 lines in the standard 400 line timing
// (449 lines, 70 Hz), centred the same way: 16 empty lines above and below
int program_368_lines() {
    static const unsigned char vt[7][2] = {
        {0x06, 0xBF},   // vertical total: 449 lines
        {0x07, 0x1F},   // overflow
        {0x10, 0x8C},   // vertical retrace start: 396
        {0x11, 0x8E},   // vertical retrace end: 398 (also re-locks CR0-7)
        {0x12, 0x6F},   // vertical display end: 367
        {0x15, 0x86},   // vertical blank start: 390
        {0x16, 0xA9}    // vertical blank end: 425
    };
    return program_lines(vt, 7, 23, 0x40);
}

// Letters 8 dots wide instead of 9, with the 25 MHz clock instead of 28 MHz.
// Both together leave the timing the monitor sees unchanged (31.5 kHz).
int program_8_dots() {
    unsigned char misc = inportb(0x3CC), lock, seq1;

    outportb(0x3C4, 0x01);
    seq1 = inportb(0x3C5);
    if (seq1 & 0x01) return 1;          // already 8 dots
    if ((misc & 0x0C) != 0x04) {
        refuse_reason = "the card does not use the standard clock";
        return 0;
    }

    disable();
    outportb(0x3C4, 0x00); outportb(0x3C5, 0x01);       // sequencer stopped
    outportb(0x3C4, 0x01); outportb(0x3C5, seq1 | 0x01);
    outportb(0x3C2, misc & 0xF3);                       // 25 MHz
    outportb(0x3C4, 0x00); outportb(0x3C5, 0x03);       // sequencer runs again
    lock = crtc_read(0x11);
    crtc_write(0x11, lock & 0x7F);
    crtc_write(0x04, 0x54);                             // horizontal retrace of
    crtc_write(0x05, 0x80);                             // the 640 dot modes
    crtc_write(0x11, lock);
    inportb(0x3DA);                                     // attribute controller: index next
    outportb(0x3C0, 0x10 | 0x20);                       // no 9th dot for line letters
    outportb(0x3C0, inportb(0x3C1) & 0xFB);
    outportb(0x3C0, 0x13 | 0x20);                       // no shift to the side
    outportb(0x3C0, 0x00);                              // (9 dot letters use 8 here)
    enable();
    return 1;
}

// 80x34 with 8x14 letters inside the 480 line timing: 476 lines used
void use_14_line_font() {
    union REGS regs;
    regs.x.ax = 0x1101;                 // ROM font 8x14, without changing the mode
    regs.h.bl = 0x00;
    int86(VIDEO_INT, &regs, &regs);
    crtc_write(0x09, (crtc_read(0x09) & 0xE0) | 13);
    crtc_write(0x12, 0xDB);             // display end: 475
    *(unsigned char far*)MK_FP(0x40, 0x84) = 34 - 1;
    *(unsigned far*)MK_FP(0x40, 0x4C) = 80 * 34 * 2;
    *(unsigned far*)MK_FP(0x40, 0x85) = 14;
    crtc_write(0x0A, 0x0B);             // cursor shape for 14 lines
    crtc_write(0x0B, 0x0C);
    *(unsigned far*)MK_FP(0x40, 0x60) = 0x0B0C;
}

// Count vertical retraces over about half a second
int measure_refresh_hz() {
    unsigned long start, end;
    int count = 0;

    start = bios_ticks();
    while (bios_ticks() == start) ;       // start on a tick boundary
    start = bios_ticks();
    end = start + 9;                      // 9 ticks = 0.49 s

    while (bios_ticks() < end) {
        while (!(inportb(0x3DA) & 0x08)) if (bios_ticks() >= end) goto done;
        count++;
        while (inportb(0x3DA) & 0x08) if (bios_ticks() >= end) goto done;
    }
done:
    return (int)((long)count * 182 / 90);
}

// Safety check for the tweaked modes: back to plain 80x25 if the refresh is off
int refresh_ok(int expected_hz) {
    static char why[80];
    int hz = measure_refresh_hz();
    if (hz >= expected_hz - 6 && hz <= expected_hz + 6) return 1;
    select_scan_lines(400);
    set_standard_mode(0x03);
    sprintf(why, "measured %d Hz, expected %d Hz - reverted", hz, expected_hz);
    refuse_reason = why;
    return 0;
}

// Switch the video card to a mode; returns 0 if the card refused it
int set_mode_value(int mode_value) {
    union REGS regs;

    refuse_reason = NULL;

    // --- Mode 3 variants: scan lines + font ---
    if (is_mode3_variant(mode_value)) {
        if (!has_vga && mode_value != MODE_80X28) {
            refuse_reason = "needs a VGA card";
            return 0;
        }
        // 80x43 is EGA-style 350 lines (70 Hz); the others start from 400 lines
        if (!select_scan_lines(mode_value == MODE_80X43 ? 350 : 400) && mode_value == MODE_80X43) {
            refuse_reason = "BIOS cannot select 350 lines";
            return 0;
        }
        set_standard_mode(0x03);

        if (mode_value == MODE_80X30) {
            if (!program_480_lines()) {
                set_standard_mode(0x03);
                return 0;
            }
            return refresh_ok(60);
        }

        if (mode_value >= MODE_SQ25 && mode_value <= MODE_WIDE23) {
            int ok = standard_text_timing();
            if (ok && (mode_value < MODE_TALL34 || mode_value == MODE_WIDE23)) ok = program_8_dots();
            if (ok && mode_value == MODE_TALL34) ok = program_544_lines();
            if (ok && mode_value == MODE_WIDE28) ok = program_448_lines();
            if (ok && mode_value == MODE_WIDE23) ok = program_368_lines();
            if (ok && (mode_value == MODE_SQ30 || mode_value == MODE_SQ34)) ok = program_480_lines();
            if (!ok) {
                set_standard_mode(0x03);
                return 0;
            }
            if (mode_value == MODE_SQ34) use_14_line_font();
            if (mode_value == MODE_SQ25 || mode_value == MODE_SQ30 || mode_value == MODE_WIDE23) {
                regs.x.ax = 0x1104;     // plain 8x16 letters (no 9 dot versions)
                regs.h.bl = 0x00;
                int86(VIDEO_INT, &regs, &regs);
            }
            return refresh_ok((mode_value == MODE_SQ25 || mode_value == MODE_WIDE23) ? 70 : mode_value == MODE_TALL34 ? 55 : 60);
        }

        regs.x.ax = (mode_value == MODE_80X28) ? 0x1111 : 0x1112;  // ROM font 8x14 / 8x8
        regs.h.bl = 0x00;       // Block 0
        int86(VIDEO_INT, &regs, &regs);

        regs.h.ah = 0x01;       // Fix the cursor block shape for the font
        regs.x.cx = (mode_value == MODE_80X28) ? 0x0B0C : 0x0607;
        int86(VIDEO_INT, &regs, &regs);
        return has_vga ? refresh_ok(70) : 1;
    }

    // --- The VESA Branch ---
    if (mode_value >= 0x100) {
        regs.x.ax = 0x4F02;       // VESA Set SuperVGA Mode
        regs.x.bx = mode_value;
        int86(VIDEO_INT, &regs, &regs);
        return regs.x.ax == 0x004F;
    }

    // --- The Standard VGA Branch (Includes Tseng/Trident OEM modes) ---
    // Undo a 350 line setting left by 80x43 before the standard text modes
    if (mode_value <= 0x03 || mode_value == 0x07) select_scan_lines(400);
    set_standard_mode(mode_value);
    regs.h.ah = 0x0F;             // Check the BIOS really switched
    int86(VIDEO_INT, &regs, &regs);
    return (regs.h.al & 0x7F) == mode_value;
}

// Go back to the UI's mode (if needed) and redraw the UI
void restore_ui_mode() {
    detect_screen();
    if (current_mode_value() != ui_mode_value || !is_ui_mode()) {
        set_mode_value(ui_mode_value);
        detect_screen();
    }
    if (!is_ui_mode()) {          // last resort
        set_standard_mode(0x03);
        detect_screen();
        ui_mode_value = 0x03;
    }
    setup_ui();
}

/* --- Graphics Test Pattern --- */
void gx_set_bank(int bank) {
    union REGS regs;
    regs.x.ax = 0x4F05;         // VESA window control
    regs.x.bx = gx_win;
    regs.x.dx = bank;
    int86(VIDEO_INT, &regs, &regs);
    gx_bank = bank;
}

void gx_write_byte(long off, unsigned char v) {
    int bank = (int)(off / gx_gran);
    unsigned o;
    unsigned char far* p;
    if (bank != gx_bank) gx_set_bank(bank);
    // Plain far pointer: TC++ 3.0's inline pokeb() miscompiles with a
    // variable segment and writes into our own data segment instead
    o = (unsigned)(off - (long)bank * gx_gran);
    p = (unsigned char far*)MK_FP(gx_seg, o);
    *p = v;
}

void gx_pixel(int x, int y, long color) {
    if (!gx_banked) {
        union REGS regs;
        regs.h.ah = 0x0C;       // BIOS write pixel (planar and CGA modes)
        regs.h.al = (unsigned char)color;
        regs.h.bh = 0;
        regs.x.cx = x;
        regs.x.dx = y;
        int86(VIDEO_INT, &regs, &regs);
        return;
    }
    long off = (long)y * gx_pitch + (long)x * gx_bytespp;
    int k;
    for (k = 0; k < gx_bytespp; k++) {
        gx_write_byte(off + k, (unsigned char)(color >> (8 * k)));
    }
}

// Pixel value for EGA color i in the current mode
long gx_color(int i) {
    if (gx_direct) {
        int r = ega_rgb[i][0], g = ega_rgb[i][1], b = ega_rgb[i][2];
        return ((long)(r >> (8 - gx_rs)) << gx_rp) |
               ((long)(g >> (8 - gx_gs)) << gx_gp) |
               ((long)(b >> (8 - gx_bs)) << gx_bp);
    }
    if (gx_bpp >= 4) return i;
    int top_color = (1 << gx_bpp) - 1;  // 2 and 4 color modes
    if (i == 0) return 0;
    if (i == 15) return top_color;
    return (i - 1) % top_color + 1;
}

// Horizontal run of pixels: steps through video memory without a long
// divide per byte, which matters in the big direct color modes
void gx_hline(int x1, int x2, int y, long color) {
    int x, k, bank;
    unsigned o;
    long off;
    unsigned char bytes[4];
    unsigned char far* window;

    if (!gx_banked) {
        for (x = x1; x <= x2; x++) gx_pixel(x, y, color);
        return;
    }
    for (k = 0; k < 4; k++) bytes[k] = (unsigned char)(color >> (8 * k));
    window = (unsigned char far*)MK_FP(gx_seg, 0); // see gx_write_byte
    off = (long)y * gx_pitch + (long)x1 * gx_bytespp;
    bank = (int)(off / gx_gran);
    o = (unsigned)(off - (long)bank * gx_gran);
    if (bank != gx_bank) gx_set_bank(bank);

    for (x = x1; x <= x2; x++) {
        for (k = 0; k < gx_bytespp; k++) {
            window[o] = bytes[k];
            o++;
            // Next bank when the offset passes the granularity (64K wraps to 0)
            if (o == 0 || (gx_gran < 65536L && o >= (unsigned)gx_gran)) {
                bank++;
                gx_set_bank(bank);
                o = 0;
            }
        }
    }
}

void gx_fill(int x1, int y1, int x2, int y2, long color) {
    int y;
    for (y = y1; y <= y2; y++) gx_hline(x1, x2, y, color);
}

void gx_rect(int x1, int y1, int x2, int y2, long color) {
    gx_fill(x1, y1, x2, y1, color);
    gx_fill(x1, y2, x2, y2, color);
    gx_fill(x1, y1, x1, y2, color);
    gx_fill(x2, y1, x2, y2, color);
}

// Draw text with the ROM font, centred on the screen at row y
void gx_text(int y, const char* str, long fg, long bg) {
    int len = strlen(str);
    int x0 = (gx_w - len * 8) / 2;
    int i, r, c;
    for (i = 0; i < len; i++) {
        unsigned char far* glyph = gx_font + (unsigned char)str[i] * gx_fh;
        for (r = 0; r < gx_fh; r++) {
            for (c = 0; c < 8; c++) {
                gx_pixel(x0 + i * 8 + c, y + r, (glyph[r] & (0x80 >> c)) ? fg : bg);
            }
        }
    }
}

// Work out how to draw pixels in the mode that was just set
void gx_init(const ModeInfo* m) {
    struct REGPACK reg;
    memset(&reg, 0, sizeof(reg)); // no stale values in unused registers

    gx_w = m->width;
    gx_h = m->height;
    gx_bpp = m->bpp;
    gx_direct = 0;
    gx_banked = 0;
    gx_bytespp = 1;
    gx_bank = 0;

    if (m->mode_value == 0x13) {          // linear 64000 bytes at A000
        gx_banked = 1;
        gx_pitch = 320;
        gx_seg = 0xA000;
        gx_gran = 65536L;
    } else if (m->mode_value >= 0x100 && get_mode_info(m->mode_value)) {
        int model = mode_info[27];
        if ((model == 4 || model == 6) && gx_bpp >= 8) {  // packed pixel / direct color
            gx_banked = 1;
            gx_bytespp = (gx_bpp + 7) / 8;
            gx_pitch = mode_info[16] | (mode_info[17] << 8);
            gx_gran = (long)(mode_info[4] | (mode_info[5] << 8)) * 1024L;
            if (gx_gran == 0) gx_gran = 65536L;
            // Use window A if it is writable, else window B
            gx_win = (mode_info[2] & 0x04) ? 0 : 1;
            gx_seg = gx_win ? (mode_info[10] | (mode_info[11] << 8))
                            : (mode_info[8] | (mode_info[9] << 8));
            if (gx_seg == 0) gx_seg = 0xA000;
            gx_set_bank(0);
        }
        if (gx_bpp > 8) {
            gx_direct = 1;
            gx_rs = mode_info[31]; gx_rp = mode_info[32];
            gx_gs = mode_info[33]; gx_gp = mode_info[34];
            gx_bs = mode_info[35]; gx_bp = mode_info[36];
            if (gx_rs == 0) {           // VBE 1.x leaves the masks empty
                if (gx_bpp == 15) { gx_rs = gx_gs = gx_bs = 5; gx_rp = 10; gx_gp = 5; }
                else if (gx_bpp == 16) { gx_rs = gx_bs = 5; gx_gs = 6; gx_rp = 11; gx_gp = 5; }
                else { gx_rs = gx_gs = gx_bs = 8; gx_rp = 16; gx_gp = 8; }
                gx_bp = 0;
            }
        }
    }

    // ROM font: 8x16 on tall screens, 8x8 on 200/350 line modes
    gx_fh = (gx_h >= 400) ? 16 : 8;
    reg.r_ax = 0x1130;
    reg.r_bx = (gx_fh == 16) ? 0x0600 : 0x0300;
    intr(VIDEO_INT, &reg);
    gx_font = (unsigned char far*)MK_FP(reg.r_es, reg.r_bp);
}

int gx_line_y(int line) {
    return gx_h / 2 - 4 * (gx_fh + 4) - 8 + line * (gx_fh + 4);
}

unsigned char gx_read_byte(long off) {
    int bank = (int)(off / gx_gran);
    unsigned char far* p;
    if (bank != gx_bank) gx_set_bank(bank);
    p = (unsigned char far*)MK_FP(gx_seg, (unsigned)(off - (long)bank * gx_gran));
    return *p;
}

// DOS prints through the video BIOS, and many BIOSes cannot draw text in
// the VESA direct color modes: the prompt would then be invisible.
// Draw one character at the top left of the cleared screen and look for it.
int bios_text_works() {
    union REGS regs;
    int y, b, found = 0;
    int cell = *(unsigned char far*)MK_FP(0x40, 0x85);

    if (!gx_banked) return 1;           // standard VGA/CGA modes: always supported
    if (cell == 0 || cell > 16) cell = 16;

    regs.h.ah = 0x02; regs.h.bh = 0; regs.x.dx = 0;     // cursor to 0,0
    int86(VIDEO_INT, &regs, &regs);
    regs.h.ah = 0x09; regs.h.al = 0xDB; regs.h.bh = 0;  // solid block
    regs.h.bl = 15; regs.x.cx = 1;
    int86(VIDEO_INT, &regs, &regs);

    for (y = 0; y < cell && !found; y++) {
        for (b = 0; b < 8 * gx_bytespp && !found; b++) {
            if (gx_read_byte((long)y * gx_pitch + b)) found = 1;
        }
    }
    gx_fill(0, 0, 7, cell - 1, gx_color(0));          // remove the probe
    return found;
}

void gx_test_screen(const ModeInfo* m, const char* label) {
    int i, n, sw, sx, sy, sh, lines;
    long white, black = gx_color(0);

    gx_init(m);
    white = gx_color(15);
    lines = bios_text_works() ? 4 : 5;  // 5th line: warning

    // Outer frame and centre cross show if the picture is cut off or off-centre
    gx_rect(0, 0, gx_w - 1, gx_h - 1, white);
    gx_rect(3, 3, gx_w - 4, gx_h - 4, gx_color(7));
    gx_fill(0, gx_h / 2, gx_w - 1, gx_h / 2, gx_color(8));
    gx_fill(gx_w / 2, 0, gx_w / 2, gx_h - 1, gx_color(8));

    // Color swatches below the centre
    n = (gx_bpp >= 4) ? 16 : (1 << gx_bpp);
    sw = (gx_w * 3 / 4) / n;
    sh = gx_h / 10;
    sx = (gx_w - sw * n) / 2;
    sy = gx_h / 2 + gx_h / 8;
    for (i = 0; i < n; i++) {
        gx_fill(sx + i * sw, sy, sx + (i + 1) * sw - 1, sy + sh - 1,
                (gx_bpp >= 4) ? gx_color(i) : (long)i);
    }
    gx_rect(sx - 1, sy - 1, sx + sw * n, sy + sh, white);

    // Text panel above the centre
    int tw = 34 * 8 + 16;
    if (tw > gx_w - 16) tw = gx_w - 16;
    int ty = gx_line_y(0) - 6;
    gx_fill((gx_w - tw) / 2, ty, (gx_w + tw) / 2, gx_line_y(lines) - 2, black);
    gx_rect((gx_w - tw) / 2, ty, (gx_w + tw) / 2, gx_line_y(lines) - 2, white);
    gx_text(gx_line_y(0), label, white, black);
    gx_text(gx_line_y(1), "Keep this display mode?", white, black);
    gx_text(gx_line_y(2), "Enter = Keep   Esc = Revert", white, black);
    if (lines == 5) gx_text(gx_line_y(4), "DOS can't show text in this mode", gx_color(12), black);
}

/* --- Text Test Screen (modes the UI cannot run in) --- */
void bios_char(int r, int c, unsigned char ch, unsigned char attr) {
    union REGS regs;
    regs.h.ah = 0x02;           // Set cursor position
    regs.h.bh = 0;
    regs.h.dh = r;
    regs.h.dl = c;
    int86(VIDEO_INT, &regs, &regs);
    regs.h.ah = 0x09;           // Write character and attribute
    regs.h.al = map_char(ch);
    regs.h.bh = 0;
    regs.h.bl = attr;
    regs.x.cx = 1;
    int86(VIDEO_INT, &regs, &regs);
}

void bios_center(int r, const char* str, unsigned char attr) {
    int i, c = (SCREEN_COLS - (int)strlen(str)) / 2;
    for (i = 0; str[i]; i++) bios_char(r, c + i, str[i], attr);
}

int text_test_row() {
    return SCREEN_ROWS / 2 - 4;
}

void text_test_screen(const char* label) {
    int r, c;
    int right = SCREEN_COLS - 1, bottom = SCREEN_ROWS - 1;

    hide_text_cursor();
    for (c = 1; c < right; c++) {
        bios_char(0, c, 0xC4, CLR_NORMAL);
        bios_char(bottom, c, 0xC4, CLR_NORMAL);
    }
    for (r = 1; r < bottom; r++) {
        bios_char(r, 0, 0xB3, CLR_NORMAL);
        bios_char(r, right, 0xB3, CLR_NORMAL);
    }
    bios_char(0, 0, 0xDA, CLR_NORMAL);
    bios_char(0, right, 0xBF, CLR_NORMAL);
    bios_char(bottom, 0, 0xC0, CLR_NORMAL);
    bios_char(bottom, right, 0xD9, CLR_NORMAL);

    r = text_test_row();
    bios_center(r, label, 0x0F);
    bios_center(r + 2, "Keep this display mode?", CLR_NORMAL);
    bios_center(r + 4, "Enter = Keep   Esc = Revert", CLR_NORMAL);
}

/* --- Keep / Revert Confirmation --- */
// Full screen test (graphics or small text modes): keyboard only
int confirm_fullscreen(int graphics) {
    unsigned long start = bios_ticks();
    int shown = -1, left;
    char buf[40];

    while ((left = seconds_left(start)) > 0) {
        if (left != shown) {
            sprintf(buf, "Reverting in %2d s", left);
            if (graphics) gx_text(gx_line_y(3), buf, gx_color(15), gx_color(0));
            else bios_center(text_test_row() + 6, buf, CLR_NORMAL);
            shown = left;
        }
        if (kbhit()) {
            int ch = getch();
            if (ch == 0) getch();
            else if (ch == 13) return 1;
            else if (ch == 27) return 0;
        }
    }
    return 0;
}

// Dialog over the UI (text modes the UI can run in): keyboard and mouse
int confirm_dialog() {
    int w = NARROW ? 34 : 48, h = 9;
    int left = (SCREEN_COLS - w) / 2, top = (SCREEN_ROWS - h) / 2;
    int pad = NARROW ? 5 : 10;
    int keep_col = left + pad, revert_col = left + w - pad - 10;
    unsigned long start = bios_ticks();
    int shown = -1, secs, hover, prev_hover = -1, prev_left = 1;
    char buf[60];

    hide_mouse();
    fill_area(top, left, top + h - 1, left + w - 1, CLR_NORMAL);
    draw_box(top, left, top + h - 1, left + w - 1, CLR_NORMAL);
    print_str(top + 1, left + 2, "Keep this display mode?", CLR_NORMAL);
    show_mouse();

    while ((secs = seconds_left(start)) > 0) {
        update_mouse();
        hover = 0;
        if (in_button(mouse_x, mouse_y, top + 5, keep_col, "Keep")) hover = 1;
        if (in_button(mouse_x, mouse_y, top + 5, revert_col, "Revert")) hover = 2;

        if (secs != shown || hover != prev_hover) {
            int lit = setting_hover_effects ? hover : 0;
            hide_mouse();
            sprintf(buf, NARROW ? "Reverting in %2d s" : "Reverting to the previous mode in %2d s", secs);
            print_field(top + 3, left + 2, buf, w - 4, CLR_NORMAL);
            // Keep is the default button (Enter)
            draw_button(top + 5, keep_col, "Keep", (lit != 2) ? CLR_HILITE : CLR_NORMAL);
            draw_button(top + 5, revert_col, "Revert", (lit == 2) ? CLR_HILITE : CLR_NORMAL);
            show_mouse();
            shown = secs;
            prev_hover = hover;
        }

        if (mouse_left && !prev_left && hover) return hover == 1;
        prev_left = mouse_left;

        if (kbhit()) {
            int ch = getch();
            if (ch == 0) getch();
            else if (ch == 13) return 1;
            else if (ch == 27) return 0;
        }
    }
    return 0;
}

// Switch to a mode, let the user test it, keep it or go back
void apply_mode_entry(ModeInfo m) {
    char label[60], buf[160];
    int kept, in_ui;

    mode_label(&m, label);
    if (m.status == MODE_MISSING) {
        sprintf(buf, "%s is not supported by this card.", label);
        set_status(buf, CLR_ERROR);
        return;
    }

    hide_mouse();
    if (!set_mode_value(m.mode_value)) {
        const char* why = refuse_reason;    // restore_ui_mode() resets it
        restore_ui_mode();
        if (why) sprintf(buf, "%s: %s.", label, why);
        else sprintf(buf, "%s was refused by the video card.", label);
        set_status(buf, CLR_ERROR);
        return;
    }
    detect_screen();
    if (m.width == 0) {             // tried by number: see what we got
        describe_current_mode(&m);
        mode_label(&m, label);
    }

    in_ui = m.cell_h && is_ui_mode();
    if (in_ui) {
        setup_ui();
        kept = confirm_dialog();
    } else if (m.cell_h) {
        text_test_screen(label);
        kept = confirm_fullscreen(0);
    } else {
        gx_test_screen(&m, label);
        kept = confirm_fullscreen(1);
    }

    if (kept && in_ui) {
        ui_mode_value = m.mode_value;
        sprintf(buf, "%s applied.", label);
        set_status(buf, CLR_NORMAL);
        redraw_all();
        return;
    }
    if (kept) {
        // The UI cannot run in this mode: leave it set and return to DOS
        set_mode_value(m.mode_value);   // clears the test pattern
        printf("%s\n", label);
        exit(0);
    }

    restore_ui_mode();
    set_status("Reverted to the previous mode.", CLR_NORMAL);
}

void apply_mode(int index) {
    apply_mode_entry(list_modes()[index]);
}

/* --- Try Mode Number --- */
// Dialog asking for a hex mode number; returns it, or -1 if cancelled
int ask_mode_number() {
    int w = NARROW ? 36 : 46, h = 10;
    int left = (SCREEN_COLS - w) / 2, top = (SCREEN_ROWS - h) / 2;
    int pad = NARROW ? 5 : 9;
    int try_col = left + pad, cancel_col = left + w - pad - 10;
    char digits[5] = "", field[8];
    int len = 0, hover, prev_hover = -1, prev_left = 1, changed = 1;

    hide_mouse();
    fill_area(top, left, top + h - 1, left + w - 1, CLR_NORMAL);
    draw_box(top, left, top + h - 1, left + w - 1, CLR_NORMAL);
    print_str(top + 1, left + 2, "Try a mode number", CLR_NORMAL);
    print_str(top + 3, left + 2, "Mode number (hex):", CLR_NORMAL);
    print_str(top + 8, left + 2, NARROW ? "VESA from 100. Reverts in 15 s." : "VESA modes start at 100. Reverts in 15 s.", CLR_DIM);
    show_mouse();

    while (1) {
        wait_vsync();
        update_mouse();
        hover = 0;
        if (in_button(mouse_x, mouse_y, top + 5, try_col, "Try")) hover = 1;
        if (in_button(mouse_x, mouse_y, top + 5, cancel_col, "Cancel")) hover = 2;

        if (changed || hover != prev_hover) {
            int lit = setting_hover_effects ? hover : 0;
            hide_mouse();
            sprintf(field, " %s%s", digits, (len < 4) ? "_" : "");
            print_field(top + 3, left + 21, field, 6, CLR_HILITE);
            draw_button(top + 5, try_col, "Try", (lit == 1) ? CLR_HILITE : CLR_NORMAL);
            draw_button(top + 5, cancel_col, "Cancel", (lit == 2) ? CLR_HILITE : CLR_NORMAL);
            show_mouse();
            changed = 0;
            prev_hover = hover;
        }

        if (mouse_left && !prev_left && hover) {
            if (hover == 2) return -1;
            if (len) return (int)strtol(digits, NULL, 16);
        }
        prev_left = mouse_left;

        if (kbhit()) {
            int ch = getch();
            if (ch == 0) { getch(); continue; }
            if (ch == 27) return -1;
            if (ch == 13) {
                if (len) return (int)strtol(digits, NULL, 16);
                continue;
            }
            if (ch == 8) {
                if (len) digits[--len] = '\0';
                changed = 1;
                continue;
            }
            ch = toupper(ch);
            if (len < 4 && isxdigit(ch)) {
                digits[len++] = ch;
                digits[len] = '\0';
                changed = 1;
            }
        }
    }
}

// Select and apply 'list[i]' if it holds mode v; returns 1 if found
int apply_listed(int graphics, int v) {
    ModeInfo* list = graphics ? gfx_list : text_list;
    int i, count = graphics ? gfx_count : text_count;
    for (i = 0; i < count; i++) {
        if (list[i].mode_value != v) continue;
        switch_list(graphics);
        sel = i;
        ensure_visible();
        redraw_dynamic();
        apply_mode(i);
        return 1;
    }
    return 0;
}

void try_mode_number(int v) {
    ModeInfo m;
    char buf[80];

    redraw_all();               // remove the dialog
    if ((v >= 0x80 && v < 0x100) || v > 0x3FFF) {
        sprintf(buf, "Mode %X is out of range: use 0-7F, or 100-3FFF for VESA.", v);
        set_status(buf, CLR_ERROR);
        return;
    }
    if (apply_listed(1, v) || apply_listed(0, v)) return;

    m.mode_value = v;
    m.width = m.height = m.cell_h = m.bpp = 0;  // found out after switching
    m.status = MODE_OK;
    m.note = NULL;

    if (v >= 0x100) {           // ask the VESA BIOS before switching
        if (!get_mode_info(v)) {
            sprintf(buf, "Mode 0x%X is not offered by this card's VESA BIOS.", v);
            set_status(buf, CLR_ERROR);
            return;
        }
        if (!(mode_attributes() & 0x01)) {
            sprintf(buf, "Mode 0x%X is not supported by this card.", v);
            set_status(buf, CLR_ERROR);
            return;
        }
        if (mode_attributes() & 0x02) {
            apply_mode_info(&m);
            m.note = m.cell_h ? "VESA" : NULL;
        }
    }
    apply_mode_entry(m);
}

void open_try_dialog() {
    int v = ask_mode_number();
    if (v < 0) redraw_all();
    else try_mode_number(v);
}

/* --- Input --- */
void handle_mouse_input() {
    static int prev_mouse_left = 0;
    static int prev_x = -1, prev_y = -1;
    static int last_click_item = -1;
    static unsigned long last_click_time = 0;

    int hover = hover_at(mouse_x, mouse_y);
    int item = (current_page == 0) ? item_at(mouse_x, mouse_y) : -1;

    // With hover effects off, clicks still work but nothing lights up
    int shown = setting_hover_effects ? hover : HOVER_NONE;
    if (shown != hover_id) {
        hover_id = shown;
        dirty = 1;
    }

    // A mouse resting on the list must not fight the keyboard selection
    if (mouse_x != prev_x || mouse_y != prev_y) kb_nav = 0;
    prev_x = mouse_x;
    prev_y = mouse_y;
    if (kb_nav) item = -1;

    shown = setting_hover_effects ? item : -1;
    if (shown != hover_item) {
        hover_item = shown;
        dirty = 1;
    }

    if (wheel_delta) {
        if (current_page == 0) scroll_to(top_item + wheel_delta);
        wheel_delta = 0;
    }

    if (mouse_left && !prev_mouse_left) {
        if (hover == HOVER_SETTINGS) show_page(current_page ? 0 : 1);
        else if (hover == HOVER_CLOSE) quit_program();
        else if (hover == HOVER_BACK) show_page(0);
        else if (hover >= HOVER_TAB && hover < HOVER_TAB + TAB_COUNT) show_tab(hover - HOVER_TAB);
        else if (hover > HOVER_CTRL) click_control(hover - HOVER_CTRL);
        else if (hover == HOVER_GFX_BTN) switch_list(1);
        else if (hover == HOVER_TEXT_BTN) switch_list(0);
        else if (hover == HOVER_APPLY) apply_mode(sel);
        else if (hover == HOVER_TRY) open_try_dialog();
        else if (item != -1) {
            // Click selects, a second click on the same entry applies it
            unsigned long now = bios_ticks();
            if (item == last_click_item && now - last_click_time <= DBLCLICK_TICKS) {
                last_click_item = -1;
                apply_mode(item);
            } else {
                sel = item;
                last_click_item = item;
                last_click_time = now;
                dirty = 1;
            }
        } else if (current_page == 0 && mouse_x == SB_COL && list_count() > visible_rows()) {
            // Scrollbar: arrows scroll one line, the track scrolls a page
            if (mouse_y == LB_TOP + 1) scroll_to(top_item - 1);
            else if (mouse_y == lb_bottom() - 1) scroll_to(top_item + 1);
            else if (mouse_y > LB_TOP && mouse_y < thumb_row()) scroll_to(top_item - visible_rows());
            else if (mouse_y > thumb_row() && mouse_y < lb_bottom()) scroll_to(top_item + visible_rows());
        }
    }

    prev_mouse_left = mouse_left;
}

void handle_key(int ch) {
    int count = list_count();
    int vis = visible_rows();
    int index = -1;

    if (ch == 0) {
        int scan = getch();
        if (scan == 60) { show_page(current_page ? 0 : 1); return; } // F2
        if (current_page != 0) {
            if (scan == 75) show_tab((settings_tab + TAB_COUNT - 1) % TAB_COUNT); // Left
            if (scan == 77) show_tab((settings_tab + 1) % TAB_COUNT);             // Right
            return;
        }
        if (scan == 61) { open_try_dialog(); return; }        // F3
        switch (scan) {
            case 72: if (sel > 0) sel--; break;                 // Up
            case 80: if (sel < count - 1) sel++; break;         // Down
            case 73: sel = (sel > vis) ? sel - vis : 0; break;  // PgUp
            case 81: sel = (sel + vis < count) ? sel + vis : count - 1; break; // PgDn
            case 71: sel = 0; break;                            // Home
            case 79: sel = count - 1; break;                    // End
            case 75: switch_list(1); break;                     // Left
            case 77: switch_list(0); break;                     // Right
        }
        kb_nav = 1;
        ensure_visible();
        dirty = 1;
        return;
    }

    if (current_page == 1) {
        if (ch == 27 || ch == 13) show_page(0);
        if (ch == 9) show_tab((settings_tab + 1) % TAB_COUNT);
        return;
    }

    if (ch == 27) quit_program();
    if (ch == 9) { switch_list(!is_graphics); return; }
    if (ch == 13) { apply_mode(sel); return; }

    // Hotkeys 1-9 and A-Z select an entry
    ch = toupper(ch);
    if (ch >= '1' && ch <= '9') index = ch - '1';
    else if (ch >= 'A' && ch <= 'Z') index = ch - 'A' + 9;
    if (index >= 0 && index < count) {
        sel = index;
        kb_nav = 1;
        ensure_visible();
        dirty = 1;
    }
}

/* --- Command line: RESCHANG <mode> --- */
void print_usage() {
    printf("RESCHANG v" RESCHANG_VERSION " - DOS Resolution/Mode Changer\n\n");
    printf("Usage: RESCHANG          start the menu\n");
    printf("       RESCHANG <mode>   set a mode and return to DOS\n\n");
    printf("<mode> is a hex mode number (3, 13, 101 ...) or a text size:\n");
    printf("       40x25, 80x25, 80x28, 80x30, 80x34, 80x43, 80x50\n");
    printf("       80x25s, 80x30s, 80x34s: 640 dots wide, square dots\n");
    printf("       (80x25s on a 16:10 screen, 80x30s and 80x34s on 4:3)\n");
    printf("       80x28w: 16:10 with the big 9x16 letters\n");
    printf("       80x23w: 16:9, 640 dots wide (only 23 rows)\n\n");
    printf("Examples: RESCHANG 80x50    RESCHANG 3    RESCHANG 101\n");
}

// Parse a mode argument; returns -1 if it isn't one
int parse_mode_arg(const char* a) {
    char* end;
    long v;
    if (!stricmp(a, "40x25")) return 0x01;
    if (!stricmp(a, "80x25")) return 0x03;
    if (!stricmp(a, "80x28")) return MODE_80X28;
    if (!stricmp(a, "80x30")) return MODE_80X30;
    if (!stricmp(a, "80x34")) return MODE_TALL34;
    if (!stricmp(a, "80x23w")) return MODE_WIDE23;
    if (!stricmp(a, "80x28w")) return MODE_WIDE28;
    if (!stricmp(a, "80x25s")) return MODE_SQ25;
    if (!stricmp(a, "80x30s")) return MODE_SQ30;
    if (!stricmp(a, "80x34s")) return MODE_SQ34;
    if (!stricmp(a, "80x43")) return MODE_80X43;
    if (!stricmp(a, "80x50")) return MODE_80X50;
    if (a[0] == '0' && (a[1] == 'x' || a[1] == 'X')) a += 2;
    if (!*a) return -1;
    v = strtol(a, &end, 16);
    if (*end == 'h' || *end == 'H') end++;
    if (*end || v < 0 || (v >= 0x80 && v < 0x100) || v > 0x3FFF) return -1;
    return (int)v;
}

// Set the mode without the menu; returns the DOS exit code
int command_line_mode(const char* arg) {
    int v = parse_mode_arg(arg);
    if (v < 0) {
        printf("RESCHANG: '%s' is not a mode.\n\n", arg);
        print_usage();
        return 2;
    }
    if (v >= 0x100 && !is_mode3_variant(v)) {
        if (!vesa_version || !get_mode_info(v) || !(mode_attributes() & 0x01)) {
            printf("RESCHANG: mode %X is not supported by this card.\n", v);
            return 1;
        }
    }
    if (!set_mode_value(v)) {
        if (refuse_reason) printf("RESCHANG: mode %X refused: %s.\n", v, refuse_reason);
        else printf("RESCHANG: mode %X was refused by the video card.\n", v);
        return 1;
    }
    return 0;
}

int main(int argc, char* argv[]) {
    set_cfg_path(argc > 0 ? argv[0] : NULL);
    if (argc > 1) {
        if (argv[1][0] == '/' || argv[1][0] == '-') {
            print_usage();
            return 0;
        }
        get_vesa_info();
        has_vga = vga_present();
        detect_screen();
        return command_line_mode(argv[1]);
    }
    load_config();    get_vesa_info();
    build_mode_lists();

    detect_screen();
    if (!is_ui_mode()) {
        set_standard_mode(0x03);
        detect_screen();
    }
    ui_mode_value = current_mode_value();
    setup_ui();

    while (1) {
        wait_vsync();
        update_mouse();
        handle_mouse_input();
        if (kbhit()) handle_key(getch());
        if (dirty) redraw_dynamic();
    }
}
