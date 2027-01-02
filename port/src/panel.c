#include <ctype.h>
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "bottom/page.h"
#include "controls.h"
#include "lifecycle.h"
#include "panel.h"
#include "panel_rows.h"

enum {
    ACT_MENU = 1 << 0,
    ACT_CLOSE = 1 << 1,
    ACT_UP = 1 << 2,
    ACT_DOWN = 1 << 3,
    ACT_LEFT = 1 << 4,
    ACT_RIGHT = 1 << 5,
    ACT_ACCEPT = 1 << 6,
    ACT_PAGE_PREV = 1 << 7,
    ACT_PAGE_NEXT = 1 << 8,
    ACT_PROFILE = 1 << 9
};

enum { ROW_DEAD_ZONE = RS64_N64_COUNT, ROW_RESPONSE, ROW_INVERT, ROW_RESET, CONTROL_ROWS };

_Static_assert(CONTROL_ROWS <= RS64_PANEL_ROWS, "controls rows");

enum { CAPTURE_TIMEOUT_MS = 5000, REPEAT_FIRST_MS = 400, REPEAT_NEXT_MS = 80, PREVIEW_FRAMES = 4, PREVIEW_MS = 500 };

static const char *const page_names[RS64_PANEL_PAGES] = {"Picture", "Performance", "Look", "Controls", "Second screen"};
static const char *const button_names[RS64_N64_COUNT] = {"A",      "B",      "Z",       "L",           "R", "Start", "C up",
                                                         "C down", "C left", "C right", "Bottom page", "Page back", "Look toggle"};
static const char letters[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
static const char full_text[] = "All 6 of your profiles are in use. Delete one first.";

static long long default_now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (long long)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

long long (*rs64_panel_now_ms)(void) = default_now_ms;
unsigned (*rs64_panel_frames)(void);

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int is_open;
static int swallow;
static int page;
static int selected = RS64_PANEL_PROFILE_ROW;
static int mode;
static int choice;
static char name[RS64_PROFILE_NAME_MAX + 1];
static int cursor;
static int untouched;
static int key_let_go;
static char message[112];
static int capturing;
static int capture_button;
static long long capture_start;
static long long repeat_at;
static RS64InputState previous;
static int owns_pause;
static int changed;
static int preview_wanted;
static int previewing;
static unsigned preview_frame;
static long long preview_start;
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
    if ((p & RS64_PAD_LB) || (k & RS64_KEY_A)) a |= ACT_PAGE_PREV;
    if ((p & RS64_PAD_RB) || (k & RS64_KEY_S)) a |= ACT_PAGE_NEXT;
    if ((p & RS64_PAD_X) || (k & RS64_KEY_ENTER)) a |= ACT_PROFILE;
    return a;
}

static int inside(int v) {
    return v >= -RS64_INPUT_DEAD_ZONE && v <= RS64_INPUT_DEAD_ZONE;
}

static int neutral(const RS64InputState *in) {
    return in->buttons == 0 && in->keys == 0 && inside(in->lx) && inside(in->ly) && inside(in->rx) &&
           inside(in->ry) && in->lt <= RS64_INPUT_DEAD_ZONE && in->rt <= RS64_INPUT_DEAD_ZONE;
}

static const Rs64PanelSetting *setting_row(int row) {
    int i;
    for (i = 0; i < rs64_panel_setting_count; i++) {
        const Rs64PanelSetting *r = &rs64_panel_settings[i];
        if (r->page == page && !hidden[r->setting] && row-- == 0) {
            return r;
        }
    }
    return NULL;
}

static int row_count(void) {
    int n = 0;
    if (page == RS64_PANEL_CONTROLS) {
        return CONTROL_ROWS;
    }
    while (setting_row(n) != NULL) {
        n++;
    }
    return n;
}

static int value_of(Rs64Setting s) {
    return s > RS64_SET_LOOK && s < RS64_SET_BOTTOM_LOGO ? rs64_look_value(s) : rs64_settings_get(s);
}

static void step_profile(int dir) {
    rs64_profile_step(dir);
    rs64_bottom_page_follow_setting();
    preview_wanted = 1;
    changed = 1;
}

static int ready_to_change(Rs64Setting s) {
    char was[RS64_PROFILE_NAME_MAX + 1];
    char now[RS64_PROFILE_NAME_MAX + 1];
    int r;
    if (!rs64_profile_holds(s)) {
        return 1;
    }
    rs64_profile_name(rs64_profile_current(), was);
    r = rs64_profile_before_change();
    if (r == RS64_PROFILE_FULL) {
        snprintf(message, sizeof(message), "%s", full_text);
        return 0;
    }
    if (r == RS64_PROFILE_COPIED) {
        rs64_profile_name(rs64_profile_current(), now);
        snprintf(message, sizeof(message), "%s stays as it is. Your change is in %s.", was, now);
    }
    return 1;
}

static void step_setting(int dir) {
    const Rs64PanelSetting *row = setting_row(selected);
    int v;
    if (row == NULL || !ready_to_change(row->setting)) {
        return;
    }
    v = rs64_panel_setting_step(row->setting, value_of(row->setting), dir);
    if (row->page == RS64_PANEL_LOOK) {
        rs64_look_set(row->setting, v);
    } else {
        rs64_settings_set(row->setting, v);
    }
    if (rs64_profile_holds(row->setting)) {
        rs64_profile_after_change();
        preview_wanted = 1;
    }
    rs64_bottom_page_follow_setting();
    changed = 1;
}

static void step_control(int dir) {
    int v;
    switch (selected) {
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

static void step_value(int dir) {
    if (selected == RS64_PANEL_PROFILE_ROW) {
        step_profile(dir);
    } else if (page == RS64_PANEL_CONTROLS) {
        step_control(dir);
    } else {
        step_setting(dir);
    }
}

static void accept(void) {
    if (page != RS64_PANEL_CONTROLS || (selected >= ROW_DEAD_ZONE && selected != ROW_RESET) || selected < 0) {
        step_value(1);
    } else if (selected == ROW_RESET) {
        rs64_controls_reset();
        changed = 1;
    } else {
        capturing = 1;
        capture_button = selected;
        capture_start = rs64_panel_now_ms();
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

enum { AFTER_PAUSE = 1 << 0, AFTER_RESUME = 1 << 1, AFTER_SAVE = 1 << 2, AFTER_PREVIEW = 1 << 3 };

static unsigned open_panel(void) {
    owns_pause = !rs64_game_pause_requested();
    capturing = 0;
    mode = RS64_PANEL_LIST;
    selected = RS64_PANEL_PROFILE_ROW;
    message[0] = '\0';
    rs64_look_restore();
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
    previewing = 0;
    return after;
}

static unsigned preview(void) {
    unsigned frame = rs64_panel_frames != NULL ? rs64_panel_frames() : 0;
    long long t = rs64_panel_now_ms();
    if (preview_wanted && owns_pause && rs64_panel_frames != NULL) {
        previewing = 1;
        preview_frame = frame;
        preview_start = t;
        preview_wanted = 0;
        return AFTER_PREVIEW;
    }
    preview_wanted = 0;
    if (previewing && (frame - preview_frame >= PREVIEW_FRAMES || t - preview_start >= PREVIEW_MS)) {
        previewing = 0;
        return AFTER_PAUSE;
    }
    return 0;
}

static void step_page(int dir) {
    if (page + dir >= 0 && page + dir < RS64_PANEL_PAGES) {
        page += dir;
        selected = RS64_PANEL_PROFILE_ROW;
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
    if (after & AFTER_PREVIEW) {
        rs64_game_request_preview();
    }
    if (after & AFTER_RESUME) {
        rs64_game_request_pause(0);
    }
}

static void copy_profile(void) {
    char now[RS64_PROFILE_NAME_MAX + 1];
    if (!rs64_profile_copy()) {
        snprintf(message, sizeof(message), "%s", full_text);
        return;
    }
    rs64_profile_name(rs64_profile_current(), now);
    snprintf(message, sizeof(message), "Made %s.", now);
    changed = 1;
}

static void start_rename(void) {
    size_t i;
    size_t n;
    rs64_profile_name(rs64_profile_current(), name);
    n = strlen(name);
    for (i = 0; i < RS64_PROFILE_NAME_MAX; i++) {
        name[i] = i < n ? name[i] : ' ';
    }
    name[RS64_PROFILE_NAME_MAX] = '\0';
    cursor = 0;
    untouched = 1;
    key_let_go = 0;
    mode = RS64_PANEL_RENAME;
}

static int letters_start(void) {
    return (int)strspn(name, " ");
}

static void finish_rename(void) {
    int first = letters_start();
    name[first] = (char)toupper((unsigned char)name[first]);
    if (rs64_profile_rename(name)) {
        changed = 1;
    }
    mode = RS64_PANEL_LIST;
}

static void delete_profile(void) {
    char was[RS64_PROFILE_NAME_MAX + 1];
    rs64_profile_name(rs64_profile_current(), was);
    if (rs64_profile_delete()) {
        snprintf(message, sizeof(message), "Deleted %s.", was);
        rs64_bottom_page_follow_setting();
        preview_wanted = 1;
        changed = 1;
    }
}

static int choices(void) {
    if (mode == RS64_PANEL_DELETE) {
        return 2;
    }
    return rs64_profile_locked() ? 1 : 3;
}

static void menu_input(unsigned pressed) {
    if (pressed & (ACT_CLOSE | ACT_PROFILE)) {
        mode = RS64_PANEL_LIST;
    } else if (pressed & ACT_UP) {
        choice = (choice + choices() - 1) % choices();
    } else if (pressed & ACT_DOWN) {
        choice = (choice + 1) % choices();
    } else if (!(pressed & ACT_ACCEPT)) {
        return;
    } else if (mode == RS64_PANEL_DELETE) {
        mode = RS64_PANEL_LIST;
        if (choice == 1) {
            delete_profile();
        }
    } else if (choice == 0) {
        mode = RS64_PANEL_LIST;
        copy_profile();
    } else if (choice == 1) {
        start_rename();
    } else {
        mode = RS64_PANEL_DELETE;
        choice = 0;
    }
}

static unsigned repeats(unsigned now, unsigned pressed) {
    long long t = rs64_panel_now_ms();
    if (pressed & (ACT_UP | ACT_DOWN)) {
        repeat_at = t + REPEAT_FIRST_MS;
    } else if ((now & (ACT_UP | ACT_DOWN)) && t >= repeat_at) {
        repeat_at = t + REPEAT_NEXT_MS;
        pressed |= now & (ACT_UP | ACT_DOWN);
    }
    return pressed;
}

static void put_letter(int letter) {
    name[cursor] = letters[letter];
    if (cursor > letters_start()) {
        name[cursor] = (char)tolower((unsigned char)name[cursor]);
    }
}

static void type_letter(char c) {
    if (untouched) {
        memset(name, ' ', RS64_PROFILE_NAME_MAX);
        cursor = 0;
        untouched = 0;
    }
    if (name[RS64_PROFILE_NAME_MAX - 1] != ' ') {
        return;
    }
    memmove(name + cursor + 1, name + cursor, (size_t)(RS64_PROFILE_NAME_MAX - 1 - cursor));
    name[cursor] = c;
    if (cursor < RS64_PROFILE_NAME_MAX - 1) {
        cursor++;
    }
}

static void erase_letter(void) {
    if (untouched) {
        cursor = (int)strlen(name);
        while (cursor > 0 && name[cursor - 1] == ' ') {
            cursor--;
        }
        untouched = 0;
    } else if (cursor == RS64_PROFILE_NAME_MAX - 1 && name[cursor] != ' ') {
        cursor++;
    }
    if (cursor > 0) {
        cursor--;
        memmove(name + cursor, name + cursor + 1, (size_t)(RS64_PROFILE_NAME_MAX - 1 - cursor));
        name[RS64_PROFILE_NAME_MAX - 1] = ' ';
    }
}

static unsigned rename_actions(const RS64InputState *in) {
    RS64InputState s = *in;
    s.keys &= RS64_KEY_UP | RS64_KEY_DOWN | RS64_KEY_LEFT | RS64_KEY_RIGHT | RS64_KEY_F3;
    return actions(&s);
}

static void rename_input(unsigned pressed) {
    int n = (int)sizeof(letters) - 1;
    const char *at = strchr(letters, toupper((unsigned char)name[cursor]));
    int letter = at != NULL ? (int)(at - letters) : 0;
    if (pressed & (ACT_UP | ACT_DOWN | ACT_LEFT | ACT_RIGHT)) {
        untouched = 0;
    }
    if (pressed & ACT_CLOSE) {
        mode = RS64_PANEL_LIST;
    } else if (pressed & ACT_ACCEPT) {
        finish_rename();
    } else if (pressed & ACT_UP) {
        put_letter((letter + n - 1) % n);
    } else if (pressed & ACT_DOWN) {
        put_letter((letter + 1) % n);
    } else if ((pressed & ACT_LEFT) && cursor > 0) {
        cursor--;
    } else if ((pressed & ACT_RIGHT) && cursor < RS64_PROFILE_NAME_MAX - 1) {
        cursor++;
    }
}

static void list_input(unsigned pressed) {
    int n = row_count() + 1;
    if (pressed) {
        message[0] = '\0';
    }
    if (pressed & ACT_PROFILE) {
        mode = RS64_PANEL_MENU;
        choice = 0;
    } else if (pressed & ACT_PAGE_PREV) {
        step_page(-1);
    } else if (pressed & ACT_PAGE_NEXT) {
        step_page(1);
    } else if (pressed & ACT_UP) {
        selected = (selected + n) % n - 1;
    } else if (pressed & ACT_DOWN) {
        selected = (selected + 2) % n - 1;
    } else if (pressed & ACT_ACCEPT) {
        accept();
    } else if (pressed & ACT_RIGHT) {
        step_value(1);
    } else if (pressed & ACT_LEFT) {
        step_value(-1);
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
    if (mode == RS64_PANEL_RENAME) {
        now = rename_actions(in);
        pressed &= now;
        key_let_go |= in->keys == 0;
    }
    if (!is_open) {
        if (pressed & ACT_MENU) {
            after = open_panel();
        } else if (swallow && neutral(in)) {
            __atomic_store_n(&swallow, 0, __ATOMIC_SEQ_CST);
        }
    } else if (capturing) {
        capture_poll(in, pressed);
    } else if ((pressed & ACT_MENU) || (mode == RS64_PANEL_LIST && (pressed & ACT_CLOSE))) {
        after = close_panel();
    } else if (mode == RS64_PANEL_RENAME) {
        rename_input(repeats(now, pressed));
    } else if (mode != RS64_PANEL_LIST) {
        menu_input(pressed);
    } else {
        list_input(pressed);
    }
    previous = *in;
    if (is_open && after == 0) {
        after = preview();
    }
    pthread_mutex_unlock(&lock);
    run_after(after);
}

void rs64_panel_request_open(void) {
    unsigned after = 0;
    pthread_mutex_lock(&lock);
    if (!is_open) {
        after = open_panel();
        held = ~0u;
    }
    pthread_mutex_unlock(&lock);
    run_after(after);
}

int rs64_panel_open(void) {
    return __atomic_load_n(&is_open, __ATOMIC_SEQ_CST);
}

int rs64_panel_swallowing(void) {
    return __atomic_load_n(&swallow, __ATOMIC_SEQ_CST);
}

static int typing(void) {
    return is_open && mode == RS64_PANEL_RENAME;
}

int rs64_panel_typing(void) {
    int t;
    pthread_mutex_lock(&lock);
    t = typing();
    pthread_mutex_unlock(&lock);
    return t;
}

void rs64_panel_type(const char *text) {
    pthread_mutex_lock(&lock);
    for (; typing() && key_let_go && *text != '\0'; text++) {
        if (*text == ' ' || ((unsigned char)*text < 0x80 && isalnum((unsigned char)*text))) {
            type_letter(*text);
        }
    }
    pthread_mutex_unlock(&lock);
}

void rs64_panel_type_key(int key) {
    pthread_mutex_lock(&lock);
    if (!typing() || !key_let_go) {
        pthread_mutex_unlock(&lock);
        return;
    }
    if (key == RS64_PANEL_KEY_ERASE) {
        erase_letter();
    } else {
        if (key == RS64_PANEL_KEY_SAVE) {
            finish_rename();
        }
        mode = RS64_PANEL_LIST;
        held = ~0u;
    }
    pthread_mutex_unlock(&lock);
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

const char *rs64_panel_page_name(int p) {
    return p >= 0 && p < RS64_PANEL_PAGES ? page_names[p] : "";
}

void rs64_panel_set_hidden(Rs64Setting s, int hide) {
    if ((int)s < 0 || (int)s >= RS64_SET_COUNT) {
        return;
    }
    pthread_mutex_lock(&lock);
    hidden[s] = hide != 0;
    selected = RS64_PANEL_PROFILE_ROW;
    rs64_look_set_ready(s, !hide);
    pthread_mutex_unlock(&lock);
}

static void put_row(Rs64PanelView *out, const char *label, const char *value, int steps) {
    Rs64PanelRow *row = &out->rows[out->count++];
    snprintf(row->label, sizeof(row->label), "%s", label);
    snprintf(row->value, sizeof(row->value), "%s", value);
    row->steps = steps;
}

static void put_button(Rs64PanelView *out, int button) {
    Rs64N64Button b = (Rs64N64Button)button;
    const char *action = rs64_controls_action_fn != NULL ? rs64_controls_action_fn(rs64_controls_n64_bit(b)) : NULL;
    char label[24];
    size_t at;
    size_t i;
    snprintf(label, sizeof(label), "%s", button_names[button]);
    if (action != NULL) {
        at = strlen(label);
        snprintf(label + at, sizeof(label) - at, ": %s", action);
        for (i = at; label[i] != '\0'; i++) {
            label[i] = (char)tolower((unsigned char)label[i]);
        }
    }
    put_row(out, label,
            capturing && capture_button == button ? "Press..." : rs64_controls_source_name(rs64_controls_binding(b)), 0);
}

static void controls_rows(Rs64PanelView *out) {
    int i;
    for (i = 0; i < RS64_N64_COUNT; i++) {
        put_button(out, i);
    }
    put_row(out, "Stick dead zone", rs64_controls_dead_zone_label(rs64_controls_dead_zone_step()), 1);
    put_row(out, "Stick response", rs64_controls_response() == RS64_RESPONSE_SMOOTH ? "Smooth" : "Linear", 1);
    put_row(out, "Invert Y", rs64_controls_invert_y() ? "On" : "Off", 1);
    put_row(out, "Reset controls", "", 0);
}

static void put_restart_note(Rs64PanelView *out) {
    if (rs64_settings_get(RS64_SET_HD_TEXTURES) != rs64_settings_startup(RS64_SET_HD_TEXTURES)) {
        snprintf(out->note, sizeof(out->note), "HD textures change after a restart");
    }
}

static void list_help(Rs64PanelView *out) {
    const Rs64PanelSetting *row = page != RS64_PANEL_CONTROLS && selected >= 0 ? setting_row(selected) : NULL;
    const char *help;
    if (capturing) {
        help = "Press the button to use.";
    } else if (message[0] != '\0') {
        help = message;
    } else if (row != NULL) {
        help = row->help;
    } else if (selected >= 0) {
        help = "Buttons and sticks are the same in every profile.";
    } else if (rs64_profile_locked()) {
        help = "Built in. Changing a setting makes a copy for you.";
    } else {
        help = "Your profile. Changes are saved as you make them.";
    }
    snprintf(out->help, sizeof(out->help), "%s", help);
    if (row != NULL && row->note != NULL) {
        snprintf(out->note, sizeof(out->note), "%s", row->note);
    } else if (row == NULL ? selected < 0 : row->setting == RS64_SET_HD_TEXTURES) {
        put_restart_note(out);
    }
}

static void list_view(Rs64PanelView *out) {
    const Rs64PanelSetting *row;
    int i;
    out->selected = selected;
    if (page == RS64_PANEL_CONTROLS) {
        controls_rows(out);
    } else {
        for (i = 0; (row = setting_row(i)) != NULL; i++) {
            put_row(out, row->label, row->values[value_of(row->setting)], 1);
        }
    }
    list_help(out);
}

static void menu_view(Rs64PanelView *out) {
    out->selected = choice;
    if (mode == RS64_PANEL_DELETE) {
        char label[24];
        snprintf(label, sizeof(label), "Delete %s", out->profile);
        put_row(out, "Keep it", "", 0);
        put_row(out, label, "", 0);
        snprintf(out->help, sizeof(out->help), "This cannot be undone.");
        return;
    }
    put_row(out, "Copy to a new profile", "", 0);
    if (rs64_profile_locked()) {
        snprintf(out->help, sizeof(out->help), "%s is built in, so it cannot be renamed or deleted.", out->profile);
        return;
    }
    put_row(out, "Rename", "", 0);
    put_row(out, "Delete", "", 0);
}

void rs64_panel_view(Rs64PanelView *out) {
    memset(out, 0, sizeof(*out));
    pthread_mutex_lock(&lock);
    rs64_profile_name(rs64_profile_current(), out->profile);
    out->page = page;
    out->mode = mode;
    out->capturing = capturing;
    if (mode == RS64_PANEL_LIST) {
        list_view(out);
    } else if (mode == RS64_PANEL_RENAME) {
        memcpy(out->name, name, sizeof(name));
        out->cursor = cursor;
        snprintf(out->help, sizeof(out->help), "Type a name. Or use the pad: up and down change the letter, left and right move.");
    } else {
        menu_view(out);
    }
    pthread_mutex_unlock(&lock);
}
