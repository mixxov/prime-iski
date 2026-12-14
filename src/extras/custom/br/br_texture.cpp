// br_texture.cpp — see br_texture.h
#include "br_texture.h"

#include <cstring>
#include <vector>

#include "common.h"
#include "br_catalog.h"

#if defined ANDROID
#include <android/log.h>
#define BTLOG(...) __android_log_print(ANDROID_LOG_INFO, "BRTEX", __VA_ARGS__)
#else
#define BTLOG(...) debug(__VA_ARGS__)
#endif

static inline uint32_t rd32(const uint8_t *p)
{
	uint32_t v;
	memcpy(&v, p, 4);
	return v;
}

static const uint8_t KTX_ID[12] = {
	0xAB, 'K', 'T', 'X', ' ', '1', '1', 0xBB, 0x0D, 0x0A, 0x1A, 0x0A
};

bool br::ParseBtxHeader(const void *data, size_t size, BtxInfo *out)
{
	if (!data || size < 0x40 || memcmp(data, KTX_ID, 12) != 0)
		return false;
	const uint8_t *p = (const uint8_t *)data;

	// KTX 11 header fields (all little-endian from byte 12):
	// 0x0C endianness, 0x10 glType, 0x14 glTypeSize, 0x18 glFormat,
	// 0x1C glInternalFormat, 0x20 glBaseInternalFormat,
	// 0x24 width, 0x28 height, 0x2C depth,
	// 0x30 arrayElements, 0x34 faces, 0x38 mipLevels,
	// 0x3C keyValueBytes
	uint32_t glType = rd32(p + 0x10);
	uint32_t glFormat = rd32(p + 0x18);
	uint32_t glInternal = rd32(p + 0x1C);

	out->width = (RwInt32)rd32(p + 0x24);
	out->height = (RwInt32)rd32(p + 0x28);
	out->mipLevels = (RwInt32)rd32(p + 0x38);
	out->glInternalFormat = glInternal;

	// ASTC internal formats: 0x93B0..0x93C7 (OpenGL GL_COMPRESSED_*_ASTC_*_KHR)
	static const int blocks[24][2] = {
		{4,4},{4,5},{5,4},{5,5},{6,5},{5,6},{6,6},{8,5},
		{5,8},{8,6},{6,8},{8,8},{10,5},{5,10},{10,6},{6,10},
		{8,10},{10,8},{10,10},{12,10},{10,12},{12,12},{6,6},{8,8}
	};
	if (glInternal >= 0x93B0 && glInternal <= 0x93C7) {
		out->codec = BtxCodec::Astc;
		out->astcBlockX = blocks[glInternal - 0x93B0][0];
		out->astcBlockY = blocks[glInternal - 0x93B0][1];
	} else if (glType == 0x1401 && (glFormat == 0x1908 || glFormat == 0x1907)) {
		out->codec = BtxCodec::Rgba8;
	} else if (glInternal == 0x8D64 || glFormat == 0x8D64) {
		out->codec = BtxCodec::Etc1;
	} else {
		out->codec = BtxCodec::Unknown;
	}
	return true;
}

RwTexture *br::LoadBtxAsTexture(const char *name)
{
	std::vector<uint8_t> raw;
	if (!GetCatalog().Read(name, raw)) {
		BTLOG("texture %s not found", name);
		return nullptr;
	}
	BtxInfo info;
	if (!ParseBtxHeader(raw.data(), raw.size(), &info)) {
		BTLOG("texture %s: bad KTX header", name);
		return nullptr;
	}

	uint32_t kv = rd32(raw.data() + 0x3C);
	size_t dataOff = 0x40 + kv;

	if (info.codec == BtxCodec::Rgba8) {
		// mip 0 size = ceil(w/4)*ceil(h/4)*16 for ASTC, but for RGBA8:
		size_t need = (size_t)info.width * (size_t)info.height * 4;
		if (dataOff + 4 + need > raw.size()) {
			BTLOG("texture %s: RGBA8 payload truncated", name);
			return nullptr;
		}
		RwImage *img = RwImageCreate(info.width, info.height, 32);
		if (!img)
			return nullptr;
		RwImageAllocatePixels(img);
		uint8_t *dst = RwImageGetPixels(img);
		int32 stride = RwImageGetStride(img);
		const uint8_t *src = raw.data() + dataOff + 4;
		for (int y = 0; y < info.height; y++)
			memcpy(dst + (size_t)y * stride, src + (size_t)y * info.width * 4,
			       (size_t)info.width * 4);

		int32 w, h, d, f;
		RwImageFindRasterFormat(img, rwRASTERTYPETEXTURE, &w, &h, &d, &f);
		RwRaster *ras = RwRasterCreate(w, h, d, f);
		if (ras) {
			RwRasterSetFromImage(ras, img);
			RwTexture *tex = RwTextureCreate(ras);
			BTLOG("texture %s: RGBA8 %dx%d -> %p", name, info.width, info.height, (void*)tex);
			RwImageDestroy(img);
			return tex;
		}
		RwImageDestroy(img);
		return nullptr;
	}

	if (info.codec == BtxCodec::Astc) {
		// ASTC is compressed; a full upload path needs direct GL calls.
		// Report the exact payload so the GL path can be added next.
		uint32_t mipSize = 0;
		if (dataOff + 4 <= raw.size())
			mipSize = rd32(raw.data() + dataOff);
		BTLOG("texture %s: ASTC %dx%d %dx%d mip0=%u B — compressed path pending",
		      name, info.astcBlockX, info.astcBlockY, info.width, info.height, mipSize);
		return nullptr;
	}

	BTLOG("texture %s: codec=%d not supported yet", name, (int)info.codec);
	return nullptr;
}

void br::DebugLoadFirstTexture()
{
	// gui_textures.bpc has PNGs; try a known .btx from a texture archive.
	RwTexture *t = LoadBtxAsTexture("radar00.btx");
	BTLOG("DebugLoadFirstTexture: %s", t ? "OK" : "FAILED (RGBA8/compressed pending)");
}
