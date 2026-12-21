// The mission intro crawl: runIntroCrawl, called from menu_init_and_unlocks.c
// with the level's crawl id, shows the planet title, the "starwars" logo flying away and the crawl text
// (built as one quad mesh per glyph by buildIntroCrawlTextMesh), then tilts up for the craft flyby along the
// "route_%d" splines of frontend/starwars.dat, with the crawl song and 3D engine sounds. Skippable once seen
// (unlock bit crawlId + 1). Per-craft state is gPostIntroCrawlCraft (struct UnkModelViewerCraft).
#include <stddef.h>
#include "common.h"
#include "game_settings.h"
#include "main/streamed_voices_3d_audio.h"
#include "common_variables.h"

#include "main/string_utils.h"
#include "compiler/gcc/string.h"
#include "main/display_list_builder.h"
#include "main/math_vec_trig.h"
#include "main/font_and_player_anim.h"
#include "main/lookup_tables_asset_load.h"
#include "main/audio_listener_snd_load.h"
#include "main/musyx_synth.h"
#include "PR/os.h"
#include "common_types.h"
#include "hmp.h"
#include "main/player_struct_init.h"
#include "main/terrain_grid_raster.h"
#include "main/grid_cell_cache.h"
#include "hob.h"
#include "main/mesh_objects.h"
#include "main/resource_tracking.h"
#include "main/snd_file_parsing.h"
#include "main/dat_file_loading.h"
#include "main/model_projection_helpers.h"
#include "PR/ultratypes.h"
#include "main/scene_slots.h"
#include "main/npc_cues_emitters.h"
#include "main/random_effect_npcs.h"
#include "menu_overlay/hangar_scene.h"
#include "main/main_heap.h"
#include "main/192E0.h"
#include "main/text_files.h"
#include "menu_overlay/intro_crawl.h"
#include "echo_config.h"
#include "menu_overlay/format_text_elements.h"

u8 gIntroCrawlTextId[4] = { 0x3E, 0x3F, 0x40, 0x41 };
u8 gPostIntroCrawlNumCraft[4] = { 3, 4, 4, 4 };
char *gPostIntroCrawlCraftObjectNames[4][4] = {
    { "xwing", "xwing", "xwing", NULL },
    { "xwing", "xwing", "xwing", "xwing" },
    { "awing", "awing", "awing", "awing" },
    { "vwing", "vwing", "vwing", "vwing" },
};
char *gPostIntroCrawlHobFiles[4][4] = {
    { "pl_crafts/xwing", NULL, NULL, NULL },
    { "pl_crafts/xwing", NULL, NULL, NULL },
    { "pl_crafts/awing", NULL, NULL, NULL },
    { "pl_crafts/vwing", NULL, NULL, NULL },
};
u8 introCrawlYellowColor[4] = { 0xEB, 0xCD, 0x69, 0xFF };
f32 gIntroCrawlCraftLodDistances[3] = { 32000.0f, 32000.0f, 32000.0f };
f32 gIntroCrawlCraftVolumeRamp = 0.0f;
u32 D_menu_overlay_800CD50C = 0x3C048010;


struct UnkModelViewerView {
    struct meshdef0_inner *scene; /* the mesh list drawn */
    void *lights;
    void *lateList;
    void *earlyList;
    s32 width;
    s32 height;
    s32 centerX;
    s32 centerY;
    f32 fov;
    f32 nearPlane;
    f32 farPlane;
    Mat4x3 invMtx;
};

/* A position as the f32[3] the sound calls take, or as x, y, z. */
typedef union {
    f32 v[3];
    struct Struct3f s;
} MvVec3;

struct UnkModelViewerCraft {
    struct MeshInstance *mesh;
    f32 routeT;
    struct SndEmitter emitter; /* MusyX 3D emitter */
    u8 maxVolume;
    u8 pad4D[3];
    MvVec3 pos;
    f32 rot[3];
    MvVec3 prevPos;
    u32 route[3];
    struct Struct3f routeStart;
    void *modelInstance;
}; // size 0x90

struct UnkModelViewerDatXform {
    u8 pad00[0x10];
    struct Struct3f pos;   /* 0x10 */
    struct Struct3f rot;   /* 0x1C */
    struct Struct3f scale; /* 0x28 */
};

struct UnkModelViewerModel {
    char *name;
    struct MeshInstance *mesh;
    struct UnkModelViewerDatXform *datItem;
    struct Struct3f pos;   /* 0x0C */
    struct Struct3f rot;   /* 0x18 */
    struct Struct3f scale; /* 0x24 */
}; // size 0x30

Mat4x3 gIntroCrawlListenerMtx;
struct EchoConfig gIntroCrawlEchoConfig;
u8 D_menu_overlay_800D0008[8];
struct Struct3f gIntroCrawlListenerPrevPos;
struct SndListener {
    u8 bytes[0x88];
};

struct SndListener gIntroCrawlListener;
s32 gIntroCrawlSongHandle;
struct UnkModelViewerModel gIntroCrawlModels[2];
struct UnkGlyphFace *gIntroCrawlGlyphFaces;
u8 D_menu_overlay_800D0118[8];
struct UnkModelViewerCraft gPostIntroCrawlCraft[4];
void *gIntroCrawlUiTable;
void *gIntroCrawlOverlayUiTable;
u8 D_menu_overlay_800D0368[8];
struct UnkModelViewerView gIntroCrawlCameraSetup;
void *gIntroCrawlDat;

extern struct UnkModelViewerModel gIntroCrawlModels[];

int sprintf(char *, const char *, ...);

struct UnkMeshListOwner;
struct UnkModelViewer;

void initIntroCrawl(void);
f32 buildIntroCrawlTextMesh(u8 crawlId, struct meshdef0_inner *page);
void startIntroCrawlAudio(u8 crawlId);
void updateIntroCrawlAudio(f32 dt, f32 spin, u8 crawlId);
void loadIntroCrawlModels(u8 crawlId);
void shutdownIntroCrawl(void);
void releaseMeshLinkedList(struct UnkMeshListOwner *page);
void freeIntroCrawlTextMesh(struct UnkModelViewer *page);
void releaseIntroCrawlModels(u8 crawlId);

void placeOnSplineWithOrientation(void *, void *, void *, void *, f32, f32, f32);
f32 advanceFrameAndGetDeltaTime(void);
void allocAnimationPhasePool(s32);
u16 load_full_header_image(char *);
s32 copyPolledControllerPads(void);
void setNewAndPreviousButtonsPressed(void);
u32 getControllerNewButtonsPressed(u8);
s32 isUnlockBitSet(u8);
void setUnlockBitAndPersist(u8);
void sndSeqVolume(u8 volume, u16 time, s32 seqId, u8 mode);

/* Push a mesh node onto the front of the view's draw list. */
#define VIEW_PUSH(node)                                                                              \
    do {                                                                                             \
        if (((node)->next_meshdef0_pointer = (struct meshdef0 *)gIntroCrawlCameraSetup.scene) != NULL) { \
            (node)->next_meshdef0_pointer->inner.prev_meshdef0_pointer = (struct meshdef0 *)(node);  \
        }                                                                                            \
        (node)->prev_meshdef0_pointer = NULL;                                                        \
        gIntroCrawlCameraSetup.scene = (node);                                                       \
    } while (0)

void runIntroCrawl(u8 ctrl, u8 crawlId) {
    char name[0x20];
    struct meshdef0_inner page;
    f32 vec[3];
    u8 showLogo;
    u8 done;
    u8 soundPlayed;
    u8 state;
    s32 counter;
    f32 logoY;
    f32 logoZ;
    f32 fogNear;
    f32 fogScale;
    f32 speed;
    f32 time;
    f32 timer;
    struct TextureContext *textElem;
    f32 dt;
    f32 spin;
    f32 fade;
    f32 t;
    f32 r;
    f32 textY;
    f32 (*mtx)[3];
    f32 (*lmtx)[3];
    u8 skip;
    u8 res;
    u8 i;

    initIntroCrawl();
    sprintf(name, "planet_%d", crawlId);
    logoY = -5.0f;
    fogScale = 1.1f;
    fogNear = 15.0f;
    logoZ = 10.6f;
    textElem = loadBackdropTextureContext(name, 2, 0x40, 0x20, 0, gMainLoopWorkerId);
    showLogo = 1;
    counter = 0;
    soundPlayed = 0;
    state = 0;
    setTextureContextPos(textElem, -320, 150);
    spin = 0.0f;
    insertLookupEntry(gIntroCrawlUiTable, getTextureContextUiElement(textElem), 10);
    time = 0.0f;
    timer = 0.0f;
    fade = 0.0f;
    initMeshObjectTables();
    load_hmt_and_hob("frontend/starwars/starwars", NULL, 0, 0);
    selectPostCrawlCraft(crawlId);
    loadIntroCrawlModels(crawlId);
    startIntroCrawlAudio(crawlId);
    allocAnimationPhasePool(4);
    load_full_header_image("frontend/ref_TM");
    speed = buildIntroCrawlTextMesh(crawlId, &page) / 28.8f * 1.05f;
    while (TRUE) {
        dt = advanceFrameAndGetDeltaTime();
        copyPolledControllerPads();
        setNewAndPreviousButtonsPressed();
        done = 0;
        waitForPrevFrameDone();
        frameStartReset();
        gIntroCrawlCameraSetup.scene = NULL;
        time += dt;
        gIntroCrawlCameraSetup.lateList = rebuildActiveDisplayObjectList(gIntroCrawlUiTable);
        setIntroCrawlListenerMtx(spin);
        updateIntroCrawlAudio(dt, spin, crawlId);
        VIEW_PUSH(gIntroCrawlModels[0].mesh->meshdef0);
        setClearEnabled(1);
        setupCameraMatrices((struct CameraSetup *)&gIntroCrawlCameraSetup);
        initRenderStateArrays();
        gIntroCrawlCameraSetup.scene = NULL;
        gIntroCrawlCameraSetup.lateList = rebuildActiveDisplayObjectList(gIntroCrawlOverlayUiTable);
        switch (state) {
        case 0:
            buildTranslationMat34(page.mtx, 0.6f, logoY, 4.2f);
            rotateMat34X(page.mtx, -72.0f);
            translateMat34(page.mtx, 0.0f, -0.12f, 0.0f);
            VIEW_PUSH(&page);
            state = 1;
            /* fallthrough */
        case 1:
            logoZ += dt * 10.0f;
            if (logoZ > 140.0f) {
                showLogo = 0;
                state = 2;
                fogNear = 15.0f;
                fogScale = 1.5f;
            }
            if (logoZ > 90.0f) {
                logoY -= dt * speed / 1.65f;
                goto scroll;
            }
            break;
        case 2:
            logoY -= dt * speed / 1.65f;
            if (time > 82.5f) {
                fogScale += dt * 0.5f;
                if (fogScale >= 2.5f) {
                    state = 3;
                    break;
                }
            }
        scroll:
            buildTranslationMat34(page.mtx, 0.2f, logoY, 4.2f);
            rotateMat34X(page.mtx, -72.0f);
            translateMat34(page.mtx, 0.0f, -0.12f, 0.0f);
            VIEW_PUSH(&page);
            break;
        case 3:
            fade += dt * 0.25f;
            if (fade > 1.0f) {
                fade = 1.0f;
            }
            spin = quadraticEaseInOut(fade) * 5.0f;
            textY = 150.0f;
            if (spin > 2.1f) {
                textY = 150.0f - (spin - 2.1f) * 128.0f / 2.9f;
            }
            setTextureContextPos(textElem, -320, textY);
            if (fade == 1.0f) {
                releaseMeshLinkedList((struct UnkMeshListOwner *)&page);
                fogScale = 1.5f;
                state = 4;
                fogNear = 20.0f;
            }
            break;
        case 4:
            timer += dt;
            if (timer > 0.3f && !soundPlayed) {
                sndFXStart(0x25, 0x73, 0x40);
                soundPlayed = 1;
            }
            for (i = 0; i < gPostIntroCrawlNumCraft[crawlId]; i++) {
                gPostIntroCrawlCraft[i].routeT += dt / 7.0f;
                mtx = gPostIntroCrawlCraft[i].mesh->meshdef0[0].mtx;
                if (gPostIntroCrawlCraft[i].routeT > 0.98f) {
                    done = 1;
                }
                t = gPostIntroCrawlCraft[i].routeT;
                if (t < 0.0f) {
                    r = 0.0f;
                } else if (t > 1.0f) {
                    r = 1.0f;
                    /* Dead store (t = r follows), needed to match: with two sets in this arm jump.c does not turn
                       the inner if/else into `r = t; if (t > 1) r = 1;`, so the target's plain if/else layout stays. */
                    t = 1.0f;
                } else {
                    r = t;
                }
                t = r;
                buildScaleMat34(mtx, 0.0125f, 0.0125f, 0.0125f);
                placeOnSplineWithOrientation(gPostIntroCrawlCraft[i].route, &gPostIntroCrawlCraft[i].routeStart,
                                                    &gPostIntroCrawlCraft[i].pos, gPostIntroCrawlCraft[i].rot,
                                                    4.0f, 0.0125f, t);
                rotateMat34Z(mtx, gPostIntroCrawlCraft[i].rot[2]);
                rotateMat34X(mtx, gPostIntroCrawlCraft[i].rot[0]);
                rotateMat34Y(mtx, gPostIntroCrawlCraft[i].rot[1]);
                gPostIntroCrawlCraft[i].pos.s.x += 0.625f;
                gPostIntroCrawlCraft[i].pos.s.y += 1.375f;
                translateMat34(mtx, gPostIntroCrawlCraft[i].pos.s.x, gPostIntroCrawlCraft[i].pos.s.y,
                              gPostIntroCrawlCraft[i].pos.s.z);
                submitMeshInstanceIfVisible((struct UnkRenderCtx *)&gIntroCrawlCameraSetup, gPostIntroCrawlCraft[i].mesh,
                                         (f32 *)&gPostIntroCrawlCraft[i].pos,
                                         gPostIntroCrawlCraft[i].mesh->object_entry->afloat_list[2] * 0.0125f);
                vec[0] = 0.0f;
                vec[1] = spin;
                vec[2] = 0.0f;
                updateCraftEnvMapAndEngineFlicker((struct AnimTexState *)gPostIntroCrawlCraft[i].modelInstance, vec, 6.0f);
            }
            break;
        }
        if (showLogo == 1) {
            gIntroCrawlModels[showLogo].pos.z = logoZ;
            lmtx = gIntroCrawlModels[1].mesh->meshdef0[0].mtx;
            buildScaleMat34(lmtx, gIntroCrawlModels[showLogo].scale.x * 0.2f, gIntroCrawlModels[showLogo].scale.y * 0.2f, gIntroCrawlModels[showLogo].scale.z * 0.2f);
            rotateMat34X(lmtx, gIntroCrawlModels[showLogo].rot.x);
            rotateMat34Y(lmtx, gIntroCrawlModels[showLogo].rot.y);
            rotateMat34Z(lmtx, gIntroCrawlModels[showLogo].rot.z);
            translateMat34(lmtx, gIntroCrawlModels[showLogo].pos.x, gIntroCrawlModels[showLogo].pos.y, gIntroCrawlModels[showLogo].pos.z * 0.2f);
            VIEW_PUSH(gIntroCrawlModels[1].mesh->meshdef0);
        } else {
            if (++counter == 4) {
                releaseMeshInstance(gIntroCrawlModels[1].mesh);
                gIntroCrawlModels[1].mesh = NULL;
            }
            if (counter == 8) {
                setLookupEntryActive(gIntroCrawlUiTable, getTextureContextUiElement(textElem), 1);
            }
        }
        setFogParams(0, 0, 0, fogNear, fogScale);
        setClearEnabled(0);
        setupCameraMatrices((struct CameraSetup *)&gIntroCrawlCameraSetup);
        drawFrameProfilerBars();
        submitGfxFrame();
        skip = isUnlockBitSet(crawlId + 1);
        res = 0;
        if (skip) {
            res = (getControllerNewButtonsPressed(ctrl) & 0x9000) != 0;
        }
        skip = res;
        if (stepScreenFade(gIntroCrawlOverlayUiTable, &gIntroCrawlCameraSetup, dt)) {
            break;
        }
        if ((skip || done) && !isScreenFadeActive()) {
            sndSeqVolume(0, 300, gIntroCrawlSongHandle, 1);
            sndVolume(0, 300, 0xFE);
            startScreenFade(gIntroCrawlOverlayUiTable, &gIntroCrawlCameraSetup, 16.0f);
        }
    }
    sndSilence();
    while (!sndIsIdle()) {
    }
    bufferArbiterProducerScanWait();
    endScreenFade(gIntroCrawlOverlayUiTable, &gIntroCrawlCameraSetup);
    releaseTextureContextIndex(textElem);
    runMusyXTaskWrapper(crawlId);
    releaseIntroCrawlModels(crawlId);
    freeIntroCrawlTextMesh((struct UnkModelViewer *)&page);
    shutdownIntroCrawl();
    setUnlockBitAndPersist(crawlId + 1);
}


void initIntroCrawl(void) {
    gIntroCrawlCameraSetup.width = 0x280;
    gIntroCrawlCameraSetup.height = 0x12C;
    gIntroCrawlCameraSetup.centerX = 0x140;
    gIntroCrawlCameraSetup.lights = 0;
    gIntroCrawlCameraSetup.lateList = 0;
    gIntroCrawlCameraSetup.earlyList = 0;
    gIntroCrawlCameraSetup.centerY = 0x96;
    gIntroCrawlCameraSetup.fov = 45.0f;
    gIntroCrawlCameraSetup.nearPlane = 0.1171875f;
    gIntroCrawlCameraSetup.farPlane = 78.125f;
    selectRenderPresetByIndex(0);
    setFogColor(0, 0, 0);
    setFogEnabled(1);
    gIntroCrawlUiTable = allocateSlotTable(8);
    gIntroCrawlOverlayUiTable = allocateSlotTable(8);
    loadFont((u32)gIntroCrawlUiTable, 3, 1, 0x10);
    gIntroCrawlDat = loadDatFile("frontend/starwars");
}

/* One glyph quad of the text mesh: a face group with a single textured quad face. */
struct UnkGlyphQuad {
    u32 flags;   /* 0x00 */
    u32 stuffed; /* 0x04 */
    u32 tex;     /* 0x08 */
    u16 idx[4];  /* 0x0C */
    u32 uv[4];   /* 0x14 */
}; // size 0x24

struct UnkGlyphFace {
    struct facegroup grp;     /* 0x00 */
    struct UnkGlyphQuad face; /* 0x10 */
    struct rgba color;        /* 0x34 */
}; // size 0x38

/* A text line: a meshdef1 followed by the pointer to its vertex block. */
struct UnkTextMesh {
    struct meshdef1 m;
    f32 (*verts)[3]; /* 0x5C */
}; // size 0x60

struct UnkCrawlNode;
struct UnkCrawlLists;


void appendFaceGroupToList(struct UnkCrawlLists *owner, struct UnkCrawlNode *newNode);
void appendMeshdef1ToList(struct UnkCrawlLists *owner, struct UnkCrawlNode *newNode);

f32 buildIntroCrawlTextMesh(u8 crawlId, struct meshdef0_inner *page) {
    struct {
        u8 spaces[16];
        f32 verts[0x200][3];
    } work;
    u8 centered;
    char *savedP;
    s32 savedFace;
    char *text;
    char *p;
    char *stop;
    struct UnkTextMesh *mesh;
    struct UnkGlyphFace *g;

    void *buf;
    struct UnkGlyphQuad *f;
    f32 x;
    f32 sx;
    f32 sy;
    f32 y;
    f32 w;
    f32 gap;
    u32 nverts;
    u32 vbytes;
    f32 (*v)[3];
    s32 face;
    u16 i;
    u16 j;
    u16 count;
    u8 c;
    u8 nspaces;
    u16 alt;
    u16 tex;
    s32 row;
    s32 col;
    s32 k;
    struct rgba *yellow;

    text = getGameOrFrontText(gIntroCrawlTextId[crawlId]);
    count = 0;
    for (i = 0; i < strlen(text); i++) {
        if (text[i] == '\n') {
            continue;
        }
        if (text[i] != '*') {
            count++;
        }
    }
    gIntroCrawlGlyphFaces = rs_malloc(count * sizeof(struct UnkGlyphFace), 0);
    p = text;
    stop = NULL;
    face = 0;
    rs_memset(page, 0, sizeof(struct meshdef0_inner));
    y = 0.0f;
    do {
        mesh = rs_malloc(sizeof(struct UnkTextMesh), 0);
    retry:
        mesh->verts = NULL;
        rs_memset(mesh, 0, sizeof(struct meshdef1));
        mesh->m.flags = 0x60009;
        nspaces = 0;
        nverts = 0;
        vbytes = 0;
        x = 0.0f;
        sx = 1.0f;
        centered = 0;
        savedP = p;
        savedFace = face;
        sy = 1.0f;
        while (TRUE) {
            c = *p++;
            // TODO(revisit): owner-approved dead-code trick (2026-12-03); replace it if the original source shape turns up.
            /* Dead store plus the dead clamp below (every loop resets i before reading it, so gcc deletes the
               clamp), needed to match: the clamp keeps this i = 0 alive until jump2, which is the target's
               `move s0,zero` in the delay slot of the c == '\n' beq (p++ stays before the compare). */
            i = 0;
            if (c == '\n' || c == '\0' || stop == p || (x > 7.7f && c == ' ')) {
                stop = NULL;
                if (nverts != 0) {
                    buf = rs_malloc(vbytes, 0);
                    mesh->m.vertex_pointers[0] = buf;
                    mesh->verts = buf;
                    zmemcpy(buf, work.verts, vbytes);
                }
                mesh->m.vertex_counts[0] = nverts;
                resetMeshFrameStamp(&mesh->m);
                // TODO(revisit): dead clamp, see the i = 0 above.
                if (i > nverts) {
                    i = nverts;
                }
                if (nverts != 0) {
                    w = ((f32(*)[3])((u8 *)mesh->verts + vbytes))[-4][0] +
                        getGlyphWidth(3, 0) * 0.015625f * sx;
                    if (centered) {
                        gap = (8.7f - w) * 0.5f;
                        for (i = 0; i < nverts; i++) {
                            mesh->verts[i][0] += gap;
                        }
                    } else {
                        gap = (8.7f - w) / nspaces;
                        if (gap < -0.1f) {
                            stop = p - 2;
                            rs_free(mesh->verts);
                            while (*stop != ' ') {
                                stop--;
                            }
                            p = savedP;
                            face = savedFace;
                            stop++;
                            goto retry;
                        }
                        if (c != '\n' && c != '\0') {
                            for (i = 0; i < nspaces; i++) {
                                for (j = work.spaces[i]; j < nverts; j++) {
                                    mesh->verts[j][0] += gap;
                                }
                            }
                        }
                    }
                    for (i = 0; i < nverts; i++) {
                        mesh->verts[i][0] -= 4.35f;
                    }
                }
                appendMeshdef1ToList((struct UnkCrawlLists *)page, (struct UnkCrawlNode *)mesh);
                y += 1.2f;
                break;
            }
            switch (c) {
            case ' ':
                work.spaces[nspaces++] = nverts;
                x += 0.28f;
                break;
            case '*':
                centered = 1;
                break;
            case '{':
                sx = 1.2f;
                sy = 1.8f;
                x = 0.10000002384185791f; /* (1.2f - 1.0f) / 2 */
                break;
            case '}':
                sx = 0.86956524848937988f;  /* 1 / 1.15 */
                sy = 0.76923078298568726f;  /* 1 / 1.3 */
                x = -0.065217375755310059f; /* (sx - 1.0f) / 2 */
                break;
            default:
                yellow = (struct rgba *)introCrawlYellowColor;
                alt = getGlyphTextureIdA(3, c);
                tex = getGlyphTextureIdS(3, c);
                if (alt != 0xFFFF) {
                    tex = alt;
                }
                g = &gIntroCrawlGlyphFaces[face];
                g->grp.prev_facegroup = NULL;
                g->grp.next_facegroup = NULL;
                f = &g->face;
                g->grp.face_offset = (struct face *)f;
                g->grp.face_count = 1;
                f->flags = 0xC;
                f->stuffed = 0x0A0C9005;
                f->tex = 0;
                f->flags |= 0x82;
                f->tex = tex << 16;
                f->idx[0] = nverts;
                f->idx[1] = nverts + 1;
                f->idx[2] = nverts + 3;
                f->idx[3] = nverts + 2;
                f->uv[0] = 0;
                f->uv[1] = 0xFC0 << 16;
                f->uv[2] = (0xFC0 << 16) | 0xFC0;
                f->uv[3] = 0xFC0;
                g->color = *yellow;
                v = (f32(*)[3])((u8 *)work.verts + vbytes);
                k = 0;
                for (row = 0; row < 2; row++) {
                    for (col = 0; col < 2; col++) {
                        v[k][0] = sx * (col + -0.5f) + x;
                        v[k][1] = sy * (row + -0.5f) + y;
                        v[k][2] = 0.0f;
                        k++;
                    }
                }
                appendFaceGroupToList((struct UnkCrawlLists *)mesh,
                                     (struct UnkCrawlNode *)&gIntroCrawlGlyphFaces[face]);
                vbytes += 0x30;
                nverts += 4;
                face++;
                x += getGlyphWidth(3, c) * 0.015625f * sx;
                break;
            }
        }
    } while (c != '\0');
    page->two_floats[0] = 0.0f;
    setMat34Identity(page->mtx);
    return y;
}



/* Same body as setIntroCrawlListenerMtx below, which is defined too late to be inlined here. */
static inline f32 *setIntroCrawlListenerMtxInline(f32 y) {
    buildScaleMat34(gIntroCrawlListenerMtx, 0.625f, 0.625f, 1.0f);
    translateMat34(gIntroCrawlListenerMtx, 0.0f, y, 0.0f);
    mat3x3InverseInto(gIntroCrawlCameraSetup.invMtx, gIntroCrawlListenerMtx);
    return &gIntroCrawlListenerMtx[0][0];
}

void startIntroCrawlAudio(u8 crawlId) {
    f32 v1[4];
    f32 v2[4];
    f32 v3[4];
    f32 vel[3];
    f32 *m;
    void *pos;
    char *name;
    u8 i;

    rs_memset(vel, 0, 0xC);
    pushSndGroup(2);
    loadSongFileById(gMainLoopWorkerId, 2);
    sndVolume(0x7F, 0x32, 0xFE);
    sndVolume(0x78, 0x32, 0xFD);
    gIntroCrawlEchoConfig.ringBufferMs = 0xA0;
    gIntroCrawlEchoConfig.tapCount = 1;
    gIntroCrawlEchoConfig.tapGain[0] = 0x78;
    gIntroCrawlEchoConfig.feedback = 0x32;
    gIntroCrawlEchoConfig.filterCoef[0] = 0x51E;
    gIntroCrawlEchoConfig.filterCoef[1] = 0xF5C;
    gIntroCrawlEchoConfig.tapDelayMs[0] = 0xA0;
    gIntroCrawlEchoConfig.filterCoef[2] = 0x1999;
    gIntroCrawlEchoConfig.filterEnabled = 1;
    gIntroCrawlEchoConfig.filterCoef[3] = 0x800;
    setEchoConfigIfSynthActive(&gIntroCrawlEchoConfig);
    gIntroCrawlSongHandle = sndSeqPlay(2, 2, findLoadedSongFile(2), 0);
    m = NULL;
    for (i = 0; i < gPostIntroCrawlNumCraft[crawlId]; i++) {
        pos = &gPostIntroCrawlCraft[i].pos;
        m = setIntroCrawlListenerMtxInline(0.0f);
        name = gPostIntroCrawlCraftObjectNames[crawlId][i];
        if (name == NULL) {
            break;
        }
        switch (name[0]) {
        case 'a':
            sndAddEmitter(&gPostIntroCrawlCraft[i].emitter, (struct SndFVector *)pos, (struct SndFVector *)vel, 10.0f, 0.3f, 15, 15, 0, 0);
            gPostIntroCrawlCraft[i].maxVolume = 0x78;
            break;
        case 'x':
            sndAddEmitter(&gPostIntroCrawlCraft[i].emitter, (struct SndFVector *)pos, (struct SndFVector *)vel, 10.0f, 0.5f, 15, 0xE, 0, 0);
            gPostIntroCrawlCraft[i].maxVolume = 0x78;
            break;
        case 's':
            sndAddEmitter(&gPostIntroCrawlCraft[i].emitter, (struct SndFVector *)pos, (struct SndFVector *)vel, 10.0f, 0.0f, 15, 0x13, 0x78, 0);
            gPostIntroCrawlCraft[i].maxVolume = 0x5A;
            break;
        case 'v':
            sndAddEmitter(&gPostIntroCrawlCraft[i].emitter, (struct SndFVector *)pos, (struct SndFVector *)vel, 10.0f, 0.3f, 15, 0x12, 0x78, 0);
            gPostIntroCrawlCraft[i].maxVolume = 0x64;
            break;
        case 'y':
            sndAddEmitter(&gPostIntroCrawlCraft[i].emitter, (struct SndFVector *)pos, (struct SndFVector *)vel, 10.0f, 0.3f, 15, 0x11, 0x78, 0);
            gPostIntroCrawlCraft[i].maxVolume = 0x64;
            break;
        case 't':
            sndAddEmitterEx(&gPostIntroCrawlCraft[i].emitter, (struct SndFVector *)pos, (struct SndFVector *)vel, 21.0f, 0.6f, 15, 7, 1, 0x7F, 0x28);
            gPostIntroCrawlCraft[i].maxVolume = 0x7F;
            break;
        case 'f':
            sndAddEmitter(&gPostIntroCrawlCraft[i].emitter, (struct SndFVector *)pos, (struct SndFVector *)vel, 12.0f, 0.6f, 15, 0x2E, 0x78, 0);
            gPostIntroCrawlCraft[i].maxVolume = 0x78;
            break;
        case 'k':
            sndAddEmitter(&gPostIntroCrawlCraft[i].emitter, (struct SndFVector *)pos, (struct SndFVector *)vel, 10.0f, 0.7f, 15, 0x6F, 0x5A, 0);
            gPostIntroCrawlCraft[i].maxVolume = 0x6E;
            break;
        }
    }
    /* Original game bug, kept to match. The original does not test this: with a craft count of zero it reads the matrix through the NULL m.
     * The target (beqz at 800CAEC4 with m = 0 in the delay slot, branching to the reads at 800CB23C) has the same
     * path. The counts in gPostIntroCrawlNumCraft are all non-zero. */
    v1[0] = m[9];
    v1[1] = m[10];
    v1[2] = m[11];
    v2[0] = m[2];
    v2[1] = m[5];
    v2[2] = m[8];
    v3[0] = -m[1];
    v3[1] = -m[4];
    v3[2] = -m[7];
    sndAddListener(&gIntroCrawlListener, v1, v2, v2, v3, 2.0f, 2.0f, 50.0f, 0, 0x7F);
}

void updateIntroCrawlAudio(f32 dt, f32 spin, u8 crawlId) {
    MvVec3 pos;
    f32 up[3];
    f32 fw[3];
    MvVec3 vel;
    MvVec3 d;
    f32 *m;
    u16 i;

    gIntroCrawlCraftVolumeRamp = (spin != 0.0f) ? gIntroCrawlCraftVolumeRamp + dt / 5.0f : 0.0f;
    if (1.0f <= gIntroCrawlCraftVolumeRamp) {
        gIntroCrawlCraftVolumeRamp = 1.0f;
    }
    m = setIntroCrawlListenerMtxInline(spin);
    pos.s.x = m[9];
    pos.s.y = m[10];
    pos.s.z = m[11];
    if (0.0f < dt) {
        vel.s.x = (pos.s.x - gIntroCrawlListenerPrevPos.x) / dt;
        vel.s.y = (pos.s.y - gIntroCrawlListenerPrevPos.y) / dt;
        vel.s.z = (pos.s.z - gIntroCrawlListenerPrevPos.z) / dt;
    } else {
        vel.s.x = vel.s.y = vel.s.z = 0.0f;
    }
    gIntroCrawlListenerPrevPos = pos.s;
    up[0] = m[2];
    up[1] = m[5];
    up[2] = m[8];
    fw[0] = -m[1];
    fw[1] = -m[4];
    fw[2] = -m[7];
    sndUpdateListener(&gIntroCrawlListener, pos.v, vel.v, up, fw, 0x7F);
    for (i = 0; i < gPostIntroCrawlNumCraft[crawlId]; i++) {
        MvVec3 *a = &gPostIntroCrawlCraft[i].pos;
        MvVec3 *b = &gPostIntroCrawlCraft[i].prevPos;

        d.s.x = a->s.x - b->s.x;
        d.s.y = a->s.y - b->s.y;
        d.s.z = a->s.z - b->s.z;
        gPostIntroCrawlCraft[i].prevPos = gPostIntroCrawlCraft[i].pos;
        sndUpdateEmitter(&gPostIntroCrawlCraft[i].emitter, (struct SndFVector *)a->v, (struct SndFVector *)d.v,
                                  (u8)(u32)(gPostIntroCrawlCraft[i].maxVolume * gIntroCrawlCraftVolumeRamp));
    }
}


void loadIntroCrawlModels(u8 crawlId) {
    char name[0x40];
    f32 color[3];
    struct UnkModelViewerModel *m;
    struct UnkModelViewerModel *logo;
    struct UnkModelViewerDatXform *x;
    f32 (*mtx)[3];
    u16 i;

    gIntroCrawlModels[0].name = "+starwars";
    gIntroCrawlModels[1].name = "-starwars_logo";
    for (i = 0; i < 2; i++) {
        m = &gIntroCrawlModels[i];
        m->mesh = instantiateHobObjectByName((char *)extractTextBeforeFmtChar(m->name));
        if (i == 1) {
            color[0] = introCrawlYellowColor[0] * 0.00390625f;
            color[1] = introCrawlYellowColor[1] * 0.00390625f;
            color[2] = introCrawlYellowColor[2] * 0.00390625f;
            logo = &gIntroCrawlModels[1]; // needed to match: hoisted into s8 as base + 0x30
            applyMeshdef1AnimColors(logo->mesh->object_entry->meshdef0->inner.meshdef1_pointer,
                                    color);
        }
        x = getDatItemByName(gIntroCrawlDat, m->name + 1);
        m->datItem = x;
        m->pos = x->pos;
        m->rot = x->rot;
        m->scale = x->scale;
        mtx = m->mesh->meshdef0[0].mtx;
        buildScaleMat34(mtx, m->scale.x, m->scale.y, m->scale.z);
        rotateMat34X(mtx, m->rot.x);
        rotateMat34Y(mtx, m->rot.y);
        rotateMat34Z(mtx, m->rot.z);
        translateMat34(mtx, m->pos.x, m->pos.y, m->pos.z);
    }
    setMeshInstanceFlags(gIntroCrawlModels[0].mesh, NULL, 0x60000, 0);
    setMeshInstanceFlags(gIntroCrawlModels[1].mesh, NULL, 0x60000, 0);
    for (i = 0; i < 4; i++) {
        if (gPostIntroCrawlHobFiles[crawlId][i] == NULL) {
            break;
        }
        load_hmt_and_hob(gPostIntroCrawlHobFiles[crawlId][i], NULL, 1, 0x10000);
    }
    for (i = 0; i < gPostIntroCrawlNumCraft[crawlId]; i++) {
        gPostIntroCrawlCraft[i].mesh = instantiateHobObjectByName((char *)gPostIntroCrawlCraftObjectNames[crawlId][i]);
        gPostIntroCrawlCraft[i].mesh->lodDistances = (void *)gIntroCrawlCraftLodDistances;
        gPostIntroCrawlCraft[i].routeT = i * -0.05f;
        gPostIntroCrawlCraft[i].modelInstance = allocAndSetupModelInstance(gPostIntroCrawlCraft[i].mesh);
        sprintf(name, "route_%d", i % 3);
        x = findDatItemInTableByName(gIntroCrawlDat, gPostIntroCrawlCraft[i].route, name);
        gPostIntroCrawlCraft[i].routeStart = x->pos;
        setupActorAnchorTransformType1(gPostIntroCrawlCraft[i].route, &gPostIntroCrawlCraft[i].routeStart,
                                       &gPostIntroCrawlCraft[i].pos,
                                       (struct UnkAnchorTransform *)gPostIntroCrawlCraft[i].rot, 0.0f);
        gPostIntroCrawlCraft[i].prevPos.s.x = 0.0f;
        gPostIntroCrawlCraft[i].prevPos.s.y = 0.0f;
        gPostIntroCrawlCraft[i].prevPos.s.z = 0.0f;
    }
}

/* gGameSettings.vehicleId; the assembly uses a separate symbol for this byte. */

void selectPostCrawlCraft(u8 crawlId) {
    u8 i;
    char *objectName;
    char *hobFile;

    switch (gGameSettings.vehicleId) {
    case CRAFT_XWING:
        hobFile = "pl_crafts/xwing";
        objectName = "xwing";
        break;
    case CRAFT_YWING:
        hobFile = "pl_crafts/ywing";
        objectName = "ywing";
        break;
    case CRAFT_AWING:
        hobFile = "pl_crafts/awing";
        objectName = "awing";
        break;
    case CRAFT_VWING:
        hobFile = "pl_crafts/vwing";
        objectName = "vwing";
        break;
    case CRAFT_SNOWSPEEDER:
        hobFile = "pl_crafts/snowspeeder";
        objectName = "snowspeeder";
        break;
    case CRAFT_FALCON:
        hobFile = "pl_crafts/falcon";
        objectName = "falcon";
        break;
    case CRAFT_TIEINTER:
        hobFile = "imp_stuff/tieinter";
        objectName = "tie_inter";
        break;
    case CRAFT_T16:
        hobFile = "pl_crafts/t16";
        objectName = "t16";
        break;
    case CRAFT_KOELSCH:
        hobFile = "pl_crafts/koelsch";
        objectName = "koelsch";
        break;
    default:
        return;
    }
    gPostIntroCrawlCraftObjectNames[crawlId][0] = objectName;
    for (i = 0; i < 4; i++) {
        if (gPostIntroCrawlHobFiles[crawlId][i] == NULL) {
            gPostIntroCrawlHobFiles[crawlId][i] = hobFile;
            break;
        }
        if (rs_strcmp((char *)gPostIntroCrawlHobFiles[crawlId][i], (char *)hobFile) == 0) {
            break;
        }
    }
}

void rs_free(void *);

void shutdownIntroCrawl(void) {
    rs_free(gIntroCrawlDat);
    clearFontGlyphTables(3);
    rs_free(gIntroCrawlOverlayUiTable);
    rs_free(gIntroCrawlUiTable);
}

struct UnkMeshListOwner {
    u8 pad00[offsetof(struct meshdef0_inner, meshdef1_pointer)];
    struct meshdef1 *lines;
};


void releaseMeshLinkedList(struct UnkMeshListOwner *page) {
    struct meshdef1 *node;

    for (node = page->lines; node != NULL; node = node->next_meshdef1_pointer) {
        enqueueMeshForDeferredRelease(node);
    }
}

struct UnkModelViewerMesh {
    struct UnkModelViewerMesh *next;
    u8 pad04[offsetof(struct UnkTextMesh, verts) - sizeof(void *)];
    void *verts;
};

struct UnkModelViewer {
    u8 pad00[offsetof(struct meshdef0_inner, meshdef1_pointer)];
    struct UnkModelViewerMesh *lines;
};


void freeIntroCrawlTextMesh(struct UnkModelViewer *page) {
    struct UnkModelViewerMesh *next = page->lines;
    struct UnkModelViewerMesh *node;

    while (next != NULL) {
        node = next;
        next = node->next;
        if (node->verts != NULL) {
            rs_free(node->verts);
        }
        rs_free(node);
    }
    rs_free(gIntroCrawlGlyphFaces);
}

void releaseIntroCrawlModels(u8 crawlId) {
    u8 i;

    for (i = 0; i < 2; i++) {
        if (gIntroCrawlModels[i].mesh != NULL) {
            releaseMeshInstance(gIntroCrawlModels[i].mesh);
        }
    }
    for (i = 0; i < gPostIntroCrawlNumCraft[crawlId]; i++) {
        releaseMeshInstance(gPostIntroCrawlCraft[i].mesh);
    }
}

Mat4x3 *setIntroCrawlListenerMtx(f32 y) {
    buildScaleMat34(gIntroCrawlListenerMtx, 0.625f, 0.625f, 1.0f);
    translateMat34(gIntroCrawlListenerMtx, 0.0f, y, 0.0f);
    mat3x3InverseInto(gIntroCrawlCameraSetup.invMtx, gIntroCrawlListenerMtx);
    return &gIntroCrawlListenerMtx;
}

void runMusyXTaskWrapper(u8 crawlId UNUSED) {
    runMusyXTaskLocked();
}

struct UnkCrawlNode {
    struct UnkCrawlNode *next;
    struct UnkCrawlNode *prev;
};

struct UnkCrawlLists {
    u8 pad00[offsetof(struct meshdef0_inner, meshdef1_pointer)];
    struct UnkCrawlNode *meshList;
    u8 pad14[offsetof(struct meshdef1, facegroup_pointer) - offsetof(struct meshdef0_inner, meshdef1_pointer) - sizeof(void *)];
    struct UnkCrawlNode *faceGroupList;
};

void appendFaceGroupToList(struct UnkCrawlLists *owner, struct UnkCrawlNode *newNode) {
    struct UnkCrawlNode *node;

    if (owner->faceGroupList == NULL) {
        owner->faceGroupList = newNode;
        return;
    }
    node = owner->faceGroupList;
    while (node->next != NULL) {
        node = node->next;
    }
    node->next = newNode;
    newNode->prev = node;
}

void appendMeshdef1ToList(struct UnkCrawlLists *owner, struct UnkCrawlNode *newNode) {
    struct UnkCrawlNode *node;

    if (owner->meshList == NULL) {
        owner->meshList = newNode;
        return;
    }
    node = owner->meshList;
    while (node->next != NULL) {
        node = node->next;
    }
    node->next = newNode;
    newNode->prev = node;
}

// DO NOT DELETE ME I AM REQUIRED FOR MATCHING
const u32 rodata_junk_intro_crawl_handling[] = {
    0x000520C0,
    0x00832021,
};
