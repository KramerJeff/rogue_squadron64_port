#ifndef SNG_H
#define SNG_H

#include "PR/ultratypes.h"
#include "common_types.h"

struct SNG_unk00_type {
    u32 time;        /* 0x0 */
    u8  prgChange;   /* 0x4 */
    u8  velocity;    /* 0x5 */
    u16 pad6;        /* 0x6 */
    s16 pattern;     /* 0x8 might be u16? */
    u8  transpose;   /* 0xA */
    u8  velocityAdd; /* 0xB */
}; // size 0xC

struct SNG_unk04_unkC_type {
    u32 time;     /* 0x0 */
    u16 length;   /* 0x4 */
    u8  key;      /* 0x6 */
    u8  velocity; /* 0x7 */
}; // size 0x8;

struct SNG_unk04_type {
    u32 headerLen;                 /* 0x0 */
    u32 pitchBend;                 /* 0x4 */
    u32 modulation;                /* 0x8 */
    // The array size here is artificial
    // In reality there is an unpredictable/unknowable(?) amount of entries
    // The array ends when there's an entry with both key and velocity set to 0xFF
    struct SNG_unk04_unkC_type *noteData[1]; /* 0xC */
}; // size variable

struct SNG_unk0C_type {
    u32 time; /* 0x0 */
    u32 bpm;  /* 0x4 */
}; // size 0x8

struct SeqTrack {
    struct SNG_unk00_type *base; /* 0x00 */
    struct SNG_unk00_type *addr; /* 0x04 */
    u32 timeLow;                 /* 0x08 */
    u32 timeHigh;                /* 0x0C */
}; // size 0x10

struct SeqNote {
    struct SeqNote *next; /* 0x00 */
    struct SeqNote *prev; /* 0x04 */
    s32 id;               /* 0x08 */
    s32 endTime;          /* 0x0C */
    s32 timeLow;          /* 0x10 */
    s32 timeHigh;         /* 0x14 */
}; // size 0x18

struct SeqPattern {
    u32 timeLow;                       /* 0x00 0x568 */
    u32 timeHigh;                      /* 0x04 0x56C */
    struct SNG_unk04_unkC_type *addr;  /* 0x08 0x570 */
    UNIDENTIFIED_TYPE *pitchBendAddr;  /* 0x0C 0x574 same type as struct SNG_unk04_type pitchBend */
    UNIDENTIFIED_TYPE *modulationAddr; /* 0x10 0x578 same type as struct SNG_unk04_type modulation */
    u16 pitchBendValue;                /* 0x14 0x57C */
    u16 modulationValue;               /* 0x16 0x57E */
    u32 pitchBendTime;                 /* 0x18 0x580 */
    u32 modulationTime;                /* 0x1C 0x584 */
    u8  midi;                          /* 0x20 0x588 */
    u8  velocityAdd;                   /* 0x21 0x589 */
    u8  transpose;                     /* 0x22 0x58A */
    u8  trackId;                       /* 0x23 0x58B */
}; // size 0x24

struct SNG_file_header {
    u32 tTab;                      /* 0x00 */
    u32 pTab;                      /* 0x04 */
    u32 tmTab;                     /* 0x08 */
    u32 mTrack;                    /* 0x0C */
    u32 info;                      /* 0x10 */
    u32 loopPoint;                 /* 0x14 */
};

// A song's instrument bank: its program table and the program -> table entry map (0xFF unmapped).
struct SongBank {
    u8 *tbl;      /* 0x00 */
    u8 map[0x80]; /* 0x04 */
}; // size 0x84

// MusyX SND_CROSSFADE: fade song seqId1 out over time1 and song seqId2 (CONTINUE, flag 2) or a new song
// gid2/sid2/arr2 in over time2. flags: 1 pause old, 2 continue, 4 sync (at the 0x68 pattern event),
// 8 pause new, 0x10 trackMute, 0x20 speed, 0x40 mute old, 0x80 mute new.
struct SongCmd {
    s32 seqId1;   /* 0x00 */
    u16 time1;    /* 0x04 */
    u16 pad06;    /* 0x06 */
    s32 seqId2;   /* 0x08 */
    u16 time2;    /* 0x0C */
    u16 pad0E;    /* 0x0E */
    struct SNG_file_header *arr2; /* 0x10: song file */
    u16 gid2;     /* 0x14 */
    u16 sid2;     /* 0x16 */
    u8 vol2;      /* 0x18 */
    u8 pad19[3];  /* 0x19 */
    s32 trackMute0; /* 0x1C */
    s32 trackMute1; /* 0x20 */
    u16 speed2;   /* 0x24 */
    u8 flags;     /* 0x26 */
    u8 pad27;     /* 0x27 */
}; // size 0x28, also kept at SeqInstance+0xEC8

struct SeqInstance {
    u32 publicId;                      /* 0x000 */
    struct SongBank banks[2];          /* 0x004 */
    struct SNG_file_header *SNG_file;  /* 0x10C */
    u32 trackMute[2];                  /* 0x110 */
    s32 tickFrac;                      /* 0x118 */
    s32 tickStep;                      /* 0x11C */
    s32 halfTickStep;                  /* 0x120 */
    u32 bpm;                           /* 0x124 */
    struct SeqTrack track[0x40];       /* 0x128 */
    u8  trackVolGroup[0x040];          /* 0x528 */
    struct SeqPattern pattern[0x40];   /* 0x568 */
    struct SNG_unk0C_type *mTrackBase; /* 0xE68 */
    struct SNG_unk0C_type *mTrackAddr; /* 0xE6C */
    u32 timeLow;                       /* 0xE70 */
    u32 timeHigh;                      /* 0xE74 */
    struct SeqNote *noteLists[2];      /* 0xE78 two event lists */
    u32 channelProgram[0x10];          /* 0xE80 per-channel program word, -1 when unset */
    u8  playing;                       /* 0xEC0 */
    u8  isFree;                        /* 0xEC1 */
    u16 speed;                         /* 0xEC2 */
    u8  defVGroup;                     /* 0xEC4 */
    u8  loopDisable;                   /* 0xEC5 */
    u16 loopCnt;                       /* 0xEC6 */
    struct SongCmd crossInfo;          /* 0xEC8 */
    s32 *crossSeqIdPtr;                /* 0xEF0 */
    u8  crossActive;                   /* 0xEF4 */
    u8  padEF5[3];                     /* 0xEF5 */
}; // size 0xEF8

#endif
