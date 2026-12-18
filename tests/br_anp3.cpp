// C++11 host checks. Optional input: length-prefixed .ani members on stdin.
#include "../src/extras/custom/br/br_anp3.h"
#include <cassert>
#include <cstdio>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

static void Put32(std::vector<uint8_t> &bytes, size_t offset, uint32_t value)
{
	for (int i = 0; i < 4; ++i) bytes[offset + i] = uint8_t(value >> (8 * i));
}

int main(int argc, char **)
{
	// The first key leaves the second header at offset 118, not 120.
	std::vector<uint8_t> b(170, 0);
	memcpy(b.data(), "ANP3ped\0junk", 12);
	Put32(b, 28, 1);
	Put32(b, 32, b.size() - 8);
	memset(&b[36], 'a', 24);
	Put32(b, 60, 2);
	Put32(b, 64, 26);
	Put32(b, 68, 1);
	memcpy(&b[72], "Root", 4);
	Put32(b, 96, 3);
	Put32(b, 100, 1);
	memcpy(&b[118], "Hand", 4);
	Put32(b, 142, 4);
	Put32(b, 146, 1);
	Put32(b, 150, 34);
	b[165] = 0xfc;
	br::Anp3File file;
	assert(br::ParseAnp3(b.data(), b.size(), 1, file));
	assert(!strcmp(file.block, "ped") && strlen(file.animations[0].name) == 24);
	const auto &hand = file.animations[0].sequences[1];
	assert(hand.boneId == 34 && hand.translated && br::Anp3I16(hand.frames + 10) == -1024);
	assert(!br::ParseAnp3(b.data(), b.size(), 0, file));
	for (size_t n = 0; n < b.size(); ++n) {
		auto shortFile = b;
		if (n >= 36) Put32(shortFile, 32, n - 8);
		assert(!br::ParseAnp3(shortFile.data(), n, 1, file));
	}
	for (size_t field : {0, 28, 32, 60, 64, 96, 100, 142, 146, 150}) {
		auto bad = b;
		Put32(bad, field, 0x7fffffff);
		assert(!br::ParseAnp3(bad.data(), bad.size(), 1, file));
	}
	b.resize(2048);
	assert(br::ParseAnp3(b.data(), b.size(), 1, file) && file.consumed == 170);
	puts("ANP3 boundary checks passed");
	if (argc == 1) return 0;
#ifdef _WIN32
	_setmode(_fileno(stdin), _O_BINARY);
#endif
	uint8_t length[4];
	size_t blocks = 0, clips = 0;
	while (fread(length, 1, 4, stdin) == 4) {
		b.resize(br::Anp3U32(length));
		if (fread(b.data(), 1, b.size(), stdin) != b.size() ||
		    !br::ParseAnp3(b.data(), b.size(), 450, file)) {
			fprintf(stderr, "Rejected block %zu\n", blocks);
			return 1;
		}
		if (!strcmp(file.block, "ped")) {
			assert(file.animations.size() == 294 && file.rotationSequences == 7352);
			assert(file.translationSequences == 255 && file.keyframes == 112150);
			assert(file.consumed == 1433248 && file.consumed == b.size());
			assert(!strcmp(file.animations[0].name, "abseil") && file.animations[0].sequences.size() == 22);
			puts("ped: reference counts matched");
		}
		++blocks;
		clips += file.animations.size();
	}
	printf("Parsed %zu blocks, %zu clips\n", blocks, clips);
	return blocks ? 0 : 1;
}
