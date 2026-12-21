// Save storage: the checksummed save records on the cartridge EEPROM (mode 1, osEepromLongRead/Write) or on a
// Controller Pak (mode 2, osPfs* through initMemoryPack). Each record copy is a SaveCopyHeader (two adler32 sums,
// a 0x10-byte header) followed by the body; problems are reported to gSaveErrorCallback, whose answer picks
// retry, repair/format or give up. Callers take the serial bus with waitForSerialIdle / releaseSerialLock.
// Entry points: initSaveData (probes and formats the EEPROM), writeSaveRecord, readSaveRecord, readSaveRecordHeaders.
#include "common.h"
#include "rs64_native.h"

#include "PR/os.h"

#include "main/main_heap.h"
#include "main/controller_si_polling.h"
#include "main/save_eeprom_pak.h"
#include "main/string_utils.h"
#include "compiler/gcc/string.h"
#include "zlib/adler32.h"
#include "save.h"

extern u8 gControllerBits[];
extern OSContStatus gControllerStatuses[];
extern OSMesgQueue gSIEventMesgQueue;

struct gamesave_asset gGamesaveAsset;
OSMesgQueue *gSaveSiMesgQueue;
u8 *gSaveControllerBits;
OSContStatus *gSaveControllerStatuses;
u8 gEepromPresent;
u8 D_main_bss_801126ED;
s32 (*gSaveErrorCallback)(s32);
u32 D_main_bss_801126F4;
u8 D_main_bss_801126F8[8];
u8 gEepromHeaderReadBuf[0x20];
s32 gDefaultSaveDevice;
void *gSaveDataBuffer;
s32 gSaveDataBodySize;
u8 D_main_bss_8011272C;
OSPfs gControllerPakFs[4];

/* Header + body checksum block that precedes each saved copy of the save body. */
// One copy of a save record: two adler32 checksums, the 0x10-byte header, then save_data_size bytes of body.
struct SaveCopyHeader {
    /* 0x00 */ u32 bodyChecksum;
    /* 0x04 */ u32 headerChecksum;
    /* 0x08 */ u8 header[0x10];
    /* 0x18 */ u8 body[0];
};

s32 readPakSaveRecord(u32, s32, void *, s32);
s32 writePakSaveRecord(u32, s32, void *, void *, s32);
void readPakSaveHeaders(u32, u8 *);


s32 initMemoryPack(s32 slot) {
    s32 result;
    s32 cbRet;

restart:
    result = 0;
    if (((*gSaveControllerBits >> slot) & 1) != 0) {

        if ((gSaveControllerStatuses[slot].type & 5) == 5) {
            switch (osPfsInitPak(gSaveSiMesgQueue, &gControllerPakFs[slot], slot)) {
            case 1:
                osContStartQuery(gSaveSiMesgQueue);
                osRecvMesg(gSaveSiMesgQueue, NULL, OS_MESG_BLOCK);
                osContGetQuery(gSaveControllerStatuses);
                if (gSaveControllerStatuses[slot].errno == 8) {
                    goto notPresent;
                }
                result = 1;
                break;
            case 2:
                result = 7;
                break;
            case 4:
                result = 9;
                break;
            case 10:
                cbRet = 0;
                if (gSaveErrorCallback != NULL) {
                    cbRet = gSaveErrorCallback(8);
                }
                switch (cbRet) {
                case 1:
                    goto restart;
                case 0:
                    goto zero;
                case 2:
                    osPfsRepairId(&gControllerPakFs[slot]);
                    goto restart;
                }
                break;
            case 0:
zero:
                return 0;
            case 11:
                if (gSaveErrorCallback != NULL) {
                    gSaveErrorCallback(0xD);
                }
                return 0xD;
            default:
                break;
            }
            cbRet = 0;
            if (gSaveErrorCallback != NULL) {
                cbRet = gSaveErrorCallback(result);
            }
            if (cbRet == 0) {
                return result;
            }
            if (cbRet < 0) {
                goto done;
            }
            if (cbRet >= 3) {
                goto done;
            }
            goto restart;
        } else {
            if (gSaveErrorCallback != NULL) {
                gSaveErrorCallback(0xC);
            }
            return 0xC;
        }
    } else {
notPresent:
        if (gSaveErrorCallback != NULL) {
            gSaveErrorCallback(0xB);
        }
        return 0xB;
    }
done:
    return result;
}

s32 writePakSaveRecord(u32 slot, s32 rec, void *hdr, void *body, s32 size) {
    /*
     * Left uninitialised on purpose: we believe this is how the original code worked. The switch below has no
     * case for osPfsAllocateFile codes 6 (PFS_ERR_BAD_DATA), 10 (PFS_ERR_ID_FATAL), 11 (PFS_ERR_DEVICE) or
     * negative values, and the original binary never sets result's register (s0) on those paths, so it then
     * acts on whatever the caller left there. Initialising it adds a "move s0,zero" the original does not have.
     * This reads an indeterminate value (undefined behaviour in C); the owner accepted it for this function
     * and readPakSaveRecord to match the original game (2026-11-30).
     */
    s32 result UB_INIT(0);
    s32 initResult;
    s32 cbRet;
    struct SaveCopyHeader *buf;
    u8 *bodyDst;
    u8 *hdrDst;
    u8 ext[4];
    s32 fileNo;
    u32 fileSize;

restart:
    initResult = initMemoryPack(slot);
    if (initResult != 0) {
        goto end;
    }
    rs_memset(ext, 0, 4);
    if (rec != 0) {
        ext[0] = rec + 0x11;
    } else {
        ext[0] = 0;
    }
    fileSize = (size + 0x117) & ~0xFF;
allocate:
    switch (osPfsAllocateFile(&gControllerPakFs[slot], gGamesaveAsset.company_code, gGamesaveAsset.game_code,
                              (u8 *)gGamesaveAsset.game_name, ext, fileSize, &fileNo)) {
    case 0:
        result = 0;
        break;
    case 1:
        osContStartQuery(gSaveSiMesgQueue);
        osRecvMesg(gSaveSiMesgQueue, NULL, OS_MESG_BLOCK);
        osContGetQuery(gSaveControllerStatuses);
        if (gSaveControllerStatuses[slot].errno == 8) {
            if (gSaveErrorCallback != NULL) {
                gSaveErrorCallback(0xB);
            }
            return 0xB;
        }
        result = 1;
        break;
    case 2:
        result = 7;
        break;
    case 3:
    case 4:
    case 5:
        result = 9;
        break;
    case 7:
    case 8:
        result = 2;
        break;
    case 9:
        result = 6;
        break;
    }
    if (result != 0) {
        cbRet = gSaveErrorCallback != NULL ? gSaveErrorCallback(result) : 0;
        switch (result) {
        case 1:
        case 9:
            if (cbRet != 0) {
                goto allocate;
            }
            break;
        case 6:
            if (cbRet == 0) {
                break;
            }
            if (osPfsDeleteFile(&gControllerPakFs[slot], gGamesaveAsset.company_code,
                                gGamesaveAsset.game_code, (u8 *)gGamesaveAsset.game_name, ext) == 0) {
                goto allocate;
            }
            result = 5;
            if (gSaveErrorCallback != NULL) {
                gSaveErrorCallback(result);
            }
            break;
        case 7:
            goto retry;
        case 2:
        case 3:
        case 4:
        case 5:
        case 8:
        default:
            break;
        }
    } else {
        buf = gSaveDataBuffer;
        rs_memset(buf, 0, fileSize);
        bodyDst = buf->body;
        memcpy(bodyDst, body, size);
        hdrDst = buf->header;
        memcpy(hdrDst, hdr, 0x10);
        buf->headerChecksum = adler32(adler32(0, NULL, 0), hdrDst, 0x10);
        buf->bodyChecksum = adler32(adler32(0, NULL, 0), bodyDst, gGamesaveAsset.save_data_size);
        if (osPfsReadWriteFile(&gControllerPakFs[slot], fileNo, 1, 0, fileSize, gSaveDataBuffer) == 0) {
            goto end;
        }
        result = 5;
        cbRet = gSaveErrorCallback != NULL ? gSaveErrorCallback(result) : 0;
retry:
        if (cbRet != 0) {
            goto restart;
        }
    }
    return result;
end:
    return initResult;
}

s32 readPakSaveRecord(u32 slot, s32 rec, void *dest, s32 size) {
    /*
     * Left uninitialised on purpose: we believe this is how the original code worked. The switch below has no
     * case for osPfsFindFile codes 6 and up or negative values, and the original binary never sets result's
     * register (s1) on those paths, so it returns (or, if that happens to be 0, reads the file with) whatever
     * the caller left there. Initialising it adds a "move s1,zero" the original does not have. This reads an
     * indeterminate value (undefined behaviour in C); the owner accepted it for this function and
     * writePakSaveRecord to match the original game (2026-11-30).
     */
    s32 result UB_INIT(0);
    u32 fileSize;
    s32 initResult;
    s32 cbRet;
    struct SaveCopyHeader *buf;
    u8 *body;
    u8 ext[4];
    s32 fileNo;

restart:
    initResult = initMemoryPack(slot);
    if (initResult != 0) {
        goto end;
    }
    rs_memset(ext, 0, 4);
    if (rec != 0) {
        ext[0] = rec + 0x11;
    } else {
        ext[0] = 0;
    }
    fileSize = (size + 0x117) & ~0xFF;
    switch (osPfsFindFile(&gControllerPakFs[slot], gGamesaveAsset.company_code, gGamesaveAsset.game_code,
                          (u8 *)gGamesaveAsset.game_name, ext, &fileNo)) {
    case 0:
        result = 0;
        break;
    case 1:
        result = 1;
        osContStartQuery(gSaveSiMesgQueue);
        osRecvMesg(gSaveSiMesgQueue, NULL, OS_MESG_BLOCK);
        osContGetQuery(gSaveControllerStatuses);
        if (gSaveControllerStatuses[slot].errno == 8) {
            result = 0xB;
        }
        break;
    case 2:
        result = 7;
        break;
    case 3:
    case 4:
        result = 9;
        break;
    case 5:
        result = 3;
        break;
    }
    if (result != 0) {
        return result;
    }
    if (osPfsReadWriteFile(&gControllerPakFs[slot], fileNo, 0, 0, fileSize, gSaveDataBuffer) != 0) {
        result = 4;
        cbRet = gSaveErrorCallback != NULL ? gSaveErrorCallback(result) : 0;
        if (cbRet != 0) {
            goto restart;
        }
        return result;
    }
    buf = gSaveDataBuffer;
    if (buf->headerChecksum != adler32(adler32(0, NULL, 0), buf->header, 0x10)) {
        return 4;
    }
    body = buf->body;
    if (buf->bodyChecksum != adler32(adler32(0, NULL, 0), body, gGamesaveAsset.save_data_size)) {
        return 4;
    }
    memcpy(dest, body, size);
end:
    return initResult;
}

void readPakSaveHeaders(u32 slot, u8 *dest) {
    OSPfs *pfs;
    struct SaveCopyHeader *buf;
    u8 *hdr;
    u8 ext[4];
    s32 fileNo;
    s32 i;

    for (i = 0; i < gGamesaveAsset.data_copy_count; i++) {
        pfs = &gControllerPakFs[slot];
        if (initMemoryPack(slot) == 0) {
            rs_memset(ext, 0, 4);
            ext[0] = i != 0 ? i + 0x11 : 0;
            if (osPfsFindFile(pfs, gGamesaveAsset.company_code, gGamesaveAsset.game_code,
                              (u8 *)gGamesaveAsset.game_name, ext, &fileNo) == 0
                && osPfsReadWriteFile(pfs, fileNo, 0, 0, 0x20, gSaveDataBuffer) == 0) {
                buf = gSaveDataBuffer;
                hdr = buf->header;
                if (buf->headerChecksum == adler32(adler32(0, NULL, 0), hdr, 0x10)) {
                    do { // the do/while(0) keeps i and dest + i*16 in the target's registers
                        memcpy(dest + i * 0x10, hdr, 0x10);
                    } while (0);
                    continue;
                }
            }
            rs_memset(dest + i * 0x10, 0, 0x10);
        }
    }
}

u8 initSaveData(void *asset, s32 (*callback)(s32)) {
    u32 hdr[8]; // the expected EEPROM header: "GSYS" and "GAME" blocks, each with its adler32
    u8 *image;
    s32 i;
    s32 status;
    s32 cbRet;
    struct SaveCopyHeader *rec;
    s32 off;

    gSaveErrorCallback = callback;
    memcpy(&gGamesaveAsset, asset, 0x20);
    rs64_swap32(&gGamesaveAsset, 3);
    rs64_swap16(&gGamesaveAsset.company_code, 2);
    D_main_bss_8011272C = 1;
    gSaveSiMesgQueue = &gSIEventMesgQueue;
    gSaveControllerBits = gControllerBits;
    gSaveControllerStatuses = gControllerStatuses;
    gSaveDataBodySize = gGamesaveAsset.save_data_size + 0x18;
    gSaveDataBuffer = rs_malloc(gGamesaveAsset.save_data_size + 0x118, 0x81);
    gDefaultSaveDevice = gGamesaveAsset.save_file_size != 0 ? 1 : 2;
    waitForSerialIdle();
    gEepromPresent = osEepromProbe(gSaveSiMesgQueue) != 0;
    releaseSerialLock();
    if (gGamesaveAsset.save_file_size == 0) {
        goto done;
    }
    if (gEepromPresent == 0) {
        if (gSaveErrorCallback != NULL) {
            gSaveErrorCallback(8);
        }
        return 0;
    }
    if (gEepromPresent != 1) {
        goto done;
    }
    hdr[1] = 0xF5F5F5F5;
    hdr[5] = 0x47414D45;
    hdr[2] = 0x47535953;
    hdr[3] = 0xAAAAAAAA;
    hdr[7] = 0x55555555;
    hdr[6] = ((u16)gGamesaveAsset.save_data_size << 16) | gGamesaveAsset.data_copy_count;
    hdr[0] = adler32(adler32(0, NULL, 0), (u8 *)&hdr[1], 0xC);
    hdr[4] = adler32(adler32(0, NULL, 0), (u8 *)&hdr[5], 0xC);
readHeader:
    waitForSerialIdle();
    status = osEepromLongRead(gSaveSiMesgQueue, 0, gEepromHeaderReadBuf, 0x20);
    releaseSerialLock();
    if (status != 0) {
        cbRet = 0;
        if (gSaveErrorCallback != NULL) {
            cbRet = gSaveErrorCallback(9);
        }
        if (cbRet == 1) {
            goto readHeader;
        }
        gEepromPresent = 0;
        gDefaultSaveDevice = 2;
        return 0;
    }
    if (bcmp(hdr, gEepromHeaderReadBuf, 0x20) != 0) {
        cbRet = gSaveErrorCallback != NULL ? gSaveErrorCallback(8) : 0; // ternary here, not if (cb): otherwise gcc keeps the lui of the callback pointer for the cb(2) below
        if (cbRet == 1) {
            goto readHeader;
        }
        if (cbRet == 2) {
            if (gGamesaveAsset.save_file_size < (u32)(gGamesaveAsset.data_copy_count * gSaveDataBodySize + 0x20)) {
                if (gSaveErrorCallback != NULL) {
                    gSaveErrorCallback(2);
                }
                return 0;
            }
            image = rs_malloc(gGamesaveAsset.save_file_size, 8);
            rs_memset(image, 0, gGamesaveAsset.save_file_size);
            for (i = 0; i < gGamesaveAsset.data_copy_count; i++) {
                off = i * (gGamesaveAsset.save_data_size + 0x18) + 0x20;
                rec = (struct SaveCopyHeader *)(image + off);
                rec->headerChecksum = adler32(adler32(0, NULL, 0), rec->header, 0x10);
                rec->bodyChecksum = adler32(adler32(0, NULL, 0), rec->body, gGamesaveAsset.save_data_size);
            }
writeHeader:
            waitForSerialIdle();
            if (osEepromLongWrite(gSaveSiMesgQueue, 0, image, gGamesaveAsset.save_file_size) != 0) {
                releaseSerialLock();
                cbRet = gSaveErrorCallback != NULL ? gSaveErrorCallback(9) : 0; // ternary here, if (cb) in the next failure path: cross-jumping then merges only the call, as in the target
                if (cbRet == 1) {
                    goto writeHeader;
                }
                gEepromPresent = 0;
                gDefaultSaveDevice = 2;
                rs_free(image);
                return 0;
            }
            status = osEepromLongWrite(gSaveSiMesgQueue, 0, (u8 *)hdr, 0x20);
            releaseSerialLock();
            if (status != 0) {
                cbRet = 0;
                if (gSaveErrorCallback != NULL) {
                    cbRet = gSaveErrorCallback(9);
                }
                if (cbRet == 1) {
                    goto writeHeader;
                }
                gEepromPresent = 0;
                gDefaultSaveDevice = 2;
                rs_free(image);
                return 0;
            }
            rs_free(image);
            goto readHeader;
        }
        return 0;
    }
done:
    D_main_bss_801126ED = 0;
    return 1;
}

s32 freeSaveDataBuffer(void) {
    rs_free(gSaveDataBuffer);
    return 1;
}

void setSaveDataCallback(void *callback) {
    gSaveErrorCallback = (s32 (*)(s32))callback;
}

s32 writeSaveRecord(s32 mode, u32 slot, s32 rec, void *hdr, void *body, s32 size) {
    s32 result UB_INIT(0); /* left unset as in the original: only the default of the mode switch returns it
                 * unset, and every caller passes mode 1 or 2 */
    struct SaveCopyHeader *buf;
    u8 *bodyDst;
    u8 *hdrDst;

    if (mode == 0) {
        mode = gDefaultSaveDevice;
    }
    waitForSerialIdle();
    switch (mode) {
    case 1:
        buf = gSaveDataBuffer;
        rs_memset(buf, 0, gSaveDataBodySize);
        bodyDst = buf->body;
        memcpy(bodyDst, body, size);
        hdrDst = buf->header;
        memcpy(hdrDst, hdr, 0x10);
        buf->headerChecksum = adler32(adler32(0, NULL, 0), hdrDst, 0x10);
        buf->bodyChecksum = adler32(adler32(0, NULL, 0), bodyDst, gGamesaveAsset.save_data_size);
        result = 0;
        osEepromLongWrite(gSaveSiMesgQueue, ((u32)(rec * gSaveDataBodySize + 0x20) >> 3) & 0xFF,
                          gSaveDataBuffer, gSaveDataBodySize);
        break;
    case 2:
        if (slot >= 4) {
            return 0xA;
        }
        result = writePakSaveRecord(slot, rec, hdr, body, size);
        break;
    }
    releaseSerialLock();
    return result;
}

s32 readSaveRecord(s32 mode, u32 slot, s32 rec, void *dest, s32 size) {
    s32 result UB_INIT(0); /* left unset as in the original: only the default of the mode switch returns it
                 * unset, and every caller passes mode 1 or 2 */
    struct SaveCopyHeader *buf;
    u8 *body;

    if (mode == 0) {
        mode = gDefaultSaveDevice;
    }
    waitForSerialIdle();
    switch (mode) {
    case 1:
        osEepromLongRead(gSaveSiMesgQueue, ((u32)(rec * gSaveDataBodySize + 0x20) >> 3) & 0xFF,
                         gSaveDataBuffer, gSaveDataBodySize);
        buf = gSaveDataBuffer;
        if (buf->headerChecksum != adler32(adler32(0, NULL, 0), buf->header, 0x10)) {
            result = 4;
        } else {
            body = buf->body;
            if (buf->bodyChecksum != adler32(adler32(0, NULL, 0), body, gGamesaveAsset.save_data_size)) {
                result = 4;
            } else {
                memcpy(dest, body, size);
                result = 0;
            }
        }
        break;
    case 2:
        if (slot >= 4) {
            return 0xA;
        }
        result = readPakSaveRecord(slot, rec, dest, size);
        break;
    }
    releaseSerialLock();
    return result;
}

void readSaveRecordHeaders(s32 mode, u32 slot, u8 *dest) {
    struct SaveCopyHeader *buf;
    u8 *hdr;
    u8 off;
    s32 i;

    if (mode == 0) {
        mode = gDefaultSaveDevice;
    }
    waitForSerialIdle();
    switch (mode) {
    case 1:
        for (i = 0; i < gGamesaveAsset.data_copy_count; i++) {
            off = ((u32)(i * gSaveDataBodySize + 0x20) >> 3) & 0xFF;
            osEepromLongRead(gSaveSiMesgQueue, off, gSaveDataBuffer, 0x18);
            buf = gSaveDataBuffer;
            hdr = buf->header;
            if (buf->headerChecksum != adler32(adler32(0, NULL, 0), hdr, 0x10)) {
                rs_memset(dest + i * 0x10, 0, 0x10);
            } else {
                memcpy(dest + i * 0x10, hdr, 0x10);
            }
        }
        break;
    case 2:
        readPakSaveHeaders(slot, dest);
        break;
    }
    releaseSerialLock();
}

INCLUDE_ASM("asm/nonmatchings/main/save_eeprom_pak", fake_func_80006BFC);
