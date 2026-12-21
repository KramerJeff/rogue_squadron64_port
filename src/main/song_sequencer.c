// MusyX song sequencer (MusyX seq.c and seq_api.c). seqInstance[8] (include/sng.h) holds the playing songs:
// per-track TENTRY cursors, per-pattern note/pitch-bend/modulation cursors, the program state and a pending
// SND_CROSSFADE (SongCmd); seqNote[256] is the note pool (free list noteFree). seqStartPlay starts a song,
// seqHandle (called every audio frame) advances every playing one. Entry points: the seq* / sndSeq* API
// (Pause, Stop, Continue, Loop, Speed, Mute, Volume, CrossFade, GetValid, GetLoopCnt, GetVolGroup), seqInit.
#include "common.h"

#include "main/musyx_synth.h"
#include "main/song_sequencer.h"
#include "main/snd_file_parsing.h"

u32 seq_next_id;
s32 gSeqActivePatternCount;
u8 curFadeOutState;
u32 gSeqUsedNoteCount;
struct SeqInstance seqInstance[8];
struct SeqNote seqNote[0x100];
struct SeqInstance *gCurrentSong;
struct SeqNote *noteFree;
u32 curSeqId;
#define curSeqIdByte ((u8)curSeqId)
s32 gSeqKeyOffNoteCount;

static inline s32 seqGetPrivateIdByAlias(u32 seqId) {
    u32 i;

    for (i = 0; i < 8; i++) {
        if (seqInstance[i].isFree == 0 && seqInstance[i].publicId == (seqId & 0x7FFFFFFF)) {
            return i | (seqId & 0x80000000);
        }
    }
    return -1;
}


static inline void ResetNotes(struct SeqInstance *seq) {
    struct SeqNote *note;

    note = seq->noteLists[0];
    if (note != NULL) {
        while (note->next != NULL) {
            note = note->next;
        }
        if (noteFree != NULL) {
            note->next = noteFree;
            noteFree->prev = note;
        }
        noteFree = seq->noteLists[0];
        seq->noteLists[0] = NULL;
    }
    note = seq->noteLists[1];
    if (note != NULL) {
        while (note->next != NULL) {
            note = note->next;
        }
        if (noteFree != NULL) {
            note->next = noteFree;
            noteFree->prev = note;
        }
        noteFree = seq->noteLists[1];
        seq->noteLists[1] = NULL;
    }
}

// MusyX SND_SEQVOLDEF: a track and the volume group it starts in.
struct SeqVolDef {
    u8 track;
    u8 volGroup;
};

// MusyX SND_PLAYPARA: optional start parameters of seqStartPlay (flags 1 trackMute, 2 speed, 4 volume,
// 8 seqVolDef, 0x10 start paused).
struct SongStartOpts {
    u32 flags;                    /* 0x00 */
    s32 trackMute0;               /* 0x04 */
    s32 trackMute1;               /* 0x08 */
    u16 speed;                    /* 0x0C */
    u16 volumeTime;               /* 0x0E */
    u8 volumeTarget;              /* 0x10 */
    u8 pad11;                     /* 0x11 */
    u8 numSeqVolDef;              /* 0x12 */
    u8 pad13;                     /* 0x13 */
    struct SeqVolDef *seqVolDef;  /* 0x14 */
    u8 numFaded;                  /* 0x18 */
    u8 pad19[3];                  /* 0x19 */
    u8 *faded;                    /* 0x1C */
};

extern u8 synthTrackVolume[];
void inpResetMidiCtrl(u8, u8);

static inline void BuildTransTab(u8 *trans, u8 *page) {
    u8 i;
    u8 index;

    for (i = 0; i < 0x80; i++) {
        trans[i] = 0xFF;
    }
    i = 0;
    while ((index = page[5]) != 0xFF) {
        trans[index] = i;
        page += 8;
        i++;
    }
}

static inline void DoPrgChangeForSeq(struct SeqInstance *seq, u8 midi, u8 prg) {
    if (midi != 9) {
        u8 *ent;

        prg = seq->banks[0].map[prg];
        if (prg != 0xFF) {
            seq->channelProgram[midi] =
                (ent = (u8 *) ((prg * 8) + (u32) seq->banks[0].tbl),
                 (*(u16 *) ent << 16) | (ent[2] << 8) | ent[3]);
        }
    } else {
        u8 *ent;

        prg = seq->banks[1].map[prg];
        if (prg != 0xFF) {
            ent = (u8 *) ((prg * 8) + (u32) seq->banks[1].tbl);
            seq->channelProgram[midi] = (*(u16 *) ent << 16) | (ent[2] << 8) | ent[3];
        }
    }
}

// The counter goes through this inline's return value: that is the target's lw v0 / move a0,v0 copy.
static inline u32 nextPublicId(void) {
    u32 id;

    id = seq_next_id;
    seq_next_id = (id + 1) & 0x7FFFFFFF;
    return id;
}

static inline u32 GetPublicId(u32 slot) {
    u32 pubId;
    u32 j;

    do {
        pubId = nextPublicId();
        for (j = 0; j < 8; j++) {
            if (seqInstance[j].isFree == 0 && seqInstance[j].publicId == pubId) {
                pubId = -1;
                break;
            }
        }
    } while (pubId == (u32)-1);
    seqInstance[slot].publicId = pubId;
    // needed to match: assigning the parameter makes the inline copy slot (the target's move a1,s5)
    slot = pubId;
    return slot;
}

s32 seqStartPlay(u8 *normPage, u8 *drumPage, u8 *midiSetup, struct SNG_file_header *arrFile, struct SongStartOpts *para) {
    struct SeqInstance *song;
    u32 slot;
    s32 i;
    s32 bank;
    u32 *trackTab;
    u32 seqId;
    u32 j UNUSED;
    u32 bpm;
    struct SNG_unk0C_type *mTrack;
    u8 *page;
    u8 *trans;

    for (slot = 0; slot < 8; slot++) {
        if (seqInstance[slot].isFree != 0) {
            break;
        }
    }
    if (slot == 8) {
        goto fail;
    }
    song = &seqInstance[slot];
    song->banks[0].tbl = normPage;
    song->crossActive = 0;
    song->banks[1].tbl = drumPage;
    song->SNG_file = arrFile;
    BuildTransTab(song->banks[0].map, song->banks[0].tbl);
    BuildTransTab(song->banks[1].map, song->banks[1].tbl);
    song->defVGroup = slot + 0x17;
    for (i = 0; i < 0x40; i++) {
        song->trackVolGroup[i] = song->defVGroup;
    }
    if (para == NULL) {
        song->trackMute[0] = -1;
        song->trackMute[1] = -1;
        song->speed = 0x100;
    } else {
        if (para->flags & 1) {
            song->trackMute[0] = para->trackMute0;
            song->trackMute[1] = para->trackMute1;
        } else {
            song->trackMute[0] = -1;
            song->trackMute[1] = -1;
        }
        if (para->flags & 2) {
            song->speed = para->speed;
        } else {
            song->speed = 0x100;
        }
        if (para->flags & 8) {
            for (i = 0; i < para->numSeqVolDef; i++) {
                song->trackVolGroup[para->seqVolDef[i].track] = para->seqVolDef[i].volGroup;
                synthSetMusicVolumeType(para->seqVolDef[i].volGroup, 0);
            }
        }
        if (para->flags & 4) {
            synthVolume(para->volumeTarget, para->volumeTime, song->defVGroup, 0, 0);
            for (i = 0; i < para->numFaded; i++) {
                synthVolume(para->volumeTarget, para->volumeTime, para->faded[i], 0, 0);
            }
        }
    }
    song->bpm = bpm = arrFile->info;
    synthSetBpm(bpm, slot);
    mTrack = (struct SNG_unk0C_type *) ((u32) arrFile->mTrack + (u32) arrFile);
    song->timeLow = 0;
    song->timeHigh = 0;
    song->loopDisable = 0;
    song->mTrackBase = mTrack;
    song->mTrackAddr = mTrack;
    trackTab = (u32 *) ((u32) arrFile->tTab + (u32) arrFile);
    for (i = 0; i < 0x40; i++) {
        synthTrackVolume[i] = 0x7F;
        song->track[i].timeLow = 0;
        song->track[i].timeHigh = 0;
        song->pattern[i].addr = NULL;
        song->pattern[i].pitchBendAddr = NULL;
        song->pattern[i].modulationAddr = NULL;
        if (trackTab[i] != 0) {
            struct SNG_unk00_type *tentry = (struct SNG_unk00_type *) (trackTab[i] + (u32) arrFile);

            song->track[i].base = tentry;
            song->track[i].addr = tentry;
        } else {
            song->track[i].base = NULL;
            song->track[i].addr = NULL;
        }
    }
    song->noteLists[0] = NULL;
    song->noteLists[1] = NULL;
    for (i = 0; i < 0x10; i++) {
        inpResetMidiCtrl(i, slot);
    }
    seqId = -1;
    for (i = 0xF; i >= 0; i--) {
        song->channelProgram[i] = seqId;
    }
    page = song->banks[0].tbl;
    trans = song->banks[0].map;
    for (bank = 0; bank < 2; bank++) {
        for (i = 0; i < 0x80; i++) {
            u8 idx;
            u8 *entry;

            idx = trans[i];
            if (idx != 0xFF) {
                entry = (u8 *) ((idx * 8) + (u32) page);
                if (entry[4] != 0xFF) {
                    song->channelProgram[entry[4]] = (*(u16 *) entry << 16) | (entry[2] << 8) | entry[3];
                }
            }
        }
        page = song->banks[1].tbl;
        trans = song->banks[1].map;
    }
    if (midiSetup != NULL) {
        for (i = 0; i < 0x10; i++) {
            DoPrgChangeForSeq(song, i, midiSetup[i * 8 + 4]);
            inpSetMidiCtrl(7, i, slot, midiSetup[i * 8 + 5]);
            inpSetMidiCtrl(10, i, slot, midiSetup[i * 8 + 6]);
            inpSetMidiCtrl(0x5B, i, slot, midiSetup[i * 8 + 7]);
            inpSetMidiCtrl(0x5D, i, slot, midiSetup[i * 8 + 8]);
        }
    }
    song->loopCnt = 0;
    if (para == NULL || !(para->flags & 0x10)) {
        song->playing = 1;
    }
    seqId = GetPublicId(slot);
    song->isFree = 0;
    return seqId;
fail:
    return -1;
}

struct SongTimePair {
    u32 timeLow;
    u32 timeHigh;
};

static inline struct SeqNote *AllocateNote(void) {
    struct SeqNote *note;

    note = noteFree;
    if (note != NULL) {
        noteFree = note->next;
        if (noteFree != NULL) {
            noteFree->prev = NULL;
        }
        note->prev = NULL;
        note->next = gCurrentSong->noteLists[0];
        if (note->next != NULL) {
            gCurrentSong->noteLists[0]->prev = note;
        }
        gCurrentSong->noteLists[0] = note;
    }
    return note;
}

// prg comes first and midi is s32: the zero_extend of the u8 midi argument then sits between the prg argument and
// its parameter copy, so cse does not merge them, and the reused prg keeps that copy alive (the target's move v1,a0)
static inline void DoPrgChange(u8 prg, s32 midi) {
    if (midi != 9) {
        u8 *ent;

        prg = gCurrentSong->banks[0].map[prg];
        if (prg != 0xFF) {
            gCurrentSong->channelProgram[midi] =
                (ent = (u8 *) ((prg * 8) + (u32) gCurrentSong->banks[0].tbl),
                 (*(u16 *) ent << 16) | (ent[2] << 8) | ent[3]);
        }
    } else {
        u8 *ent;

        prg = gCurrentSong->banks[1].map[prg];
        if (prg != 0xFF) {
            ent = (u8 *) ((prg * 8) + (u32) gCurrentSong->banks[1].tbl);
            gCurrentSong->channelProgram[midi] = (*(u16 *) ent << 16) | (ent[2] << 8) | ent[3];
        }
    }
}

s32 handlePatternNotes(void) {
    s32 i;
    s32 active;
    struct SeqInstance *song;
    struct SNG_unk04_unkC_type *noteEv;
    s32 key;
    s32 velocity;
    u8 midi;
    s32 trackId;
    s32 voice;
    struct SeqNote *note;

    active = 0;
    for (i = 0; i < 0x40; i++) {
        if (gCurrentSong->pattern[i].addr != NULL) {
            gSeqActivePatternCount++;
            active = 1;
            while (gCurrentSong->pattern[i].addr != NULL) {
                song = gCurrentSong;
                noteEv = song->pattern[i].addr;
                if ((u32) (song->pattern[i].timeHigh + song->halfTickStep) < noteEv->time) {
                    break;
                }
                key = noteEv->key;
                velocity = noteEv->velocity;
                midi = song->pattern[i].midi;
                if ((key == 0xFF) & (velocity == 0xFF)) {
                    song->pattern[i].addr = NULL;
                    continue;
                }
                if ((((u32) key >> 7) & 1) & (velocity == 0)) {
                    DoPrgChange(key & 0x7F, midi);
                } else if ((((u32) key >> 7) & 1) & (velocity == 1)) {
                    inpSetMidiCtrl(0x82, midi, curSeqIdByte, key & 0x7F);
                } else if ((key & 0x80) && (velocity & 0x80)) {
                    if ((velocity & 0x7F) == 0x68) {
                        if (song->crossActive != 0) {
                        seqCrossFade(&song->crossInfo, song->crossSeqIdPtr, 1);
                        gCurrentSong->crossActive = 0;
                        }
                    } else {
                        inpSetMidiCtrl(velocity & 0x7F, midi, curSeqIdByte, key & 0x7F);
                    }
                } else {
                    trackId = gCurrentSong->pattern[i].trackId;
                    if (gCurrentSong->trackMute[trackId / 32] & (1 << (trackId & 0x1F))) {
                        voice = gCurrentSong->channelProgram[midi];
                        if (voice != -1) {
                            key += (s8) gCurrentSong->pattern[i].transpose;
                            key = (key < 0x80) ? ((key < 0) ? 0 : key) : 0x7F;
                            velocity += (s8) gCurrentSong->pattern[i].velocityAdd;
                            velocity = (velocity < 0x80) ? ((velocity < 0) ? 0 : velocity) : 0x7F;
                            note = AllocateNote();
                            if (note != NULL) {
                                voice = synthStartSound(voice, key, velocity, 0x40, midi, curSeqIdByte, 0, trackId,
                                                                   gCurrentSong->trackVolGroup[trackId],
                                                                   curFadeOutState ? -1 : 0);
                                if (voice != -1) {
                                    note->id = voice;
                                    note->endTime = gCurrentSong->pattern[i].addr->time + gCurrentSong->pattern[i].addr->length;
                                    *(struct SongTimePair *) &note->timeLow = *(struct SongTimePair *) &gCurrentSong->pattern[i].timeLow;
                                } else {
                                    if (note->next != NULL) {
                                        note->next->prev = note->prev;
                                    }
                                    if (note->prev != NULL) {
                                        note->prev->next = note->next;
                                    } else {
                                        gCurrentSong->noteLists[0] = note->next;
                                    }
                                    note->next = noteFree;
                                    if (noteFree != NULL) {
                                        noteFree->prev = note;
                                    }
                                    note->prev = NULL;
                                    noteFree = note;
                                }
                            }
                        }
                    }
                }
                gCurrentSong->pattern[i].addr++;
            }
        }
    }
    return active;
}

s32 HandleNotes(void) {
    s32 timeSum;
    struct SeqNote *next;
    struct SeqNote *note;
    struct SeqNote *head;

    head = gCurrentSong->noteLists[0];
    if (head == NULL) return 0;
    note = head;
    do {
        gSeqUsedNoteCount += 1;
        next = note->next;
        if ((note->timeHigh + gCurrentSong->halfTickStep) >= note->endTime) {
            synthSendKeyOff(note->id);
            if (note->next != NULL) {
                note->next->prev = note->prev;
            }
            if (note->prev != NULL) {
                note->prev->next = note->next;
            } else {
                gCurrentSong->noteLists[0] = note->next;
            }
            note->next = gCurrentSong->noteLists[1];
            if (note->next != NULL) {
                gCurrentSong->noteLists[1]->prev = note;
            }
            note->prev = NULL;
            gCurrentSong->noteLists[1] = note;
        } else {
            timeSum = note->timeLow + gCurrentSong->tickFrac;
            note->timeLow = timeSum & 0xFFFF;
            note->timeHigh += (timeSum >> 0x10) + gCurrentSong->tickStep;
        }
        note = next;
    } while (note != NULL);
    return 1;
}


void stepSongPitchBendLanes(void) {
    s32 i;
    u8 done;
    u8 *p;
    u8 *q;
    s32 b0;
    s32 b1;
    u32 time;
    u32 end;
    s32 len;
    s32 delta;

    for (i = 0; i < 0x40; i++) {
        if (gCurrentSong->pattern[i].pitchBendAddr != NULL) {
            done = 0;
            do {
                p = gCurrentSong->pattern[i].pitchBendAddr;
                b0 = p[0];
                b1 = p[1];
                if ((b0 == 0x80) & (b1 == 0)) {
                    gCurrentSong->pattern[i].pitchBendAddr = NULL;
                    done = 1;
                } else {
                    if (b0 & 0x80) {
                        time = b1 | ((b0 & 0x7F) << 8);
                        len = 2;
                    } else {
                        time = b0 & 0xFF;
                        len = 1;
                    }
                    end = time + gCurrentSong->pattern[i].pitchBendTime;
                    if ((u32) (gCurrentSong->pattern[i].timeHigh + gCurrentSong->halfTickStep) >= end) {
                        gCurrentSong->pattern[i].pitchBendAddr = (u8 *) gCurrentSong->pattern[i].pitchBendAddr + len;
                        gCurrentSong->pattern[i].pitchBendTime = end;
                        q = gCurrentSong->pattern[i].pitchBendAddr;
                        b0 = q[0];
                        b1 = q[1];
                        if (b0 & 0x80) {
                            delta = ((s32) ((b1 | ((b0 & 0x7F) << 8)) << 17)) >> 17;
                            gCurrentSong->pattern[i].pitchBendAddr = q + 2;
                        } else {
                            delta = ((s32) (b0 << 25)) >> 25;
                            gCurrentSong->pattern[i].pitchBendAddr = q + 1;
                        }
                        gCurrentSong->pattern[i].pitchBendValue += delta;
                        inpSetMidiCtrl(0x80, gCurrentSong->pattern[i].midi, curSeqIdByte, (gCurrentSong->pattern[i].pitchBendValue >> 7) & 0xFF);
                        inpSetMidiCtrl(0x81, gCurrentSong->pattern[i].midi, curSeqIdByte, (u8)gCurrentSong->pattern[i].pitchBendValue & 0x7F);
                    } else {
                        done = 1;
                    }
                }
            } while (!done);
        }
    }
}

void stepSongModulationLanes(void) {
    s32 i;
    u8 done;
    u8 *p;
    u8 *q;
    s32 b0;
    s32 b1;
    u32 end;
    s32 len;
    s32 delta;

    for (i = 0; i < 0x40; i++) {
        if (gCurrentSong->pattern[i].modulationAddr != NULL) {
            done = 0;
            do {
                p = gCurrentSong->pattern[i].modulationAddr;
                b0 = p[0];
                b1 = p[1];
                if ((b0 == 0x80) & (b1 == 0)) {
                    gCurrentSong->pattern[i].modulationAddr = NULL;
                    done = 1;
                } else {
                    if (b0 & 0x80) {
                        delta = b1 | ((b0 & 0x7F) << 8);
                        len = 2;
                    } else {
                        delta = b0 & 0xFF;
                        len = 1;
                    }
                    end = gCurrentSong->pattern[i].modulationTime + (s16) delta; // delta doubles as the time delta here (needed to match)
                    if ((u32) (gCurrentSong->pattern[i].timeHigh + gCurrentSong->halfTickStep) >= end) {
                        gCurrentSong->pattern[i].modulationAddr = (u8 *) gCurrentSong->pattern[i].modulationAddr + len;
                        gCurrentSong->pattern[i].modulationTime = end;
                        q = gCurrentSong->pattern[i].modulationAddr;
                        b0 = q[0];
                        b1 = q[1];
                        if (b0 & 0x80) {
                            delta = ((s32) ((b1 | ((b0 & 0x7F) << 8)) << 17)) >> 17;
                            gCurrentSong->pattern[i].modulationAddr = q + 2;
                        } else {
                            delta = ((s32) (b0 << 24)) >> 24;
                            gCurrentSong->pattern[i].modulationAddr = q + 1;
                        }
                        gCurrentSong->pattern[i].modulationValue += delta;
                        inpSetMidiCtrl(0x01, gCurrentSong->pattern[i].midi, curSeqIdByte, (gCurrentSong->pattern[i].modulationValue >> 7) & 0xFF);
                        inpSetMidiCtrl(0x21, gCurrentSong->pattern[i].midi, curSeqIdByte, (u8)gCurrentSong->pattern[i].modulationValue & 0x7F);
                    } else {
                        done = 1;
                    }
                }
            } while (!done);
        }
    }
}


s32 handleTrackEvents(void) {
    u32 *pTab;
    s32 i;
    u8 first;
    s32 active;
    struct SeqInstance *song;
    struct SNG_unk00_type *tentry;
    struct SNG_file_header *arr;
    u32 trk;
    u16 pattern;
    u8 midi;

    first = 1;
    active = 0;
    for (i = 0; i < 0x40; i++) {
        song = gCurrentSong;
        if (song->track[i].addr != NULL) {
            active = 1;
            while ((u32) (song->track[i].timeHigh + song->halfTickStep) >= song->track[i].addr->time) {
                tentry = song->track[i].addr;
                pattern = tentry->pattern;
                switch (pattern) {
                case 0xFFFF:
                    song->track[i].addr = NULL;
                    goto next;
                case 0xFFFE:
                    if (song->loopDisable != 0) {
                        song->track[i].addr = NULL;
                        goto next;
                    }
                    // trk doubles as a scratch variable here and below (needed to match)
                    song->track[i].addr = song->track[i].base + (trk = *(u16 *) &tentry->transpose);
                    song->track[i].timeHigh = song->SNG_file->loopPoint;
                    song->track[i].timeLow = 0;
                    if (first) {
                        first = 0;
                        updateSongTempoTickRate(song->SNG_file->loopPoint);
                        gCurrentSong->loopCnt++;
                    }
                    break;
                default:
                    arr = song->SNG_file;
                    // the pTab temporary is needed to match (register choice of pattern)
                    pTab = (u32 *) ((u8 *) arr->pTab + (u32) arr);
                    trk = pTab[pattern] + (u32) arr;
                    song->pattern[i].timeHigh = 0;
                    song->pattern[i].timeLow = 0;
                    song->pattern[i].addr = (struct SNG_unk04_unkC_type *) (trk + 0xC);
                    if (((struct SNG_unk04_type *) trk)->pitchBend != 0) {
                        song->pattern[i].pitchBendAddr = (u8 *) ((struct SNG_unk04_type *) trk)->pitchBend + (u32) song->SNG_file;
                    } else {
                        song->pattern[i].pitchBendAddr = NULL;
                    }
                    gCurrentSong->pattern[i].pitchBendTime = 0;
                    gCurrentSong->pattern[i].pitchBendValue = 0x2000;
                    if (((struct SNG_unk04_type *) trk)->modulation != 0) {
                        gCurrentSong->pattern[i].modulationAddr = (u8 *) ((struct SNG_unk04_type *) trk)->modulation + (u32) gCurrentSong->SNG_file;
                    } else {
                        gCurrentSong->pattern[i].modulationAddr = NULL;
                    }
                    gCurrentSong->pattern[i].modulationTime = 0;
                    gCurrentSong->pattern[i].modulationValue = 0;
                    gCurrentSong->pattern[i].midi = ((u8 *) (gCurrentSong->SNG_file->tmTab + (u32) gCurrentSong->SNG_file))[i];
                    gCurrentSong->pattern[i].velocityAdd = tentry->velocityAdd;
                    gCurrentSong->pattern[i].transpose = tentry->transpose;
                    gCurrentSong->pattern[i].trackId = i;
                    if (tentry->prgChange != 0xFF) {
                        midi = gCurrentSong->pattern[i].midi;
                        if (midi != 9) {
                            u8 idx;
                            u8 *entry;

                            idx = gCurrentSong->banks[0].map[tentry->prgChange];
                            if (idx != 0xFF) {
                                // entry is assigned inside the store so that the store address is computed first (needed to match)
                                gCurrentSong->channelProgram[midi] =
                                    (entry = (u8 *) ((idx * 8) + (u32) gCurrentSong->banks[0].tbl),
                                     (*(u16 *) entry << 16) | (entry[2] << 8) | entry[3]);
                            }
                        } else {
                            u8 idx;
                            u8 *entry;

                            idx = gCurrentSong->banks[1].map[tentry->prgChange];
                            if (idx != 0xFF) {
                                entry = (u8 *) ((idx * 8) + (u32) gCurrentSong->banks[1].tbl);
                                gCurrentSong->channelProgram[midi] = (*(u16 *) entry << 16) | (entry[2] << 8) | entry[3];
                            }
                        }
                    }
                    if (tentry->velocity != 0xFF) {
                        inpSetMidiCtrl(7, gCurrentSong->pattern[i].midi, curSeqIdByte, tentry->velocity);
                    }
                    gCurrentSong->track[i].addr++;
                    break;
                }
                song = gCurrentSong;
            }
            trk = gCurrentSong->track[i].timeLow + gCurrentSong->tickFrac;
            gCurrentSong->track[i].timeLow = trk & 0xFFFF;
            trk >>= 16;
            gCurrentSong->track[i].timeHigh += trk + gCurrentSong->tickStep;
        }
    next:;
    }
    return active;
}

extern s32 synthInfoNumSamples;
extern s32 synthInfoMixFrq;

static inline void HandleMasterTrack(void) {
    struct SNG_unk0C_type *mEvent;
    u32 bpm;

    while (gCurrentSong->mTrackAddr->time != -1U) {
        mEvent = gCurrentSong->mTrackAddr;
        if ((u32) (gCurrentSong->timeHigh + gCurrentSong->halfTickStep) < mEvent->time) {
            break;
        }
        bpm = mEvent->bpm;
        gCurrentSong->bpm = bpm;
        synthSetBpm(bpm, curSeqIdByte);
        gCurrentSong->mTrackAddr++;
    }
}

static inline void SetTickDelta(void) {
    u32 tickDelta;
    u32 t;

    t = ((u32) (gCurrentSong->bpm * 0x600) / 240) * ((synthInfoNumSamples << 0x10) / synthInfoMixFrq);
    tickDelta = t * gCurrentSong->speed;
    t = tickDelta >> 8; // reusing t is needed to match (keeps tickDelta in v0)
    gCurrentSong->tickFrac = (u16) t;
    gCurrentSong->tickStep = tickDelta >> 24;
    gCurrentSong->halfTickStep = gCurrentSong->tickStep >> 1;
}

void updateSongTempoTickRate(u32 time) {
    gCurrentSong->mTrackAddr = gCurrentSong->mTrackBase;
    gCurrentSong->timeHigh = time;
    gCurrentSong->timeLow = 0;
    HandleMasterTrack();
    SetTickDelta();
}

static inline s32 seqGetPrivateId(u32 seqId) {
    u32 i;

    for (i = 0; i < 8; i++) {
        if (seqInstance[i].isFree == 0 && seqInstance[i].publicId == (seqId & 0x7FFFFFFF)) {
            return i | (seqId & 0x80000000);
        }
    }
    return -1;
}

u16 sndSeqGetLoopCnt(u32 seqId) {
    s32 slot;

    if (gMusyXActiveFlag != 0) {
        slot = seqGetPrivateId(seqId);
        if (slot != -1) {
            if (slot >= 0) {
                return seqInstance[slot].loopCnt;
            }
        }
    }
    return 0;
}

u8 sndSeqGetValid(u32 seqId) {
    if (gMusyXActiveFlag != 0) {
        return seqGetPrivateId(seqId) != -1;
    }
    return 0;
}

void seqPause(s32 seqId) {
    struct SeqInstance *seq;
    struct SeqNote *note;

    seqId = seqGetPrivateIdByAlias(seqId);
    if (seqId != -1) {
        if (seqId >= 0) {
            if (seqInstance[seqId].playing != 0 && seqInstance[seqId].isFree == 0) {
                seq = &seqInstance[seqId];
                seqInstance[seqId].playing = 0;
                for (note = seq->noteLists[0]; note != NULL; note = note->next) {
                    voiceKillSound(note->id);
                }
                for (note = seq->noteLists[1]; note != NULL; note = note->next) {
                    voiceKillSound(note->id);
                }
                ResetNotes(&seqInstance[seqId]);
            }
        } else {
            seqId &= 0x7FFFFFFF;
            if (seqInstance[seqId].playing != 0 && seqInstance[seqId].isFree == 0) {
                seqInstance[seqId].crossInfo.flags |= 8;
            }
        }
    }
}

void hwDisableIrq(void);
void hwEnableIrq(void);

void sndSeqPause(s32 seqId) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        seqPause(seqId);
        hwEnableIrq();
    }
}

void seqStop(s32 seqId) {
    struct SeqInstance *seq;
    struct SeqNote *note;

    seqId = seqGetPrivateIdByAlias(seqId);
    if (seqId != -1) {
        if (seqId >= 0) {
            if (seqInstance[seqId].playing != 0 && seqInstance[seqId].isFree == 0) {
                seq = &seqInstance[seqId];
                seqInstance[seqId].playing = 0;
                for (note = seq->noteLists[0]; note != NULL; note = note->next) {
                    voiceKillSound(note->id);
                }
                for (note = seq->noteLists[1]; note != NULL; note = note->next) {
                    voiceKillSound(note->id);
                }
                ResetNotes(&seqInstance[seqId]);
            }
            seqInstance[seqId].isFree = 1;
        } else {
            seqId &= 0x7FFFFFFF;
            if (seqInstance[seqId].playing != 0 && seqInstance[seqId].isFree == 0) {
                seqInstance[seqId].crossSeqIdPtr = 0;
            }
        }
    }
}

void sndSeqStop(s32 seqId) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        seqStop(seqId);
        hwEnableIrq();
    }
}

void seqKillAllInstances(void) {
    u32 i;

    for (i = 0; i < 8; i++) {
        seqStop(seqInstance[i].publicId);
    }
}

s32 sndSeqLoop(u32 seqId, u8 on) {
    s32 slot;

    if (gMusyXActiveFlag != 0) {
        slot = seqGetPrivateId(seqId);
        if (slot != -1) {
            if (slot >= 0) {
                seqInstance[slot].loopDisable = on == 0;
                return 1;
            }
        }
    }
    return 0;
}

void seqSpeed(s32 seqId, u16 speed) {
    seqId = seqGetPrivateId(seqId);

    if (seqId != -1) {
        if (seqId >= 0) {
            seqInstance[seqId].speed = speed;
        } else {
            seqId &= 0x7FFFFFFF;
            seqInstance[seqId].crossInfo.speed2 = speed;
            seqInstance[seqId].crossInfo.flags |= 0x20;
        }
    }
}

void sndSeqSpeed(s32 seqId, u16 speed) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        seqSpeed(seqId, speed);
        hwEnableIrq();
    }
}

void seqContinue(s32 seqId) {
    seqId = seqGetPrivateId(seqId);

    if (seqId != -1) {
        if (seqId >= 0) {
            seqInstance[seqId].playing = 1;
        } else {
            seqInstance[seqId & 0x7FFFFFFF].crossInfo.flags &= ~8;
        }
    }
}

void sndSeqContinue(s32 seqId) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        seqContinue(seqId);
        hwEnableIrq();
    }
}

void seqMute(s32 seqId, s32 mask1, s32 mask2) {
    seqId = seqGetPrivateId(seqId);

    if (seqId != -1) {
        if (seqId >= 0) {
            seqInstance[seqId].trackMute[0] = mask1;
            seqInstance[seqId].trackMute[1] = mask2;
        } else {
            seqId &= 0x7FFFFFFF;
            seqInstance[seqId].crossInfo.trackMute0 = mask1;
            seqInstance[seqId].crossInfo.trackMute1 = mask2;
            seqInstance[seqId].crossInfo.flags |= 0x10;
        }
    }
}

void sndSeqMute(s32 seqId, s32 mask1, s32 mask2) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        seqMute(seqId, mask1, mask2);
        hwEnableIrq();
    }
}

void seqVolume(u8 volume, u16 time, s32 seqId, u8 mode) {
    s32 pubId = seqId;
    u32 i;

    seqId = seqGetPrivateIdByAlias(seqId);
    if (seqId != -1) {
        if (seqId >= 0) {
            synthVolume(volume, time, seqInstance[seqId].defVGroup, mode, pubId);
            for (i = 0; i < 0x40; i++) {
                if (seqInstance[seqId].trackVolGroup[i] != seqInstance[seqId].defVGroup) {
                    synthVolume(volume, time, seqInstance[seqId].trackVolGroup[i], 0, 0);
                }
            }
        } else {
            seqId &= 0x7FFFFFFF;
            switch (mode & 0xF) {
                case 0:
                    seqInstance[seqId].crossInfo.vol2 = volume;
                    break;
                case 1:
                    seqInstance[seqId].crossSeqIdPtr = 0;
                    break;
                case 2:
                    seqInstance[seqId].crossInfo.vol2 = volume;
                    seqInstance[seqId].crossInfo.flags |= 8;
                    break;
                case 3:
                    seqInstance[seqId].crossInfo.vol2 = volume;
                    seqInstance[seqId].crossInfo.flags |= 0x80;
                    break;
            }
        }
    }
}


void sndSeqVolume(u8 volume, u16 time, s32 seqId, u8 mode) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        seqVolume(volume, time, seqId, mode);
        hwEnableIrq();
    }
}

u8 sndSeqGetVolGroup(u32 seqId) {
    s32 slot;

    if (gMusyXActiveFlag != 0) {
        slot = seqGetPrivateId(seqId);
        if (slot != -1) {
            return seqInstance[slot].defVGroup;
        }
    }
    return 0;
}

void sndSeqAssignVolGroup2Track(u32 seqId, u8 track, u8 vGroup) {
    s32 slot;

    if (gMusyXActiveFlag != 0) {
        slot = seqGetPrivateId(seqId);
        if (slot != -1) {
            seqInstance[slot].trackVolGroup[track] = vGroup;
            synthSetMusicVolumeType(vGroup, 2);
        }
    }
}


static inline void sndSeqVolumeInl(u8 volume, u16 time, s32 seqId, u8 mode) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        seqVolume(volume, time, seqId, mode);
        hwEnableIrq();
    }
}

static inline void sndSeqContinueInl(s32 seqId) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        seqContinue(seqId);
        hwEnableIrq();
    }
}

static inline void sndSeqMuteInl(s32 seqId, s32 mask1, s32 mask2) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        seqMute(seqId, mask1, mask2);
        hwEnableIrq();
    }
}

static inline void sndSeqSpeedInl(s32 seqId, u16 speed) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        seqSpeed(seqId, speed);
        hwEnableIrq();
    }
}

void seqCrossFade(struct SongCmd *ci, s32 *newSeqId, s32 irqCall) {
    struct SongStartOpts pp;
    s32 slot;
    s32 privId;
    s32 seqId;
    s32 seqId2;

    slot = seqGetPrivateIdByAlias(ci->seqId1);
    if (slot == -1) {
        return;
    }
    if (ci->flags & 4) {
        seqInstance[slot].crossInfo = *ci;
        seqInstance[slot].crossActive = 1;
        seqInstance[slot].crossSeqIdPtr = newSeqId;
        seqInstance[slot].crossInfo.flags &= ~4;
        *newSeqId = ci->seqId1 | 0x80000000;
        return;
    }
    if ((u8) irqCall) {
        if (ci->flags & 1) {
            seqVolume(0, ci->time1, ci->seqId1, 2);
        } else if (ci->flags & 0x40) {
            seqVolume(0, ci->time1, ci->seqId1, 3);
        } else {
            seqVolume(0, ci->time1, ci->seqId1, 1);
        }
    } else if (ci->flags & 1) {
        sndSeqVolumeInl(0, ci->time1, ci->seqId1, 2);
    } else if (ci->flags & 0x40) {
        sndSeqVolumeInl(0, ci->time1, ci->seqId1, 3);
    } else {
        sndSeqVolumeInl(0, ci->time1, ci->seqId1, 1);
    }
    if (newSeqId == NULL) {
        return;
    }
    if (ci->flags & 2) {
        privId = seqGetPrivateIdByAlias(ci->seqId2);
        if (privId != -1) {
            if ((u8) irqCall) {
                seqContinue(ci->seqId2);
                seqVolume(ci->vol2, ci->time2, ci->seqId2, 0);
                if (ci->flags & 0x10) {
                    seqMute(ci->seqId2, ci->trackMute0, ci->trackMute1);
                }
                if (ci->flags & 0x20) {
                    seqSpeed(ci->seqId2, ci->speed2);
                }
            } else {
                sndSeqContinueInl(ci->seqId2);
                sndSeqVolumeInl(ci->vol2, ci->time2, ci->seqId2, 0);
                if (ci->flags & 0x10) {
                    sndSeqMuteInl(ci->seqId2, ci->trackMute0, ci->trackMute1);
                }
                if (ci->flags & 0x20) {
                    sndSeqSpeedInl(ci->seqId2, ci->speed2);
                }
            }
            *newSeqId = ci->seqId2;
        } else {
            *newSeqId = privId;
        }
        return;
    }
    pp.flags = 4;
    if (ci->flags & 8) {
        pp.flags = 0x14;
    }
    if (ci->flags & 0x20) {
        pp.flags |= 2;
        pp.speed = ci->speed2;
    }
    if (ci->flags & 0x10) {
        pp.flags |= 1;
        pp.trackMute0 = ci->trackMute0;
        pp.trackMute1 = ci->trackMute1;
    }
    pp.volumeTime = ci->time2;
    pp.volumeTarget = ci->vol2;
    pp.numFaded = 0;
    if ((u8) irqCall) {
        seqId = seqPlaySong(ci->gid2, ci->sid2, ci->arr2, &pp, 1);
        *newSeqId = seqId;
        if (seqId != -1 && (ci->flags & 0x80)) {
            seqMute(seqId, 0, 0);
        }
    } else {
        seqId2 = sndSeqPlay(ci->gid2, ci->sid2, ci->arr2, &pp);
        *newSeqId = seqId2;
        if (seqId2 != -1 && (ci->flags & 0x80)) {
            sndSeqMuteInl(seqId2, 0, 0);
        }
    }
}


void sndSeqCrossFade(struct SongCmd *ci, s32 *newSeqId) {
    if (gMusyXActiveFlag != 0) {
        hwDisableIrq();
        seqCrossFade(ci, newSeqId, 0);
        hwEnableIrq();
    }
}

u8 sndSeqCrossFadeDone(s32 *newSeqId) {
    s32 seqId = *newSeqId;
    s32 done;

    if (seqId == -1) {
        done = 1;
    } else {
        done = ((u32)seqId >> 31) ^ 1;
    }
    return done;
}

s32 handlePatternNotes(void);

void seqHandle(void) {
    u32 i;
    s32 j;
    u8 tracksActive;
    u8 regionActive;
    u8 eventsActive;
    s32 timeSum;
    u32 time;
    struct SeqInstance *song UNUSED;
    struct SeqPattern *pattern UNUSED;
    struct SeqNote *note;
    struct SeqNote *next;

    if (synthInfoNumSamples != 0) {
        gSeqActivePatternCount = 0;
        gSeqUsedNoteCount = 0;
        gSeqKeyOffNoteCount = 0;
        for (i = 0; i < 8; i++) {
            if (seqInstance[i].playing != 0) {
                gCurrentSong = &seqInstance[i];
                curSeqId = i;
                curFadeOutState = synthIsFadeOutActive(seqInstance[i].defVGroup);
                HandleMasterTrack();
                SetTickDelta();
                time = gCurrentSong->timeLow + gCurrentSong->tickFrac;
                gCurrentSong->timeLow = time & 0xFFFF;
                time >>= 16; // shifting time in place is needed to match
                gCurrentSong->timeHigh += time + gCurrentSong->tickStep;
                regionActive = handleTrackEvents();
                tracksActive = handlePatternNotes();
                stepSongPitchBendLanes();
                stepSongModulationLanes();
                for (j = 0; j < 0x40; j++) {
                    timeSum = gCurrentSong->pattern[j].timeLow + gCurrentSong->tickFrac;
                    gCurrentSong->pattern[j].timeLow = timeSum & 0xFFFF;
                    gCurrentSong->pattern[j].timeHigh += (timeSum >> 16) + gCurrentSong->tickStep;
                }
                eventsActive = HandleNotes();
                note = gCurrentSong->noteLists[1];
                while (note != NULL) {
                    gSeqKeyOffNoteCount++;
                    next = note->next;
                    if (sndFXCheck(note->id) == -1) {
                        if (note->next != NULL) {
                            note->next->prev = note->prev;
                        }
                        if (note->prev != NULL) {
                            note->prev->next = note->next;
                        } else {
                            gCurrentSong->noteLists[1] = note->next;
                        }
                        note->next = noteFree;
                        if (noteFree != NULL) {
                            noteFree->prev = note;
                        }
                        note->prev = NULL;
                        noteFree = note;
                    }
                    note = next;
                }
                if ((!regionActive & !tracksActive) && !eventsActive) {
                    seqInstance[i].playing = 0;
                    seqInstance[i].isFree = 1;
                }
            }
        }
    }
}

void seqInit(void) {
    struct SeqNote *prevNote;
    u32 i;
    s32 j;

    for (i = 0; i < 8; i++) {
        seqInstance[i].playing = 0;
        seqInstance[i].isFree = 1; 
    }
    prevNote = NULL;
    noteFree = seqNote;
    for (j = 0; j < 0x100; j++) {
        seqNote[j].prev = prevNote;
        if (prevNote != NULL) {
            prevNote->next = &seqNote[j];
        }
        prevNote = &seqNote[j];
    }
    prevNote->next = NULL;
    seq_next_id = 0;
}

INCLUDE_ASM("asm/nonmatchings/main/song_sequencer", fake_func_8009711C);
