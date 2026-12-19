#include "common.h"

#include "FontCharset.h"

// The engine font is 8-bit: characters above 127 are looked up in
// Font.cpp's `foreign_table`, which is the GTA SA Russian charset (a CP1251
// variant). So the text has to be converted UTF-8 -> CP1251 byte -> glyph.
//
// The table below is the CP1251 layout the Russian font expects:
//
//   0xC0..0xFF -> uppercase/lowercase Cyrillic (А..я)
//   0xA8..0xBF -> the Ukrainian/Belarusian extras Й І Ў Ї Є Ѕ Ї
//   0x80..0xBF -> punctuation and Ё/ё
//
// Chars the font cannot show become '?'.

// Unicode code point -> CP1251 byte (0 if the font has no glyph for it).
uint16_t Utf8ToCp1251(uint32_t cp)
{
	// Cyrillic uppercase А..Я = U+0410..U+042F -> 0xC0..0xDF
	if (cp >= 0x0410 && cp <= 0x042F)
		return (uint16_t)(0xC0 + (cp - 0x0410));
	// Cyrillic lowercase а..я = U+0430..U+044F -> 0xE0..0xFF
	if (cp >= 0x0430 && cp <= 0x044F)
		return (uint16_t)(0xE0 + (cp - 0x0430));
	// Ё U+0401 -> 0xA8, ё U+0451 -> 0xB8
	if (cp == 0x0401) return 0xA8;
	if (cp == 0x0451) return 0xB8;
	// Й U+0419 -> 0xA9 (the font puts it in the punctuation block)
	if (cp == 0x0419) return 0xA9;
	if (cp == 0x0439) return 0xB9;
	// Ukrainian І U+0406 -> 0xAA, Ї U+0407 -> 0xAF, Є U+0404 -> 0xAC
	if (cp == 0x0406) return 0xAA;
	if (cp == 0x0407) return 0xAF;
	if (cp == 0x0404) return 0xAC;
	// Ў U+040E -> 0xAB, Ѕ U+0405 -> 0xAD
	if (cp == 0x040E) return 0xAB;
	if (cp == 0x0405) return 0xAD;
	// Ъ U+042A -> 0xAE (the font has it in the punctuation block)
	if (cp == 0x042A) return 0xAE;
	if (cp == 0x044A) return 0xBE;
	// « U+00AB -> 0xAB-ish; the Russian font uses 0xAB for the left quote
	// and 0xBB for the right one, which are already covered above.
	if (cp == 0x00AB) return 0xAB;
	if (cp == 0x00BB) return 0xBB;
	// Typographic quotes and dashes the BR server sends in chat.
	if (cp == 0x2014 || cp == 0x2013) return 0x97; // em/en dash
	if (cp == 0x2018 || cp == 0x2019) return 0x92; // quotes
	if (cp == 0x201C || cp == 0x201D) return 0x93; // quotes
	if (cp == 0x2026) return 0x85;                // ellipsis
	if (cp == 0x00A0) return ' ';                // nbsp

	// Latin-1 range that CP1251 shares with ASCII in the 0x80..0xBF block.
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
		uint16_t c = Utf8ToCp1251(cp);
		out += c ? (char)c : '?';
	}
	return out;
}
