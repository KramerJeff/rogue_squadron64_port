#include "mission_overlay/music_zones.c"

void rs64t_music_zone_fields(const u8 *item, u32 *out) {
    const TcSrc *src = (const TcSrc *)item;
    out[0] = (u16)src->enterSong;
    out[1] = (u16)src->h42;
    out[2] = (u16)src->h46;
    out[3] = (u16)src->exitSong;
    out[4] = (u8)src->b77;
    out[5] = (u8)src->b97;
    out[6] = (u8)src->b9B;
    out[7] = (u8)src->b9F;
}

struct LevelDat gLevelDat;
u16 gNpcCategoryHeads[0x20];

int rs64t_music_zone_box(u32 *item, u32 *list, u32 *file, f32 *box, void **frame) {
    static struct NpcContext npc;
    static u8 block[0x100];
    __builtin_memset(&gLevelDat, 0, sizeof(gLevelDat));
    gLevelDat.file = (struct dat_file_header *)file;
    file[0x34 / 4] = (u32)(uintptr_t)list;
    npc.ctx = (void *)block;
    musicZoneNpcHandler(&npc, 1, item);
    box[0] = ((CmData *)block)->boxMinX;
    box[1] = ((CmData *)block)->boxMinZ;
    box[2] = ((CmData *)block)->boxMaxX;
    box[3] = ((CmData *)block)->boxMaxZ;
    *frame = (void *)npc.frame;
    return (void *)npc.frame == (void *)&((CmData *)block)->x;
}
