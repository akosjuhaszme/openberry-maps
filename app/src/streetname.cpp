#include "streetname.hpp"

namespace {

struct Respelling { const char *from; const char *to; };

// Whole words only. Abbreviations, then family names whose historic spelling
// eSpeak NG's Hungarian rules read letter by letter.
const Respelling kHungarian[] = {
    { "u.", "utca" }, { "U.", "utca" }, { "krt.", "k\xc3\xb6r\xc3\xbat" }, { "Krt.", "k\xc3\xb6r\xc3\xbat" },
    { "stny.", "s\xc3\xa9t\xc3\xa1ny" }, { "ltp.", "lak\xc3\xb3telep" }, { "Szt.", "Szent" },
    { "Dr.", "Doktor" }, { "dr.", "doktor" }, { "Id.", "Id\xc5\x91sebb" }, { "id.", "id\xc5\x91sebb" },
    { "Ifj.", "Ifjabb" }, { "ifj.", "ifjabb" }, { "Gr.", "Gr\xc3\xb3" "f" }, { "gr.", "gr\xc3\xb3" "f" },
    { "Batthy\xc3\xa1ny", "Batty\xc3\xa1nyi" }, { "Batthy\xc3\xa1nyi", "Batty\xc3\xa1nyi" },
    { "E\xc3\xb6tv\xc3\xb6s", "\xc3\x96tv\xc3\xb6s" }, { "We\xc3\xb6res", "V\xc3\xb6r\xc3\xb6s" },
    { "Dessewffy", "Dezs\xc5\x91" "fi" }, { "Mad\xc3\xa1" "ch", "Mad\xc3\xa1" "cs" },
    { "Semmelweis", "Szemmelvejsz" }
};

const char *const kHungarianWords[] = {
    "utca", "\xc3\xbat", "\xc3\xbatja", "t\xc3\xa9r", "tere", "k\xc3\xb6r\xc3\xbat", "k\xc3\xb6rt\xc3\xa9r",
    "k\xc3\xb6z", "sor", "fasor", "rakpart", "h\xc3\xad" "d", "s\xc3\xa9t\xc3\xa1ny", "liget",
    "aut\xc3\xb3p\xc3\xa1lya", "aut\xc3\xb3\xc3\xbat", "lak\xc3\xb3telep", "u.", "krt."
};

bool isDigit(char c) { return c >= '0' && c <= '9'; }

std::vector<std::string> words(const std::string &s)
{
    std::vector<std::string> out;
    std::string word;
    for (size_t i = 0; i <= s.size(); ++i) {
        if (i == s.size() || s[i] == ' ' || s[i] == '\t') {
            if (!word.empty()) out.push_back(word);
            word.clear();
        } else {
            word += s[i];
        }
    }
    return out;
}

std::string joined(const std::vector<std::string> &parts)
{
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) out += (i ? " " : "") + parts[i];
    return out;
}

// "Fő utca / Hauptstraße" and "A;B" are two names of one street: the first is enough.
std::string firstName(const std::string &name)
{
    size_t end = name.find(';');
    const size_t slash = name.find(" / ");
    if (slash < end) end = slash;
    return joined(words(name.substr(0, end)));
}

// Road number: up to three capitals, then digits ("M3", "E 71", "31").
bool isRoadNumber(const std::string &name, std::string *letters, std::string *digits)
{
    size_t i = 0;
    letters->clear();
    digits->clear();
    while (i < name.size() && name[i] >= 'A' && name[i] <= 'Z') *letters += name[i++];
    if (letters->size() > 3) return false;
    if (i < name.size() && i > 0 && (name[i] == ' ' || name[i] == '-')) ++i;
    while (i < name.size() && isDigit(name[i])) *digits += name[i++];
    return i == name.size() && !digits->empty();
}

// "31" -> "31-es": the ending follows the last spoken number.
std::string hungarianRoad(const std::string &digits)
{
    static const char *const ones[] = { "", "-es", "-es", "-as", "-es", "-\xc3\xb6s", "-os", "-es", "-as", "-es" };
    static const char *const tens[] = { "", "-es", "-as", "-as", "-es", "-es", "-as", "-es", "-as", "-es" };
    const size_t n = digits.size();
    const int one = digits[n - 1] - '0';
    const int ten = n > 1 ? digits[n - 2] - '0' : 0;
    const char *ending = "-as";                // száz, and "nullás"
    if (one) ending = ones[one];
    else if (ten) ending = tens[ten];
    else if (n > 3 && digits[n - 3] == '0') ending = "-es";   // ezer
    return digits + ending + " \xc3\xbat";
}

} // namespace

namespace StreetName {

std::string choose(const std::vector<std::string> &names)
{
    std::string number, letters, digits;
    for (size_t i = 0; i < names.size(); ++i) {
        const std::string name = firstName(names[i]);
        if (name.empty()) continue;
        if (!isRoadNumber(name, &letters, &digits)) return name;
        // E-roads are not what the signs at a turn say; five digits are link roads.
        if (number.empty() && letters != "E" && digits.size() <= 4) number = letters + digits;
    }
    return number;
}

bool isHungarian(const std::string &name)
{
    // ő Ő ű Ű
    if (name.find("\xc5\x91") != std::string::npos || name.find("\xc5\x90") != std::string::npos ||
        name.find("\xc5\xb1") != std::string::npos || name.find("\xc5\xb0") != std::string::npos) return true;
    const std::vector<std::string> parts = words(name);
    for (size_t i = 0; i < parts.size(); ++i)
        for (size_t k = 0; k < sizeof(kHungarianWords) / sizeof(kHungarianWords[0]); ++k)
            if (parts[i] == kHungarianWords[k]) return true;
    return false;
}

std::string spoken(const std::string &name, const std::string &lang)
{
    std::string letters, digits;
    const bool number = isRoadNumber(name, &letters, &digits);
    if (lang != "hu") return number && letters.empty() ? "road " + digits : name;
    if (number) return letters.empty() ? hungarianRoad(digits) : name;
    std::vector<std::string> parts = words(name);
    for (size_t i = 0; i < parts.size(); ++i)
        for (size_t k = 0; k < sizeof(kHungarian) / sizeof(kHungarian[0]); ++k)
            if (parts[i] == kHungarian[k].from) { parts[i] = kHungarian[k].to; break; }
    return joined(parts);
}

} // namespace StreetName
