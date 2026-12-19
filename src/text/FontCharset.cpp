#include "common.h"

#include "FontCharset.h"

// The engine font is 8-bit. The Black Russia client ships its own Russian font
// (MODELS/FONTS_R.TXD) whose character codes are NOT CP1251 - the client packs
// every Cyrillic letter into its own slots:
//
//   0x80..0x96  ->  Б В Г Д Ж З И Й Л М Н П У Ф Х Ч Ш Щ Ы Ь Э Ю Я
//   0x97..0xAD  ->  the very same sequence again
//   0x41 0x43 0x45 0x4B 0x4F 0x50 0x79  ->  А С Е К О Р Т
//   0x61 0x65                            ->  А Е (the font is a caps-only font)
//
// The mapping below was recovered from the Russian language file of the client
// (TEXT/russian.gxt), where every string is stored with exactly those bytes.
//
// The font has no glyph for Ц, so it falls back to '?'.

namespace {
// The 23 letters of the Cyrillic block the font provides, in the order of the
// slots 0x80..0x96 (the block 0x97..0xAD repeats it).
const uint16_t gs_aCyrillicBlock[23] = {
	0x0411, // Б
	0x0412, // В
	0x0413, // Г
	0x0414, // Д
	0x0416, // Ж
	0x0417, // З
	0x0418, // И
	0x0419, // Й
	0x041B, // Л
	0x041C, // М
	0x041D, // Н
	0x041F, // П
	0x0423, // У
	0x0424, // Ф
	0x0425, // Х
	0x0427, // Ч
	0x0428, // Ш
	0x0429, // Щ
	0x042B, // Ы
	0x042C, // Ь
	0x042D, // Э
	0x042E, // Ю
	0x042F, // Я
};

// The letters the font keeps in the ASCII slots.
const uint16_t gs_aCyrillicAscii[11] = {
	0x0410, // А
	0x0421, // С
	0x0415, // Е
	0x041A, // К
	0x041E, // О
	0x0420, // Р
	0x0422, // Т
	0x0410, // А (the lowercase slot holds the caps glyph too)
	0x0415, // Е
	0x0426, // Ц
	0x0426, // Ц
};
const uint8_t gs_aCyrillicAsciiSlot[11] = {
	0x41, 0x43, 0x45, 0x4B, 0x4F, 0x50, 0x79, 0x61, 0x65, 0x56, 0x76,
};
} // namespace

// Unicode code point -> the byte the font expects (0 if the font has no glyph).
uint16_t Utf8ToFontChar(uint32_t cp)
{
	// The Cyrillic block of the font.
	if (cp >= 0x0410 && cp <= 0x042F) {
		for (int i = 0; i < 23; i++) {
			if (gs_aCyrillicBlock[i] == cp)
				return (uint16_t)(0x80 + i);
		}
		// The letters that live in the ASCII slots.
		for (int i = 0; i < 11; i++) {
			if (gs_aCyrillicAscii[i] == cp)
				return gs_aCyrillicAsciiSlot[i];
		}
		return 0;
	}
	// The lowercase letters are drawn with the caps glyphs of the font.
	if (cp >= 0x0430 && cp <= 0x044F)
		return Utf8ToFontChar(cp - 0x20);
	// Ё and ё have no glyph.
	if (cp == 0x0401 || cp == 0x0451)
		return 0;

	// The punctuation the BR server sends in the chat.
	switch (cp) {
	case 0x2014: return 0x97; // em dash
	case 0x2013: return 0x96; // en dash
	case 0x2018: return 0x92; // left single quote
	case 0x2019: return 0x92; // right single quote
	case 0x201C: return 0x93; // left double quote
	case 0x201D: return 0x93; // right double quote
	case 0x2026: return 0x85; // ellipsis
	case 0x00A0: return ' ';  // nbsp
	default: break;
	}

	// Latin-1 punctuation the font shares with ASCII.
	if (cp >= 0x00A1 && cp <= 0x00BF) {
		switch (cp) {
		case 0x00A9: return 0xA9; // (c)
		case 0x00AB: return 0xAB;
		case 0x00BB: return 0xBB;
		case 0x00B0: return 0xB0;
		case 0x00B1: return 0xB1;
		case 0x00B5: return 0xB5;
		case 0x00B6: return 0xB6;
		case 0x00B7: return 0xB7;
		case 0x00B8: return 0xB8;
		case 0x00B9: return 0xB9;
		case 0x00BD: return 0xBD;
		default: break;
		}
	}

	return 0;
}

// Decodes one UTF-8 code point, advancing `i`.
uint32_t NextCodePoint(const std::string &s, size_t &i)
{
	unsigned char c = (unsigned char)s[i];
	if (c < 0x80) {
		i++;
		return c;
	}
	int extra;
	uint32_t cp;
	if ((c & 0xE0) == 0xC0) { extra = 1; cp = c & 0x1F; }
	else if ((c & 0xF0) == 0xE0) { extra = 2; cp = c & 0x0F; }
	else if ((c & 0xF8) == 0xF0) { extra = 3; cp = c & 0x07; }
	else { i++; return '?'; }

	if (i + (size_t)extra >= s.size()) {
		// Truncated sequence at the end of the string.
		i = s.size();
		return '?';
	}
	for (int k = 1; k <= extra; k++) {
		unsigned char cc = (unsigned char)s[i + (size_t)k];
		if ((cc & 0xC0) != 0x80) {
			i++;
			return '?';
		}
		cp = (cp << 6) | (cc & 0x3F);
	}
	i += (size_t)extra + 1;
	return cp;
}

// Converts UTF-8 to the engine font's 8-bit charset.
std::string ToFontChars(const std::string &s)
{
	std::string out;
	out.reserve(s.size());
	size_t i = 0;
	while (i < s.size()) {
		uint32_t cp = NextCodePoint(s, i);
		if (cp < 0x80) {
			out += (char)cp;
			continue;
		}
		uint16_t c = Utf8ToFontChar(cp);
		out += c ? (char)c : '?';
	}
	return out;
}
