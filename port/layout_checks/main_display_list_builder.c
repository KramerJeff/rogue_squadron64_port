#include "main/display_list_builder.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct CameraSetup, lights, struct SceneRenderCtx, lights);
RS64_SAME_FIELD(struct CameraSetup, mtx, struct SceneRenderCtx, mtx);

RS64_SAME_FIELD(struct DepthDrawEntry, next, struct TextDlRef, next);
RS64_SAME_FIELD(struct DepthDrawEntry, dl, struct TextDlRef, dl);

RS64_SAME_FIELD(struct FaceBucketNode, next, struct GlyphBucketNode, next);
RS64_SAME_PLACE(struct FaceBucketNode, face, struct GlyphBucketNode, col);

RS64_SAME_FIELD(struct FaceBucketNode, next, struct SpriteFaceNode, next);
RS64_SAME_FIELD(struct FaceBucketNode, face, struct SpriteFaceNode, face);

RS64_SAME_FIELD(struct FaceBucketNode, next, struct TexFaceNode, next);
RS64_SAME_FIELD(struct FaceBucketNode, face, struct TexFaceNode, face);

RS64_SAME_FIELD(struct FaceMeshCtx, flags, struct SceneMeshNode, flags);
RS64_SAME_FIELD(struct FaceMeshCtx, flags2, struct SceneMeshNode, flags2);

RS64_SAME_FIELD(struct LitMesh, flags, struct SceneMeshNode, flags);
RS64_SAME_FIELD(struct LitMesh, lights, struct SceneMeshNode, lights);
RS64_SAME_FIELD(struct LitMesh, groups, struct SceneMeshNode, mats);

RS64_SAME_FIELD(struct MeshdefDL, flags, struct SceneMeshNode, flags);
RS64_SAME_FIELD(struct MeshdefDL, flags2, struct SceneMeshNode, flags2);
RS64_SAME_FIELD(struct MeshdefDL, a, struct SceneMeshNode, a);
RS64_SAME_FIELD(struct MeshdefDL, b, struct SceneMeshNode, vtx);
RS64_SAME_FIELD(struct MeshdefDL, c, struct SceneMeshNode, col);
RS64_SAME_FIELD(struct MeshdefDL, d, struct SceneMeshNode, faces);
RS64_SAME_FIELD(struct MeshdefDL, e, struct SceneMeshNode, e);

RS64_SAME_FIELD(struct meshdef1, flags, struct MeshdefDL, flags);
RS64_SAME_FIELD(struct meshdef1, unk2C, struct MeshdefDL, flags2);

RS64_SAME_PLACE(struct OrientedFace, pos, struct SpriteFace, vtx);
RS64_SAME_FIELD(struct OrientedFace, flags, struct SpriteFace, flags);
RS64_SAME_FIELD(struct OrientedFace, width, struct SpriteFace, width);
RS64_SAME_FIELD(struct OrientedFace, height, struct SpriteFace, height);
RS64_SAME_FIELD(struct OrientedFace, rgba, struct SpriteFace, rgba);

RS64_SAME_FIELD(struct SceneMeshNode, mats, struct SortFaceList, head);

RS64_SAME_FIELD(struct SceneMeshNode, flags, struct UnlitMesh, flags);
RS64_SAME_FIELD(struct SceneMeshNode, mats, struct UnlitMesh, mats);
RS64_SAME_FIELD(struct SceneMeshNode, frame, struct UnlitMesh, frame);
RS64_SAME_FIELD(struct SceneMeshNode, faces, struct UnlitMesh, dl);

RS64_SAME_FIELD(struct meshdef1, next_meshdef1_pointer, struct SceneMeshNode, next);
RS64_SAME_FIELD(struct meshdef1, sourceMesh, struct SceneMeshNode, lod);
RS64_SAME_FIELD(struct meshdef1, flags, struct SceneMeshNode, flags);
RS64_SAME_FIELD(struct meshdef1, unk10, struct SceneMeshNode, lights);
RS64_SAME_FIELD(struct meshdef1, some_float, struct SceneMeshNode, lodDist);
RS64_SAME_FIELD(struct meshdef1, facegroup_pointer, struct SceneMeshNode, mats);
RS64_SAME_FIELD(struct meshdef1, unk2C, struct SceneMeshNode, flags2);
RS64_SAME_FIELD(struct meshdef1, unk30, struct SceneMeshNode, frame);
RS64_SAME_PLACE(struct meshdef1, unk34, struct SceneMeshNode, dlA);

RS64_SAME_FIELD(struct meshdef1, unk2C, struct UnkStructPair2C30, flags2);
RS64_SAME_FIELD(struct meshdef1, unk30, struct UnkStructPair2C30, frame);
