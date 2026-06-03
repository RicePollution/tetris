// Copyright (c) 2026 RicePollution (https://github.com/RicePollution)
// This software is released under the GNU General Public License v3.0. See LICENSE file for details.
// This header needs to maintain in any file it is present in, as per the GPL license terms.

// BOREDOS_APP_DESC: Classic Tetris puzzle game.
// BOREDOS_APP_ICONS: /Library/images/icons/colloid/quadrapassel.png

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/mman.h>
#include <stdint.h>
#include <stdbool.h>
#include <syscall.h>
#include <theme.h>
#include <ui.h>
#include <novaproto.h>

#define NORMAL_LAYER 1

// Layout

#define CELL       18
#define GAP        2
#define STEP       (CELL + GAP)

#define COLS       10
#define ROWS       20

#define BOARD_PW   (COLS * STEP - GAP)
#define BOARD_PH   (ROWS * STEP - GAP)

#define BOARD_X    16
#define BOARD_Y    44

#define PANEL_X    (BOARD_X + BOARD_PW + 18)
#define PANEL_W    130

#define WIN_W      (PANEL_X + PANEL_W + 16)
#define WIN_H      (BOARD_Y + BOARD_PH + 16)

#define MINI_CELL  12
#define MINI_STEP  (MINI_CELL + 2)

// colors (0xAARRGGBB)

#define C_BG       0xFF121212
#define C_TEXT     0xFFEAEAEA
#define C_MUTED    0xFFBBBBBB
#define C_PANEL    0xFF2A2A2A
#define C_BORDER   0xFF3A3A3A
#define C_EMPTY    0xFF1E1E1E
#define C_RED      0xFFFF6B6B
#define C_GHOST    0xFF333340

#define C_I  0xFF00CFCF
#define C_O  0xFFCFCF00
#define C_T  0xFFAA00CF
#define C_S  0xFF00CF00
#define C_Z  0xFFCF0000
#define C_J  0xFF3333FF
#define C_L  0xFFCF6F00

// Piece data

typedef struct { int r, c; } cell_t;

static const cell_t SHAPES[7][4][4] = {
    // I
    {
        {{1,0},{1,1},{1,2},{1,3}},
        {{0,2},{1,2},{2,2},{3,2}},
        {{2,0},{2,1},{2,2},{2,3}},
        {{0,1},{1,1},{2,1},{3,1}},
    },
    // O
    {
        {{0,1},{0,2},{1,1},{1,2}},
        {{0,1},{0,2},{1,1},{1,2}},
        {{0,1},{0,2},{1,1},{1,2}},
        {{0,1},{0,2},{1,1},{1,2}},
    },
    // T
    {
        {{0,1},{1,0},{1,1},{1,2}},
        {{0,1},{1,1},{1,2},{2,1}},
        {{1,0},{1,1},{1,2},{2,1}},
        {{0,1},{1,0},{1,1},{2,1}},
    },
    // S
    {
        {{0,1},{0,2},{1,0},{1,1}},
        {{0,1},{1,1},{1,2},{2,2}},
        {{1,1},{1,2},{2,0},{2,1}},
        {{0,0},{1,0},{1,1},{2,1}},
    },
    // Z
    {
        {{0,0},{0,1},{1,1},{1,2}},
        {{0,2},{1,1},{1,2},{2,1}},
        {{1,0},{1,1},{2,1},{2,2}},
        {{0,1},{1,0},{1,1},{2,0}},
    },
    // J
    {
        {{0,0},{1,0},{1,1},{1,2}},
        {{0,1},{0,2},{1,1},{2,1}},
        {{1,0},{1,1},{1,2},{2,2}},
        {{0,1},{1,1},{2,0},{2,1}},
    },
    // L
    {
        {{0,2},{1,0},{1,1},{1,2}},
        {{0,1},{1,1},{2,1},{2,2}},
        {{1,0},{1,1},{1,2},{2,0}},
        {{0,0},{0,1},{1,1},{2,1}},
    },
};

static const uint32_t COLORS[7] = { C_I, C_O, C_T, C_S, C_Z, C_J, C_L };

// SRS wall kick offsets (dx, dy) — +y = down
static const int KICK_JLSTZ[4][5][2] = {
    {{ 0, 0},{-1, 0},{-1,-1},{ 0, 2},{-1, 2}},
    {{ 0, 0},{ 1, 0},{ 1, 1},{ 0,-2},{ 1,-2}},
    {{ 0, 0},{ 1, 0},{ 1,-1},{ 0, 2},{ 1, 2}},
    {{ 0, 0},{-1, 0},{-1, 1},{ 0,-2},{-1,-2}},
};

static const int KICK_I[4][5][2] = {
    {{ 0, 0},{-2, 0},{ 1, 0},{-2, 1},{ 1,-2}},
    {{ 0, 0},{-1, 0},{ 2, 0},{-1,-2},{ 2, 1}},
    {{ 0, 0},{ 2, 0},{-1, 0},{ 2,-1},{-1, 2}},
    {{ 0, 0},{ 1, 0},{-2, 0},{ 1, 2},{-2,-1}},
};

// Game state

static uint32_t board[ROWS][COLS];

static int  cur_type, cur_rot, cur_x, cur_y;
static int  next_type;
static bool game_over;
static int  score, best_score, level, lines_cleared;
static int  drop_speed_ms;

static uint32_t rng;

static void rng_seed(void) {
    // Seed from the system tick counter so each game differs
    rng = (uint32_t)sys_system(SYSTEM_CMD_GET_TICKS, 0, 0, 0, 0);
    if (rng == 0) rng = 0xDEADBEEFu;
}

static uint32_t rng_next(void) {
    rng = rng * 1664525u + 1013904223u;
    return rng;
}

// 7-bag randomizer
static int bag[7];
static int bag_pos = 7;

static void bag_shuffle(void) {
    for (int i = 0; i < 7; i++) bag[i] = i;
    for (int i = 6; i > 0; i--) {
        int j = (int)(rng_next() % (uint32_t)(i + 1));
        int tmp = bag[i]; bag[i] = bag[j]; bag[j] = tmp;
    }
    bag_pos = 0;
}

static int bag_next(void) {
    if (bag_pos >= 7) bag_shuffle();
    return bag[bag_pos++];
}

static bool fits(int type, int rot, int px, int py) {
    for (int i = 0; i < 4; i++) {
        int r = py + SHAPES[type][rot][i].r;
        int c = px + SHAPES[type][rot][i].c;
        if (c < 0 || c >= COLS || r >= ROWS) return false;
        if (r >= 0 && board[r][c]) return false;
    }
    return true;
}

static void lock_piece(void) {
    uint32_t color = COLORS[cur_type];
    for (int i = 0; i < 4; i++) {
        int r = cur_y + SHAPES[cur_type][cur_rot][i].r;
        int c = cur_x + SHAPES[cur_type][cur_rot][i].c;
        if (r >= 0 && r < ROWS && c >= 0 && c < COLS)
            board[r][c] = color;
    }
}

static int clear_lines(void) {
    int cleared = 0;
    for (int r = ROWS - 1; r >= 0; r--) {
        bool full = true;
        for (int c = 0; c < COLS; c++)
            if (!board[r][c]) { full = false; break; }
        if (full) {
            for (int rr = r; rr > 0; rr--)
                for (int c = 0; c < COLS; c++)
                    board[rr][c] = board[rr - 1][c];
            for (int c = 0; c < COLS; c++)
                board[0][c] = 0;
            cleared++;
            r++;
        }
    }
    return cleared;
}

static int max_int(int a, int b) { return a > b ? a : b; }

static void update_score(int cleared) {
    static const int pts[5] = { 0, 100, 300, 500, 800 };
    if (cleared > 4) cleared = 4;
    score += pts[cleared] * (level + 1);
    lines_cleared += cleared;
    level = lines_cleared / 10;
    // Start at 500ms, get faster with each level
    drop_speed_ms = 500 - level * 40;
    if (drop_speed_ms < 80) drop_speed_ms = 80;
    best_score = max_int(best_score, score);
}

static void spawn_piece(void) {
    cur_type = next_type;
    cur_rot  = 0;
    cur_x    = COLS / 2 - (cur_type == 0 ? 2 : 1);
    cur_y    = -1;
    next_type = bag_next();
    if (!fits(cur_type, cur_rot, cur_x, cur_y)) {
        game_over = true;
        best_score = max_int(best_score, score);
    }
}

static void init_game(void) {
    memset(board, 0, sizeof(board));
    score = 0;
    level = 0;
    lines_cleared = 0;
    drop_speed_ms = 500;
    game_over = false;
    bag_pos = 7;
    rng_seed();
    next_type = bag_next();
    spawn_piece();
}

static int ghost_y(void) {
    int gy = cur_y;
    while (fits(cur_type, cur_rot, cur_x, gy + 1)) gy++;
    return gy;
}

static bool try_rotate(void) {
    int new_rot = (cur_rot + 1) % 4;
    const int (*kicks)[2] = (cur_type == 0) ? KICK_I[cur_rot] : KICK_JLSTZ[cur_rot];

    for (int k = 0; k < 5; k++) {
        int nx = cur_x + kicks[k][0];
        int ny = cur_y + kicks[k][1];
        if (fits(cur_type, new_rot, nx, ny)) {
            cur_x = nx;
            cur_y = ny;
            cur_rot = new_rot;
            return true;
        }
    }
    return false;
}

static void hard_drop(void) {
    cur_y = ghost_y();
    lock_piece();
    update_score(clear_lines());
    spawn_piece();
}

// Apply gravity by one step, locking and spawning when grounded
static void game_tick(void) {
    if (game_over) return;
    if (fits(cur_type, cur_rot, cur_x, cur_y + 1)) {
        cur_y++;
    } else {
        lock_piece();
        update_score(clear_lines());
        spawn_piece();
    }
}

// Rendering — draws into the shared-memory surface buffer

static uint32_t *g_px;
static int g_w, g_h;
static int g_font_size = 14;

static const char *HINT_PLAY = "Arrows/WASD  -  Space drop  -  R reset";
static const char *HINT_OVER = "Game Over - press R to restart";
static int g_hint_x, g_over_x; // precomputed centered x positions

static void fill_bg(uint32_t color) {
    for (int i = 0; i < g_w * g_h; i++) g_px[i] = color;
}

static void cell(int x, int y, uint32_t color) {
    ui_draw_panel(g_px, g_w, g_h, x, y, CELL, CELL, color, color, 3);
}

static void text(int x, int y, const char *s, uint32_t color) {
    ui_draw_string(g_px, g_w, g_h, x, y, s, color);
}

// libui exposes no text-measurement helper and the font is proportional, so to
// center text exactly we render it into a scratch buffer and measure the extent
// of the pixels it actually touched.
static int text_w(const char *s) {
    int h = g_font_size * 2 + 8;
    uint32_t *tmp = calloc((size_t)g_w * h, sizeof(uint32_t));
    if (!tmp) return (int)(strlen(s) * g_font_size * 0.55f); // estimate fallback
    ui_draw_string(tmp, g_w, h, 0, h / 3, s, 0xFFFFFFFF);
    int max_x = 0;
    for (int y = 0; y < h; y++)
        for (int x = 0; x < g_w; x++)
            if (tmp[y * g_w + x] & 0x00FFFFFFu) { if (x > max_x) max_x = x; }
    free(tmp);
    return max_x + 1;
}

static void draw_active(int rot, int px, int py, uint32_t color) {
    for (int i = 0; i < 4; i++) {
        int r = py + SHAPES[cur_type][rot][i].r;
        int c = px + SHAPES[cur_type][rot][i].c;
        if (r < 0) continue;
        cell(BOARD_X + c * STEP, BOARD_Y + r * STEP, color);
    }
}

static void draw_mini(int type, int ox, int oy) {
    for (int i = 0; i < 4; i++) {
        int pr = SHAPES[type][0][i].r;
        int pc = SHAPES[type][0][i].c;
        ui_draw_panel(g_px, g_w, g_h, ox + pc * MINI_STEP, oy + pr * MINI_STEP,
                      MINI_CELL, MINI_CELL, COLORS[type], COLORS[type], 2);
    }
}

static void draw_stat(int x, int y, const char *label, int val) {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d", val);
    ui_draw_panel(g_px, g_w, g_h, x, y, PANEL_W, 50, C_PANEL, C_BORDER, 8);
    text(x + 10, y + 6, label, C_MUTED);
    text(x + 10, y + 26, buf, C_TEXT);
}

static void game_paint(void) {
    fill_bg(C_BG);

    // The compositor draws the window title bar ("Tetris"), so the content area
    // just shows the control hint / status line, centered along the top.
    if (game_over)
        text(g_over_x, 16, HINT_OVER, C_RED);
    else
        text(g_hint_x, 16, HINT_PLAY, C_MUTED);

    // Board well
    ui_draw_panel(g_px, g_w, g_h, BOARD_X - 6, BOARD_Y - 6,
                  BOARD_PW + 12, BOARD_PH + 12, C_PANEL, C_BORDER, 8);
    for (int r = 0; r < ROWS; r++)
        for (int c = 0; c < COLS; c++)
            cell(BOARD_X + c * STEP, BOARD_Y + r * STEP,
                 board[r][c] ? board[r][c] : C_EMPTY);

    if (!game_over) {
        int gy = ghost_y();
        if (gy != cur_y)
            draw_active(cur_rot, cur_x, gy, C_GHOST);
        draw_active(cur_rot, cur_x, cur_y, COLORS[cur_type]);
    }

    // Next piece
    text(PANEL_X, BOARD_Y - 2, "NEXT", C_MUTED);
    ui_draw_panel(g_px, g_w, g_h, PANEL_X, BOARD_Y + 16, PANEL_W, 72, C_PANEL, C_BORDER, 8);
    draw_mini(next_type, PANEL_X + 18, BOARD_Y + 34);

    // Stats
    int sy = BOARD_Y + 104;
    draw_stat(PANEL_X, sy,       "SCORE", score);
    draw_stat(PANEL_X, sy + 58,  "BEST",  best_score);
    draw_stat(PANEL_X, sy + 116, "LEVEL", level);
    draw_stat(PANEL_X, sy + 174, "LINES", lines_cleared);
}

static void handle_key(uint32_t kc) {
    if (kc == KEY_R) { init_game(); return; }
    if (game_over) return;

    switch (kc) {
        case KEY_LEFT: case KEY_A:
            if (fits(cur_type, cur_rot, cur_x - 1, cur_y)) cur_x--;
            break;
        case KEY_RIGHT: case KEY_D:
            if (fits(cur_type, cur_rot, cur_x + 1, cur_y)) cur_x++;
            break;
        case KEY_DOWN: case KEY_S:
            if (fits(cur_type, cur_rot, cur_x, cur_y + 1)) cur_y++;
            break;
        case KEY_UP: case KEY_W:
            try_rotate();
            break;
        case KEY_SPACE:
            hard_drop();
            break;
        default:
            break;
    }
}

// Nova client

// The kernel PIT ticks at ~60 Hz; gettimeofday() is only second-granular here,
// so drive gravity off the tick counter instead.
#define TICKS_PER_SEC 60

static uint32_t now_ticks(void) {
    return (uint32_t)sys_system(SYSTEM_CMD_GET_TICKS, 0, 0, 0, 0);
}

static uint32_t drop_ticks(void) {
    uint32_t t = (uint32_t)drop_speed_ms * TICKS_PER_SEC / 1000u;
    return t < 1 ? 1 : t;
}

int main(int argc, char *argv[]) {
    (void)argc;
    (void)argv;

    ThemeConfig theme;
    theme_load("/etc/nova/nova.conf", &theme);
    g_font_size = theme.font_size > 0 ? theme.font_size : 14;
    if (ui_font_init(theme.font_path, g_font_size) < 0) {
        fprintf(stderr, "tetris: failed to initialize UI font %s\n", theme.font_path);
        return 1;
    }

    int fd = nova_connect(NULL);
    if (fd < 0) {
        fprintf(stderr, "tetris: cannot connect to Nova\n");
        return 1;
    }

    uint32_t surf_id = 0;
    char shm_path[128];
    if (nova_create_surface(fd, WIN_W, WIN_H, NORMAL_LAYER,
                            SURFACE_FLAG_NO_RESIZE, &surf_id, shm_path) < 0) {
        fprintf(stderr, "tetris: surface allocation failed\n");
        close(fd);
        return 1;
    }

    int shm_fd = open(shm_path, O_RDWR);
    if (shm_fd < 0) {
        fprintf(stderr, "tetris: cannot open SHM segment %s\n", shm_path);
        close(fd);
        return 1;
    }

    g_px = mmap(NULL, (size_t)WIN_W * WIN_H * 4, PROT_READ | PROT_WRITE, MAP_SHARED, shm_fd, 0);
    close(shm_fd);
    if (g_px == MAP_FAILED) {
        fprintf(stderr, "tetris: mmap failed\n");
        close(fd);
        return 1;
    }
    g_w = WIN_W;
    g_h = WIN_H;

    // Measure the (proportional-font) hint strings once so they can be centered.
    g_hint_x = (g_w - text_w(HINT_PLAY)) / 2;
    g_over_x = (g_w - text_w(HINT_OVER)) / 2;

    nova_set_title(fd, surf_id, "Tetris");

    init_game();
    game_paint();
    NovaRect full = { 0, 0, WIN_W, WIN_H };
    nova_damage_surface(fd, surf_id, 1, &full);

    struct pollfd pfd;
    pfd.fd = fd;
    pfd.events = POLLIN;

    // The kernel's poll() only returns on an actual event — its timeout does not
    // reliably wake a blocked client. So we never block in poll(): we pace the
    // loop with usleep() (which sleeps reliably) and use a non-blocking poll() to
    // pull events. This keeps gravity running even when no input is arriving.
    uint32_t last_drop = now_ticks();
    bool running = true;
    while (running) {
        bool dirty = false;

        NovaEvent ev;
        while (nova_pending_events() || (poll(&pfd, 1, 0) > 0 && (pfd.revents & POLLIN))) {
            if (nova_poll_event(fd, &ev) != 0) break;
            if (ev.type == EVT_CLOSE_REQUEST) {
                running = false;
                break;
            } else if (ev.type == EVT_KEY && ev.data.key.pressed) {
                uint32_t kc = ev.data.key.keycode;
                if (kc == KEY_ESCAPE || kc == KEY_Q) {
                    running = false;
                    break;
                }
                handle_key(kc);
                dirty = true;
            }
        }

        uint32_t t = now_ticks();
        if (game_over) {
            last_drop = t;
        } else if (t - last_drop >= drop_ticks()) {
            last_drop = t;
            game_tick();
            dirty = true;
        }

        if (running && dirty) {
            game_paint();
            nova_damage_surface(fd, surf_id, 1, &full);
        }

        usleep(16000); // ~60 Hz pacing
    }

    nova_destroy_surface(fd, surf_id);
    munmap(g_px, (size_t)WIN_W * WIN_H * 4);
    close(fd);
    return 0;
}
