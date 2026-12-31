#include "streetclips.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace {
const char kMagic[] = "OBMSTREETS1\n";
const long kMaxClip = 200000;
}

bool StreetClips::open(const std::string &path)
{
    m_index.clear();
    std::FILE *f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char line[512];
    bool ok = std::fgets(line, sizeof line, f) && !std::strcmp(line, kMagic);
    bool ended = false;
    while (ok && !ended && std::fgets(line, sizeof line, f)) {
        if (line[0] == '\n') { ended = true; break; }
        char *a = std::strchr(line, '\t');
        char *b = a ? std::strchr(a + 1, '\t') : 0;
        if (!b) { ok = false; break; }
        Entry e;
        e.offset = std::strtol(a + 1, 0, 10);
        e.length = std::strtol(b + 1, 0, 10);
        m_index[std::string(line, size_t(a - line))] = e;
    }
    m_data = std::ftell(f);
    std::fclose(f);
    if (!ok || !ended) { m_index.clear(); return false; }
    m_path = path;
    return true;
}

std::string StreetClips::clip(const std::string &name) const
{
    std::map<std::string, Entry>::const_iterator it = m_index.find(name);
    if (it == m_index.end() || it->second.length <= 0 || it->second.length > kMaxClip) return std::string();
    std::FILE *f = std::fopen(m_path.c_str(), "rb");
    if (!f) return std::string();
    std::string out(size_t(it->second.length), '\0');
    const bool ok = std::fseek(f, m_data + it->second.offset, SEEK_SET) == 0 &&
                    std::fread(&out[0], 1, out.size(), f) == out.size();
    std::fclose(f);
    return ok ? out : std::string();
}
