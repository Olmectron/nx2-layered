// The screen of the LayeredFS programs (the direct programs' messages, Put back and restore saves, Donor options): a software
// picture of 1280 by 720 copied to the default window's framebuffer, as nx2-mods and Toronja Transfer draw (framebufferCreate on
// nwindowGetDefault, linear), with nx2-mods' own font (modmanager/source/font_data.h). Nothing of the system's own dialogs: the
// error applet, shown by a direct program over a game card's title, closed that title with an error (2026-11-28).
#pragma once
#pragma GCC diagnostic ignored "-Wunused-function"  // (each program uses some of these)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <switch.h>

#include "../modmanager/source/font_data.h"

#define W 1280
#define H 720

static u32 *px;
static Framebuffer fb;
static int have_screen;
static u32 rgb(unsigned r, unsigned g, unsigned b) { return (r & 255) | (g & 255) << 8 | (b & 255) << 16 | 0xff000000u; }
#define C_BG rgb(18, 22, 30)
#define C_BAR rgb(26, 32, 44)
#define C_CARD rgb(32, 39, 53)
#define C_CARD_HI rgb(42, 51, 69)
#define C_LINE rgb(54, 64, 84)
#define C_TEXT rgb(232, 236, 242)
#define C_DIM rgb(150, 160, 178)
#define C_ACCENT rgb(0, 212, 182)
#define C_ACCENT_DIM rgb(12, 84, 76)
#define C_OK rgb(96, 214, 120)
#define C_BAD rgb(255, 96, 96)
#define C_WARN rgb(255, 205, 100)
#define C_WARN_BG rgb(66, 54, 22)

// the screen opened (0 if it can't be: then nothing is drawn, and everything else still works)
static int screen_open(void) {
    if (px) return have_screen;  // (open already)
    px = malloc((size_t)W * H * 4);
    if (!px) return 0;
    if (R_SUCCEEDED(framebufferCreate(&fb, nwindowGetDefault(), W, H, PIXEL_FORMAT_RGBA_8888, 2))) {
        if (R_SUCCEEDED(framebufferMakeLinear(&fb))) have_screen = 1;
        else framebufferClose(&fb);
    }
    return have_screen;
}
static void screen_close(void) {
    if (have_screen) framebufferClose(&fb);
    have_screen = 0;
    free(px);
    px = NULL;
}

static void fill(int x, int y, int w, int h, u32 c) {
    if (!px) return;
    const int x0 = x < 0 ? 0 : x, y0 = y < 0 ? 0 : y, x1 = x + w > W ? W : x + w, y1 = y + h > H ? H : y + h;
    for (int yy = y0; yy < y1; yy++)
        for (int xx = x0; xx < x1; xx++) px[yy * W + xx] = c;
}
// a box with its corners cut round (r: their radius)
static void round_box(int x, int y, int w, int h, int r, u32 c) {
    for (int row = 0; row < h; row++) {
        int cut = 0;
        const int t = row < r ? r - 1 - row : row >= h - r ? row - (h - r) : -1;
        if (t >= 0) {
            while (cut < r && (r - cut) * (r - cut) + t * t > r * r) cut++;
        }
        fill(x + cut, y + row, w - 2 * cut, 1, c);
    }
}
// a ring (the gear's and the arrows' body)
static void ring(int cx, int cy, int r0, int r1, u32 c) {
    for (int y = -r1; y <= r1; y++)
        for (int x = -r1; x <= r1; x++) {
            const int d = x * x + y * y;
            if (d <= r1 * r1 && d >= r0 * r0) fill(cx + x, cy + y, 1, 1, c);
        }
}
// UTF-8 as the font draws it: accented Latin letters without their accent, the rest a box
static void plain(const char *s, char *out, size_t size) {
    static const char latin1[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYPsaaaaaaaceeeeiiiidnooooo/ouuuuypy";
    size_t o = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p && o + 1 < size) {
        const unsigned c = *p;
        if (c < 0x80) {
            out[o++] = c < 32 ? ' ' : (char)c;
            p++;
            continue;
        }
        const int more = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : 0;
        u32 cp = more == 1 ? (c & 0x1F) : more == 2 ? (c & 0x0F) : (c & 0x07);
        p++;
        int got = 0;
        while (got < more && (*p & 0xC0) == 0x80) cp = cp << 6 | (*p++ & 0x3F), got++;
        out[o++] = (more && got == more && cp >= 0xC0 && cp <= 0xFF) ? latin1[cp - 0xC0] : (cp == 0x2019 ? '\'' : '\x7f');
    }
    out[o] = 0;
}
static int text_w(const char *s, int scale) { return (int)strlen(s) * (kFontW + 1) * scale; }
// text with its top left at x, y, each dot scale pixels a side, at most `most` characters (0: all); the x after it
static int text(int x, int y, const char *utf8, int scale, u32 c, int most) {
    char s[512];
    plain(utf8, s, sizeof s);
    if (most > 3 && (int)strlen(s) > most) strcpy(s + most - 3, "...");
    for (const char *p = s; *p; p++) {
        int ch = (unsigned char)*p;
        ch = ch < kFontFirst || ch >= kFontFirst + kFontCount ? kFontFirst + kFontCount - 1 : ch;
        const unsigned char *rows = kFontRows[ch - kFontFirst];
        for (int r = 0; r < kFontH; r++)
            for (int k = 0; k < kFontW; k++)
                if (rows[r] & (0x10 >> k)) fill(x + k * scale, y + r * scale, scale, scale, c);
        x += (kFontW + 1) * scale;
    }
    return x;
}
static void text_mid(int mid, int y, const char *s, int scale, u32 c) {
    char p[512];
    plain(s, p, sizeof p);
    text(mid - text_w(p, scale) / 2, y, s, scale, c, 0);
}
// text in lines of at most `width` characters, broken at spaces; returns the y after it
static int text_wrap(int x, int y, const char *utf8, int scale, u32 c, int width, int line_h) {
    char s[1024];
    plain(utf8, s, sizeof s);
    const char *p = s;
    while (*p) {
        while (*p == ' ') p++;
        int n = (int)strlen(p);
        if (n > width) {
            n = width;
            while (n > 0 && p[n] != ' ') n--;
            if (!n) n = width;
        }
        char line[256];
        snprintf(line, sizeof line, "%.*s", n, p);
        text(x, y, line, scale, c, 0);
        y += line_h;
        p += n;
    }
    return y;
}
static void present(void) {
    if (!have_screen) return;
    u32 stride = 0;
    u8 *base = framebufferBegin(&fb, &stride);
    if (!base) return;
    for (int y = 0; y < H; y++) memcpy(base + (size_t)y * stride, px + (size_t)y * W, W * 4);
    framebufferEnd(&fb);
}
static u64 now_ms(void) { return armTicksToNs(armGetSystemTick()) / 1000000ull; }

// the programs' marks, 44 by 44 at x, y: 'r' two arrows round (put back), 'g' a gear (options), '!' a warning, 'p' a play sign
static void logo(int x, int y, char what) {
    const u32 bg = what == '!' ? C_WARN : C_ACCENT;
    round_box(x, y, 44, 44, 10, bg);
    const int cx = x + 22, cy = y + 22;
    if (what == 'g') {
        for (int k = 0; k < 8; k++) {  // (the teeth: eight small boxes round the ring)
            static const int tx[8] = {0, 7, 10, 7, 0, -7, -10, -7}, ty[8] = {-10, -7, 0, 7, 10, 7, 0, -7};
            fill(cx + tx[k] * 15 / 10 - 3, cy + ty[k] * 15 / 10 - 3, 7, 7, C_BG);
        }
        ring(cx, cy, 5, 12, C_BG);
    } else if (what == 'r') {
        ring(cx, cy, 9, 14, C_BG);
        fill(cx - 3, y + 2, 7, 12, bg), fill(cx - 3, y + 30, 7, 12, bg);  // (the ring cut top and bottom)
        for (int k = 0; k < 7; k++) fill(cx + 4 - k, cy - 18 + k, 1, 14 - 2 * k > 0 ? 14 - 2 * k : 1, C_BG);
        for (int k = 0; k < 7; k++) fill(cx - 4 + k, cy + 4 + k, 1, 14 - 2 * k > 0 ? 14 - 2 * k : 1, C_BG);
    } else if (what == '!') {
        fill(cx - 3, y + 9, 6, 18, C_BG), fill(cx - 3, y + 31, 6, 6, C_BG);
    } else {
        for (int k = 0; k < 18; k++) fill(cx - 7 + k, cy - (18 - k) / 2, 1, 18 - k, C_BG);
    }
}
static void header(char mark, const char *title, const char *sub, const char *step) {
    fill(0, 0, W, H, C_BG);
    fill(0, 0, W, 92, C_BAR);
    fill(0, 92, W, 2, C_LINE);
    logo(48, 24, mark);
    text(112, 22, title, 4, C_TEXT, 44);
    if (sub) text(112, 64, sub, 2, C_DIM, 70);
    if (step) text(W - 48 - text_w(step, 2), 40, step, 2, C_DIM, 0);
}
static void footer(const char *hints) {
    fill(0, H - 60, W, 60, C_BAR);
    fill(0, H - 60, W, 2, C_LINE);
    text(48, H - 40, hints, 2, C_TEXT, 0);
}
// a step's mark: 0 waiting, 1 working (turning), 2 done, 3 failed, 4 a note
static void mark(int x, int y, int st) {
    const u32 c = st == 2 ? C_OK : st == 3 ? C_BAD : st == 1 ? C_ACCENT : st == 4 ? C_WARN : C_LINE;
    round_box(x, y, 28, 28, 14, c);
    if (st == 2) text(x + 8, y + 5, "v", 2, C_BG, 0);
    else if (st == 3) text(x + 8, y + 5, "x", 2, C_BG, 0);
    else if (st == 4) text(x + 9, y + 5, "!", 2, C_BG, 0);
    else if (st == 1) {
        const int phase = (int)(now_ms() / 120 % 4);
        static const int dx[4] = {0, 1, 1, 0}, dy[4] = {0, 0, 1, 1};
        fill(x + 8 + dx[phase] * 6, y + 8 + dy[phase] * 6, 6, 6, C_BG);
    } else round_box(x + 4, y + 4, 20, 20, 10, C_CARD);
}
