#include <GLES3/gl3.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "../src/gfx/gfx.h"
#include "../src/gles/gles.h"
#include "../src/perf.h"

#define SIZE 128
#define TILE 64
#define GROUND_LEVEL 2
#define LAST_LEVEL 6
#define MAX_ANISOTROPY_EXT 0x84FE
#define MAX_MAX_ANISOTROPY_EXT 0x84FF

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static Rs64GfxVertex vertices[64];
static Rs64GfxDraw draws[4];
static Rs64GfxTexture textures[2];
static Rs64GfxFrame frame;
static u8 pixels[SIZE * SIZE * 4];
static u8 off_pixels[SIZE * SIZE * 4];
static u8 stripes[TILE * TILE * 4];
static u8 left_tile[TILE * TILE * 4];
static u8 right_tile[TILE * TILE * 4];

static void grey(u8 *rgba, int x, int y, int v) {
    u8 *p = rgba + (y * TILE + x) * 4;

    p[0] = p[1] = p[2] = (u8)v;
    p[3] = 255;
}

static void begin(void) {
    int i;

    memset(&frame, 0, sizeof(frame));
    memset(draws, 0, sizeof(draws));
    memset(textures, 0, sizeof(textures));
    for (i = 0; i < TILE * TILE; i++) {
        grey(stripes, i % TILE, i / TILE, i % 2 ? 255 : 0);
    }
    frame.vertices = vertices;
    frame.draws = draws;
    frame.textures = textures;
    frame.texture_count = 2;
    frame.width = frame.height = SIZE;
    for (i = 0; i < 2; i++) {
        textures[i].width = textures[i].height = TILE;
        textures[i].rgba = (u32 *)stripes;
        textures[i].key = 0xF117E5 + i;
    }
}

static Rs64GfxDraw *world(void) {
    Gfx cc = gsDPSetCombineMode(G_CC_DECALRGBA, G_CC_DECALRGBA);
    Rs64GfxDraw *d = &draws[frame.draw_count++];

    d->othermode_h = G_CYC_1CYCLE | G_TF_BILERP;
    d->othermode_l = Z_CMP | Z_UPD;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture_count = 1;
    d->texture[1] = -1;
    d->st_in_texels = 1;
    d->cimg = 0x200;
    d->zimg = 0x100;
    d->viewport_scale[0] = d->viewport_scale[1] = SIZE / 2;
    d->viewport_trans[0] = d->viewport_trans[1] = SIZE / 2;
    d->first_vertex = frame.vertex_count;
    return d;
}

static Rs64GfxDraw *ground(int texture) {
    Rs64GfxDraw *d = world();

    d->othermode_l = 0;
    d->terrain = 1;
    d->texture[0] = texture;
    return d;
}

static void corner(float x, float y, float s, float t) {
    Rs64GfxVertex *v = &vertices[frame.vertex_count++];

    memset(v, 0, sizeof(*v));
    v->x = x;
    v->y = y;
    v->w = 1;
    v->s = s;
    v->t = t;
    v->r = v->g = v->b = v->a = 255;
    draws[frame.draw_count - 1].vertex_count++;
}

static void quad(float x0, float y0, float x1, float y1, float s, float t) {
    corner(x0, y0, 0, 0);
    corner(x1, y0, s, 0);
    corner(x1, y1, s, t);
    corner(x0, y0, 0, 0);
    corner(x1, y1, s, t);
    corner(x0, y1, 0, t);
}

static void clear(void) {
    static const Rs64GfxDraw none;
    Rs64GfxDraw *d = &draws[frame.draw_count++];

    *d = none;
    d->othermode_h = G_CYC_FILL;
    d->screen_space = 1;
    d->cimg = d->zimg = 0x100;
    d->first_vertex = frame.vertex_count;
    quad(0, 0, SIZE, SIZE, 0, 0);
}

static void render(int on, u8 *out) {
    rs64_gles_set_sharp_textures(on);
    rs64_gles_draw_frame(&frame);
    rs64_gles_read_rgba(out);
    rs64_gles_set_sharp_textures(0);
}

static float shimmer(const u8 *rgba) {
    long sum = 0;
    int x;
    int y;

    for (y = 32; y < 96; y++) {
        for (x = 32; x < 96; x++) {
            const u8 *p = &rgba[(y * SIZE + x) * 4];
            sum += abs(p[0] - p[4]);
        }
    }
    return (float)sum / (64 * 64);
}

static void grating(Rs64GfxDraw *d) {
    (void)d;
    if (d->screen_space) {
        quad(0, 0, SIZE, SIZE, SIZE * 5.3f, SIZE * 5.3f);
    } else {
        quad(-1, -1, 1, 1, SIZE * 5.3f, SIZE * 5.3f);
    }
}

static void expect_same(const char *what) {
    render(0, off_pixels);
    render(1, pixels);
    checkf(shimmer(off_pixels) > 40.0f, "%s: the grating shimmers as it is (%.1f)", what, shimmer(off_pixels));
    checkf(memcmp(off_pixels, pixels, sizeof(pixels)) == 0, "%s: the same picture with the switch on", what);
}

static void expect_quiet(const char *what) {
    float before;
    float after;

    render(0, off_pixels);
    render(1, pixels);
    before = shimmer(off_pixels);
    after = shimmer(pixels);
    checkf(before > 40.0f && after < before / 10.0f, "%s: neighbouring pixels differ by %.1f, and by %.1f with the switch on",
           what, before, after);
}

static int sampler_with(GLenum name, float value) {
    int found = 0;
    GLuint s;

    for (s = 1; s < 512; s++) {
        GLint min = 0;
        GLfloat got = 0;
        if (!glIsSampler(s)) {
            continue;
        }
        glGetSamplerParameteriv(s, GL_TEXTURE_MIN_FILTER, &min);
        glGetSamplerParameterfv(s, name, &got);
        found += min == GL_LINEAR_MIPMAP_LINEAR && got == value;
    }
    return found;
}

static int textures_down_to(int level) {
    int found = 0;
    GLuint t;

    for (t = 1; t < 512; t++) {
        GLint last = 0;
        if (glIsTexture(t)) {
            glBindTexture(GL_TEXTURE_2D, t);
            glGetTexParameteriv(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, &last);
            found += last == level;
        }
    }
    return found;
}

static void let_samplers_go_further(float from, float to) {
    GLuint s;

    for (s = 1; s < 512; s++) {
        GLfloat got = 0;
        if (glIsSampler(s)) {
            glGetSamplerParameterfv(s, GL_TEXTURE_MAX_LOD, &got);
            if (got == from) {
                glSamplerParameterf(s, GL_TEXTURE_MAX_LOD, to);
            }
        }
    }
}

static int mip_samplers(void) {
    return sampler_with(GL_TEXTURE_MIN_FILTER, (float)GL_LINEAR_MIPMAP_LINEAR);
}

static unsigned long long counted(int on, enum Rs64PerfCounter c) {
    rs64_perf_enable(1);
    rs64_perf_frame_end();
    render(on, pixels);
    rs64_perf_frame_end();
    rs64_perf_enable(0);
    return rs64_perf_last()->counter[c];
}

TEST(off_makes_no_mips_and_no_new_calls) {
    unsigned long long left_out;
    unsigned long long taken;

    begin();
    clear();
    grating(world());
    taken = counted(0, RS64_PERF_GL_CALLS);
    rs64_gles_draw_forget();
    draws[1].othermode_l |= G_AC_THRESHOLD;
    counted(0, RS64_PERF_GL_CALLS);
    rs64_gles_draw_forget();
    left_out = counted(0, RS64_PERF_GL_CALLS);
    rs64_gles_draw_forget();
    draws[1].othermode_l &= ~3u;
    counted(0, RS64_PERF_GL_CALLS);
    rs64_gles_draw_forget();
    taken = counted(0, RS64_PERF_GL_CALLS);
    checkf(taken == left_out, "off: %llu GL calls for a draw the filter would take, %llu for one it would not", taken, left_out);
    check(mip_samplers() == 0, "off: no sampler reads mips");
}

TEST(the_world_stops_shimmering) {
    begin();
    clear();
    grating(world());
    expect_quiet("a depth-tested triangle");
    check(sampler_with(GL_TEXTURE_MAX_LOD, 1000.0f) == 1, "its sampler may use every level");
    begin();
    grating(ground(0));
    expect_quiet("ground");
    check(sampler_with(GL_TEXTURE_MAX_LOD, (float)GROUND_LEVEL) == 1, "the ground's sampler stops at level 2");
}

TEST(the_filter_is_anisotropic_where_it_can_be) {
    const char *extensions = (const char *)glGetString(GL_EXTENSIONS);
    GLfloat most = 1.0f;

    if (extensions == NULL || strstr(extensions, "GL_EXT_texture_filter_anisotropic") == NULL) {
        check(mip_samplers() == 2, "without the extension the samplers are still made");
        return;
    }
    glGetFloatv(MAX_MAX_ANISOTROPY_EXT, &most);
    most = most > 8.0f ? 8.0f : most;
    checkf(sampler_with(MAX_ANISOTROPY_EXT, most) == 2, "both samplers use %.0f times", most);
}

TEST(ground_stops_at_level_two_whatever_the_sampler_does) {
    static u8 capped[SIZE * SIZE * 4];
    int ground_before;
    int world_before;

    begin();
    textures[0].clamp_s = textures[0].clamp_t = 1;
    ground(0);
    quad(-1, -1, 1, 1, SIZE * 5.3f, SIZE * 5.3f);
    textures[0].key = 0xF117E5 + 0x300;
    ground_before = textures_down_to(GROUND_LEVEL);
    world_before = textures_down_to(LAST_LEVEL);
    render(1, capped);
    check(textures_down_to(GROUND_LEVEL) == ground_before + 1, "a ground tile has no level past 2");
    let_samplers_go_further((float)GROUND_LEVEL, 999.0f);
    render(1, pixels);
    let_samplers_go_further(999.0f, (float)GROUND_LEVEL);
    check(memcmp(pixels, capped, sizeof(pixels)) == 0, "a driver that ignores the sampler's limit draws the same");
    clear();
    world();
    quad(-1, -1, 1, 0, SIZE * 5.3f, SIZE * 5.3f);
    check(counted(1, RS64_PERF_TEX_UPLOADS) == 1, "the same texture on a model is uploaded for itself");
    check(textures_down_to(GROUND_LEVEL) == ground_before + 1, "the ground's copy stays capped");
    check(textures_down_to(LAST_LEVEL) == world_before + 1, "the model's copy goes down to one texel");
}

TEST(what_the_rule_leaves_out_is_unchanged) {
    static const char *const names[] = {
        "a rectangle", "a point-sampled triangle", "an alpha threshold", "an alpha dither", "no depth test",
        "a nearest texture", "the boot logos", "cut-out ground",
    };
    int i;

    for (i = 0; i < 8; i++) {
        Rs64GfxDraw *d;
        begin();
        clear();
        d = i == 7 ? ground(0) : world();
        switch (i) {
            case 0: d->screen_space = 1; break;
            case 1: d->othermode_h = G_CYC_1CYCLE | G_TF_POINT; break;
            case 2: case 7: d->othermode_l |= G_AC_THRESHOLD; break;
            case 3: d->othermode_l |= G_AC_DITHER; break;
            case 4: d->othermode_l = 0; break;
            case 5: textures[0].nearest = 1; break;
            case 6: frame.boot_logos = 1; break;
        }
        grating(d);
        expect_same(names[i]);
    }
}

TEST(other_screens_are_unchanged) {
    Rs64GlesTarget *bottom = rs64_gles_target_create(SIZE, SIZE);
    GLuint fbo = 0;
    GLuint colour = 0;

    begin();
    clear();
    grating(world());
    rs64_gles_draw_frame_to(bottom, &frame);
    rs64_gles_target_read_rgba(bottom, off_pixels);
    rs64_gles_set_sharp_textures(1);
    rs64_gles_draw_frame_to(bottom, &frame);
    rs64_gles_target_read_rgba(bottom, pixels);
    check(shimmer(off_pixels) > 40.0f && memcmp(pixels, off_pixels, sizeof(pixels)) == 0, "the bottom screen");
    glGenFramebuffers(1, &fbo);
    glGenRenderbuffers(1, &colour);
    glBindRenderbuffer(GL_RENDERBUFFER, colour);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_RGBA8, SIZE, SIZE);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, colour);
    draws[1].othermode_l = 0;
    draws[1].terrain = 1;
    rs64_gles_draw_frame_over(&frame, SIZE, SIZE);
    glReadPixels(0, 0, SIZE, SIZE, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    checkf(shimmer(pixels) > 40.0f, "what is drawn over the window (%.1f)", shimmer(pixels));
    rs64_gles_set_sharp_textures(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteRenderbuffers(1, &colour);
    glDeleteFramebuffers(1, &fbo);
    rs64_gles_target_destroy(bottom);
}

TEST(the_second_texture_is_filtered_too) {
    Gfx cc = gsDPSetCombineLERP(0, 0, 0, TEXEL1, 0, 0, 0, TEXEL1, 0, 0, 0, COMBINED, 0, 0, 0, COMBINED);
    Rs64GfxDraw *d;

    begin();
    clear();
    d = world();
    d->othermode_h = G_CYC_2CYCLE | G_TF_BILERP;
    d->combine_hi = cc.words.w0 & 0xFFFFFF;
    d->combine_lo = cc.words.w1;
    d->texture_count = 2;
    d->texture[1] = 1;
    grating(d);
    expect_quiet("the second texture");
}

TEST(a_texture_used_both_ways_keeps_both) {
    Rs64GfxDraw *d;
    int x;
    int same = 1;
    long apart = 0;

    begin();
    clear();
    world();
    quad(-1, -1, 1, 0, SIZE * 5.3f, SIZE * 5.3f);
    d = world();
    d->othermode_l |= G_AC_THRESHOLD;
    quad(-1, 0, 1, 1, SIZE * 5.3f, SIZE * 5.3f);
    rs64_gles_draw_forget();
    check(counted(1, RS64_PERF_TEX_UPLOADS) == 3, "one texture with mips, one without, and one nobody draws");
    check(counted(1, RS64_PERF_TEX_UPLOADS) == 0, "the next frame uploads nothing");
    render(0, off_pixels);
    for (x = 0; x < SIZE; x++) {
        same &= memcmp(&pixels[(96 * SIZE + x) * 4], &off_pixels[(96 * SIZE + x) * 4], 4) == 0;
        apart += abs(pixels[(32 * SIZE + x) * 4] - off_pixels[(32 * SIZE + x) * 4]);
    }
    check(same, "the cut-out half is unchanged");
    checkf(apart / SIZE > 30, "the other half is filtered (%ld)", apart / SIZE);
}

TEST(the_switch_goes_back_to_the_same_picture) {
    begin();
    clear();
    grating(world());
    render(0, off_pixels);
    render(1, pixels);
    check(memcmp(pixels, off_pixels, sizeof(pixels)) != 0, "on: another picture");
    render(0, pixels);
    check(memcmp(pixels, off_pixels, sizeof(pixels)) == 0, "off again: the first picture");
}

TEST(an_opaque_intensity_texture_keeps_its_brightness) {
    int i;

    begin();
    clear();
    for (i = 0; i < TILE * TILE; i++) {
        memset(&stripes[i * 4], i % 4 == 0 ? 200 : 0, 4);
    }
    textures[0].key = 0xF117E5 + 0x200;
    grating(world());
    render(1, pixels);
    checkf(abs(pixels[(64 * SIZE + 64) * 4] - 50) < 8, "a quarter of 200 is 50, not %d", pixels[(64 * SIZE + 64) * 4]);
}

TEST(a_rewritten_texture_shows_no_old_mips) {
    int i;

    begin();
    clear();
    grating(world());
    render(1, pixels);
    for (i = 0; i < TILE * TILE; i++) {
        grey(stripes, i % TILE, i / TILE, 40);
    }
    textures[0].key = 0xF117E5 + 0x100;
    render(1, pixels);
    checkf(pixels[(64 * SIZE + 64) * 4] == 40, "the new texels, far away: %d, want 40", pixels[(64 * SIZE + 64) * 4]);
}

static int seam(int first, int step, int on) {
    int worst = 0;
    int x;
    int y;

    begin();
    for (y = 0; y < TILE; y++) {
        int edge = 126 + (y % 8 < 4 ? 6 : -6);
        for (x = 0; x < TILE; x++) {
            grey(left_tile, x, y, step ? x * step : first);
            grey(right_tile, x, y, step ? 126 + x * step : 255 - first);
        }
        grey(left_tile, TILE - 1, y, step ? 126 : edge);
        grey(right_tile, 0, y, step ? 126 : edge);
    }
    for (x = 0; x < 2; x++) {
        textures[x].rgba = (u32 *)(x ? right_tile : left_tile);
        textures[x].key = 0x5EA0 + (u64)first * 4 + (u64)step * 1024 + x;
        textures[x].clamp_s = textures[x].clamp_t = 1;
        ground(x);
        quad(x ? 0.0f : -0.25f, -0.25f, x ? 0.25f : 0.0f, 0.0f, TILE - 1, TILE - 1);
    }
    render(on, pixels);
    for (y = 50; y < 62; y++) {
        int apart = abs(pixels[(y * SIZE + 63) * 4] - pixels[(y * SIZE + 64) * 4]);
        worst = apart > worst ? apart : worst;
    }
    return worst;
}

TEST(two_ground_tiles_meet_without_a_seam) {
    int off = seam(0, 0, 0);
    int on = seam(0, 0, 1);

    checkf(on <= off && on < 64, "tiles that share only their edge: the step is %d, and %d with the switch on", off, on);
    off = seam(0, 1, 0);
    on = seam(0, 1, 1);
    checkf(on <= off, "a slope across two tiles: the step is %d, and %d with the switch on", off, on);
}

int main(void) {
    int r = rs64_gles_offscreen_init(SIZE, SIZE);

    if (r == 77) {
        fprintf(stderr, "no EGL display; skipping\n");
        return 77;
    }
    if (r != 0) {
        fprintf(stderr, "FAIL offscreen init returned %d\n", r);
        return 1;
    }
    return rs64_test_run();
}
