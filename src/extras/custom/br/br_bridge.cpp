// br_bridge.cpp — see br_bridge.h
#include "br_bridge.h"

#include "common.h"
#include "br_catalog.h"
#include "br_mod.h"

#if defined ANDROID
#include <android/log.h>
#define BRLOG(...) __android_log_print(ANDROID_LOG_INFO, "BRMODEL", __VA_ARGS__)
#else
#define BRLOG(...) debug(__VA_ARGS__)
#endif

RpClump *br::LoadModAsClump(const char *name)
{
	std::vector<uint8_t> raw;
	if (!GetCatalog().Read(name, raw)) {
		BRLOG("model %s not found in catalog", name);
		return nullptr;
	}

	std::vector<uint8_t> rw;
	int variant = -1;
	if (!DecryptMod(raw.data(), raw.size(), rw, &variant)) {
		BRLOG("model %s: DecryptMod failed", name);
		return nullptr;
	}
	// BR и librw используют ОДНО соглашение: size НЕ включает 12-байтный
	// заголовок (подтверждено эталоном brformats.h:writeNode). Никакого
	// "size += 12" — он даёт чтение на 12 байт дальше и stack corruption.
	BRLOG("model %s: variant=%d, rw=%d bytes (no size fixup)",
	      name, variant, (int)rw.size());

	RwMemory mem;
	mem.start = rw.data();
	mem.length = rw.size();
	RwStream *stream = RwStreamOpen(rwSTREAMMEMORY, rwSTREAMREAD, &mem);
	if (!stream) {
		BRLOG("model %s: RwStreamOpen failed", name);
		return nullptr;
	}
	RpClump *clump = nullptr;
	if (RwStreamFindChunk(stream, rwID_CLUMP, nil, nil)) {
		clump = RpClumpStreamRead(stream);
		BRLOG("model %s: clump=%p variant=%d rw=%d bytes", name, (void*)clump, variant, (int)rw.size());
	} else {
		BRLOG("model %s: no CLUMP chunk (first bytes %02x %02x %02x %02x)",
			name, rw[0], rw[1], rw[2], rw[3]);
	}
	RwStreamClose(stream, &mem);
	return clump;
}

void br::DebugLoadFirstModel()
{
	// arrow.mod is the smallest well-formed model; use it as the canary.
	RpClump *c = LoadModAsClump("arrow.mod");
	BRLOG("DebugLoadFirstModel: %s", c ? "OK" : "FAILED");
}
