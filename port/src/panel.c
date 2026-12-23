#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "bottom/page.h"
#include "controls.h"
#include "font.h"
#include "lifecycle.h"
#include "panel.h"

#define LINE_H (RS64_FONT_H + 2)

enum {
    ACT_MENU = 1 << 0,
    ACT_CLOSE = 1 << 1,
    ACT_UP = 1 << 2,
    ACT_DOWN = 1 << 3,
    ACT_LEFT = 1 << 4,
    ACT_RIGHT = 1 << 5,
    ACT_ACCEPT = 1 << 6,
    ACT_PAGE_PREV = 1 << 7,
    ACT_PAGE_NEXT = 1 << 8
};

enum {
    ROW_DEAD_ZONE = RS64_N64_COUNT,
    ROW_RESPONSE,
    ROW_INVERT,
    ROW_RESET
};

_Static_assert(RS64_PANEL_CONTROL_ROWS == ROW_RESET + 1, "controls rows");
_Static_assert(RS64_SET_LOOK + 3 <= RS64_PANEL_LINES, "graphics rows");
_Static_assert(RS64_SET_COUNT - RS64_SET_LOOK + 4 <= RS64_PANEL_LINES, "look rows");

enum { CAPTURE_TIMEOUT_MS = 5000 };

static const char *const page_names[RS64_PANEL_PAGES] = {"GRAPHICS", "CONTROLS", "LOOK"};

static long long default_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

long long (*rs64_panel_now_ms)(void) = default_now_ms;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int is_open;
static int swallow;
static int selection[RS64_PANEL_PAGES] = {[RS64_PANEL_PAGE_LOOK] = RS64_SET_LOOK};
static int page;
static int capturing;
static int capture_button;
static long long capture_start;
static RS64InputState previous;
static int owns_pause;
static int changed;
static unsigned held;
static int hidden[RS64_SET_COUNT];

static unsigned actions(const RS64InputState *in) {
    unsigned a = 0;
    u32 p = in->buttons;
    u32 k = in->keys;
    if ((p & RS64_PAD_BACK) || (k & RS64_KEY_F3)) a |= ACT_MENU;
    if ((p & RS64_PAD_B) || (k & RS64_KEY_C)) a |= ACT_CLOSE;
    if ((p & RS64_PAD_DPAD_UP) || (k & RS64_KEY_UP)) a |= ACT_UP;
    if ((p & RS64_PAD_DPAD_DOWN) || (k & RS64_KEY_DOWN)) a |= ACT_DOWN;
    if ((p & RS64_PAD_DPAD_LEFT) || (k & RS64_KEY_LEFT)) a |= ACT_LEFT;
    if ((p & RS64_PAD_DPAD_RIGHT) || (k & RS64_KEY_RIGHT)) a |= ACT_RIGHT;
    if ((p & RS64_PAD_A) || (k & RS64_KEY_X)) a |= ACT_ACCEPT;
    if (p & RS64_PAD_LB) a |= ACT_PAGE_PREV;
    if (p & RS64_PAD_RB) a |= ACT_PAGE_NEXT;
    return a;
}

static int inside(int v) {
    return v >= -RS64_INPUT_DEAD_ZONE && v <= RS64_INPUT_DEAD_ZONE;
}

static int neutral(const RS64InputState *in) {
    return in->buttons == 0 && in->keys == 0 && inside(in->lx) && inside(in->ly) && inside(in->rx) &&
           inside(in->ry) && in->lt <= RS64_INPUT_DEAD_ZONE && in->rt <= RS64_INPUT_DEAD_ZONE;
}

static int shown(int s, int on_page) {
    return !hidden[s] && on_page == (s >= RS64_SET_LOOK ? RS64_PANEL_PAGE_LOOK : RS64_PANEL_PAGE_GRAPHICS);
}

static int visible_count(int on_page) {
    int i;
    int n = 0;
    for (i = 0; i < RS64_SET_COUNT; i++) {
        if (shown(i, on_page)) {
            n++;
        }
    }
    return n;
}

static void step_selection(int on_page, int dir) {
    int *selected = &selection[on_page];
    int i;
    for (i = 0; i < RS64_SET_COUNT; i++) {
        *selected = (*selected + dir + RS64_SET_COUNT) % RS64_SET_COUNT;
        if (shown(*selected, on_page)) {
            return;
        }
    }
}

static void fix_selection(int on_page) {
    if (hidden[selection[on_page]]) {
        step_selection(on_page, 1);
    }
}

static void step_look(Rs64Setting s, int dir) {
    int n = rs64_settings_values(s);
    if (s == RS64_SET_LOOK) {
        rs64_look_step(dir);
    } else {
        rs64_look_set(s, (rs64_look_value(s) + dir + n) % n);
    }
    changed = 1;
}

static void step_value(int dir) {
    Rs64Setting s = (Rs64Setting)selection[page];
    int n = rs64_settings_values(s);
    int v;
    if (n <= 0 || hidden[s]) {
        return;
    }
    if (page == RS64_PANEL_PAGE_LOOK && s != RS64_SET_BOTTOM_LOGO) {
        step_look(s, dir);
        return;
    }
    v = (rs64_settings_get(s) + dir + n) % n;
    if (v != rs64_settings_get(s)) {
        rs64_settings_set(s, v);
        rs64_bottom_page_follow_setting();
        changed = 1;
    }
}

static void step_controls_selection(int dir) {
    int *selected = &selection[RS64_PANEL_PAGE_CONTROLS];
    *selected = (*selected + dir + RS64_PANEL_CONTROL_ROWS) % RS64_PANEL_CONTROL_ROWS;
}

static void step_controls_value(int dir) {
    int v;
    switch (selection[RS64_PANEL_PAGE_CONTROLS]) {
    case ROW_DEAD_ZONE:
        v = (rs64_controls_dead_zone_step() + dir + RS64_DEAD_ZONE_STEPS) % RS64_DEAD_ZONE_STEPS;
        rs64_controls_set_dead_zone_step(v);
        break;
    case ROW_RESPONSE:
        rs64_controls_set_response(rs64_controls_response() == RS64_RESPONSE_LINEAR ? RS64_RESPONSE_SMOOTH
                                                                                   : RS64_RESPONSE_LINEAR);
        break;
    case ROW_INVERT:
        rs64_controls_set_invert_y(!rs64_controls_invert_y());
        break;
    default:
        return;
    }
    changed = 1;
}

static void accept_controls(void) {
    int selected = selection[RS64_PANEL_PAGE_CONTROLS];
    if (selected < RS64_N64_COUNT) {
        capturing = 1;
        capture_button = selected;
        capture_start = rs64_panel_now_ms();
    } else if (selected == ROW_RESET) {
        rs64_controls_reset();
        changed = 1;
    } else {
        step_controls_value(1);
    }
}

static void capture_poll(const RS64InputState *in, unsigned pressed) {
    Rs64Source src;
    if (pressed & ACT_MENU) {
        capturing = 0;
        return;
    }
    if (rs64_panel_now_ms() - capture_start >= CAPTURE_TIMEOUT_MS) {
        capturing = 0;
        return;
    }
    src = rs64_controls_first_new(in, &previous);
    if (src != RS64_SRC_NONE) {
        rs64_controls_bind((Rs64N64Button)capture_button, src);
        changed = 1;
        capturing = 0;
    }
}

enum { AFTER_PAUSE = 1 << 0, AFTER_RESUME = 1 << 1, AFTER_SAVE = 1 << 2 };

static unsigned open_panel(void) {
    owns_pause = !rs64_game_pause_requested();
    capturing = 0;
    __atomic_store_n(&is_open, 1, __ATOMIC_SEQ_CST);
    __atomic_store_n(&swallow, 1, __ATOMIC_SEQ_CST);
    return AFTER_PAUSE;
}

static unsigned close_panel(void) {
    unsigned after = 0;
    __atomic_store_n(&is_open, 0, __ATOMIC_SEQ_CST);
    if (changed) {
        after |= AFTER_SAVE;
    }
    changed = 0;
    if (owns_pause) {
        after |= AFTER_RESUME;
    }
    owns_pause = 0;
    return after;
}

static void step_page(int dir) {
    if (page + dir >= 0 && page + dir < RS64_PANEL_PAGES) {
        page += dir;
    }
}

static void run_after(unsigned after) {
    const char *path = rs64_settings_path();
    if ((after & AFTER_SAVE) && path != NULL && !rs64_settings_save(path)) {
        fprintf(stderr, "settings: could not save %s\n", path);
    }
    if (after & AFTER_PAUSE) {
        rs64_game_request_pause(1);
    }
    if (after & AFTER_RESUME) {
        rs64_game_request_pause(0);
    }
}

void rs64_panel_input(const RS64InputState *in) {
    unsigned now;
    unsigned pressed;
    unsigned after = 0;

    pthread_mutex_lock(&lock);
    now = actions(in);
    pressed = now & ~held;
    held = now;
    if (!is_open) {
        if (pressed & ACT_MENU) {
            after = open_panel();
        } else if (swallow && neutral(in)) {
            __atomic_store_n(&swallow, 0, __ATOMIC_SEQ_CST);
        }
    } else if (capturing) {
        capture_poll(in, pressed);
    } else if (pressed & (ACT_MENU | ACT_CLOSE)) {
        after = close_panel();
    } else if (pressed & ACT_PAGE_PREV) {
        step_page(-1);
    } else if (pressed & ACT_PAGE_NEXT) {
        step_page(1);
    } else if (page == RS64_PANEL_PAGE_CONTROLS) {
        if (pressed & ACT_UP) {
            step_controls_selection(-1);
        }
        if (pressed & ACT_DOWN) {
            step_controls_selection(1);
        }
        if (pressed & ACT_ACCEPT) {
            accept_controls();
        } else if (pressed & ACT_RIGHT) {
            step_controls_value(1);
        }
        if (pressed & ACT_LEFT) {
            step_controls_value(-1);
        }
    } else {
        if (pressed & ACT_UP) {
            step_selection(page, -1);
        }
        if (pressed & ACT_DOWN) {
            step_selection(page, 1);
        }
        if (pressed & (ACT_RIGHT | ACT_ACCEPT)) {
            step_value(1);
        }
        if (pressed & ACT_LEFT) {
            step_value(-1);
        }
    }
    previous = *in;
    pthread_mutex_unlock(&lock);
    run_after(after);
}

int rs64_panel_open(void) {
    return __atomic_load_n(&is_open, __ATOMIC_SEQ_CST);
}

int rs64_panel_swallowing(void) {
    return __atomic_load_n(&swallow, __ATOMIC_SEQ_CST);
}

int rs64_panel_selected(void) {
    int s;
    pthread_mutex_lock(&lock);
    s = selection[page];
    pthread_mutex_unlock(&lock);
    return s;
}

int rs64_panel_page(void) {
    int p;
    pthread_mutex_lock(&lock);
    p = page;
    pthread_mutex_unlock(&lock);
    return p;
}

int rs64_panel_capturing(void) {
    int c;
    pthread_mutex_lock(&lock);
    c = capturing;
    pthread_mutex_unlock(&lock);
    return c;
}

void rs64_panel_set_hidden(Rs64Setting s, int hide) {
    if ((int)s < 0 || (int)s >= RS64_SET_COUNT) {
        return;
    }
    pthread_mutex_lock(&lock);
    hidden[s] = hide != 0;
    fix_selection(RS64_PANEL_PAGE_GRAPHICS);
    fix_selection(RS64_PANEL_PAGE_LOOK);
    rs64_look_set_ready(s, !hide);
    pthread_mutex_unlock(&lock);
}

static void put_row(char *line, int is_selected, const char *left, const char *right) {
    int rlen = (int)strlen(right);
    int w = RS64_PANEL_COLUMNS - 2 - rlen;
    snprintf(line, RS64_PANEL_COLUMNS + 1, "%s%-*.*s%s", is_selected ? "> " : "  ", w, w > 0 ? w - 1 : 0, left, right);
}

static void put_title(char *line) {
    char title[RS64_PANEL_PAGES * RS64_PANEL_COLUMNS] = "LB";
    int i;
    for (i = 0; i < RS64_PANEL_PAGES; i++) {
        size_t n = strlen(title);
        snprintf(title + n, sizeof(title) - n, i == page ? " [%s]" : " %s", page_names[i]);
    }
    snprintf(line, RS64_PANEL_COLUMNS + 1, "%.*s RB", RS64_PANEL_COLUMNS - 3, title);
}

static int controls_lines_locked(char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1], int *sel_line) {
    int selected = selection[RS64_PANEL_PAGE_CONTROLS];
    int i;
    char left[RS64_PANEL_COLUMNS + 1];
    for (i = 0; i < RS64_PANEL_CONTROL_ROWS; i++) {
        const char *right = "";
        if (i < RS64_N64_COUNT) {
            Rs64N64Button b = (Rs64N64Button)i;
            const char *action = rs64_controls_action_fn != NULL ? rs64_controls_action_fn(rs64_controls_n64_bit(b)) : NULL;
            if (action != NULL) {
                snprintf(left, sizeof(left), "%s %s", rs64_controls_button_name(b), action);
            } else {
                snprintf(left, sizeof(left), "%s", rs64_controls_button_name(b));
            }
            right = capturing && capture_button == i ? "PRESS..." : rs64_controls_source_name(rs64_controls_binding(b));
        } else if (i == ROW_DEAD_ZONE) {
            snprintf(left, sizeof(left), "STICK DEAD ZONE");
            right = rs64_controls_dead_zone_label(rs64_controls_dead_zone_step());
        } else if (i == ROW_RESPONSE) {
            snprintf(left, sizeof(left), "STICK RESPONSE");
            right = rs64_controls_response() == RS64_RESPONSE_SMOOTH ? "SMOOTH" : "LINEAR";
        } else if (i == ROW_INVERT) {
            snprintf(left, sizeof(left), "INVERT Y");
            right = rs64_controls_invert_y() ? "ON" : "OFF";
        } else {
            snprintf(left, sizeof(left), "RESET CONTROLS");
        }
        put_row(lines[1 + i], i == selected, left, right);
    }
    *sel_line = 1 + selected;
    snprintf(lines[RS64_PANEL_LINES - 1], RS64_PANEL_COLUMNS + 1, "%s",
             capturing ? "SELECT TO CANCEL" : "SELECT OR B TO CLOSE");
    return RS64_PANEL_LINES;
}

static int look_row_locked(char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1], int n, Rs64Setting s, int v,
                           int *sel_line) {
    int selected = selection[RS64_PANEL_PAGE_LOOK] == (int)s;

    if (!shown(s, RS64_PANEL_PAGE_LOOK)) {
        return n;
    }
    put_row(lines[n], selected, rs64_settings_label(s), rs64_settings_value_label(s, v));
    if (selected) {
        *sel_line = n;
    }
    return n + 1;
}

static int look_lines_locked(char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1], int *sel_line) {
    int i;
    int n = look_row_locked(lines, 1, RS64_SET_LOOK, rs64_settings_get(RS64_SET_LOOK), sel_line);
    for (i = RS64_SET_LOOK + 1; i < RS64_SET_BOTTOM_LOGO; i++) {
        n = look_row_locked(lines, n, (Rs64Setting)i, rs64_look_value((Rs64Setting)i), sel_line);
    }
    snprintf(lines[n], RS64_PANEL_COLUMNS + 1, "  %s", n == 2 ? "NO REMASTER EFFECTS YET" : "REMASTER USES MORE BATTERY");
    n = look_row_locked(lines, n + 1, RS64_SET_BOTTOM_LOGO, rs64_settings_get(RS64_SET_BOTTOM_LOGO), sel_line);
    snprintf(lines[n + 1], RS64_PANEL_COLUMNS + 1, "SELECT OR B TO CLOSE");
    return n + 2;
}

static int lines_locked(char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1], int *sel_line) {
    int selected = selection[RS64_PANEL_PAGE_GRAPHICS];
    int i;
    int n = 1;

    memset(lines, 0, sizeof(char) * RS64_PANEL_LINES * (RS64_PANEL_COLUMNS + 1));
    put_title(lines[0]);
    *sel_line = -1;
    if (page == RS64_PANEL_PAGE_CONTROLS) {
        return controls_lines_locked(lines, sel_line);
    }
    if (page == RS64_PANEL_PAGE_LOOK) {
        return look_lines_locked(lines, sel_line);
    }
    for (i = 0; i < RS64_SET_COUNT; i++) {
        Rs64Setting s = (Rs64Setting)i;
        char right[RS64_PANEL_COLUMNS + 1];
        int v;
        if (!shown(i, RS64_PANEL_PAGE_GRAPHICS)) {
            continue;
        }
        v = rs64_settings_get(s);
        snprintf(right, sizeof(right), "%s%s", rs64_settings_value_label(s, v),
                 s == RS64_SET_HD_TEXTURES && v != rs64_settings_startup(s) ? " RESTART" : "");
        snprintf(lines[n], RS64_PANEL_COLUMNS + 1, "%s%-*s%*s", i == selected ? "> " : "  ",
                 RS64_PANEL_COLUMNS - 2 - (int)strlen(right), rs64_settings_label(s), (int)strlen(right), right);
        if (i == selected) {
            *sel_line = n;
        }
        n++;
    }
    n++;
    snprintf(lines[n], RS64_PANEL_COLUMNS + 1, "SELECT OR B TO CLOSE");
    return n + 1;
}

void rs64_panel_lines(char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1]) {
    int sel_line;
    rs64_panel_text(lines, &sel_line);
}

static int height_for(int count) {
    return count * LINE_H - 2 + 2 * RS64_PANEL_MARGIN;
}

static int line_count(void) {
    switch (page) {
    case RS64_PANEL_PAGE_CONTROLS:
        return RS64_PANEL_LINES;
    case RS64_PANEL_PAGE_LOOK:
        return visible_count(page) + 4;
    default:
        return visible_count(page) + 3;
    }
}

int rs64_panel_height(void) {
    int n;
    pthread_mutex_lock(&lock);
    n = line_count();
    pthread_mutex_unlock(&lock);
    return height_for(n);
}

int rs64_panel_text(char lines[RS64_PANEL_LINES][RS64_PANEL_COLUMNS + 1], int *sel_line) {
    int count;
    pthread_mutex_lock(&lock);
    count = lines_locked(lines, sel_line);
    pthread_mutex_unlock(&lock);
    return count;
}

void rs64_panel_place(int w, int h, int *x, int *y, int *pw, int *ph) {
    int box_h = rs64_panel_height();
    int fit = (w < h ? w : h) * 4 / 5;
    int big = RS64_PANEL_W > box_h ? RS64_PANEL_W : box_h;
    int scale = fit / big;

    if (scale < 1) {
        scale = 1;
    }
    *pw = RS64_PANEL_W * scale;
    *ph = box_h * scale;
    *x = (w - *pw) / 2;
    *y = (h - *ph) / 2;
    if (*x < 0) {
        *x = 0;
    }
    if (*y < 0) {
        *y = 0;
    }
}
