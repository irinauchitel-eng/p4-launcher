/*
 * Tetris for the ESP32-P4 launcher (PAPP app), touch screen + optional gamepad.
 *
 * Screen 800x480 (landscape). Board 10 x 20 cells in the middle.
 * Touch buttons: left side  = LEFT / RIGHT (hold to repeat),
 *                right side = ROTATE / DOWN (hold) / DROP,
 *                top        = PAUSE / EXIT.
 * Gamepad: left/right/down, A or UP = rotate, B = drop, START = pause, X = exit.
 */
#include <string.h>
#include "papp/papp.h"

PAPP_MANIFEST(.id = "irina.tetris", .name = "Tetris", .version = PAPP_APP_VERSION, .main_stack = 16384);

#define W 800
#define H 480
#define BW 10
#define BH 20
#define CELL 22
#define BX ((W - BW * CELL) / 2)      /* 290 */
#define BY ((H - BH * CELL) / 2)      /* 20  */

#define RGB(r, g, b) (uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3))

static const uint16_t C_BG = RGB(12, 16, 36), C_PANEL = RGB(28, 34, 64), C_GRID = RGB(22, 27, 52),
                      C_TEXT = RGB(235, 240, 255), C_DIM = RGB(140, 150, 190), C_BTN = RGB(40, 70, 140),
                      C_BTN_ON = RGB(80, 140, 240), C_RED = RGB(200, 60, 70);
static const uint16_t piece_col[8] = { 0, RGB(0, 220, 230), RGB(240, 220, 0), RGB(170, 60, 230),
                                       RGB(40, 210, 80), RGB(235, 50, 60), RGB(40, 100, 240), RGB(250, 150, 30) };

/* 7 pieces x 4 rotations, each a 4x4 bitmap (16 bits, row 0 = top, bit 15 = top left) */
static const uint16_t shapes[7][4] = {
    { 0x0F00, 0x2222, 0x00F0, 0x4444 },   /* I */
    { 0x6600, 0x6600, 0x6600, 0x6600 },   /* O */
    { 0x4E00, 0x4640, 0x0E40, 0x4C40 },   /* T */
    { 0x6C00, 0x4620, 0x06C0, 0x8C40 },   /* S */
    { 0xC600, 0x2640, 0x0C60, 0x4C80 },   /* Z */
    { 0x8E00, 0x6440, 0x0E20, 0x44C0 },   /* J */
    { 0x2E00, 0x4460, 0x0E80, 0xC440 },   /* L */
};

static uint8_t board[BH][BW];          /* 0 = empty, 1..7 = colour */
static int cur, rot, px, py, nxt;
static int score, lines, level, best;
static bool paused, over;
static uint16_t *fb;
static int stride;
static uint32_t rng = 2463534242u;

static uint32_t rnd(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }

/* ── drawing ──────────────────────────────────────────────────────────── */
static void fill(int x, int y, int w, int h, uint16_t c)
{
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    if (y + h > H) h = H - y;
    for (int j = 0; j < h; j++) {
        uint16_t *p = fb + (y + j) * stride + x;
        for (int i = 0; i < w; i++) p[i] = c;
    }
}

static uint16_t shade(uint16_t c, int num, int den)
{
    int r = (c >> 11) * num / den, g = ((c >> 5) & 63) * num / den, b = (c & 31) * num / den;
    if (r > 31) r = 31;
    if (g > 63) g = 63;
    if (b > 31) b = 31;
    return (uint16_t)((r << 11) | (g << 5) | b);
}

static void block(int x, int y, int s, uint16_t c)
{
    fill(x, y, s, s, shade(c, 1, 2));
    fill(x + 1, y + 1, s - 2, s - 2, c);
    fill(x + 3, y + 3, s - 8, 3, shade(c, 3, 2));
}

/* 5x7 font: digits, A-Z and a few symbols */
static const uint8_t font_digits[10][7] = {
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{31,2,4,2,1,17,14},{2,6,10,18,31,2,2},
    {31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,2,12}};
static const uint8_t font_alpha[26][7] = {
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{28,18,17,17,17,18,28},
    {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},{17,17,25,21,19,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31}};
static const uint8_t font_lt[7] = {2,4,8,16,8,4,2}, font_gt[7] = {8,4,2,1,2,4,8},
                     font_ex[7] = {4,4,4,4,4,0,4}, font_dash[7] = {0,0,0,31,0,0,0};

static const uint8_t *glyph(char ch)
{
    if (ch >= '0' && ch <= '9') return font_digits[ch - '0'];
    if (ch >= 'A' && ch <= 'Z') return font_alpha[ch - 'A'];
    if (ch == '<') return font_lt;
    if (ch == '>') return font_gt;
    if (ch == '!') return font_ex;
    if (ch == '-') return font_dash;
    return 0;
}

static int text_w(const char *s, int sc) { int n = 0; while (s[n]) n++; return n ? n * 6 * sc - sc : 0; }

static void text(int x, int y, const char *s, int sc, uint16_t c)
{
    for (; *s; s++, x += 6 * sc) {
        const uint8_t *g = glyph(*s);
        if (!g) continue;
        for (int r = 0; r < 7; r++)
            for (int b = 0; b < 5; b++)
                if (g[r] & (16 >> b)) fill(x + b * sc, y + r * sc, sc, sc, c);
    }
}

static void text_c(int cx, int y, const char *s, int sc, uint16_t c) { text(cx - text_w(s, sc) / 2, y, s, sc, c); }

static void num(char *out, int v)
{
    char tmp[12]; int n = 0;
    if (v == 0) tmp[n++] = '0';
    while (v > 0) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
    for (int i = 0; i < n; i++) out[i] = tmp[n - 1 - i];
    out[n] = 0;
}

/* ── game logic ───────────────────────────────────────────────────────── */
static bool cell_of(int p, int r, int cx, int cy) { return shapes[p][r] & (0x8000 >> (cy * 4 + cx)); }

static bool fits(int p, int r, int x, int y)
{
    for (int cy = 0; cy < 4; cy++)
        for (int cx = 0; cx < 4; cx++) {
            if (!cell_of(p, r, cx, cy)) continue;
            int bx = x + cx, by = y + cy;
            if (bx < 0 || bx >= BW || by >= BH) return false;
            if (by >= 0 && board[by][bx]) return false;
        }
    return true;
}

static void spawn(void)
{
    cur = nxt;
    nxt = (int)(rnd() % 7);
    rot = 0; px = 3; py = -1;
    if (!fits(cur, rot, px, py)) {
        over = true;
        if (score > best) best = score;
    }
}

static void reset_game(void)
{
    memset(board, 0, sizeof(board));
    score = lines = 0; level = 1;
    paused = over = false;
    nxt = (int)(rnd() % 7);
    spawn();
}

static void lock_piece(void)
{
    for (int cy = 0; cy < 4; cy++)
        for (int cx = 0; cx < 4; cx++)
            if (cell_of(cur, rot, cx, cy) && py + cy >= 0) board[py + cy][px + cx] = (uint8_t)(cur + 1);
    int cleared = 0;
    for (int y = BH - 1; y >= 0; y--) {
        bool full = true;
        for (int x = 0; x < BW; x++) if (!board[y][x]) { full = false; break; }
        if (full) {
            for (int yy = y; yy > 0; yy--) memcpy(board[yy], board[yy - 1], BW);
            memset(board[0], 0, BW);
            cleared++; y++;
        }
    }
    static const int pts[5] = { 0, 100, 300, 500, 800 };
    score += pts[cleared] * level;
    lines += cleared;
    level = 1 + lines / 10;
    spawn();
}

static bool move(int dx, int dy)
{
    if (fits(cur, rot, px + dx, py + dy)) { px += dx; py += dy; return true; }
    return false;
}

static void rotate(void)
{
    int r = (rot + 1) & 3;
    static const int kicks[5] = { 0, -1, 1, -2, 2 };
    for (int i = 0; i < 5; i++)
        if (fits(cur, r, px + kicks[i], py)) { rot = r; px += kicks[i]; return; }
}

static void soft_down(void) { if (move(0, 1)) score += 1; else lock_piece(); }

static void hard_drop(void)
{
    int n = 0;
    while (move(0, 1)) n++;
    score += 2 * n;
    lock_piece();
}

/* ── buttons ──────────────────────────────────────────────────────────── */
enum { B_LEFT, B_RIGHT, B_ROT, B_DOWN, B_DROP, B_PAUSE, B_EXIT, NB };
typedef struct { int x, y, w, h; const char *label; bool repeat; } button_t;
static const button_t btn[NB] = {
    [B_LEFT]  = {  20, 250, 120, 210, "<",      true  },
    [B_RIGHT] = { 150, 250, 120, 210, ">",      true  },
    [B_ROT]   = { 530, 250, 250,  95, "ROTATE", false },
    [B_DOWN]  = { 530, 365, 120,  95, "DOWN",   true  },
    [B_DROP]  = { 660, 365, 120,  95, "DROP",   false },
    [B_PAUSE] = { 530, 190, 120,  45, "PAUSE",  false },
    [B_EXIT]  = { 660, 190, 120,  45, "EXIT",   false },
};
static bool held[NB];
static int64_t next_rep[NB];

static void draw_button(int i)
{
    const button_t *b = &btn[i];
    uint16_t c = held[i] ? C_BTN_ON : (i == B_EXIT ? C_RED : C_BTN);
    fill(b->x, b->y, b->w, b->h, shade(c, 1, 2));
    fill(b->x + 2, b->y + 2, b->w - 4, b->h - 4, c);
    const char *lbl = (i == B_PAUSE && paused) ? "PLAY" : b->label;
    int sc = (b->label[1] == 0) ? 8 : (b->h < 60 ? 2 : 3);
    text_c(b->x + b->w / 2, b->y + (b->h - 7 * sc) / 2, lbl, sc, C_TEXT);
}

/* ── frame ────────────────────────────────────────────────────────────── */
static void draw(void)
{
    fill(0, 0, W, H, C_BG);
    /* board */
    fill(BX - 4, BY - 4, BW * CELL + 8, BH * CELL + 8, C_PANEL);
    for (int y = 0; y < BH; y++)
        for (int x = 0; x < BW; x++) {
            int sx = BX + x * CELL, sy = BY + y * CELL;
            if (board[y][x]) block(sx, sy, CELL, piece_col[board[y][x]]);
            else fill(sx + 1, sy + 1, CELL - 2, CELL - 2, C_GRID);
        }
    if (!over) {
        /* ghost: where the piece would land */
        int gy = py;
        while (fits(cur, rot, px, gy + 1)) gy++;
        for (int cy = 0; cy < 4; cy++)
            for (int cx = 0; cx < 4; cx++)
                if (cell_of(cur, rot, cx, cy) && gy + cy >= 0)
                    fill(BX + (px + cx) * CELL + 3, BY + (gy + cy) * CELL + 3, CELL - 6, CELL - 6,
                         shade(piece_col[cur + 1], 1, 3));
        for (int cy = 0; cy < 4; cy++)
            for (int cx = 0; cx < 4; cx++)
                if (cell_of(cur, rot, cx, cy) && py + cy >= 0)
                    block(BX + (px + cx) * CELL, BY + (py + cy) * CELL, CELL, piece_col[cur + 1]);
    }
    /* left panel */
    char s[16];
    text_c(145, 22, "TETRIS", 5, C_BTN_ON);
    text(30, 80, "SCORE", 2, C_DIM);  num(s, score); text(30, 100, s, 3, C_TEXT);
    text(30, 140, "LINES", 2, C_DIM); num(s, lines); text(30, 160, s, 3, C_TEXT);
    text(160, 140, "LEVEL", 2, C_DIM); num(s, level); text(160, 160, s, 3, C_TEXT);
    text(160, 80, "BEST", 2, C_DIM);  num(s, best);  text(160, 100, s, 3, C_TEXT);
    /* next piece */
    text(540, 22, "NEXT", 2, C_DIM);
    fill(540, 45, 110, 110, C_PANEL);
    for (int cy = 0; cy < 4; cy++)
        for (int cx = 0; cx < 4; cx++)
            if (cell_of(nxt, 0, cx, cy)) block(551 + cx * 22, 56 + cy * 22, 22, piece_col[nxt + 1]);
    text(670, 60, "HOLD", 2, C_DIM);
    text(670, 80, "< >", 2, C_DIM);
    text(670, 100, "TO", 2, C_DIM);
    text(670, 120, "MOVE", 2, C_DIM);
    for (int i = 0; i < NB; i++) draw_button(i);
    if (paused || over) {
        fill(BX + 10, BY + 170, BW * CELL - 20, 110, shade(C_PANEL, 3, 2));
        if (over) {
            text_c(W / 2, BY + 185, "GAME", 4, C_RED);
            text_c(W / 2, BY + 220, "OVER", 4, C_RED);
            text_c(W / 2, BY + 260, "TAP BOARD", 2, C_TEXT);
        } else {
            text_c(W / 2, BY + 205, "PAUSE", 4, C_TEXT);
        }
    }
}

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    uint32_t seed;
    if (papp_random(&seed, sizeof(seed)) && seed) rng = seed;
    else rng ^= (uint32_t)papp_time_us();

    papp_surface_cfg_t cfg = { .width = W, .height = H, .format = PAPP_PIXFMT_RGB565,
                               .scale = PAPP_SCALE_FIT_ASPECT, .buffers = 2 };
    papp_surface_t *surf = papp_disp_surface_create(&cfg);
    if (!surf) { papp_log("tetris: no display\n"); return 1; }

    reset_game();
    int64_t next_fall = papp_time_us() + 800000;
    uint32_t prev_pad = 0;
    bool board_touched = false;

    while (!papp_exit_requested()) {
        int64_t now = papp_time_us();

        /* touch: which buttons are held now (multi-touch) */
        papp_touch_point_t pts[5];
        int n = papp_disp_touch(surf, pts, 5);
        bool now_held[NB] = { 0 };
        bool on_board = false;
        for (int t = 0; t < n; t++) {
            int x = pts[t].x, y = pts[t].y;
            for (int i = 0; i < NB; i++)
                if (x >= btn[i].x && x < btn[i].x + btn[i].w && y >= btn[i].y && y < btn[i].y + btn[i].h) now_held[i] = true;
            if (x >= BX && x < BX + BW * CELL && y >= BY && y < BY + BH * CELL) on_board = true;
        }
        bool press[NB] = { 0 };
        for (int i = 0; i < NB; i++) {
            if (now_held[i] && !held[i]) { press[i] = true; next_rep[i] = now + 220000; }
            else if (now_held[i] && btn[i].repeat && now >= next_rep[i]) {
                press[i] = true; next_rep[i] = now + (i == B_DOWN ? 50000 : 90000);
            }
            held[i] = now_held[i];
        }
        bool board_tap = on_board && !board_touched;
        board_touched = on_board;

        /* gamepad */
        papp_gamepad_t pad;
        uint32_t bt = papp_input_gamepad(0, &pad) ? pad.buttons : 0, edge = bt & ~prev_pad;
        prev_pad = bt;
        if (edge & PAPP_BTN_LEFT) press[B_LEFT] = true;
        if (edge & PAPP_BTN_RIGHT) press[B_RIGHT] = true;
        if (edge & PAPP_BTN_DOWN) press[B_DOWN] = true;
        if (edge & (PAPP_BTN_A | PAPP_BTN_UP)) press[B_ROT] = true;
        if (edge & PAPP_BTN_B) press[B_DROP] = true;
        if (edge & PAPP_BTN_START) press[B_PAUSE] = true;
        if (edge & PAPP_BTN_X) press[B_EXIT] = true;

        if (press[B_EXIT]) break;
        if (over) {
            if (board_tap || (edge & (PAPP_BTN_A | PAPP_BTN_START))) { reset_game(); next_fall = now + 800000; }
        } else {
            if (press[B_PAUSE]) paused = !paused;
            if (!paused) {
                if (press[B_LEFT]) move(-1, 0);
                if (press[B_RIGHT]) move(1, 0);
                if (press[B_ROT]) rotate();
                if (press[B_DROP]) { hard_drop(); next_fall = now + 50000; }
                else if (press[B_DOWN]) { soft_down(); next_fall = now + 400000; }
                int fall_us = 800000 - (level - 1) * 70000;
                if (fall_us < 100000) fall_us = 100000;
                if (!over && now >= next_fall) {
                    if (!move(0, 1)) lock_piece();
                    next_fall = now + fall_us;
                }
            }
        }

        fb = papp_disp_lock(surf, &stride);
        if (!fb) { papp_delay_ms(16); continue; }
        draw();
        papp_disp_present(surf);
    }
    papp_disp_surface_destroy(surf);
    return 0;
}
