#include "cinematic_overlay/cutscene_player.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct CinematicBackdrop, elem, struct CinematicBackdropView, elem);

RS64_SAME_FIELD(struct CinematicBackdropElem, alpha, struct ui_element_mk2, rgba.a);

RS64_SAME_FIELD(struct CinematicLoopCtx, head, struct CinematicRenderCtx, drawList);

RS64_SAME_FIELD(struct CinematicLoopCtx, head, struct CinematicViewSetup, scene);

RS64_SAME_FIELD(struct CraftShadow, lightShift, struct CutsceneShadowView, lightShift);
RS64_SAME_FIELD(struct CraftShadow, fadeHeight, struct CutsceneShadowView, fadeHeight);

RS64_SAME_FIELD(struct meshdef0_inner, parent, struct CutsceneHobNode, next);
RS64_SAME_FIELD(struct meshdef0_inner, mtx, struct CutsceneHobNode, mtx);

RS64_SAME_FIELD(struct MeshInstance, object_entry, struct CutsceneMeshInst, top);

RS64_SAME_FIELD(struct meshdef0_inner, next_meshdef0_pointer, struct CutsceneSceneNode, next);
RS64_SAME_FIELD(struct meshdef0_inner, prev_meshdef0_pointer, struct CutsceneSceneNode, prev);
RS64_SAME_FIELD(struct meshdef0_inner, parent, struct CutsceneSceneNode, parent);
RS64_SAME_FIELD(struct meshdef0_inner, firstChild, struct CutsceneSceneNode, child);

RS64_SAME_FIELD(struct meshdef1, facegroup_pointer, struct EnvMapMesh, list);
RS64_SAME_PLACE(struct meshdef1, vertex_pointers, struct EnvMapMesh, verts);

RS64_SAME_FIELD(struct MeshInstance, object_entry, struct CutsceneDebrisModel, name);

RS64_SAME_FIELD(struct MeshInstance, lodDistances, struct CutsceneHobView, lodDistances);

RS64_SAME_FIELD(struct SceneViewCamera, scene, struct CinematicRenderCtx, drawList);
RS64_SAME_FIELD(struct SceneViewCamera, lights, struct CinematicRenderCtx, lights);
RS64_SAME_FIELD(struct SceneViewCamera, lateList, struct CinematicRenderCtx, overlayObjects);
RS64_SAME_FIELD(struct SceneViewCamera, earlyList, struct CinematicRenderCtx, backdropObjects);
RS64_SAME_FIELD(struct SceneViewCamera, nearPlane, struct CinematicRenderCtx, nearZ);
RS64_SAME_FIELD(struct SceneViewCamera, farPlane, struct CinematicRenderCtx, farZ);

RS64_SAME_FIELD(struct meshdef0_inner, next_meshdef0_pointer, struct CinematicListNode, next);
RS64_SAME_FIELD(struct meshdef0_inner, prev_meshdef0_pointer, struct CinematicListNode, prev);
RS64_SAME_FIELD(struct meshdef0_inner, parent, struct CinematicListNode, parent);
RS64_SAME_FIELD(struct meshdef0_inner, firstChild, struct CinematicListNode, child);
RS64_SAME_FIELD(struct meshdef0_inner, meshdef1_pointer, struct CinematicListNode, mesh);
RS64_SAME_PLACE(struct meshdef0_inner, two_floats, struct CinematicListNode, unk14);
RS64_PLACE_INSIDE(struct meshdef0_inner, two_floats, 0x4, struct CinematicListNode, unk18);
RS64_SAME_FIELD(struct meshdef0_inner, mtx, struct CinematicListNode, matrix);

RS64_SAME_FIELD(struct ui_element, rgba.a, struct CinematicBackdropElem, alpha);
