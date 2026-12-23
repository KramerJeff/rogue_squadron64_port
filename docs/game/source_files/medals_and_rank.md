# menu_overlay/medals_and_rank

## Data and bss

`menu_overlay/1346B0.data` (0x10) links right after this file's `.data`, the last in the menu overlay, so this file
owns it (`tools/data_owners.txt`: `asm/data/menu_overlay/1346B0.data.o 0x0 0x10 src/menu_overlay/medals_and_rank.c`).
Defined `char *gCreditsTextPtr = creditsString;` and the non-zero pad `u32 D_menu_overlay_800CD514[3]`. The yaml
line is now `.data` under this file's name. `creditsString` stays in `10EDA0.rodata`, declared `extern char
creditsString[]` in `include/menu_overlay/medals_and_rank.h`, with `extern char *gCreditsTextPtr`; menu_screens's
local `extern s32 gCreditsTextPtr` is gone and `allocCreditsState` casts it to `s32`. check_func: OBJECT MATCH.

## Credits text (Task 9, 2026-12-13)

The standalone rodata `menu_overlay/10EDA0` (`creditsString`, 0x1670) is this file's. It holds the 5731-byte
credits text with its NUL (0x1664), then 3 junk words (`0xC7C00024 0x44801000 0x4602003C`). Its only user is
`gCreditsTextPtr`. It follows this file's junk pad word `datajunk` (`0x8FC200C0`), so it was emitted after the
other rodata. `gCreditsTextPtr` is now initialised with the text as a string literal. It is defined at the end of
the file, after `datajunk`, with `D_menu_overlay_800CD514` and then
`static const u32 rodata_padding_medals_and_rank[] UNUSED` for the junk words (a filler listed here). The `.data`
order is unchanged. The text uses `\t` and `\n` and octal escapes for its three Latin-1 letters (`\344`, `\351`, `\374`).
`extern char creditsString[]` left `include/menu_overlay/medals_and_rank.h`, and the label left
`symbol_files/menu_overlay.txt`. Before the flip, the candidate `.rodata` (0x1690) equalled the reference
`.rodata` followed by the 10EDA0 bytes. After the flip and snapshot: OBJECT MATCH.
