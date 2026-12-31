#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "streetclips.hpp"
#include "streetname.hpp"
#include "streetvoice.hpp"

#include <cstdlib>
#include <string>
#include <vector>

namespace {

std::string choose(const char *a, const char *b = 0, const char *c = 0)
{
    std::vector<std::string> names;
    names.push_back(a);
    if (b) names.push_back(b);
    if (c) names.push_back(c);
    return StreetName::choose(names);
}

const std::string kData = std::string(OBM_SOURCE_DIR) + "/app/assets";

} // namespace

TEST_CASE("the name that is said")
{
    CHECK(choose("Rákóczi út") == "Rákóczi út");
    CHECK(choose("E 71", "M3") == "M3");
    CHECK(choose("31", "Kerepesi út") == "Kerepesi út");
    CHECK(choose("E71") == "");
    CHECK(choose("51104") == "");
    CHECK(choose("  Fő   utca / Hauptstraße") == "Fő utca");
    CHECK(choose("Fő utca;Kossuth utca") == "Fő utca");
    CHECK(choose("") == "");
    CHECK(StreetName::choose(std::vector<std::string>()) == "");
    // Numbers in a real name do not make it a road number.
    CHECK(choose("48-as tér") == "48-as tér");
    CHECK(choose("XIV. utca") == "XIV. utca");
}

TEST_CASE("voice by name")
{
    CHECK(StreetName::isHungarian("Rákóczi út"));
    CHECK(StreetName::isHungarian("Szent István krt."));
    CHECK(StreetName::isHungarian("Üllői"));
    CHECK_FALSE(StreetName::isHungarian("Mariahilfer Straße"));
    CHECK_FALSE(StreetName::isHungarian("Main Street"));
    CHECK_FALSE(StreetName::isHungarian("M3"));
}

TEST_CASE("respelling")
{
    CHECK(StreetName::spoken("Batthyány u.", "hu") == "Battyányi utca");
    CHECK(StreetName::spoken("Szt. István krt.", "hu") == "Szent István körút");
    CHECK(StreetName::spoken("Dr. Ambedkar utca", "hu") == "Doktor Ambedkar utca");
    CHECK(StreetName::spoken("Rákóczi út", "hu") == "Rákóczi út");
    CHECK(StreetName::spoken("M3", "hu") == "M3");
    CHECK(StreetName::spoken("31", "hu") == "31-es út");
    CHECK(StreetName::spoken("3", "hu") == "3-as út");
    CHECK(StreetName::spoken("5", "hu") == "5-ös út");
    CHECK(StreetName::spoken("10", "hu") == "10-es út");
    CHECK(StreetName::spoken("86", "hu") == "86-os út");
    CHECK(StreetName::spoken("100", "hu") == "100-as út");
    CHECK(StreetName::spoken("1000", "hu") == "1000-es út");
    CHECK(StreetName::spoken("31", "en") == "road 31");
}

TEST_CASE("recorded names")
{
    StreetClips hu, en, none;
    CHECK_FALSE(none.open(kData + "/voice/hu/arrived.opus"));
    CHECK_FALSE(none.open(kData + "/voice/missing.pack"));
    CHECK(none.clip("Rákóczi út") == "");
    REQUIRE(hu.open(kData + "/voice/streets-hu.pack"));
    REQUIRE(en.open(kData + "/voice/streets-en.pack"));
    CHECK(hu.count() > 5000);
    const char *const names[] = { "Rákóczi út", "Kossuth Lajos utca", "Üllői út", "M3", "31" };
    for (int i = 0; i < 5; ++i) {
        INFO(names[i]);
        const std::string clip = hu.clip(names[i]);
        CHECK(clip.size() > 500);
        CHECK(clip.substr(0, 4) == "OggS");
        // One whole clip, not the start of the next.
        CHECK(clip.find("OpusHead", 40) == std::string::npos);
    }
    CHECK(en.clip("M3").substr(0, 4) == "OggS");
    CHECK(en.clip("31") != hu.clip("31"));
    CHECK(hu.clip("Nincs Ilyen utca") == "");
}

TEST_CASE("resampling keeps the length in time")
{
    std::vector<short> in(22050, 1000);
    CHECK(StreetVoice::resample(in, 22050, 48000).size() == 48000);
    CHECK(StreetVoice::resample(in, 22050, 48000)[40000] == 1000);
    CHECK(StreetVoice::resample(in, 22050, 22050).size() == in.size());
}

TEST_CASE("the shipped data speaks Hungarian and English")
{
    std::vector<short> hu, en, again;
    REQUIRE(StreetVoice::synthesize(kData, "hu", "Rákóczi út", 48000, &hu));
    CHECK(hu.size() > 48000 / 2);
    CHECK(hu.size() < 48000 * 4);
    int peak = 0;
    for (size_t i = 0; i < hu.size(); ++i) peak = std::max(peak, std::abs(int(hu[i])));
    CHECK(peak > 25000);
    REQUIRE(StreetVoice::synthesize(kData, "en", "Main Street", 48000, &en));
    CHECK(en.size() > 48000 / 2);
    // The language can change back and forth.
    REQUIRE(StreetVoice::synthesize(kData, "hu", "Rákóczi út", 48000, &again));
    // (Not sample for sample: eSpeak NG varies a little from one utterance to the next.)
    CHECK(double(again.size()) == doctest::Approx(double(hu.size())).epsilon(0.05));
    CHECK_FALSE(StreetVoice::synthesize(kData, "hu", "", 48000, &again));
}
