#ifndef __GTA_FONTCHARSET_H__
#define __GTA_FONTCHARSET_H__

#include <cstdint>
#include <string>

// The engine font is 8-bit: the characters above 127 are looked up in the
// `foreign_table` of Font.cpp, which is the GTA SA Russian charset (a CP1251
// variant). So every text that is not plain ASCII has to be converted into
// the CP1251 byte values before it is handed to the font.
//
// The functions here are shared by the chat and by the text system, which
// adds the strings of the new menus.

// Unicode code point -> CP1251 byte (0 if the font has no glyph for it).
uint16_t Utf8ToCp1251(uint32_t cp);

// Decodes one UTF-8 code point, advancing `i`.
uint32_t NextCodePoint(const std::string &s, size_t &i);

// Converts UTF-8 to the engine font's 8-bit charset.
std::string ToFontChars(const std::string &s);

#endif // __GTA_FONTCHARSET_H__
