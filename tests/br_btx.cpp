// Host test. Run with tests/check_btx.py to also inspect a directory of archives.
#include "../src/extras/custom/br/br_btx.h"
#include <cassert>
#include <cstdio>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void Put32(std::vector<uint8_t> &v, size_t p, uint32_t word)
{
	for (int i = 0; i < 4; ++i)
		v[p + i] = uint8_t(word >> (8 * i));
}

int main(int argc, char **)
{
	br::BtxInfo info = {};
	std::vector<uint8_t> b(4 + 64 + 4 + 16, 0);
	memcpy(&b[4], "\xABKTX 11\xBB\r\n\x1A\n", 12);
	Put32(b, 16, 0x04030201);
	Put32(b, 24, 1);
	Put32(b, 28, 0x1908);
	Put32(b, 32, 0x93b4);
	Put32(b, 40, 6);
	Put32(b, 44, 5);
	Put32(b, 56, 1);
	Put32(b, 60, 1);
	Put32(b, 68, 16);
	assert(br::ParseBtxHeader(b.data(), b.size(), &info));
	assert(info.width == 6 && info.height == 5 && info.levels[0].offset == 72);
	assert(info.astcBlockX == 6 && info.astcBlockY == 6);
	assert(br::ParseBtxHeader(b.data()+4, b.size()-4, &info));
	assert(info.levels[0].offset == 68);
	for (size_t n = 0; n < b.size(); ++n)
		assert(!br::ParseBtxHeader(b.data(), n, &info));
	for (size_t offset : {4, 16, 20, 24, 32, 40, 44, 48, 52, 56, 60, 64, 68}) {
		std::vector<uint8_t> bad = b;
		Put32(bad, offset, 0xffffffffU);
		assert(!br::ParseBtxHeader(bad.data(), bad.size(), &info));
	}
	assert(!br::ParseBtxHeader(nullptr, b.size(), &info));
	assert(!br::ParseBtxHeader(b.data(), b.size(), nullptr));
	puts("BTX boundary checks passed");
	if (argc < 2)
		return 0;
#ifdef _WIN32
	_setmode(_fileno(stdin), _O_BINARY);
#endif
	uint32_t size;
	unsigned count = 0, rejected = 0;
	while (fread(&size, sizeof(size), 1, stdin)) {
		if (size > 128 * 1024 * 1024)
			return 2;
		b.resize(size);
		if (fread(b.data(), 1, size, stdin) != size)
			return 2;
		if (!br::ParseBtxHeader(b.data(), size, &info)) {
			printf("rejected %u\n", count);
			++rejected;
		}
		++count;
	}
	printf("Checked %u, accepted %u, rejected %u\n", count, count - rejected, rejected);
	return ferror(stdin) ? 2 : 0;
}
