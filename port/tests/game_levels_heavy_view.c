#include "main/heavy_mech_effects.c"

_Static_assert(offsetof(HmNode, parent) == offsetof(struct meshdef0_inner, parent), "heavy mech node parent");
_Static_assert(offsetof(HmNode, m) == offsetof(struct meshdef0_inner, mtx), "heavy mech node matrix");
_Static_assert(offsetof(struct MeshParentNode, parent) == offsetof(struct meshdef0_inner, parent), "chain node parent");
_Static_assert(offsetof(struct MeshParentNode, mtx) == offsetof(struct meshdef0_inner, mtx), "chain node matrix");
