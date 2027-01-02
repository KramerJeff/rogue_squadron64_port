#include <math.h>
#include <stdint.h>
#include <string.h>

#include "gfx.h"
#include "ground.h"
#include "bunker.h"
#include "rubble.h"
#include "solid_picture.h"
#include "static_model.h"
#include "../sun.h"
#include "../water.h"

#define MAX_SLOTS 32
#define MAX_MODELVIEW 10
#define OP_TRIGEN 0x05
#define TRIGEN_SLOTS 5
#define TRIGEN_MAX_SIDE 33
#define TRIGEN_FLAT 0x200
#define WORLD_UNIT 256.0f
#define DOME_SIDES 64
#define DOME_RINGS 20
#define DOME_LOWEST -0.35f
#define DOME_HALO 1.07f
#define DOME_ROOM 1.3f

typedef struct {
    float x, y, z, w;
} Slot;

static float projection[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
static float modelview[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
static float modelview_stack[MAX_MODELVIEW][4][4];
static int modelview_depth;
static float combined[4][4];
static int combined_dirty = 1;
static Slot slots[MAX_SLOTS];
static u32 slot_count;
static const u8 *colour_base;
static u32 colour_length;

void rs64_gfx_task_begin(void) {
    modelview_depth = 0;
    rs64_gfx_segments_reset();
}

static void decode_mtx(const u32 *w, float out[4][4]) {
    int i;
    for (i = 0; i < 16; i++) {
        u32 hi = w[i / 2];
        u32 lo = w[8 + i / 2];
        u32 fixed = (i & 1) ? ((hi << 16) | (lo & 0xFFFF)) : ((hi & 0xFFFF0000u) | (lo >> 16));
        out[i / 4][i % 4] = (float)(s32)fixed / 65536.0f;
    }
}

static void mul(float a[4][4], float b[4][4], float out[4][4]) {
    float r[4][4];
    int i, j, k;
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            r[i][j] = 0;
            for (k = 0; k < 4; k++) {
                r[i][j] += a[i][k] * b[k][j];
            }
        }
    }
    memcpy(out, r, sizeof(r));
}

static void matrix(Rs64GfxFrame *f, u32 w0, u32 w1) {
    u32 flags = (w0 >> 16) & 0xFF;
    const u32 *src = rs64_gfx_resolve_range(w1, 64);
    float m[4][4];

    if (src == NULL) {
        rs64_gfx_error(f, "matrix outside memory", 0x01, w1);
        return;
    }
    decode_mtx(src, m);
    if (flags & G_MTX_PROJECTION) {
        if (flags & G_MTX_LOAD) {
            memcpy(projection, m, sizeof(m));
        } else {
            mul(m, projection, projection);
        }
    } else {
        if (flags & G_MTX_PUSH) {
            if (modelview_depth == MAX_MODELVIEW) {
                rs64_gfx_error(f, "matrix stack full", 0x01, w1);
            } else {
                memcpy(modelview_stack[modelview_depth++], modelview, sizeof(modelview));
            }
        }
        if (flags & G_MTX_LOAD) {
            memcpy(modelview, m, sizeof(m));
        } else {
            mul(m, modelview, modelview);
        }
    }
    combined_dirty = 1;
}

static void colours(Rs64GfxFrame *f, u32 w0, u32 w1) {
    colour_length = (w0 & 0xFFFF) + 1;
    colour_base = rs64_gfx_resolve_range(w1, colour_length);
    if (colour_base == NULL) {
        colour_length = 0;
        rs64_gfx_error(f, "vertex colours outside memory", 0x02, w1);
    }
}

static void viewport(Rs64GfxState *s, const Gfx *cmd) {
    u32 w[4];
    s16 v[8];
    int i;

    w[0] = cmd[1].words.w0;
    w[1] = cmd[1].words.w1;
    w[2] = cmd[2].words.w0;
    w[3] = cmd[2].words.w1;
    for (i = 0; i < 8; i++) {
        v[i] = (s16)((i & 1) ? (w[i / 2] & 0xFFFF) : (w[i / 2] >> 16));
    }
    for (i = 0; i < 4; i++) {
        s->draw.viewport_scale[i] = i < 2 ? v[i] / 4.0f : v[i];
        s->draw.viewport_trans[i] = i < 2 ? v[4 + i] / 4.0f : v[4 + i];
    }
}

static void transform(float x, float y, float z, float out[4]) {
    int k;
    if (combined_dirty) {
        mul(modelview, projection, combined);
        combined_dirty = 0;
    }
    for (k = 0; k < 4; k++) {
        out[k] = x * combined[0][k] + y * combined[1][k] + z * combined[2][k] + combined[3][k];
    }
}

static void vertices(Rs64GfxFrame *f, u32 w0, u32 w1) {
    u32 count = (w0 >> 10) & 0x3F;
    const s16 *src;
    u32 i;

    if (count > MAX_SLOTS) {
        rs64_gfx_error(f, "too many vertices", 0x04, w1);
        count = MAX_SLOTS;
    }
    src = rs64_gfx_resolve_range(w1, count * 8);
    if (src == NULL) {
        rs64_gfx_error(f, "vertices outside memory", 0x04, w1);
        count = 0;
    }
    slot_count = count;
    for (i = 0; i < count; i++) {
        float out[4];
        transform(src[i * 4 + 0], src[i * 4 + 1], src[i * 4 + 2], out);
        slots[i].x = out[0];
        slots[i].y = out[1];
        slots[i].z = out[2];
        slots[i].w = out[3];
    }
}

Rs64GfxDraw *rs64_gfx_open_draw(Rs64GfxFrame *f, const Rs64GfxDraw *proto) {
    Rs64GfxDraw *d;
    if (f->draw_count != 0 && (f->scene_look == 0 || f->scene_end != f->draw_count)) {
        Rs64GfxDraw same;
        d = &f->draws[f->draw_count - 1];
        same = *proto;
        same.first_vertex = d->first_vertex;
        same.vertex_count = d->vertex_count;
        if (d->first_vertex + d->vertex_count == f->vertex_count && memcmp(&same, d, sizeof(same)) == 0) {
            return d;
        }
    }
    d = rs64_gfx_frame_add_draw(f);
    *d = *proto;
    d->first_vertex = f->vertex_count;
    d->vertex_count = 0;
    return d;
}

Rs64GfxDraw *rs64_gfx_open_state_draw(Rs64GfxFrame *f, Rs64GfxState *s, u8 terrain) {
    Rs64GfxDraw *d;

    if (s->draw_clean && f->open_state == s && f->open_terrain == terrain) {
        d = &f->draws[f->draw_count - 1];
        if (d->first_vertex + d->vertex_count == f->vertex_count) {
            return d;
        }
    }
    if (!terrain) {
        d = rs64_gfx_open_draw(f, &s->draw);
    } else {
        Rs64GfxDraw proto = s->draw;
        proto.st_in_texels = 1;
        proto.terrain = 1;
        d = rs64_gfx_open_draw(f, &proto);
    }
    s->draw_clean = 1;
    f->open_state = s;
    f->open_terrain = terrain;
    return d;
}

int rs64_gfx_slot_clip(int slot, float out[4]) {
    if (slot < 0 || (u32)slot >= slot_count) {
        return 0;
    }
    out[0] = slots[slot].x;
    out[1] = slots[slot].y;
    out[2] = slots[slot].z;
    out[3] = slots[slot].w;
    return 1;
}

void rs64_gfx_projection_scale(float *sx, float *sy) {
    *sx = projection[0][0];
    *sy = projection[1][1];
}

static int slot_of(u32 ref) {
    u32 slot = (ref & 0xFF) / 5;
    if ((ref & 0xFF) % 5 != 0 || slot >= slot_count) {
        return -1;
    }
    return (int)slot;
}

u8 rs64_gfx_fog_alpha(const Rs64GfxState *s, float z, float w) {
    float a;
    if (!(w > 0.0f)) {
        return 0;
    }
    a = (z / w * (float)s->fog_multiplier + (float)s->fog_offset) / 256.0f;
    if (!(a > 0.0f)) {
        return 0;
    }
    if (!(a < 255.0f)) {
        return 255;
    }
    return (u8)a;
}

static void emit(Rs64GfxFrame *f, Rs64GfxState *s, const int idx[3], const u32 off[3], const u32 st[3], int textured) {
    Rs64GfxDraw *d;
    Rs64GfxVertex *v;
    int i;

    rs64_gfx_bind_textures(f, s);
    d = rs64_gfx_open_state_draw(f, s, 0);
    v = rs64_gfx_frame_add_vertices(f, 3);

    for (i = 0; i < 3; i++) {
        const Slot *p = &slots[idx[i]];
        v[i].x = p->x;
        v[i].y = p->y;
        v[i].z = p->z;
        v[i].w = p->w;
        v[i].s = textured ? (float)(s16)(st[i] >> 16) : 0.0f;
        v[i].t = textured ? (float)(s16)(st[i] & 0xFFFF) : 0.0f;
        if (colour_base != NULL && off[i] + 4 <= colour_length) {
            v[i].r = colour_base[off[i] + 0];
            v[i].g = colour_base[off[i] + 1];
            v[i].b = colour_base[off[i] + 2];
            v[i].a = colour_base[off[i] + 3];
        } else {
            v[i].r = v[i].g = v[i].b = v[i].a = 0xFF;
            rs64_gfx_error(f, "vertex colour outside the colour block", 0xBF, off[i]);
        }
        if (s->draw.geometry_mode & G_FOG) {
            v[i].a = rs64_gfx_fog_alpha(s, p->z, p->w);
        }
    }
    d->vertex_count += 3;
}

static int culled_clip(const Rs64GfxState *s, const float *p, const float *q, const float *r) {
    float det;
    if (!(s->draw.geometry_mode & G_CULL_BACK)) {
        return 0;
    }
    det = p[0] * (q[1] * r[3] - r[1] * q[3]) - p[1] * (q[0] * r[3] - r[0] * q[3]) + p[3] * (q[0] * r[1] - r[0] * q[1]);
    return det > 0.0f;
}

static int culled(const Rs64GfxState *s, int a, int b, int c) {
    float p[4] = {slots[a].x, slots[a].y, slots[a].z, slots[a].w};
    float q[4] = {slots[b].x, slots[b].y, slots[b].z, slots[b].w};
    float r[4] = {slots[c].x, slots[c].y, slots[c].z, slots[c].w};
    return culled_clip(s, p, q, r);
}

static const Rs64GfxDraw solid_cast;

static int casts(const Rs64GfxState *s) {
    u32 l = s->draw.othermode_l;

    return s->casting && s->draw.sunlit && s->sun_words[RS64_SUN_WORDS - 1] == RS64_SUN_FULL &&
           (l & Z_UPD) && (l & ZMODE_DEC) != ZMODE_DEC && !rs64_gfx_at_far_plane(&s->draw);
}

static void cast(Rs64GfxFrame *f, Rs64GfxState *s, const int idx[3], const u32 st[3], int textured) {
    int cut = textured && (s->draw.othermode_l & 3) != G_AC_NONE;
    Rs64GfxVertex *v;
    int i;

    if (!casts(s)) {
        return;
    }
    if (cut) {
        rs64_gfx_bind_textures(f, s);
    }
    v = rs64_gfx_frame_add_cast(f, cut ? &s->draw : &solid_cast);
    for (i = 0; i < 3; i++) {
        const Slot *p = &slots[idx[i]];
        memset(&v[i], 0, sizeof(v[i]));
        v[i].x = p->x;
        v[i].y = p->y;
        v[i].z = p->z;
        v[i].w = p->w;
        v[i].s = cut ? (float)(s16)(st[i] >> 16) : 0.0f;
        v[i].t = cut ? (float)(s16)(st[i] & 0xFFFF) : 0.0f;
    }
}

static int whole_model(Rs64GfxFrame *f, Rs64GfxState *s);

static int triangles(Rs64GfxFrame *f, Rs64GfxState *s, const Gfx *cmd, u32 op) {
    u32 w0 = cmd[0].words.w0;
    u32 w1 = cmd[0].words.w1;
    u32 offsets = cmd[1].words.w0;
    int textured = (w0 & 2) != 0;
    int quad = op == 0xB4;
    u32 st[4] = {0, 0, 0, 0};
    int slot[4];
    u32 off[4];
    int k;

    if (s->covered || whole_model(f, s)) {
        return textured ? 4 : 2;
    }
    if (textured) {
        st[0] = cmd[2].words.w0;
        st[1] = cmd[2].words.w1;
        st[2] = cmd[3].words.w0;
        st[3] = cmd[3].words.w1;
    }
    for (k = 0; k < 4; k++) {
        int shift = k == 3 ? 24 : 16 - k * 8;
        slot[k] = slot_of(w1 >> shift);
        off[k] = (offsets >> shift) & 0xFF;
    }
    if (slot[0] < 0 || slot[1] < 0 || slot[2] < 0 || (quad && slot[3] < 0)) {
        rs64_gfx_error(f, "triangle uses a vertex slot that is not loaded", op, w1);
        return textured ? 4 : 2;
    }
    if ((s->draw.geometry_mode & G_LIGHTING) && !f->lit_reported) {
        f->lit_reported = 1;
        rs64_gfx_error(f, "lit geometry drawn in vertex colour", op, w1);
    }
    {
        int a[3] = {slot[0], slot[1], slot[2]};
        u32 o[3] = {off[0], off[1], off[2]};
        u32 t[3] = {st[0], st[1], st[2]};
        cast(f, s, a, t, textured);
        if (!culled(s, a[0], a[1], a[2])) {
            emit(f, s, a, o, t, textured);
        }
    }
    if (quad) {
        int a[3] = {slot[0], slot[2], slot[3]};
        u32 o[3] = {off[0], off[2], off[3]};
        u32 t[3] = {st[0], st[2], st[3]};
        cast(f, s, a, t, textured);
        if (!culled(s, a[0], a[1], a[2])) {
            emit(f, s, a, o, t, textured);
        }
    }
    return textured ? 4 : 2;
}

typedef struct {
    float clip[4];
    float s, t;
    u8 rgba[4];
} GridVertex;

typedef struct {
    u32 side, level, shift, colour_side;
    u8 edge_level[4];
    float blend[5];
    const s8 *heights;
    const s16 *smooth;
} Grid;

static GridVertex grid_vertices[TRIGEN_MAX_SIDE * TRIGEN_MAX_SIDE];

static u32 word(const Gfx *cmd, int k) {
    return (k & 1) ? cmd[k / 2].words.w1 : cmd[k / 2].words.w0;
}

static float grid_height(const Grid *g, u32 x, u32 z) {
    u32 at = z * g->side + x;
    return g->smooth != NULL ? g->smooth[at] / 16.0f : g->heights[at];
}

static float lerp(float a, float b, float k) {
    return a + (b - a) * k;
}

static float coarse_height(const Grid *g, u32 x, u32 z, u32 step) {
    int odd_x = (x / step) & 1;
    int odd_z = (z / step) & 1;
    if (odd_x && odd_z) {
        return (grid_height(g, x - step, z - step) + grid_height(g, x + step, z + step)) / 2.0f;
    }
    if (odd_x) {
        return (grid_height(g, x - step, z) + grid_height(g, x + step, z)) / 2.0f;
    }
    return (grid_height(g, x, z - step) + grid_height(g, x, z + step)) / 2.0f;
}

static float morphed_height(const Grid *g, u32 x, u32 z, u32 level, float blend) {
    u32 step = 1u << level;
    float h = grid_height(g, x, z);
    if ((x / step) % 2 == 0 && (z / step) % 2 == 0) {
        return h;
    }
    if (2 * step > g->side - 1 || blend == 0.0f) {
        return h;
    }
    return lerp(h, coarse_height(g, x, z, step), blend);
}

static int grid_edge(const Grid *g, u32 x, u32 z, u32 *along) {
    u32 last = g->side - 1;
    if (x == 0 || x == last) {
        *along = z;
        return x == 0 ? 0 : 1;
    }
    if (z == 0 || z == last) {
        *along = x;
        return z == 0 ? 2 : 3;
    }
    return -1;
}

static float vertex_height(const Grid *g, u32 x, u32 z) {
    u32 along = 0;
    int edge = grid_edge(g, x, z, &along);
    u32 level;
    u32 step;
    u32 lo;

    if (edge < 0) {
        return morphed_height(g, x, z, g->level, g->blend[0]);
    }
    if (along == 0 || along == g->side - 1) {
        return grid_height(g, x, z);
    }
    level = g->edge_level[edge] > g->level ? g->edge_level[edge] : g->level;
    step = 1u << level;
    if (step > g->side - 1) {
        step = g->side - 1;
    }
    if (along % step == 0) {
        return morphed_height(g, x, z, level, g->blend[edge + 1]);
    }
    lo = along / step * step;
    if (edge < 2) {
        return lerp(grid_height(g, x, lo), grid_height(g, x, lo + step), (float)(along - lo) / step);
    }
    return lerp(grid_height(g, lo, z), grid_height(g, lo + step, z), (float)(along - lo) / step);
}

static void grid_triangle(Rs64GfxFrame *f, Rs64GfxState *s, const GridVertex *a, const GridVertex *b,
                          const GridVertex *c) {
    const GridVertex *in[3] = {a, b, c};
    Rs64GfxDraw *d;
    Rs64GfxVertex *v;
    int i;

    if (culled_clip(s, a->clip, b->clip, c->clip)) {
        return;
    }
    rs64_gfx_bind_textures(f, s);
    d = rs64_gfx_open_state_draw(f, s, 1);
    v = rs64_gfx_frame_add_vertices(f, 3);
    for (i = 0; i < 3; i++) {
        v[i].x = in[i]->clip[0];
        v[i].y = in[i]->clip[1];
        v[i].z = in[i]->clip[2];
        v[i].w = in[i]->clip[3];
        v[i].s = in[i]->s;
        v[i].t = in[i]->t;
        v[i].r = in[i]->rgba[0];
        v[i].g = in[i]->rgba[1];
        v[i].b = in[i]->rgba[2];
        v[i].a = (s->draw.geometry_mode & G_FOG) ? rs64_gfx_fog_alpha(s, in[i]->clip[2], in[i]->clip[3])
                                                 : in[i]->rgba[3];
    }
    d->vertex_count += 3;
}

static void grid_draw(Rs64GfxFrame *f, Rs64GfxState *s, u32 count) {
    u32 i;
    u32 j;
    for (j = 0; j + 1 < count; j++) {
        for (i = 0; i + 1 < count; i++) {
            const GridVertex *a = &grid_vertices[j * count + i];
            const GridVertex *b = &grid_vertices[j * count + i + 1];
            const GridVertex *c = &grid_vertices[(j + 1) * count + i + 1];
            const GridVertex *e = &grid_vertices[(j + 1) * count + i];
            grid_triangle(f, s, a, b, c);
            grid_triangle(f, s, a, c, e);
        }
    }
}

static int invert(float m[4][4], float out[16]) {
    double a[4][8];
    int i;
    int j;
    int k;

    for (i = 0; i < 4; i++) {
        for (j = 0; j < 8; j++) {
            a[i][j] = j < 4 ? m[i][j] : j - 4 == i;
        }
    }
    for (i = 0; i < 4; i++) {
        int best = i;
        double pivot;
        for (k = i + 1; k < 4; k++) {
            best = fabs(a[k][i]) > fabs(a[best][i]) ? k : best;
        }
        pivot = a[best][i];
        if (pivot == 0.0) {
            return 0;
        }
        for (j = 0; j < 8; j++) {
            double moved = a[best][j];
            a[best][j] = a[i][j];
            a[i][j] = moved / pivot;
        }
        for (k = 0; k < 4; k++) {
            double by = a[k][i];
            for (j = 0; k != i && j < 8; j++) {
                a[k][j] -= by * a[i][j];
            }
        }
    }
    for (i = 0; i < 16; i++) {
        out[i] = (float)a[i / 4][4 + i % 4];
    }
    return 1;
}

static float row_length(const float row[4]) {
    return sqrtf(row[0] * row[0] + row[1] * row[1] + row[2] * row[2]);
}

static int sun_view(Rs64GfxFrame *f, const u32 words[RS64_SUN_WORDS]) {
    static float lens[4][4];
    static u32 seen[RS64_SUN_WORDS];
    float w[RS64_SUN_WORDS - 1];
    float view[4][4];
    float along;
    int i;
    int j;

    if (f->sun.on) {
        return memcmp(lens, projection, sizeof(lens)) == 0 && memcmp(seen, words, sizeof(seen)) == 0;
    }
    memcpy(w, words, sizeof(w));
    for (i = 0; i < 4; i++) {
        for (j = 0; j < 4; j++) {
            view[i][j] = j < 3 ? w[i * 3 + j] * WORLD_UNIT : i == 3;
        }
    }
    mul(view, projection, view);
    if (!invert(view, f->sun.world) || f->sun.world[11] == 0.0f) {
        return 0;
    }
    memcpy(lens, projection, sizeof(lens));
    memcpy(seen, words, sizeof(seen));
    along = sqrtf(w[2] * w[2] + w[5] * w[5] + w[8] * w[8]);
    for (i = 0; i < 3; i++) {
        f->sun.eye[i] = f->sun.world[8 + i] / f->sun.world[11];
        f->sun.ahead[i] = w[i * 3 + 2] / along;
        f->sun.towards[i] = w[12 + i];
    }
    f->sun.on = (u8)words[RS64_SUN_WORDS - 1];
    return 1;
}

static Rs64GfxDraw *add_model(Rs64GfxFrame *f, const Rs64GfxState *s, u32 model, const Rs64ModelGroup *group) {
    Rs64GfxModelView *m = rs64_gfx_frame_add_model(f);
    Rs64GfxDraw *d;

    m->model = model;
    m->first_index = group->first_index;
    m->index_count = group->index_count;
    m->picture = group->picture;
    memcpy(m->modelview, modelview, sizeof(m->modelview));
    memcpy(m->projection, projection, sizeof(m->projection));
    m->fog_multiplier = s->fog_multiplier;
    m->fog_offset = s->fog_offset;
    m->fogged = (s->draw.geometry_mode & G_FOG) != 0;
    m->lighting = s->lighting;
    m->outward = 0;
    d = rs64_gfx_frame_add_draw(f);
    *d = s->draw;
    d->model = f->model_count;
    d->first_vertex = f->vertex_count;
    d->vertex_count = 0;
    return d;
}

int rs64_gfx_model(Rs64GfxFrame *f, Rs64GfxState *s, u32 mark) {
    Rs64GfxDraw *d;
    Rs64ModelGroup group;
    u32 model;

    if (!rs64_model_find(mark, &model, &group)) {
        s->lighting.lit = 0;
        return 0;
    }
    rs64_gfx_bind_textures(f, s);
    d = add_model(f, s, model, &group);
    s->lighting.lit = 0;
    if (casts(s)) {
        rs64_gfx_frame_add_model_cast(f, d->texture_count > 0 && (d->othermode_l & 3) != G_AC_NONE ? d : &solid_cast);
    }
    return 1;
}

static void light_whole(Rs64GfxState *s, const Rs64ModelGroup *group) {
    Rs64ModelLighting *l = &s->lighting;
    float ambient[3];
    float sun[3];
    float most[3];
    u8 tint[4];
    int i;
    int j;

    memcpy(tint, &s->whole.tint, sizeof(tint));
    memset(l, 0, sizeof(*l));
    l->ambient_part = l->diffuse_part = 1.0f;
    rs64_light_on(group->tinted ? RS64_LIT_SHIP : group->painted ? RS64_LIT_PAINTED : RS64_LIT_PLAIN, &s->whole.light, ambient, sun, most);
    for (i = 0; i < 3; i++) {
        const float *row = &modelview[i][0];
        float size = row_length(row);
        float own = !group->painted ? tint[i] / 255.0f : s->whole.rubble > RS64_RUBBLE_KINDS ? tint[i] / RS64_BUNKER_EVEN : 1.0f;
        float level = group->painted ? own : fminf(own, most[i]);

        l->ambient[i] = ambient[i] * level;
        l->light[0].colour[i] = sun[i] * level;
        for (j = 0; j < 3 && size > 0.0f; j++) {
            l->light[0].place[i] += row[j] * s->whole.light.towards[j] / size;
        }
    }
}

static void see_through(Rs64GfxFrame *f, Rs64GfxDraw *d) {
    d->othermode_l &= ~(0xFFFF0000u | ZMODE_DEC | Z_UPD);
    d->othermode_l |= Z_CMP | FORCE_BL | ZMODE_XLU | GBL_c1(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA) |
                      GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA);
    d->geometry_mode |= G_CULL_BACK;
    f->models[f->model_count - 1].fogged = 0;
}

static void add_whole_group(Rs64GfxFrame *f, Rs64GfxState *s, const Rs64ModelGroup *group) {
    Rs64GfxDraw *d;

    light_whole(s, group);
    s->lighting.lit = group->glows || group->film ? 0 : 2;
    d = add_model(f, s, s->whole.model, group);
    f->models[f->model_count - 1].outward = 1;
    rs64_gfx_solid_picture(d);
    d->film = group->film;
    d->geometry_mode |= group->closed ? G_CULL_BACK : 0;
    if (group->glows) {
        d->sunlit = 0;
    }
    if (group->soft) {
        see_through(f, d);
    } else if (s->casting && s->draw.sunlit) {
        rs64_gfx_frame_add_model_cast(f, &solid_cast);
    }
}

static void dome_corner(int side, int ring, float size, float out[3]) {
    static float turn[DOME_SIDES][2];
    static float tilt[DOME_RINGS + 1][2];
    int i;

    if (tilt[0][1] == 0.0f) {
        for (i = 0; i < DOME_SIDES; i++) {
            turn[i][0] = cosf((float)i * 6.2831853f / DOME_SIDES);
            turn[i][1] = sinf((float)i * 6.2831853f / DOME_SIDES);
        }
        for (i = DOME_RINGS; i >= 0; i--) {
            float at = (float)i * acosf(DOME_LOWEST) / DOME_RINGS;

            tilt[i][0] = sinf(at);
            tilt[i][1] = cosf(at);
        }
    }
    side %= DOME_SIDES;
    out[0] = tilt[ring][0] * turn[side][0] * size;
    out[1] = tilt[ring][1] * size;
    out[2] = tilt[ring][0] * turn[side][1] * size;
}

static int faces_eye(float p[3][3], const float *eye) {
    float out = 0.0f;
    int i;

    for (i = 0; i < 3; i++) {
        int j = (i + 1) % 3;
        int k = (i + 2) % 3;
        float normal = (p[1][j] - p[0][j]) * (p[2][k] - p[0][k]) - (p[1][k] - p[0][k]) * (p[2][j] - p[0][j]);

        out += normal * (eye[i] - p[0][i]);
    }
    return out > 0.0f;
}

static u32 dome_faces(Rs64GfxFrame *f, const float *eye, float size, int front, u8 kind) {
    static const u8 corners[2][3][2] = {{{0, 0}, {1, 0}, {1, 1}}, {{0, 0}, {1, 1}, {0, 1}}};
    u32 count = 0;
    int at;
    int i;

    for (at = 0; at < DOME_SIDES * DOME_RINGS * 2; at++) {
        float p[3][3];
        Rs64GfxVertex *v;

        if (at < DOME_SIDES * 2 && (at & 1) == 0) {
            continue;
        }
        for (i = 0; i < 3; i++) {
            const u8 *c = corners[at & 1][i];

            dome_corner(at / 2 % DOME_SIDES + c[0], at / 2 / DOME_SIDES + c[1], size, p[i]);
        }
        if (faces_eye(p, eye) != front) {
            continue;
        }
        v = rs64_gfx_frame_add_vertices(f, 3);
        memset(v, 0, 3 * sizeof(*v));
        for (i = 0; i < 3; i++) {
            transform(p[i][0] * WORLD_UNIT, -p[i][1] * WORLD_UNIT, p[i][2] * WORLD_UNIT, &v[i].x);
            v[i].r = kind;
        }
        count += 3;
    }
    return count;
}

static void add_dome(Rs64GfxFrame *f, Rs64GfxState *s, const Rs64Dome *dome) {
    Rs64GfxDomeView *view = &f->domes[f->dome_count];
    float here[4];
    float away;
    u32 first = f->vertex_count;
    u32 count = 0;
    Rs64GfxDraw *d;
    int i;

    if (dome == NULL || dome->up <= 0.0f || f->dome_count == RS64_GFX_DOMES) {
        return;
    }
    transform(0.0f, 0.0f, 0.0f, here);
    if (!invert(combined, view->inverse) || view->inverse[11] == 0.0f) {
        return;
    }
    for (i = 0; i < 3; i++) {
        view->eye[i] = view->inverse[8 + i] / view->inverse[11] / (i == 1 ? -WORLD_UNIT : WORLD_UNIT);
    }
    view->dome = *dome;
    f->dome_count++;
    away = row_length(view->eye);
    if (away > DOME_ROOM) {
        count = dome_faces(f, view->eye, DOME_HALO, 0, RS64_DOME_HALO);
    }
    count += dome_faces(f, view->eye, 1.0f, 0, RS64_DOME_BACK);
    count += dome_faces(f, view->eye, 1.0f, 1, RS64_DOME_FRONT);
    d = rs64_gfx_frame_add_draw(f);
    *d = s->draw;
    d->texture_count = 0;
    d->sunlit = d->water = 0;
    d->othermode_h &= ~(3u << G_MDSFT_CYCLETYPE);
    d->othermode_l &= ~(0xFFFF0000u | ZMODE_DEC | Z_UPD | 3u);
    d->othermode_l |= Z_CMP | FORCE_BL | ZMODE_XLU | GBL_c1(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA) |
                      GBL_c2(G_BL_CLR_IN, G_BL_A_IN, G_BL_CLR_MEM, G_BL_1MA);
    d->dome = (u8)f->dome_count;
    d->first_vertex = first;
    d->vertex_count = count;
    s->draw_clean = 0;
}

static void fit_model(Rs64GfxState *s) {
    float stretch[3];
    float fit[3];
    u32 model;
    int i;
    int k;

    for (i = 0; i < 3; i++) {
        stretch[i] = row_length(modelview[i]);
    }
    model = s->whole.rubble > RS64_RUBBLE_KINDS ? rs64_bunker_fit(s->whole.rubble, stretch, fit) : rs64_rubble_fit(s->whole.rubble, stretch, fit);
    if (model == 0) {
        return;
    }
    s->whole.model = model;
    for (i = 0; i < 3; i++) {
        for (k = 0; k < 4; k++) {
            modelview[i][k] *= fit[i];
        }
    }
    combined_dirty = 1;
}

static int whole_model(Rs64GfxFrame *f, Rs64GfxState *s) {
    const Rs64ModelShape *shape;
    float before[4][4];
    u32 i;

    if (s->whole.model == 0 || s->whole.drawn) {
        return s->whole.model != 0;
    }
    if (s->whole.model & RS64_DOME_FLAG) {
        s->whole.drawn = 1;
        if (!s->whole.hide) {
            add_dome(f, s, rs64_dome_view(s->whole.model));
        }
        return 1;
    }
    memcpy(before, modelview, sizeof(before));
    fit_model(s);
    shape = rs64_model_lock(s->whole.model);
    if (shape == NULL) {
        memcpy(modelview, before, sizeof(before));
        combined_dirty = 1;
        s->whole.model = 0;
        return 0;
    }
    s->whole.drawn = 1;
    for (i = 0; i < shape->group_count; i++) {
        if (shape->groups[i].level == s->whole.pose && shape->groups[i].late == s->whole.hide) {
            add_whole_group(f, s, &shape->groups[i]);
        }
    }
    rs64_model_unlock();
    memcpy(modelview, before, sizeof(before));
    combined_dirty = 1;
    s->lighting.lit = 0;
    return 1;
}

void rs64_gfx_whole_word(Rs64GfxState *s, u32 w0, u32 w1) {
    if (w0 == RS64_WHOLE_MARK) {
        s->whole.rubble = (w1 & RS64_DOME_FLAG) ? 0 : (u8)((w1 & RS64_RUBBLE_BITS) >> RS64_RUBBLE_SHIFT);
        s->whole.model = w1 & ~(RS64_WHOLE_HIDE | (s->whole.rubble != 0 ? RS64_RUBBLE_BITS : 0));
        s->whole.hide = (w1 & RS64_WHOLE_HIDE) != 0;
        s->whole.drawn = 0;
        s->whole.pose = 0;
        s->covered = 0;
    } else if (w0 == RS64_WHOLE_TINT_MARK) {
        s->whole.tint = w1;
    } else if (w0 == RS64_WHOLE_POSE_MARK) {
        s->whole.pose = (u8)w1;
    }
}

void rs64_gfx_light_word(Rs64GfxFrame *f, Rs64GfxState *s, u32 at, u32 word) {
    const Rs64LevelLight *l = &s->whole.light;
    int i;

    if (at >= RS64_LIGHT_WORDS) {
        return;
    }
    memcpy((u8 *)&s->whole.light + at * sizeof(word), &word, sizeof(word));
    for (i = 0; i < 3 && at == RS64_LIGHT_WORDS - 1 && rs64_light_known(l); i++) {
        f->sun.shadow[i] = l->base[i] / 255.0f;
        f->sun.beam[i] = l->sun[i] / 255.0f;
    }
}

void rs64_gfx_lamp_word(Rs64GfxFrame *f, u32 at, u32 word) {
    if (at < RS64_LAMPS * RS64_LAMP_WORDS) {
        memcpy((u8 *)f->lamps + at * sizeof(word), &word, sizeof(word));
        f->lamp_count = (at + 1) / RS64_LAMP_WORDS;
    }
}

void rs64_gfx_model_light_word(Rs64GfxState *s, u32 at, u32 word) {
    if (at < RS64_MODEL_LIGHT_WORDS) {
        memcpy((u8 *)&s->lighting + at * sizeof(word), &word, sizeof(word));
    }
    if (s->lighting.lit > 1 + RS64_MODEL_LIGHTS) {
        s->lighting.lit = 0;
    }
}

void rs64_gfx_sun_word(Rs64GfxFrame *f, Rs64GfxState *s, u32 at, u32 word) {
    s->sun_words[at] = word;
    if (at == RS64_SUN_WORDS - 1) {
        s->draw.sunlit = word != 0 && sun_view(f, s->sun_words);
    }
}

static int water_view(Rs64GfxFrame *f, const Rs64WaterView *water) {
    static float seen[4][4];
    Rs64GfxWaterView *w = &f->water_views[f->water_view_count];
    int i;

    if (f->water_view_count > 0 && memcmp(seen, combined, sizeof(seen)) == 0) {
        return (int)f->water_view_count - 1;
    }
    if (f->water_view_count == RS64_GFX_WATER_VIEWS || !invert(combined, w->inverse) || w->inverse[11] == 0.0f ||
        row_length(modelview[0]) == 0.0f) {
        return -1;
    }
    memcpy(seen, combined, sizeof(seen));
    for (i = 0; i < 3; i++) {
        w->eye[i] = w->inverse[8 + i] / w->inverse[11];
    }
    w->tall = row_length(modelview[1]) / row_length(modelview[0]);
    w->origin_x = water->origin_x;
    w->origin_z = water->origin_z;
    w->time = water->time;
    w->shine = water->shine;
    w->level = water->level;
    return (int)f->water_view_count++;
}

static void ground_draw(Rs64GfxFrame *f, Rs64GfxState *s, u32 count) {
    Rs64GfxDraw land;
    int view;

    rs64_gfx_bind_textures(f, s);
    land = s->draw;
    s->draw.wet = (u8)rs64_gfx_over_water(s);
    if (!rs64_gfx_bind_water(f, s)) {
        s->draw_clean = s->draw_clean && !s->draw.wet;
        grid_draw(f, s, count);
        s->draw_clean = s->draw_clean && !s->draw.wet;
        s->draw.wet = 0;
        return;
    }
    if (s->draw.water == RS64_WATER_REAL) {
        view = water_view(f, rs64_water_view(s->water));
        s->draw.water = view >= 0 ? RS64_WATER_REAL : RS64_WATER_SMOOTH;
        s->draw.water_view = view >= 0 ? (u8)view : 0;
    }
    s->draw_clean = 0;
    grid_draw(f, s, count);
    s->draw = land;
    s->draw_clean = 0;
}

static void put_rgba(u8 out[4], u32 w) {
    out[0] = (u8)(w >> 24);
    out[1] = (u8)(w >> 16);
    out[2] = (u8)(w >> 8);
    out[3] = (u8)w;
}

static int find_ground(const Rs64GfxFrame *f, const Rs64GfxState *s, float x, float y, float z, Rs64GfxGround *out) {
    const float *m = f->sun.world;
    float clip[4];
    float at[3];
    int i;

    if (rs64_gfx_ground == NULL || !s->draw.sunlit || !f->sun.on) {
        return 0;
    }
    transform(x, y, z, clip);
    for (i = 0; i < 3; i++) {
        at[i] = clip[0] * m[i] + clip[1] * m[4 + i] + clip[2] * m[8 + i] + clip[3] * m[12 + i];
    }
    return rs64_gfx_ground(at[0], at[2], f->sun.eye[0], f->sun.eye[2], out);
}

static float between(const float *values, int stride, float x, float z) {
    int column = x >= 4.0f ? 3 : (int)x;
    int row = z >= 4.0f ? 3 : (int)z;
    const float *a = values + (row * 5 + column) * stride;
    const float *b = a + 5 * stride;

    x -= (float)column;
    return lerp(lerp(a[0], a[stride], x), lerp(b[0], b[stride], x), z - (float)row);
}

static void round_ground(Rs64GfxFrame *f, Rs64GfxState *s, const Rs64GfxGround *g, const float place[3], float size,
                         float texels, const float moved[25], const float colours[25][4]) {
    const float *heights = rs64_gfx_ground_heights(g);
    int count = g->segments + 1;
    int i;
    int j;
    int k;

    for (j = 0; j < count; j++) {
        for (i = 0; i < count; i++) {
            GridVertex *v = &grid_vertices[j * count + i];
            float across = (float)i / (float)g->segments;
            float down = (float)j / (float)g->segments;
            float h = heights[j * count + i] + between(moved, 1, across * 4.0f, down * 4.0f);
            transform(place[0] + across * size, place[1] + 16.0f * h, place[2] + down * size, v->clip);
            v->s = across * texels;
            v->t = (1.0f - down) * texels;
            for (k = 0; k < 4; k++) {
                v->rgba[k] = (u8)(between(&colours[0][k], 4, across * 4.0f, down * 4.0f) + 0.5f);
            }
        }
    }
    ground_draw(f, s, (u32)count);
}

static void round_flat(Rs64GfxFrame *f, Rs64GfxState *s, const Gfx *cmd, const Rs64GfxGround *g, const float place[3]) {
    float moved[25];
    float colours[25][4];
    float corner[4];
    u8 rgba[4][4];
    int i;
    int k;

    for (k = 0; k < 4; k++) {
        u32 pair = word(cmd, 1 + k / 2);
        s16 h = (s16)((k & 1) ? (pair & 0xFFFF) : (pair >> 16));
        corner[k] = h / 16.0f - g->around[1 + (k >> 1) * 4][1 + (k & 1) * 4];
        put_rgba(rgba[k], word(cmd, 3 + k));
    }
    for (i = 0; i < 25; i++) {
        float x = (float)(i % 5) / 4.0f;
        float z = (float)(i / 5) / 4.0f;
        moved[i] = lerp(lerp(corner[0], corner[1], x), lerp(corner[2], corner[3], x), z);
        for (k = 0; k < 4; k++) {
            colours[i][k] = lerp(lerp(rgba[0][k], rgba[1][k], x), lerp(rgba[2][k], rgba[3][k], x), z);
        }
    }
    round_ground(f, s, g, place, (s16)(word(cmd, 9) & 0xFFFF), (word(cmd, 7) & 0xFFFF) / 32.0f, moved, colours);
}

static const u8 *point_colour(const Grid *g, const u8 *colours, u32 x, u32 z) {
    return &colours[((z >> g->shift) * g->colour_side + (x >> g->shift)) * 4];
}

static void round_grid(Rs64GfxFrame *f, Rs64GfxState *s, const Grid *grid, const Rs64GfxGround *g, const float place[3],
                       float size, float texels, const u8 *rgba) {
    Grid change = *grid;
    float moved[25];
    float colours[25][4];
    s16 off[25];
    u32 step = 1u << grid->level;
    int any = 0;
    u32 i;
    int k;

    for (i = 0; i < 25; i++) {
        off[i] = (s16)lroundf((grid_height(grid, i % 5, i / 5) - g->around[1 + i / 5][1 + i % 5]) * 16.0f);
        any |= off[i];
        moved[i] = 0.0f;
    }
    change.smooth = off;
    for (i = 0; i < 25; i++) {
        u32 x = i % 5;
        u32 z = i / 5;
        u32 left = x / step * step;
        u32 top = z / step * step;
        u32 right = left + step > 4 ? 4 : left + step;
        u32 bottom = top + step > 4 ? 4 : top + step;
        float a = (float)(x - left) / (float)step;
        float b = (float)(z - top) / (float)step;
        u32 along;
        const u8 *c[4] = {point_colour(grid, rgba, left, top), point_colour(grid, rgba, right, top),
                          point_colour(grid, rgba, left, bottom), point_colour(grid, rgba, right, bottom)};
        for (k = 0; k < 4; k++) {
            colours[i][k] = lerp(lerp(c[0][k], c[1][k], a), lerp(c[2][k], c[3][k], a), b);
        }
        if (!any) {
            continue;
        }
        moved[i] = grid_edge(grid, x, z, &along) >= 0
                       ? vertex_height(&change, x, z)
                       : lerp(lerp(vertex_height(&change, left, top), vertex_height(&change, right, top), a),
                              lerp(vertex_height(&change, left, bottom), vertex_height(&change, right, bottom), a), b);
    }
    round_ground(f, s, g, place, size, texels, moved, colours);
}

static void trigen_flat(Rs64GfxFrame *f, Rs64GfxState *s, const Gfx *cmd) {
    float x = (s16)(word(cmd, 8) >> 16);
    float y = (s16)(word(cmd, 8) & 0xFFFF);
    float z = (s16)(word(cmd, 9) >> 16);
    float size = (s16)(word(cmd, 9) & 0xFFFF);
    float texels = (word(cmd, 7) & 0xFFFF) / 32.0f;
    Rs64GfxGround ground;
    int k;

    if (find_ground(f, s, x, y, z, &ground)) {
        round_flat(f, s, cmd, &ground, (float[3]){x, y, z});
        return;
    }
    for (k = 0; k < 4; k++) {
        GridVertex *v = &grid_vertices[k];
        u32 hw = word(cmd, 1 + k / 2);
        s16 h = (s16)((k & 1) ? (hw & 0xFFFF) : (hw >> 16));
        int i = k & 1;
        int j = k >> 1;
        transform(x + i * size, y + h, z + j * size, v->clip);
        v->s = i * texels;
        v->t = (1 - j) * texels;
        put_rgba(v->rgba, word(cmd, 3 + k));
    }
    ground_draw(f, s, 2);
}

static void trigen_grid(Rs64GfxFrame *f, Rs64GfxState *s, const Gfx *cmd) {
    u32 w0 = word(cmd, 0);
    float x = (s16)(word(cmd, 8) >> 16);
    float y = (s16)(word(cmd, 8) & 0xFFFF);
    float z = (s16)(word(cmd, 9) >> 16);
    float step = (s16)(word(cmd, 9) & 0xFFFF);
    float texels = (word(cmd, 7) & 0xFFFF) / 32.0f;
    const u8 *colours;
    s16 smooth[25];
    Grid g;
    Rs64GfxGround ground;
    u32 count;
    u32 i;
    u32 j;
    int k;

    g.side = (w0 >> 16) & 0xFF;
    g.shift = (w0 >> 12) & 0xF;
    g.level = w0 & 0xFF;
    for (k = 0; k < 4; k++) {
        g.edge_level[k] = (u8)(word(cmd, 1) >> (24 - 8 * k));
    }
    for (k = 0; k < 5; k++) {
        u32 w = word(cmd, 5 + k / 2);
        g.blend[k] = ((k & 1) ? (w & 0xFFFF) : (w >> 16)) / 65536.0f;
    }
    if (g.side < 2) {
        return;
    }
    if (g.side > TRIGEN_MAX_SIDE || g.level > 8) {
        rs64_gfx_error(f, "triangle generator grid too large", OP_TRIGEN, w0);
        return;
    }
    if (((g.side - 1) & (g.side - 2)) != 0) {
        rs64_gfx_error(f, "triangle generator side is not a power of two plus one", OP_TRIGEN, w0);
        return;
    }
    g.colour_side = ((g.side - 1) >> g.shift) + 1;
    g.heights = rs64_gfx_resolve_range(word(cmd, 2), g.side * g.side);
    if (g.heights == NULL) {
        rs64_gfx_error(f, "triangle generator heights outside memory", OP_TRIGEN, word(cmd, 2));
        return;
    }
    g.smooth = g.side == 5 && rs64_water_tile_heights(g.heights, smooth) ? smooth : NULL;
    colours = rs64_gfx_resolve_range(word(cmd, 3), g.colour_side * g.colour_side * 4);
    if (colours == NULL) {
        rs64_gfx_error(f, "triangle generator colours outside memory", OP_TRIGEN, word(cmd, 3));
        return;
    }
    count = ((g.side - 1) >> g.level) + 1;
    if (g.side == 5 && g.level <= 2 && find_ground(f, s, x, y, z, &ground)) {
        round_grid(f, s, &g, &ground, (float[3]){x, y, z}, step * (count - 1), texels * (count - 1), colours);
        return;
    }
    for (j = 0; j < count; j++) {
        for (i = 0; i < count; i++) {
            GridVertex *v = &grid_vertices[j * count + i];
            u32 gx = i << g.level;
            u32 gz = j << g.level;
            const u8 *c = point_colour(&g, colours, gx, gz);
            transform(x + i * step, y + 16.0f * vertex_height(&g, gx, gz), z + j * step, v->clip);
            v->s = i * texels;
            v->t = (count - 1 - j) * texels;
            memcpy(v->rgba, c, 4);
        }
    }
    ground_draw(f, s, count);
}

static int trigen(Rs64GfxFrame *f, Rs64GfxState *s, const Gfx *cmd) {
    if (cmd->words.w0 & TRIGEN_FLAT) {
        trigen_flat(f, s, cmd);
    } else {
        trigen_grid(f, s, cmd);
    }
    return TRIGEN_SLOTS;
}

static void texture_size(Rs64GfxState *s, const Gfx *cmd) {
    u32 hi = cmd[1].words.w0;
    u32 lo = cmd[2].words.w0;

    s->texture_scale_s = (hi & 0xFFFF0000u) | (lo >> 16);
    s->texture_scale_t = (hi << 16) | (lo & 0xFFFF);
    s->draw.texture_scale_s = s->texture_scale_s;
    s->draw.texture_scale_t = s->texture_scale_t;
}

int rs64_gfx_geometry(Rs64GfxFrame *f, Rs64GfxState *s, const Gfx *cmd) {
    u32 w0 = cmd->words.w0;
    u32 w1 = cmd->words.w1;
    u32 op = w0 >> 24;

    switch (op) {
        case 0x01:
            matrix(f, w0, w1);
            return 1;
        case 0x02:
            colours(f, w0, w1);
            return 1;
        case 0x03:
            if (w0 == 0x03800000 && w1 == 0) {
                if (!rs64_gfx_inline_fits(f, cmd, 3, op)) {
                    return 1;
                }
                viewport(s, cmd);
                s->draw_clean = 0;
                return 3;
            }
            if (w0 == 0x03820000 && w1 == 0) {
                if (!rs64_gfx_inline_fits(f, cmd, 3, op)) {
                    return 1;
                }
                texture_size(s, cmd);
                s->draw_clean = 0;
                return 3;
            }
            return 0;
        case 0x04:
            vertices(f, w0, w1);
            return 1;
        case OP_TRIGEN:
            if (!rs64_gfx_inline_fits(f, cmd, TRIGEN_SLOTS, op)) {
                return 1;
            }
            return trigen(f, s, cmd);
        case 0xBE:
            if (!rs64_gfx_inline_fits(f, cmd, 2, op)) {
                return 1;
            }
            s->draw.othermode_h = (s->draw.othermode_h & cmd[1].words.w0) | w1;
            s->draw_clean = 0;
            return 2;
        case 0xBF:
        case 0xB4:
            if (!rs64_gfx_inline_fits(f, cmd, (w0 & 2) ? 4 : 2, op)) {
                return 1;
            }
            return triangles(f, s, cmd, op);
        default:
            return 0;
    }
}
