// br_catalog.cpp — see br_catalog.h
#include "br_catalog.h"

#include <algorithm>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>

#include "common.h"
#include "br_mod.h"
#include "br_bridge.h"

#if defined ANDROID
#include <android/log.h>
#define BRLOG(...) __android_log_print(ANDROID_LOG_INFO, "BRCACHE", __VA_ARGS__)
#else
#define BRLOG(...) debug(__VA_ARGS__)
#endif

namespace br {

static Catalog g_catalog;

Catalog &GetCatalog() { return g_catalog; }

static bool EndsWith(const std::string &s, const char *suffix)
{
	size_t n = strlen(suffix);
	return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

static void AddDir(std::vector<std::unique_ptr<ZipArchive>> &out,
                   const std::string &dir, bool recursive)
{
	DIR *d = opendir(dir.c_str());
	if (!d)
		return;
	struct dirent *de;
	while ((de = readdir(d)) != NULL) {
		std::string name = de->d_name;
		if (name == "." || name == "..")
			continue;
		std::string full = dir + "/" + name;
		struct stat st;
		if (stat(full.c_str(), &st) != 0)
			continue;
		if (S_ISDIR(st.st_mode)) {
			if (recursive)
				AddDir(out, full, recursive);
			continue;
		}
		bool isArchive = EndsWith(name, ".bpc") || EndsWith(name, ".zip");
		if (!isArchive)
			continue;
		std::unique_ptr<ZipArchive> z(new ZipArchive());
		if (z->Open(full.c_str())) {
			BRLOG("opened %s (%d members)", full.c_str(), (int)z->Entries().size());
			out.push_back(std::move(z));
		}
	}
	closedir(d);
}

int Catalog::Init(const char *root)
{
	m_archives.clear();
	if (!root)
		return 0;
	std::string base(root);

	// Order matters: mesh first (models), then textures, then audio/gui.
	AddDir(m_archives, base + "/mesh", false);
	AddDir(m_archives, base + "/textures", false);
	AddDir(m_archives, base + "/audio", true);
	// Include root archives (common.zip, gui.bpc) even with mesh present.
	// Only recurse here when none of the standard folders yielded archives.
	AddDir(m_archives, base, m_archives.empty());

	return (int)m_archives.size();
}

int Catalog::MemberCount() const
{
	int n = 0;
	for (auto &a : m_archives)
		n += (int)a->Entries().size();
	return n;
}

const ZipEntry *Catalog::Find(const char *name) const
{
	for (auto &a : m_archives) {
		const ZipEntry *e = a->Find(name);
		if (e)
			return e;
	}
	return nullptr;
}

bool Catalog::Read(const char *name, std::vector<uint8_t> &out)
{
	for (auto &a : m_archives) {
		const ZipEntry *e = a->Find(name);
		if (e && a->Read(*e, out))
			return true;
	}
	return false;
}

void Catalog::DumpStats() const
{
	BRLOG("catalog: %d archives, %d members", ArchiveCount(), MemberCount());
}

bool Catalog::SelfTestArrow()
{
	std::vector<uint8_t> raw;
	if (!Read("arrow.mod", raw)) {
		BRLOG("selftest: arrow.mod not found");
		return false;
	}
	std::vector<uint8_t> rw;
	int variant = -1;
	if (!DecryptMod(raw.data(), raw.size(), rw, &variant)) {
		BRLOG("selftest: DecryptMod failed");
		return false;
	}
	bool ok = LooksLikeRwStream(rw.data(), rw.size());
	BRLOG("selftest arrow.mod: variant=%d, rw=%d bytes, looksRW=%d", variant, (int)rw.size(), ok ? 1 : 0);
	if (ok)
		DumpChunkTree(rw.data(), rw.size(), 3);
	return ok;
}

bool InitFromStorage()
{
	const char *root = getenv("STORAGE_ROOT");
	Catalog &cat = GetCatalog();
	int n = root ? cat.Init(root) : 0;
	if (n == 0) {
		// Today the BR cache lives in /sdcard/files, not in the VC game folder
		// passed via --dir. Fall back there before giving up.
		n = cat.Init("/sdcard/files");
	}
	if (n == 0) {
		BRLOG("no .bpc archives under %s or /sdcard/files", root ? root : "(no STORAGE_ROOT)");
		return false;
	}
	cat.DumpStats();
	cat.SelfTestArrow();
	return true;
}

// RpClumpStreamRead touches RenderWare state — must run only after
// rsRWINITIALIZE, never in InitFromStorage() (which may run before it).
void DebugLoadModelAfterRw()
{
	GetCatalog().DumpStats();
	GetCatalog().SelfTestArrow();
	br::DebugLoadFirstModel();
}

} // namespace br
