#include "BRChat.h"

#include <cstdio>
#include <cstring>
#include <cstdlib>

#include "common.h"
#include "Font.h"
#include "Sprite2d.h"
#include "Timer.h"

#if defined ANDROID
#include <android/log.h>
#define CHATLOG(...) __android_log_print(ANDROID_LOG_INFO, "BRCHAT", __VA_ARGS__)
#else
#define CHATLOG(...) ((void)0)
#endif

namespace brchat {

const size_t MAX_MESSAGES = 40;
const uint32_t MESSAGE_LIFETIME_MS = 15000;

namespace {

std::vector<Message> g_messages;
std::string g_lastSent;
std::string g_inputText;
bool g_inputOpen = false;

// ---------------------------------------------------------------------------
// Tiny JSON helpers. The chat protocol is tiny and fixed, so a full parser
// would be overkill -- but it still has to survive whatever the server sends
// (escaped quotes, unicode escapes, spaces in names, ...).
// ---------------------------------------------------------------------------

void SkipWs(const char *&p)
{
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')
		p++;
}

// Reads a JSON string value into `out`. Handles \" \\ \/ \b \f \n \r \t and
// \uXXXX (converted to UTF-8).
bool ParseString(const char *&p, std::string &out)
{
	out.clear();
	if (*p != '"')
		return false;
	p++;
	while (*p && *p != '"') {
		if (*p == '\\') {
			p++;
			switch (*p) {
			case 'n': out += '\n'; p++; break;
			case 'r': out += '\r'; p++; break;
			case 't': out += '\t'; p++; break;
			case 'b': out += '\b'; p++; break;
			case 'f': out += '\f'; p++; break;
			case 'u': {
				p++;
				unsigned code = 0;
				for (int i = 0; i < 4 && *p; i++) {
					char c = *p++;
					code <<= 4;
					if (c >= '0' && c <= '9') code |= (c - '0');
					else if (c >= 'a' && c <= 'f') code |= (c - 'a' + 10);
					else if (c >= 'A' && c <= 'F') code |= (c - 'A' + 10);
				}
				// Encode as UTF-8 (surrogate pairs are rare in chat names).
				if (code < 0x80) {
					out += (char)code;
				} else if (code < 0x800) {
					out += (char)(0xC0 | (code >> 6));
					out += (char)(0x80 | (code & 0x3F));
				} else {
					out += (char)(0xE0 | (code >> 12));
					out += (char)(0x80 | ((code >> 6) & 0x3F));
					out += (char)(0x80 | (code & 0x3F));
				}
				break;
			}
			default:
				out += *p++;
				break;
			}
		} else {
			out += *p++;
		}
	}
	if (*p != '"')
		return false;
	p++;
	return true;
}

// Reads a number or any scalar token into `out` (raw text).
bool ParseScalar(const char *&p, std::string &out)
{
	out.clear();
	while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ':' && *p != ' '
	       && *p != '\t' && *p != '\r' && *p != '\n')
		out += *p++;
	return !out.empty();
}

// Finds "key": inside the given JSON object text and returns a pointer to the
// value, or nullptr.
const char *FindValue(const char *obj, const char *key)
{
	size_t klen = strlen(key);
	const char *p = obj;
	while ((p = strchr(p, '"')) != nullptr) {
		// Read the key name.
		const char *q = p + 1;
		std::string name;
		while (*q && *q != '"') {
			if (*q == '\\' && q[1]) {
				q += 2;
				continue;
			}
			name += *q++;
		}
		if (*q != '"') break;
		q++;
		SkipWs(q);
		if (*q != ':') { p = q; continue; }
		q++;
		SkipWs(q);
		if (name == key)
			return q;
		p = q;
	}
	return nullptr;
}

// Reads the integer at `p`.
int ParseInt(const char *p)
{
	return p ? atoi(p) : 0;
}

// Strips the HTML colour markup the BR server uses for names, e.g.
// "<font color=#ff0000>Nick</font>" -> "Nick".
//
// The colour itself is kept separately so the name can be drawn in that
// colour, exactly like the BR client does (it converts the HTML span into
// an AnnotatedString with a foreground colour).
void StripHtml(const std::string &in, std::string &plain, uint32_t &rgba)
{
	plain.clear();
	rgba = 0xFFFFFFFF;

	size_t pos = 0;
	while (pos < in.size()) {
		size_t lt = in.find('<', pos);
		if (lt == std::string::npos) {
			plain += in.substr(pos);
			break;
		}
		plain += in.substr(pos, lt - pos);

		size_t gt = in.find('>', lt);
		if (gt == std::string::npos) {
			plain += in.substr(lt);
			break;
		}
		std::string tag = in.substr(lt, gt - lt + 1);

		// Look for color=#rrggbb (or #rgb) inside the tag.
		size_t c = tag.find("color");
		if (c != std::string::npos) {
			size_t hash = tag.find('#', c);
			if (hash != std::string::npos) {
				std::string hex = tag.substr(hash + 1);
				size_t end = 0;
				while (end < hex.size() && isxdigit((unsigned char)hex[end]))
					end++;
				hex = hex.substr(0, end);
				unsigned v = (unsigned)strtoul(hex.c_str(), nullptr, 16);
				if (hex.size() == 6)
					rgba = 0xFF000000u | v;
				else if (hex.size() == 3) {
					unsigned r = (v >> 8) & 0xF, g = (v >> 4) & 0xF, b = v & 0xF;
					rgba = 0xFF000000u | (r * 17) << 16 | (g * 17) << 8 | (b * 17);
				}
			}
		}

		pos = gt + 1;
	}
}

// ---------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------

// The BR client uses Montserrat; the engine only ships the GTA fonts, so the
// chat uses FONT_STANDARD for the message and FONT_HEADING for the author
// name (bold-looking, matches BR's "W400 + coloured name" closely enough).
const CRGBA COLOUR_MESSAGE(230, 230, 230, 255);
const CRGBA COLOUR_SYSTEM(255, 255, 255, 255);
const CRGBA COLOUR_YOU(255, 255, 255, 255);
const CRGBA COLOUR_SHADOW(0, 0, 0, 160);
const CRGBA COLOUR_BUBBLE(0, 0, 0, 110);

const float LINE_HEIGHT = 18.0f;
const float NAME_HEIGHT = 15.0f;

// The engine font is 8-bit: characters above 127 are looked up in
// Font.cpp's `foreign_table`, which is the GTA SA Russian charset (a CP1251
// variant). So the chat has to convert UTF-8 -> CP1251 byte -> glyph.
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

// Draws an UTF-8 string with the engine font.
void PrintUtf8(float x, float y, const std::string &s, bool rightJustify)
{
	if (s.empty())
		return;

	std::string ascii = ToFontChars(s);

	// The engine font is a fixed-width bitmap; long messages get truncated
	// instead of overflowing the buffer.
	const size_t MAX_CHARS = 400;
	if (ascii.size() > MAX_CHARS)
		ascii.resize(MAX_CHARS);

	std::vector<char> buf(ascii.begin(), ascii.end());
	buf.push_back('\0');

	wchar wbuf[MAX_CHARS + 1];
	AsciiToUnicode(buf.data(), wbuf);

	if (rightJustify)
		CFont::SetRightJustifyOn();
	else
		CFont::SetRightJustifyOff();

	CFont::PrintString(x, y, wbuf);
}

// Measures a string in the engine font (the value the font would draw).
float MeasureText(const std::string &s)
{
	std::string t = ToFontChars(s);
	if (t.size() > 400)
		t.resize(400);
	std::vector<char> buf(t.begin(), t.end());
	buf.push_back('\0');
	wchar wbuf[401];
	AsciiToUnicode(buf.data(), wbuf);
	return CFont::GetStringWidth(wbuf, false);
}

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

void AddMessage(MessageType type, const std::string &name, const std::string &text)
{
	Message msg;
	msg.type = type;
	msg.name = name;
	msg.text = text;
	msg.time = CTimer::GetTimeInMilliseconds();

	g_messages.push_back(msg);
	while (g_messages.size() > MAX_MESSAGES)
		g_messages.erase(g_messages.begin());
}

void Clear()
{
	g_messages.clear();
}

const std::vector<Message> &GetMessages()
{
	return g_messages;
}

const std::string &GetLastSent()
{
	return g_lastSent;
}

void ClearLastSent()
{
	g_lastSent.clear();
}

bool IsInputOpen()
{
	return g_inputOpen;
}

void SetInputOpen(bool open)
{
	g_inputOpen = open;
	if (!open)
		g_inputText.clear();
}

const std::string &GetInputText()
{
	return g_inputText;
}

void SetInputText(const std::string &text)
{
	g_inputText = text;
}

bool HandlePacket(const std::string &json)
{
	if (json.empty())
		return false;

	const char *t = FindValue(json.c_str(), "t");
	if (!t)
		return false;

	int type = ParseInt(t);

	if (type == 1) {
		// Vote / action request. The BR client sends {"t":1} when the player
		// taps the vote button next to a message.
		return true;
	}

	const char *tx = FindValue(json.c_str(), "tx");
	if (!tx)
		return false;

	if (*tx == '"') {
		// Outgoing message from the local player.
		const char *p = tx;
		std::string text;
		if (!ParseString(p, text))
			return false;
		g_lastSent = text;
		return true;
	}

	if (*tx != '[')
		return false;

	// Incoming batch of messages.
	const char *p = tx + 1;
	while (true) {
		SkipWs(p);
		if (*p == ']')
			break;
		if (*p == '\0')
			break; // truncated packet -- stop instead of looping forever
		if (*p != '{') {
			// Unexpected token -- skip to the next ',' or ']'.
			while (*p && *p != ',' && *p != ']')
				p++;
			if (*p == ',')
				p++;
			else if (*p == '\0')
				break;
			continue;
		}

		// Find the end of this object (no nested objects in the protocol).
		const char *objStart = p;
		int depth = 0;
		bool inString = false;
		while (*p) {
			if (inString) {
				if (*p == '\\' && p[1])
					p++;
				else if (*p == '"')
					inString = false;
			} else {
				if (*p == '"')
					inString = true;
				else if (*p == '{')
					depth++;
				else if (*p == '}') {
					depth--;
					if (depth == 0) {
						p++;
						break;
					}
				}
			}
			p++;
		}
		std::string obj(objStart, p - objStart);

		std::string text, name;
		const char *v;

		v = FindValue(obj.c_str(), "text");
		if (v && *v == '"') {
			const char *q = v;
			ParseString(q, text);
		}
		v = FindValue(obj.c_str(), "name");
		if (v && *v == '"') {
			const char *q = v;
			ParseString(q, name);
		}

		int mtype = 2;
		v = FindValue(obj.c_str(), "type");
		if (v)
			mtype = ParseInt(v);

		MessageType mt = MessageType::Enemy;
		if (mtype == 1)
			mt = MessageType::Mine;
		else if (mtype == 3)
			mt = MessageType::Middle;

		AddMessage(mt, name, text);

		SkipWs(p);
		if (*p == ',')
			p++;
	}

	return true;
}

// ---------------------------------------------------------------------------
// Rendering
// ---------------------------------------------------------------------------

void Draw()
{
	if (g_messages.empty() && !g_inputOpen)
		return;

	const uint32_t now = CTimer::GetTimeInMilliseconds();

	// Drop messages that timed out (but keep the ones while the player is
	// typing, so the conversation stays visible).
	while (!g_messages.empty() && !g_inputOpen &&
	       now - g_messages.front().time > MESSAGE_LIFETIME_MS)
		g_messages.erase(g_messages.begin());

	if (g_messages.empty() && !g_inputOpen)
		return;

	// Draw the bubble background for every message.
	RwRenderStateSet(rwRENDERSTATEVERTEXALPHAENABLE, (void*)FALSE);
	RwRenderStateSet(rwRENDERSTATESRCBLEND, (void*)rwBLENDSRCALPHA);
	RwRenderStateSet(rwRENDERSTATEDESTBLEND, (void*)rwBLENDINVSRCALPHA);

	static CSprite2d sprite;
	sprite.m_pTexture = nil;

	const float maxWidth = SCREEN_SCALE_X(320.0f);
	const float x = SCREEN_SCALE_X(24.0f);
	const float bottom = SCREEN_SCALE_FROM_BOTTOM(150.0f);

	// Work out how tall the block is, then draw from the bottom up.
	struct Line {
		const Message *msg;
		std::string plainName;
		uint32_t nameColour;
		std::string text;
		float y;
	};
	std::vector<Line> lines;

	CFont::SetScale(SCREEN_SCALE_X(0.55f), SCREEN_SCALE_Y(0.62f));
	CFont::SetJustifyOff();
	CFont::SetCentreOff();
	CFont::SetPropOff();
	CFont::SetFontStyle(FONT_STANDARD);
	CFont::SetDropShadowPosition(1);
	CFont::SetDropColor(COLOUR_SHADOW);
	CFont::SetBackgroundOff();

	float y = bottom;
	for (size_t i = g_messages.size(); i-- > 0;) {
		const Message &m = g_messages[i];
		if (now - m.time > MESSAGE_LIFETIME_MS && !g_inputOpen)
			continue;

		Line l;
		l.msg = &m;
		StripHtml(m.name, l.plainName, l.nameColour);
		l.text = m.text;
		l.y = y;
		lines.push_back(l);

		y -= LINE_HEIGHT;
		if (m.type == MessageType::Enemy && !l.plainName.empty())
			y -= NAME_HEIGHT;
		if (y < SCREEN_SCALE_Y(60.0f))
			break;
	}

	for (size_t i = 0; i < lines.size(); i++) {
		const Line &l = lines[i];
		const Message &m = *l.msg;

		float textY = l.y;

		// Black rounded bubble behind the message.
		float textWidth = SCREEN_SCALE_X(6.0f);
		{
			textWidth = MeasureText(l.text) + SCREEN_SCALE_X(12.0f);
			if (textWidth > maxWidth)
				textWidth = maxWidth;
		}

		float bx1, bx2;
		if (m.type == MessageType::Mine) {
			bx2 = SCREEN_SCALE_FROM_RIGHT(24.0f);
			bx1 = bx2 - textWidth;
		} else {
			bx1 = x;
			bx2 = x + textWidth;
		}

		const float bubbleTop = textY - SCREEN_SCALE_Y(16.0f);
		const float bubbleH = SCREEN_SCALE_Y(17.0f);
		sprite.Draw(CRect(bx1, bubbleTop, bx2, bubbleTop + bubbleH), COLOUR_BUBBLE);

		if (m.type == MessageType::Mine) {
			// "Вы <text>" -- the BR client puts the player's own messages on
			// the right, right-aligned.
			CFont::SetColor(COLOUR_YOU);
			PrintUtf8(bx2 - SCREEN_SCALE_X(6.0f), textY, l.text, true);
		} else if (m.type == MessageType::Middle) {
			// System message -- centred on screen.
			CFont::SetColor(COLOUR_SYSTEM);
			const float w = MeasureText(l.text);
			const float cx = SCREEN_WIDTH / 2.0f;
			PrintUtf8(cx - w / 2.0f, textY, l.text, false);
		} else {
			// Author name on its own line, coloured like the BR client.
			if (!l.plainName.empty()) {
				CRGBA nc((uint8)(l.nameColour >> 24), (uint8)(l.nameColour >> 16),
				         (uint8)(l.nameColour >> 8), (uint8)l.nameColour);
				CFont::SetColor(nc);
				CFont::SetFontStyle(FONT_HEADING);
				PrintUtf8(bx1 + SCREEN_SCALE_X(6.0f), textY - NAME_HEIGHT, l.plainName, false);
				CFont::SetFontStyle(FONT_STANDARD);
			}
			CFont::SetColor(COLOUR_MESSAGE);
			PrintUtf8(bx1 + SCREEN_SCALE_X(6.0f), textY, l.text, false);
		}
	}

	// While the player types, show the input box with what has been typed.
	if (g_inputOpen) {
		const float iy = SCREEN_SCALE_FROM_BOTTOM(150.0f) + SCREEN_SCALE_Y(22.0f);
		const float iw = SCREEN_SCALE_X(260.0f);
		sprite.Draw(CRect(x, iy - SCREEN_SCALE_Y(18.0f), x + iw, iy), CRGBA(0, 0, 0, 160));
		CFont::SetColor(CRGBA(255, 255, 255, 255));
		PrintUtf8(x + SCREEN_SCALE_X(6.0f), iy, g_inputText + "_", false);
	}

	// Leave the font in a sane state for whatever draws next (the HUD prints
	// more text after this call).
	CFont::SetRightJustifyOff();
	CFont::SetCentreOff();
	CFont::SetFontStyle(FONT_STANDARD);
	CFont::SetDropShadowPosition(1);
	CFont::SetColor(CRGBA(255, 255, 255, 255));

	sprite.m_pTexture = nil;
}

} // namespace brchat
