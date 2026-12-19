#ifndef __GTA_FONTCHARSET_H__
#define __GTA_FONTCHARSET_H__

#include <cstdint>
#include <string>

// The engine font is 8-bit. Black Russia ships its own Russian font, whose
// character codes are NOT CP1251: the Cyrillic letters live in the block
// 0x80..0xAD (and partly in the ASCII slots), so every text that is not plain
// ASCII has to be converted into the charset of that font before it is handed
// to the font.
//
// The functions here are shared by the chat and by the text system, which
// adds the strings of the new menus.

// Unicode code point -> the byte the font expects (0 if the font has no glyph).
uint16_t Utf8ToFontChar(uint32_t cp);

// Decodes one UTF-8 code point, advancing `i`.
uint32_t NextCodePoint(const std::string &s, size_t &i);

// Converts UTF-8 to the engine font's 8-bit charset.
std::string ToFontChars(const std::string &s);

#endif // __GTA_FONTCHARSET_H__
