#ifndef MAIN_FONT_AND_PLAYER_ANIM_H
#define MAIN_FONT_AND_PLAYER_ANIM_H

#include "PR/ultratypes.h"
#include "common_types.h"
#include "hud.h"

void loadFont(u32 uiList, u16 fontId, u16 slotCount, u16 maxGlyphs);
void loadFontIcons(u8);
void setFontTextAlpha(u16 fontId, u16 slot, u8 alpha);
f32 scaleFontTextAboutCenter(u16 fontId, u16 slot, f32 scale); // returns the y offset it applied
struct ui_element_mk2 *createBlankGlyphElement(s16, s16);
s16  getGlyphWidthByTextureId(u16, u16);
void initFonts(void);
void clearFontGlyphTables(u16);
u8 *getFontCharToGlyph(u8);
struct ui_element_mk2 *getFontTextElement(u16, u16);
void insertFontTextElements(u16, u8);
struct ui_element *setFontText(u16 fontId, char *text, u16 slot, s16 x, s16 y);
void setTextLayout(s8 flags, s16 alignWidth, s16 wrapWidth);
void setTextLineStartCallback(s16 (*)(s16));
void setFontTextColor(u16, u16, struct rgba*);
void clearFontTabStops(u16);
u16  getGlyphTextureIdS(u16, u8);
u16  getGlyphTextureIdA(u16 fontId, s32 charCode);
s16  getGlyphWidth(u16, u8);
s16  getFontTextureHeight(u16);
s16  getFontTextHeight(u16, u16);
s16  getFontLineHeight(u16);
void setFontUseTexturesA(u16, u8);
s16 getTextLineStartX(s16);
struct TypewriterText;
u8   isTextCrossFadeActive(s8 *);
u8   isTypewriterIdle(struct TypewriterText *);

/* Definitions in main/font_and_player_anim.c. */
struct TextCrossFade;
struct ui_element_mk2;
struct UnkAnimChannelRef;
struct UnkAnimChannelCount;
struct TextCrossFade * createTextCrossFade(u16 fontId, char *text, u16 fadeSpeed, u16 slot, s16 x, s16 y);
u8 crossFadeToText(struct TextCrossFade *fade, char *text);
void updateTextCrossFade(struct TextCrossFade *fade, f32 alphaScale, f32 dt);
struct TypewriterText * createTypewriterText(u16 fontId, s8 glyphsPerSecond, u16 slot, s16 x, s16 y, u8 alpha, f32 scale);
void startTypewriterText(struct TypewriterText *tw, char *text, s8 trailGlyphs);
u8 updateTypewriterText(struct TypewriterText *tw, f32 dt);
void setFontTabStops(u16 fontId, UNIDENTIFIED_TYPE *tabStops, u8 count);
struct ui_element_mk2 * getCrossFadeCurrentElement(struct UnkAnimChannelRef *fade);
struct ui_element_mk2 * getCrossFadePreviousElement(struct UnkAnimChannelRef *fade);
s32 identityReturnArg(s32 value);
s32 getTypewriterCursor(struct UnkAnimChannelCount *tw);
void startTypewriterScroll(struct TypewriterText *tw);

#endif
