#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "script.h"
#include "../bottom/page.h"

#undef errno

#define NAME_MAX_LEN 32
#define MAX_TOKENS 5
#define NO_BUTTONS "-"
#define MAX_PENDING 32
#define RELEASE_READS 3
#define DEFAULT_HOLD 3
#define TEXT_LEN 64

enum { OP_WAIT, OP_IDLE, OP_PRESS, OP_STICK, OP_PAD, OP_PAGE, OP_STICK_UNTIL };

typedef struct {
    int kind;
    int line;
    int polls;
    u16 buttons;
    s8 x;
    s8 y;
    char name[NAME_MAX_LEN];
    char text[TEXT_LEN];
} Op;

static const struct {
    const char *name;
    u16 bit;
} button_names[] = {
    {"A", A_BUTTON},     {"B", B_BUTTON},      {"Z", Z_TRIG},       {"R", R_TRIG},
    {"L", L_TRIG},       {"START", START_BUTTON}, {"CU", U_CBUTTONS}, {"CD", D_CBUTTONS},
    {"CL", L_CBUTTONS},  {"CR", R_CBUTTONS},   {"DU", U_JPAD},      {"DD", D_JPAD},
    {"DL", L_JPAD},      {"DR", R_JPAD},
};

extern const char *const rs64_milestone_names[];

static Op *ops;
static int op_count;
static int op_index;
static int tick;
static int releasing;
static int reads;
static int polled_op = -1;
static int polled_releasing;
static int active;
static int (*per_read)(void);
static int done;
static int let_go;
static char pending[MAX_PENDING][NAME_MAX_LEN];
static int pending_count;
static int announced = -1;
static FILE *echo;

static int fail(char *err, int errlen, int line, const char *what, const char *arg) {
    if (arg != NULL) {
        snprintf(err, (size_t)errlen, "line %d: %s '%s'", line, what, arg);
    } else {
        snprintf(err, (size_t)errlen, "line %d: %s", line, what);
    }
    return -1;
}

static int known_milestone(const char *name) {
    int i;
    for (i = 0; rs64_milestone_names[i] != NULL; i++) {
        if (strcmp(rs64_milestone_names[i], name) == 0) {
            return 1;
        }
    }
    return 0;
}

static int parse_int(const char *s, long lo, long hi, long *out) {
    char *end;
    long v;
    if (s[0] == '\0') {
        return 0;
    }
    v = strtol(s, &end, 10);
    if (*end != '\0' || v < lo || v > hi) {
        return 0;
    }
    *out = v;
    return 1;
}

static int parse_buttons(const char *s, u16 *out, char *bad, size_t badlen) {
    u16 bits = 0;
    for (;;) {
        const char *plus = strchr(s, '+');
        size_t len = plus != NULL ? (size_t)(plus - s) : strlen(s);
        size_t i;
        int found = 0;
        for (i = 0; i < sizeof(button_names) / sizeof(button_names[0]); i++) {
            if (strlen(button_names[i].name) == len && strncmp(button_names[i].name, s, len) == 0) {
                bits |= button_names[i].bit;
                found = 1;
                break;
            }
        }
        if (!found) {
            if (len >= badlen) {
                len = badlen - 1;
            }
            memcpy(bad, s, len);
            bad[len] = '\0';
            return 0;
        }
        if (plus == NULL) {
            break;
        }
        s = plus + 1;
    }
    *out = bits;
    return 1;
}

void rs64_script_buttons(u16 bits, char *out, size_t size) {
    size_t used = 0;
    size_t i;

    snprintf(out, size, NO_BUTTONS);
    for (i = 0; i < sizeof(button_names) / sizeof(button_names[0]); i++) {
        if ((bits & button_names[i].bit) && used < size) {
            used += (size_t)snprintf(out + used, size - used, used == 0 ? "%s" : "+%s", button_names[i].name);
        }
    }
}

static int parse_milestone(const char *name, Op *op, char *err, int errlen) {
    if (strlen(name) >= NAME_MAX_LEN) {
        return fail(err, errlen, op->line, "milestone name too long", name);
    }
    if (!known_milestone(name)) {
        return fail(err, errlen, op->line, "unknown milestone", name);
    }
    strcpy(op->name, name);
    return 0;
}

static int parse_line(char *text, int line, Op *op, char *err, int errlen) {
    char *tok[MAX_TOKENS + 1];
    int n = 0;
    char *p = text;
    char *hash = strchr(text, '#');
    long v;
    char bad[NAME_MAX_LEN];
    int i;

    if (hash != NULL) {
        *hash = '\0';
    }
    for (;;) {
        while (*p == ' ' || *p == '\t' || *p == '\r') {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        if (n == MAX_TOKENS + 1) {
            return fail(err, errlen, line, "too many arguments", NULL);
        }
        tok[n++] = p;
        while (*p != '\0' && *p != ' ' && *p != '\t' && *p != '\r') {
            p++;
        }
        if (*p != '\0') {
            *p++ = '\0';
        }
    }
    if (n == 0) {
        return 0;
    }
    memset(op, 0, sizeof(*op));
    op->line = line;
    for (i = 0; i < n; i++) {
        size_t used = strlen(op->text);
        snprintf(op->text + used, sizeof(op->text) - used, i == 0 ? "%s" : " %s", tok[i]);
    }
    if (strcmp(tok[0], "wait") == 0) {
        if (n < 2) {
            return fail(err, errlen, line, "wait needs a milestone", NULL);
        }
        if (n > 2) {
            return fail(err, errlen, line, "too many arguments", NULL);
        }
        op->kind = OP_WAIT;
        return parse_milestone(tok[1], op, err, errlen) < 0 ? -1 : 1;
    } else if (strcmp(tok[0], "idle") == 0) {
        if (n < 2) {
            return fail(err, errlen, line, "idle needs a poll count", NULL);
        }
        if (n > 2) {
            return fail(err, errlen, line, "too many arguments", NULL);
        }
        if (!parse_int(tok[1], 1, 1000000, &v)) {
            return fail(err, errlen, line, "bad number", tok[1]);
        }
        op->kind = OP_IDLE;
        op->polls = (int)v;
    } else if (strcmp(tok[0], "press") == 0) {
        if (n < 2) {
            return fail(err, errlen, line, "press needs buttons", NULL);
        }
        if (n > 3) {
            return fail(err, errlen, line, "too many arguments", NULL);
        }
        if (!parse_buttons(tok[1], &op->buttons, bad, sizeof(bad))) {
            return fail(err, errlen, line, "unknown button", bad);
        }
        op->polls = DEFAULT_HOLD;
        if (n == 3) {
            if (!parse_int(tok[2], 1, 1000000, &v)) {
                return fail(err, errlen, line, "bad number", tok[2]);
            }
            op->polls = (int)v;
        }
        op->kind = OP_PRESS;
    } else if (strcmp(tok[0], "stick") == 0) {
        int until = n >= 4 && strcmp(tok[3], "until") == 0;

        if (n < 4) {
            return fail(err, errlen, line, "stick needs x, y and a poll count", NULL);
        }
        if (until && n < 5) {
            return fail(err, errlen, line, "stick until needs a milestone", NULL);
        }
        if (n > (until ? 5 : 4)) {
            return fail(err, errlen, line, "too many arguments", NULL);
        }
        if (!parse_int(tok[1], -128, 127, &v)) {
            return fail(err, errlen, line, "bad number", tok[1]);
        }
        op->x = (s8)v;
        if (!parse_int(tok[2], -128, 127, &v)) {
            return fail(err, errlen, line, "bad number", tok[2]);
        }
        op->y = (s8)v;
        if (until) {
            op->kind = OP_STICK_UNTIL;
            return parse_milestone(tok[4], op, err, errlen) < 0 ? -1 : 1;
        }
        if (!parse_int(tok[3], 1, 1000000, &v)) {
            return fail(err, errlen, line, "bad number", tok[3]);
        }
        op->polls = (int)v;
        op->kind = OP_STICK;
    } else if (strcmp(tok[0], "pad") == 0) {
        if (n != 5) {
            return fail(err, errlen, line, "pad needs buttons, x, y and a poll count", NULL);
        }
        if (strcmp(tok[1], NO_BUTTONS) != 0 && !parse_buttons(tok[1], &op->buttons, bad, sizeof(bad))) {
            return fail(err, errlen, line, "unknown button", bad);
        }
        if (!parse_int(tok[2], -128, 127, &v)) {
            return fail(err, errlen, line, "bad number", tok[2]);
        }
        op->x = (s8)v;
        if (!parse_int(tok[3], -128, 127, &v)) {
            return fail(err, errlen, line, "bad number", tok[3]);
        }
        op->y = (s8)v;
        if (!parse_int(tok[4], 1, 1000000, &v)) {
            return fail(err, errlen, line, "bad number", tok[4]);
        }
        op->polls = (int)v;
        op->kind = OP_PAD;
    } else if (strcmp(tok[0], "page") == 0) {
        if (n > 1) {
            return fail(err, errlen, line, "too many arguments", NULL);
        }
        op->kind = OP_PAGE;
    } else {
        return fail(err, errlen, line, "unknown command", tok[0]);
    }
    return 1;
}

static void reset(void) {
    let_go = 0;
    free(ops);
    ops = NULL;
    op_count = 0;
    op_index = 0;
    tick = 0;
    releasing = 0;
    reads = 0;
    polled_op = -1;
    active = 0;
    done = 0;
    pending_count = 0;
    announced = -1;
}

int rs64_script_load(const char *text, char *err, int errlen) {
    size_t len = strlen(text);
    char *copy = malloc(len + 1);
    char *p;
    int line = 0;
    int cap = 0;

    reset();
    if (copy == NULL) {
        snprintf(err, (size_t)errlen, "out of memory");
        return -1;
    }
    memcpy(copy, text, len + 1);
    p = copy;
    while (*p != '\0') {
        char *nl = strchr(p, '\n');
        Op op;
        int r;
        if (nl != NULL) {
            *nl = '\0';
        }
        line++;
        r = parse_line(p, line, &op, err, errlen);
        if (r < 0) {
            free(copy);
            reset();
            return -1;
        }
        if (r > 0) {
            if (op_count == cap) {
                Op *grown;
                cap = cap == 0 ? 16 : cap * 2;
                grown = realloc(ops, (size_t)cap * sizeof(Op));
                if (grown == NULL) {
                    free(copy);
                    reset();
                    snprintf(err, (size_t)errlen, "out of memory");
                    return -1;
                }
                ops = grown;
            }
            ops[op_count++] = op;
        }
        if (nl == NULL) {
            break;
        }
        p = nl + 1;
    }
    free(copy);
    active = op_count > 0;
    done = !active;
    return 0;
}

void rs64_script_milestone(const char *name) {
    if (!active) {
        return;
    }
    if (pending_count == MAX_PENDING) {
        memmove(pending[0], pending[1], (MAX_PENDING - 1) * NAME_MAX_LEN);
        pending_count--;
    }
    snprintf(pending[pending_count++], NAME_MAX_LEN, "%s", name);
}

static int consume(const char *name) {
    int i;
    for (i = 0; i < pending_count; i++) {
        if (strcmp(pending[i], name) == 0) {
            memmove(pending[0], pending[i + 1], (size_t)(pending_count - i - 1) * NAME_MAX_LEN);
            pending_count -= i + 1;
            return 1;
        }
    }
    return 0;
}

static void advance(void) {
    op_index++;
    tick = 0;
    releasing = 0;
    reads = 0;
}

static void finish_if_done(void) {
    if (active && op_index >= op_count) {
        active = 0;
        done = 1;
        if (echo != NULL) {
            fprintf(echo, "input: done\n");
            fflush(echo);
        }
    }
}

static void neutral(OSContPad *out) {
    out->button = 0;
    out->stick_x = 0;
    out->stick_y = 0;
    out->errno = 0;
}

static int step(OSContPad *out) {
    if (!active) {
        return 0;
    }
    neutral(out);
    while (op_index < op_count) {
        Op *op = &ops[op_index];
        if (announced != op_index) {
            announced = op_index;
            if (echo != NULL) {
                fprintf(echo, "input: line %d: %s\n", op->line, op->text);
                fflush(echo);
            }
        }
        if (op->kind == OP_WAIT || op->kind == OP_STICK_UNTIL) {
            if (!consume(op->name)) {
                out->stick_x = op->x;
                out->stick_y = op->y;
                return 1;
            }
            advance();
            continue;
        }
        if (op->kind == OP_PAGE) {
            rs64_bottom_page_press();
            advance();
            continue;
        }
        if (op->kind == OP_PRESS) {
            if (!releasing) {
                out->button = op->buttons;
            }
            polled_op = op_index;
            polled_releasing = releasing;
            break;
        }
        if (op->kind == OP_STICK || op->kind == OP_PAD) {
            out->button = op->buttons;
            out->stick_x = op->x;
            out->stick_y = op->y;
        }
        tick += per_read ? per_read() : 1;
        if (tick >= op->polls) {
            advance();
        }
        break;
    }
    finish_if_done();
    return 1;
}

int rs64_script_poll(OSContPad *out) {
    if (!per_read) {
        return step(out);
    }
    if (active) {
        neutral(out);
    }
    return active;
}

static void count_read(void) {
    if (!active || op_index >= op_count || ops[op_index].kind != OP_PRESS || polled_op != op_index ||
        polled_releasing != releasing) {
        return;
    }
    reads++;
    if (!releasing && reads >= ops[op_index].polls) {
        releasing = 1;
        reads = 0;
    } else if (releasing && reads >= RELEASE_READS) {
        advance();
        finish_if_done();
    }
}

void rs64_script_consumed(void) {
    if (!per_read) {
        count_read();
    }
}

void rs64_script_per_read(int (*polls)(void)) {
    per_read = polls;
}

int rs64_script_read(OSContPad *out) {
    if (!per_read) {
        return 0;
    }
    if (!step(out)) {
        if (!let_go) {
            return 0;
        }
        let_go = 0;
        neutral(out);
        return 1;
    }
    let_go = 1;
    count_read();
    return 1;
}

int rs64_script_done(void) {
    return done;
}

const char *rs64_script_waiting(int *line) {
    if (!active || op_index >= op_count || (ops[op_index].kind != OP_WAIT && ops[op_index].kind != OP_STICK_UNTIL)) {
        return NULL;
    }
    *line = ops[op_index].line;
    return ops[op_index].name;
}

void rs64_script_echo(FILE *f) {
    echo = f;
}
