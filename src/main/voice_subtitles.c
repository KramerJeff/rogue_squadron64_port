// Voice subtitles: shows the voice_TXT line for the speech clip that is playing, in its own font (gSubtitleFontId).
// The line is word-wrapped once, then shown up to three lines per page, each page timed as its share of the voice's
// length. State lives in one heap struct, gActiveSubtitle (struct active_subtitle). Entry points:
// initVoiceSubtitleSystem / freeSubtitleOverlay, setActiveVoiceLine / clearActiveVoiceLine (from speech_playback.c),
// tickVoiceSubtitleDisplay (per frame) and linkHudNodeAndComputeScreenPos (adds the text to a HUD list).
#include "common.h"

#include "hud.h"
#include "game_settings.h"

#include "main/main_heap.h"
#include "main/text_files.h"
#include "main/voice_subtitles.h"
#include "main/font_and_player_anim.h"
#include "main/level_config.h"
#include "main/voice_pool.h"

struct active_subtitle {
    u16 textId; /* 0x00 */
    u8  laidOut;      /* 0x02 glyphs wrapped into lines for textId */
    u8  page;         /* 0x03 0 = not timed yet, then 1 + pages advanced */
    u8  lineCount;    /* 0x04 */
    u8  lineHeight;   /* 0x05 */
    u16 unk06;  /* 0x06 */
    u32 voiceHandle;  /* 0x08 voice the text is timed against */
    u16 pageYOffset;  /* 0x0C */
    u16 glyphsShown;  /* 0x0E */
    u16 glyphCount;   /* 0x10 */
    s16 screenX;      /* 0x12 */
    s16 screenY;      /* 0x14 */
    s16 wrapWidth;    /* 0x16 */
    f32 pageTimer;    /* 0x18 seconds left on the current page */
    f32 duration;     /* 0x1C voice length, split across the pages by line */
};

struct active_subtitle *gActiveSubtitle;
u16 gSubtitleFontId;

void initVoiceSubtitleSystem(void) {
    struct rgba color = { 0xE1, 0xAF, 0, 0xFF };
    u32 fontId;
    struct ui_element_mk2 *elem;

    loadVoiceTxtFile("voice_TXT");
    gActiveSubtitle = rs_malloc(0x20U, 0U);
    gActiveSubtitle->textId = 0xFFFF;
    setSubtitleOverlayScreenPos(0, 0);
    if (((f32)getScreenHeight() / getScreenWidth()) < 0.5f) {
        gSubtitleFontId = 0xA;
    } else {
        if (GAME_SETTING_IS_SET(1, GAME_SETTINGS_HIGH_RESOLUTION)) {
            fontId = 0xB;
        } else {
            fontId = 4;
        }
        gSubtitleFontId = fontId;
    }
    loadFont(0, gSubtitleFontId, 1, 0x12C);
    setTextLayout(1, 0, 0);
    setFontTextColor(gSubtitleFontId, 0U, &color);
    setFontText(gSubtitleFontId, "A\nA", 0, -0x64, 0xA);
    elem = getFontTextElement(gSubtitleFontId, 0U);
    elem->flags |= 0x20;
    gActiveSubtitle->lineHeight = elem->xy_offset_pointer[1].y;
}

struct subtitle_owner {
    void *pad0[2];
    struct ui_element *head;
    void *padC;
    s32 viewWidth;
    s32 viewHeight;
};

void linkHudNodeAndComputeScreenPos(struct subtitle_owner *owner) {
    struct ui_element *node;
    struct ui_element *old;

    if ((gActiveSubtitle->textId != 0xFFFF) && (gActiveSubtitle->page != 0)) {
        node = (struct ui_element *)getFontTextElement(gSubtitleFontId, 0);
        old = owner->head;
        node->prev = old;
        if (old != NULL) {
            old->next = node;
        }
        node->next = NULL;
        owner->head = node;
        node->xpos = (f32)((-owner->viewWidth / 2) + gActiveSubtitle->screenX);
        node->ypos = (f32)((owner->viewHeight / 2) + gActiveSubtitle->screenY + (s16)gActiveSubtitle->pageYOffset);
        if ((u32)(gActiveSubtitle->textId - 0x222) < 2U) {
            node->xpos = (f32)(((owner->viewWidth / 2) - node->xy_offset_pointer[node->texture_count - 1].x) - (node->xy_offset_pointer[1].x * 5));
        }
    }
}

static inline void forceSubtitleText(u16 textId) {
    if (gActiveSubtitle->textId != textId) {
        gActiveSubtitle->textId = textId;
        getVoiceText(textId);
        {
            struct active_subtitle *info = gActiveSubtitle;
            info->page = 0;
            info->voiceHandle = -1;
        }
        gActiveSubtitle->laidOut = 0;
    }
}

void tickVoiceSubtitleDisplay(f32 dt) {
    f32 duration;
    s32 wrapWidth;
    u8 *str;
    struct ui_element_mk2 *textElem;
    struct xy_offset *lineGlyphs;
    struct xy_offset *glyphs;
    s32 line;
    s32 i;
    s32 k;
    s32 lastSpace;
    s32 shift;
    s32 j;
    s32 pageGlyphs;
    s32 pageLines;

    wrapWidth = gActiveSubtitle->wrapWidth;
    if (gGameSettings.noControllerAtBoot != 0) {
        forceSubtitleText(0x222);
    } else if (DEMO_ACTIVE && !rs64_hidden(RS64_HIDE_DEMO_TEXT)) {
        forceSubtitleText(0x223);
    }
    if (gActiveSubtitle->textId == 0xFFFF) {
        return;
    }
    str = (u8 *)getVoiceTxtStringPtr(gActiveSubtitle->textId);
    if (str == NULL) {
        return;
    }
    if (gActiveSubtitle->laidOut == 0) {
        setFontText(gSubtitleFontId, (char *)str, 0, -(getScreenWidth() * 100) / 320, 10);
        textElem = getFontTextElement(gSubtitleFontId, 0);
        if (textElem->texture_count == 0) {
            gActiveSubtitle->textId = 0xFFFF;
            return;
        }
        shift = 0;
        line = shift;
        lastSpace = shift;
        gActiveSubtitle->laidOut = 1;
        gActiveSubtitle->glyphsShown = 0;
        glyphs = textElem->xy_offset_pointer;
        i = shift;
        for (k = 0; str[k] != 0; k++) {
            if (str[k] == ' ') {
                lastSpace = i;
            }
            if (getFontCharToGlyph(gSubtitleFontId)[str[k]] != 0xFF) {
                glyphs[i].x = glyphs[i].x - shift;
                if (wrapWidth < glyphs[i].x) {
                    line += gActiveSubtitle->lineHeight;
                    shift += glyphs[lastSpace].x;
                    for (j = i; j >= lastSpace; j--) {
                        glyphs[j].x = glyphs[j].x - glyphs[lastSpace].x;
                        glyphs[j].y = line;
                    }
                }
                glyphs[i].y = line;
                i++;
            }
        }
        gActiveSubtitle->lineCount = line / gActiveSubtitle->lineHeight + 1;
        {
            struct active_subtitle *info = gActiveSubtitle;
            info->glyphCount = textElem->texture_count;
            info->page = 0;
        }
    }
    {
        struct active_subtitle *info = gActiveSubtitle;
        if (info->page == 0) {
            if ((u16)(info->textId - 0x222) < 2) {
                info->pageTimer = 0.0f;
                info->page = 1;
                info->duration = 2000000.0f;
            } else if (getVoicePlaybackProgressByKey(info->voiceHandle, &duration) > 0.0f) {
                struct active_subtitle *info2 = gActiveSubtitle;
                info2->pageTimer = 0.0f;
                info2->duration = duration;
                info2->page = 1;
            }
            if (gActiveSubtitle->page == 0) {
                return;
            }
        }
    }
    gActiveSubtitle->pageTimer = gActiveSubtitle->pageTimer - dt;
    if (gActiveSubtitle->pageTimer <= 0.0f) {
        textElem = getFontTextElement(gSubtitleFontId, 0);
        if (gActiveSubtitle->glyphsShown >= gActiveSubtitle->glyphCount) {
            gActiveSubtitle->textId = 0xFFFF;
            getFontTextElement(gSubtitleFontId, 0);
            return;
        }
        if (gActiveSubtitle->page >= 2) {
            textElem->texture_id_pointer = textElem->texture_id_pointer + textElem->texture_count;
            textElem->xy_offset_pointer = textElem->xy_offset_pointer + textElem->texture_count;
        }
        pageGlyphs = 1;
        lineGlyphs = textElem->xy_offset_pointer;
        line = lineGlyphs[0].y;
        pageLines = 1;
        for (; pageGlyphs + gActiveSubtitle->glyphsShown < gActiveSubtitle->glyphCount; pageGlyphs++) {
            if (line < lineGlyphs[pageGlyphs].y) {
                if (pageLines >= 3) {
                    break;
                }
                line = lineGlyphs[pageGlyphs].y;
                pageLines++;
            }
        }
        {
            struct active_subtitle *info = gActiveSubtitle;
            info->glyphsShown = info->glyphsShown + pageGlyphs;
            textElem->texture_count = pageGlyphs;
            info->pageYOffset = -(info->lineHeight + line);
            if (info->glyphsShown >= info->glyphCount) {
                info->pageTimer = info->pageTimer + 0.5f;
            } else {
                info->page = info->page + 1;
            }
        }
        gActiveSubtitle->pageTimer = (gActiveSubtitle->duration * (f32)pageLines) / (f32)gActiveSubtitle->lineCount;
    }
}

void setSubtitleOverlayScreenPos(s16 x, s16 y) {
    gActiveSubtitle->screenX = ((x + 0x18) * (getScreenWidth())) / 320;
    gActiveSubtitle->screenY = (y * getScreenHeight()) / 224;
    gActiveSubtitle->wrapWidth = ((getScreenWidth() * 0x128) / 320) - gActiveSubtitle->screenX;
}

void freeSubtitleOverlay(void) {
    clearFontGlyphTables(gSubtitleFontId);
    rs_free(gActiveSubtitle);
}

void setActiveVoiceLine(u16 textId, u32 voiceHandle) {
    gActiveSubtitle->textId = textId;
    getVoiceText(gActiveSubtitle->textId);
    gActiveSubtitle->voiceHandle = voiceHandle;
    gActiveSubtitle->page = 0;
    gActiveSubtitle->laidOut = 0;
}

void clearActiveVoiceLine(void) {
    gActiveSubtitle->textId = 0xFFFF;
}

INCLUDE_ASM("asm/nonmatchings/main/voice_subtitles", fake_func_80056344);
