#include "menu_overlay/menu_screens.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct meshdef1, facegroup_pointer, struct EnvMapMesh, list);
RS64_SAME_PLACE(struct meshdef1, vertex_pointers, struct EnvMapMesh, verts);

RS64_SAME_FIELD(struct MenuCameraSetup, scene, struct MenuRenderList, head);
RS64_SAME_FIELD(struct MenuCameraSetup, lights, struct MenuRenderList, lights);

RS64_SAME_FIELD(struct MeshInstance, object_entry, struct MenuModelObject, object_entry);
RS64_SAME_FIELD(struct MeshInstance, lodDistances, struct MenuModelObject, lodDistances);
RS64_SAME_FIELD(struct MeshInstance, flags, struct MenuModelObject, flags);
RS64_SAME_FIELD(struct MeshInstance, currentLod, struct MenuModelObject, currentLod);
RS64_SAME_FIELD(struct MeshInstance, id, struct MenuModelObject, id);
RS64_SAME_PLACE(struct MeshInstance, meshdef0, struct MenuModelObject, link);

RS64_SAME_FIELD(struct SceneViewCamera, scene, struct MenuCameraSetup, scene);
RS64_SAME_FIELD(struct SceneViewCamera, lights, struct MenuCameraSetup, lights);
RS64_SAME_FIELD(struct SceneViewCamera, lateList, struct MenuCameraSetup, late);
RS64_SAME_FIELD(struct SceneViewCamera, earlyList, struct MenuCameraSetup, early);
RS64_SAME_FIELD(struct SceneViewCamera, width, struct MenuCameraSetup, width);
RS64_SAME_FIELD(struct SceneViewCamera, height, struct MenuCameraSetup, height);
RS64_SAME_FIELD(struct SceneViewCamera, centerX, struct MenuCameraSetup, centerX);
RS64_SAME_FIELD(struct SceneViewCamera, centerY, struct MenuCameraSetup, centerY);
RS64_SAME_FIELD(struct SceneViewCamera, fov, struct MenuCameraSetup, fov);
RS64_SAME_FIELD(struct SceneViewCamera, nearPlane, struct MenuCameraSetup, nearPlane);
RS64_SAME_FIELD(struct SceneViewCamera, farPlane, struct MenuCameraSetup, farPlane);
RS64_SAME_FIELD(struct SceneViewCamera, mtx, struct MenuCameraSetup, mtx);

RS64_SAME_FIELD(struct ScreenWipe, progress, struct ScreenWipeHandle, progress);
RS64_SAME_FIELD(struct ScreenWipe, oldImage, struct ScreenWipeHandle, oldImage);
RS64_SAME_FIELD(struct ScreenWipe, newImage, struct ScreenWipeHandle, newImage);
RS64_SAME_FIELD(struct ScreenWipe, direction, struct ScreenWipeHandle, direction);
RS64_SAME_FIELD(struct ScreenWipe, lastColumn, struct ScreenWipeHandle, lastColumn);

RS64_SAME_FIELD(struct ScreenWipe, progress, struct ScreenWipeState, progress);
RS64_SAME_FIELD(struct ScreenWipe, oldImage, struct ScreenWipeState, oldImage);
RS64_SAME_FIELD(struct ScreenWipe, newImage, struct ScreenWipeState, newImage);
RS64_SAME_FIELD(struct ScreenWipe, direction, struct ScreenWipeState, direction);
RS64_SAME_FIELD(struct ScreenWipe, lastColumn, struct ScreenWipeState, lastColumn);

RS64_SAME_FIELD(struct ScreenWipeHandle, progress, struct ScreenWipeState, progress);
RS64_SAME_FIELD(struct ScreenWipeHandle, oldImage, struct ScreenWipeState, oldImage);
RS64_SAME_FIELD(struct ScreenWipeHandle, newImage, struct ScreenWipeState, newImage);
RS64_SAME_FIELD(struct ScreenWipeHandle, direction, struct ScreenWipeState, direction);
RS64_SAME_FIELD(struct ScreenWipeHandle, lastColumn, struct ScreenWipeState, lastColumn);

RS64_SAME_PLACE(struct meshdef0_inner, next_meshdef0_pointer, struct LetterWheel, link);
RS64_SAME_FIELD(struct meshdef0_inner, parent, struct LetterWheel, parent0);
RS64_SAME_FIELD(struct meshdef0_inner, firstChild, struct LetterWheel, firstChild0);
RS64_SAME_FIELD(struct meshdef0_inner, meshdef1_pointer, struct LetterWheel, mesh0);
RS64_SAME_FIELD(struct meshdef0_inner, two_floats, struct LetterWheel, twoFloats0);
RS64_SAME_FIELD(struct meshdef0_inner, mtx, struct LetterWheel, mat0);

RS64_SAME_FIELD(struct meshdef0_inner, next_meshdef0_pointer, struct MenuListNode, next);
RS64_SAME_FIELD(struct meshdef0_inner, prev_meshdef0_pointer, struct MenuListNode, prev);
RS64_SAME_FIELD(struct meshdef0_inner, parent, struct MenuListNode, parent);
RS64_SAME_FIELD(struct meshdef0_inner, firstChild, struct MenuListNode, child);
RS64_SAME_FIELD(struct meshdef0_inner, meshdef1_pointer, struct MenuListNode, mesh);
RS64_SAME_PLACE(struct meshdef0_inner, two_floats, struct MenuListNode, unk14);
RS64_PLACE_INSIDE(struct meshdef0_inner, two_floats, 0x4, struct MenuListNode, unk18);
RS64_SAME_FIELD(struct meshdef0_inner, mtx, struct MenuListNode, matrix);

RS64_SAME_FIELD(struct meshdef0_inner, next_meshdef0_pointer, struct MenuRenderLink, next);
RS64_SAME_FIELD(struct meshdef0_inner, prev_meshdef0_pointer, struct MenuRenderLink, prev);
