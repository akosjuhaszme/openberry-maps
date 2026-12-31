#ifndef STREETCLIPS_HPP_
#define STREETCLIPS_HPP_

#include <map>
#include <string>

// The recorded street names: thousands of short Ogg/Opus clips in one file,
// made by tools/voice/street_clips.py. Plain C++98 without Qt (host tests).
//
// File: "OBMSTREETS1\n", one "name\toffset\tlength\n" per clip, an empty line,
// then the clips; offsets count from the end of that empty line.
class StreetClips
{
public:
    StreetClips() : m_data(0) {}

    bool open(const std::string &path);
    int count() const { return int(m_index.size()); }
    // The clip of a name as StreetName::choose() returns it; "" if not recorded.
    std::string clip(const std::string &name) const;

private:
    struct Entry { long offset, length; };
    std::string m_path;
    long m_data;
    std::map<std::string, Entry> m_index;
};

#endif /* STREETCLIPS_HPP_ */
