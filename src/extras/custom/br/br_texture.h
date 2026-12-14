// br_texture.h — BR .btx loader (KTX 11 + ASTC / RGBA8 / ETC1).
//
// Three codecs per plan: ASTC 6x6, RGBA8 (raw), ETC1.
// On Android/GLES3.2 ASTC uploads natively via glCompressedTexImage2D;
// a decoder is only needed on desktop/old GPUs and for ETC1.
#pragma once

#include "rwcore.h"

namespace br {

enum class BtxCodec { Astc, Rgba8, Etc1, Unknown };

struct BtxInfo {
	BtxCodec codec = BtxCodec::Unknown;
	RwInt32 width = 0;
	RwInt32 height = 0;
	RwInt32 mipLevels = 0;
	int astcBlockX = 0;
	int astcBlockY = 0;
	RwUInt32 glInternalFormat = 0;
};

// Header-only inspection, no pixel decoding.
bool ParseBtxHeader(const void *data, size_t size, BtxInfo *out);

// Load .btx as RwTexture.
//  - RGBA8: RwImage -> RwRaster -> RwTexture
//  - ASTC: compressed GL path still pending (logs exact payload)
//  - ETC1: needs a decoder (returns nullptr, logged)
RwTexture *LoadBtxAsTexture(const char *name);

// Debug probe, call only after Rw init.
void DebugLoadFirstTexture();

} // namespace br
