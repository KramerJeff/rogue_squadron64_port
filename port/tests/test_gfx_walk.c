#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <PR/ultratypes.h>
#include <PR/mbi.h>

#include "rs64_native.h"
#include "../src/gfx/gfx.h"

#define RS64_TEST_OWN_MAIN
#include "rs64_test.h"

static u32 addr32(void *p) {
    return (u32)(uintptr_t)p;
}

static Gfx *arena_list(int slot) {
    Gfx *g = (Gfx *)(rs64_rdram_base() + 0x100000 + slot * 0x1000);
    memset(g, 0, 0x1000);
    return g + 1;
}

static u32 list_addr(Gfx *commands) {
    return addr32(commands - 1);
}

static Gfx image_list[4];

static Rs64GfxFrame frame;

TEST(display_list_commands_are_8_bytes) {
    check(sizeof(Gfx) == 8, "display list commands are 8 bytes");
}

TEST(walk_follows_call_and_branch) {
    Rs64GfxFrame *f = &frame;
    Gfx *top = arena_list(0);
    Gfx *sub = arena_list(1);
    Gfx *tail = arena_list(2);
    Gfx *p;

    p = sub;
    gDPSetPrimColor(p++, 0, 0, 0x11, 0x22, 0x33, 0x44);
    gSPEndDisplayList(p++);
    p = tail;
    gDPSetEnvColor(p++, 0x55, 0x66, 0x77, 0x88);
    gSPEndDisplayList(p++);
    p = top;
    gSPDisplayList(p++, list_addr(sub));
    gSPBranchList(p++, list_addr(tail));
    gDPSetPrimColor(p++, 0, 0, 0xEE, 0xEE, 0xEE, 0xEE);
    gSPEndDisplayList(p++);

    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(list_addr(top), f);
    check(rs64_gfx_debug_state()->draw.prim_color == 0x11223344, "call sets prim colour");
    check(rs64_gfx_debug_state()->draw.env_color == 0x55667788, "branch sets env colour");
    check(f->errors == 0, "call and branch have no errors");
}

TEST(segment_addresses_resolve) {
    Rs64GfxFrame *f = &frame;
    Gfx *top = arena_list(3);
    Gfx *seg = arena_list(4);
    Gfx *p;

    p = seg + 3;
    gDPSetFogColor(p++, 1, 2, 3, 4);
    gSPEndDisplayList(p++);
    p = top;
    gSPSegment(p++, 6, addr32(seg));
    gSPDisplayList(p++, 0x06000010);
    gSPEndDisplayList(p++);

    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(list_addr(top), f);
    check(rs64_gfx_debug_state()->draw.fog_color == 0x01020304, "segment 6 list runs");
    check(f->errors == 0, "segment call has no errors");
}

TEST(bad_address_is_reported_and_skipped) {
    Rs64GfxFrame *f = &frame;
    Gfx *top = arena_list(5);
    Gfx *p = top;

    gSPSegment(p++, 0, 0);
    gSPDisplayList(p++, 0x00F00000);
    gDPSetBlendColor(p++, 9, 8, 7, 6);
    gSPEndDisplayList(p++);

    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(list_addr(top), f);
    check(f->errors == 1, "bad call counted once");
    check(rs64_gfx_debug_state()->draw.blend_color == 0x09080706, "command after bad call runs");
}

TEST(endless_list_stops) {
    Rs64GfxFrame *f = &frame;
    Gfx *top = arena_list(6);
    Gfx *p = top;

    gSPBranchList(p++, list_addr(top));

    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(list_addr(top), f);
    check(f->errors == 1, "endless list stops with one error");
}

TEST(deep_calls_stop) {
    Rs64GfxFrame *f = &frame;
    Gfx *top = arena_list(7);
    Gfx *p = top;

    gSPDisplayList(p++, list_addr(top));
    gSPEndDisplayList(p++);

    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(list_addr(top), f);
    check(f->errors == 1, "self call stops at the depth limit with one error");
}

TEST(image_window_address_resolves) {
    Rs64GfxFrame *f = &frame;
    Gfx *p = image_list + 1;

    gDPSetFillColor(p++, 0xCAFEF00D);
    gSPEndDisplayList(p++);

    check(!rs64_gfx_image_aliases_arena(), "image fits one 4 GiB window clear of the arena");
    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(addr32(image_list), f);
    check(rs64_gfx_debug_state()->draw.fill_color == 0xCAFEF00D, "list in the image runs");
    check(f->errors == 0, "image list has no errors");
}

TEST(image_window_aliasing_the_arena_is_found) {
    check(rs64_gfx_window_aliases_arena(0x7f0010000000ull, 0x7f0010000fffull), "a window whose low word is in the arena aliases");
    check(rs64_gfx_window_aliases_arena(0x7f000ff00000ull, 0x7f0010000100ull), "a window reaching into the arena aliases");
    check(rs64_gfx_window_aliases_arena(0x7f0011ffff00ull, 0x7f0012000100ull), "a window over the arena's end aliases");
    check(rs64_gfx_window_aliases_arena(0x7f000f000000ull, 0x7f0013000000ull), "a window around the arena aliases");
    check(!rs64_gfx_window_aliases_arena(0x7f0012000000ull, 0x7f0012100000ull), "a window just past the arena does not alias");
    check(!rs64_gfx_window_aliases_arena(0x7f000e000000ull, 0x7f000fffffffull), "a window just below the arena does not alias");
    check(!rs64_gfx_window_aliases_arena(0x00400000ull, 0x00800000ull), "a window below 4 GiB clear of the arena does not alias");
    check(!rs64_gfx_image_aliases_arena(), "this run's image does not alias the arena");
}

TEST(image_placement_retries_before_giving_up) {
    check(rs64_gfx_image_placement(0x7f0012000000ull, 0x7f0012100000ull, 0) == RS64_IMAGE_OK, "a clear window is kept");
    check(rs64_gfx_image_placement(0x7f0012000000ull, 0x7f0012100000ull, RS64_IMAGE_MAX_TRIES) == RS64_IMAGE_OK,
          "a clear window is kept after retries");
    check(rs64_gfx_image_placement(0x7f00fff00000ull, 0x7f0100100000ull, 0) == RS64_IMAGE_RETRY,
          "a window across 4 GiB is retried");
    check(rs64_gfx_image_placement(0x7f00fff00000ull, 0x7f0100100000ull, RS64_IMAGE_MAX_TRIES - 1) == RS64_IMAGE_RETRY,
          "a window across 4 GiB is retried up to the last try");
    check(rs64_gfx_image_placement(0x7f00fff00000ull, 0x7f0100100000ull, RS64_IMAGE_MAX_TRIES) == RS64_IMAGE_CROSSES,
          "a window across 4 GiB gives up after the last try");
    check(rs64_gfx_image_placement(0x7f0010000000ull, 0x7f0010000fffull, 0) == RS64_IMAGE_RETRY, "an aliasing window is retried");
    check(rs64_gfx_image_placement(0x7f0010000000ull, 0x7f0010000fffull, RS64_IMAGE_MAX_TRIES) == RS64_IMAGE_ALIASES,
          "an aliasing window gives up after the last try");
}

TEST(image_reexec_reports_an_exec_failure) {
    static char *args[] = {"rs64", NULL};
    const char *msg;
    int verdict;

    unsetenv("RS64_IMAGE_TRIES");
    errno = 0;
    verdict = rs64_gfx_image_reexec(args, "/nonexistent/rs64", 0x7f0010000000ull, 0x7f0010000fffull);
    check(verdict == RS64_IMAGE_EXEC_FAILED, "a re-run that cannot start is an exec failure");
    check(errno == ENOENT, "the exec failure keeps exec's errno");
    msg = rs64_gfx_image_placement_error(verdict, ENOENT);
    check(msg != NULL && strstr(msg, strerror(ENOENT)) != NULL && strstr(msg, "RDRAM arena") == NULL,
          "the exec failure is reported with its reason, not as aliasing");
    check(strstr(rs64_gfx_image_placement_error(RS64_IMAGE_ALIASES, 0), "RDRAM arena") != NULL, "aliasing keeps its message");
    check(strstr(rs64_gfx_image_placement_error(RS64_IMAGE_CROSSES, 0), "4 GiB") != NULL, "crossing keeps its message");
    check(rs64_gfx_image_placement_error(RS64_IMAGE_OK, 0) == NULL, "a kept image has no message");
}

TEST(image_reexec_clears_the_try_count_once_placed) {
    static char *args[] = {"rs64", NULL};

    setenv("RS64_IMAGE_TRIES", "3", 1);
    check(rs64_gfx_image_reexec(args, "/nonexistent/rs64", 0x7f0012000000ull, 0x7f0012100000ull) == RS64_IMAGE_OK,
          "a clear window is kept");
    check(getenv("RS64_IMAGE_TRIES") == NULL, "the try count is cleared once the image is placed");
    setenv("RS64_IMAGE_TRIES", "8", 1);
    check(rs64_gfx_image_reexec(args, "/nonexistent/rs64", 0x7f0010000000ull, 0x7f0010000fffull) == RS64_IMAGE_ALIASES,
          "the last try gives up");
    check(getenv("RS64_IMAGE_TRIES") == NULL, "the try count is cleared when it gives up");
}

TEST(state_commands_apply) {
    Rs64GfxFrame *f = &frame;
    Gfx *top = arena_list(8);
    Gfx *p = top;
    const Rs64GfxState *s;

    gSPClearGeometryMode(p++, 0xFFFFFFFF);
    gSPSetGeometryMode(p++, G_ZBUFFER | G_SHADE);
    gDPSetCycleType(p++, G_CYC_2CYCLE);
    gDPSetRenderMode(p++, G_RM_AA_ZB_OPA_SURF, G_RM_AA_ZB_OPA_SURF2);
    gSPTexture(p++, 0x8000, 0x4000, 2, 1, 1);
    gDPSetCombineMode(p++, G_CC_MODULATERGBA, G_CC_MODULATERGBA);
    gDPSetPrimDepth(p++, 0x1234, 0x0056);
    gDPSetScissor(p++, G_SC_NON_INTERLACE, 0, 0, 320, 240);
    gDPSetColorImage(p++, G_IM_FMT_RGBA, G_IM_SIZ_16b, 320, 0x10200000);
    gDPSetDepthImage(p++, 0x10300000);
    gDPPipeSync(p++);
    gDPFullSync(p++);
    gSPNoOp(p++);
    gSPEndDisplayList(p++);

    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(list_addr(top), f);
    s = rs64_gfx_debug_state();
    check(s->draw.geometry_mode == (G_ZBUFFER | G_SHADE), "geometry mode");
    check((s->draw.othermode_h & (3 << G_MDSFT_CYCLETYPE)) == G_CYC_2CYCLE, "cycle type");
    check(s->draw.othermode_l == (G_RM_AA_ZB_OPA_SURF | G_RM_AA_ZB_OPA_SURF2), "render mode");
    check(s->texture_scale_s == 0x8000 && s->texture_scale_t == 0x4000, "texture scale");
    check(s->texture_level == 2 && s->texture_tile == 1 && s->texture_on, "texture level, tile, on");
    check(s->draw.combine_hi != 0 || s->draw.combine_lo != 0, "combine words");
    check(s->draw.prim_z == 0x1234 && s->draw.prim_dz == 0x0056, "prim depth");
    check(s->draw.scissor[2] == 320 * 4 && s->draw.scissor[3] == 240 * 4, "scissor");
    check(s->cimg == 0x10200000 && s->cimg_width == 320 && s->cimg_siz == G_IM_SIZ_16b, "colour image");
    check(f->cimg == 0x10200000 && f->width == 320, "frame colour image and width");
    check(s->zimg == 0x10300000, "depth image");
    check(f->errors == 0 && f->unknown == 0, "state commands are all known");
}

typedef struct TestChunk {
    struct TestChunk *prev;
    struct TestChunk *next;
    Gfx list[0x20];
} TestChunk;

TEST(chunk_end_continues_in_next_chunk) {
    Rs64GfxFrame *f = &frame;
    Gfx *top = arena_list(20);
    TestChunk *a = (TestChunk *)(arena_list(21) - 1);
    TestChunk *b = (TestChunk *)(arena_list(22) - 1);

    a->next = b;
    b->prev = a;
    gDPSetEnvColor(&a->list[0], 0x0A, 0x0B, 0x0C, 0x0D);
    gSPLine3D(&a->list[1], 0, 0, 0);
    a->list[2].words.w0 = 0xB8000000;
    gDPSetPrimColor(&b->list[0], 0, 0, 0x0E, 0x0F, 0x10, 0x11);
    gSPEndDisplayList(&b->list[1]);
    gSPDisplayList(&top[0], addr32(&a->next));
    gDPSetFogColor(&top[1], 0x21, 0x22, 0x23, 0x24);
    gSPEndDisplayList(&top[2]);

    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(list_addr(top), f);
    check(f->errors == 0, "chunk: no errors");
    check(rs64_gfx_debug_state()->draw.env_color == 0x0A0B0C0D, "chunk: first chunk runs");
    check(rs64_gfx_debug_state()->draw.prim_color == 0x0E0F1011, "chunk: next chunk runs");
    check(rs64_gfx_debug_state()->draw.fog_color == 0x21222324, "chunk: call returns after the last chunk");
    check(f->unknown == 0, "chunk: headers are not commands");
}

TEST(link_command_branches_to_a_list) {
    Rs64GfxFrame *f = &frame;
    Gfx *top = arena_list(23);
    Gfx *next = arena_list(24);

    gDPSetBlendColor(&next[0], 0x31, 0x32, 0x33, 0x34);
    gSPEndDisplayList(&next[1]);
    top[0].words.w0 = 0x07000000;
    top[0].words.w1 = list_addr(next);
    gDPSetBlendColor(&top[1], 0xEE, 0xEE, 0xEE, 0xEE);

    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(list_addr(top), f);
    check(f->errors == 0, "link: no errors");
    check(rs64_gfx_debug_state()->draw.blend_color == 0x31323334, "link: continues in the linked list");
}

TEST(list_at_memory_end_stops) {
    Rs64GfxFrame *f = &frame;
    Gfx *last = (Gfx *)rs64_rdram_end() - 2;

    memset(last, 0, 2 * sizeof(Gfx));
    gDPSetFogColor(&last[1], 0x41, 0x42, 0x43, 0x44);

    rs64_gfx_frame_reset(f);
    rs64_gfx_interpret(addr32(last), f);
    check(f->errors == 1, "memory end: one error");
    check(rs64_gfx_debug_state()->draw.fog_color == 0x41424344, "memory end: last command runs");
}

int main(int argc, char **argv) {
    if (argc > 0 && rs64_gfx_reexec_if_aliased(argv) != 0) {
        fprintf(stderr, "FAIL the image still aliases the arena after re-running\n");
        return 1;
    }
    return rs64_test_run();
}
