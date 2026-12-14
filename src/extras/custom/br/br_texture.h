// br_texture.h — загрузчик BR .btx (KTX 11 + ASTC / RGBA8 / ETC1).
//
// Три кодека по плану: ASTC 6x6 (основной), RGBA8 (raw), ETC1 (меньшинство).
// На Android/GLES3.2 ASTC грузится аппаратно (GL_KHR_texture_compression_astc_ldr),
// декодер нужен только для десктопа и ETC1.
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

// Информация без распаковки пикселей.
bool ParseBtxHeader(const void *data, size_t size, BtxInfo *out);

// Загрузка .btx как RwTexture.
//  - RGBA8: RwImage → RwRaster → RwTexture (straightforward)
//  - ASTC на GLES3: glCompressedTexImage2D; здесь пока простой путь через
//    RwRasterCreate + lock/memcpy после декода (fallback).
//  - ETC1: требует декодера; пока возвращает nullptr с логом.
RwTexture *LoadBtxAsTexture(const char *name);

// Отладочная загрузка первой текстуры (после Rw-инициализации).
void DebugLoadFirstTexture();

} // namespace br
