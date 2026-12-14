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
	if (!data || size < 0x40)
		return false;
	const uint8_t *base = (const uint8_t *)data;
	// BR .btx: 4-byte prefix, then the KTX 11 identifier.
	const uint8_t *p = nullptr;
	for (size_t i = 0; i + 12 <= size; i++) {
		if (memcmp(base + i, KTX_ID, 12) == 0) { p = base + i; break; }
	}
	if (!p)
		return false;
	const uint8_t *h = p + 12; // KTX fields begin after the 12-byte identifier
	if ((size_t)(h - base) + 0x40 > size)
		return false;

	uint32_t glType = rd32(h + 0x10);
	uint32_t glFormat = rd32(h + 0x18);
	uint32_t glInternal = rd32(h + 0x1C);

	out->width = (RwInt32)rd32(h + 0x24);
	out->height = (RwInt32)rd32(h + 0x28);
	out->mipLevels = (RwInt32)rd32(h + 0x38);
	out->glInternalFormat = glInternal;

	// OpenGL compressed ASTC internal formats: 0x93B0 .. 0x93C7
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

	// Find the identifier again so the mip payload offset is relative to it.
	const uint8_t *base = raw.data();
	const uint8_t *idp = nullptr;
	for (size_t i = 0; i + 12 <= raw.size(); i++) {
		if (memcmp(base + i, KTX_ID, 12) == 0) { idp = base + i; break; }
	}
	const uint8_t *h = idp + 12;
	uint32_t kv = rd32(h + 0x3C);
	size_t dataOff = (size_t)(h - base) + 0x40 + kv;

	if (info.codec == BtxCodec::Rgba8) {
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

		int32 w, hgt, d, f;
		RwImageFindRasterFormat(img, rwRASTERTYPETEXTURE, &w, &hgt, &d, &f);
		RwRaster *ras = RwRasterCreate(w, hgt, d, f);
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

	uint32_t mipSize = dataOff + 4 <= raw.size() ? rd32(raw.data() + dataOff) : 0;
	BTLOG("texture %s: codec=%d ASTC %dx%d %dx%d mip0=%u (GL upload pending)",
	      name, (int)info.codec, info.astcBlockX, info.astcBlockY,
	      info.width, info.height, mipSize);
	return nullptr;
}

void br::DebugLoadFirstTexture()
{
	// Most .btx in the cache are ASTC; RGBA8 lives in texture archives too.
	RwTexture *t = LoadBtxAsTexture("radar00.btx");
	BTLOG("DebugLoadFirstTexture: %s", t ? "OK" : "FAILED (compressed pending)");
}
