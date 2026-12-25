#include "main/mesh_objects.c"
#include "layout_check.h"

RS64_SAME_FIELD(struct MeshInstance, object_entry, struct UnkModelChildOwner, objectEntry);

RS64_SAME_FIELD(struct MeshInstance, object_entry, struct UnkNameTreeOwner, objectEntry);

RS64_SAME_FIELD(struct SceneViewCamera, scene, struct UnkRenderCtx, head);
RS64_SAME_FIELD(struct SceneViewCamera, farPlane, struct UnkRenderCtx, farDistance);

RS64_SAME_FIELD(struct meshdef0, inner.next_meshdef0_pointer, struct meshdef0_inner, next_meshdef0_pointer);
RS64_SAME_FIELD(struct meshdef0, inner.prev_meshdef0_pointer, struct meshdef0_inner, prev_meshdef0_pointer);
RS64_SAME_FIELD(struct meshdef0, inner.parent, struct meshdef0_inner, parent);
RS64_SAME_FIELD(struct meshdef0, inner.firstChild, struct meshdef0_inner, firstChild);
RS64_SAME_FIELD(struct meshdef0, inner.meshdef1_pointer, struct meshdef0_inner, meshdef1_pointer);
RS64_SAME_FIELD(struct meshdef0, inner.two_floats, struct meshdef0_inner, two_floats);
RS64_SAME_FIELD(struct meshdef0, inner.mtx, struct meshdef0_inner, mtx);

RS64_SAME_FIELD(struct object_entry, meshdef0_prelude_offset, struct UnkHmtOwnerInner, meshdef0Prelude);
RS64_PLACE_INSIDE(struct object_entry, offs.lod_scan, 0x10, struct UnkHmtOwnerInner, nodeNames);

RS64_SAME_FIELD(struct object_entry, offs.hdr.namedEntryTables[1], struct UnkModelChildOwnerInner, namedMeshes);

RS64_SAME_FIELD(struct object_entry, offs.hdr.namedEntryTables[2], struct UnkNameTreeOwnerInner, attachPoints);
