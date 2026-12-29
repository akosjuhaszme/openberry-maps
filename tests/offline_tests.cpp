#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "pmtiles.hpp"
#include "tilerenderer.hpp"
#include "vectortile.hpp"

#include <QFile>
#include <QTemporaryDir>

namespace {
const char kPack[] = OBM_SOURCE_DIR "/tests/data/budapest.pmtiles";
const char kFonts[] = OBM_SOURCE_DIR "/app/assets/fonts";

int countColor(const QImage &img, QRgb c)
{
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            if ((img.pixel(x, y) & 0xffffff) == (c & 0xffffff)) ++n;
    return n;
}
}

TEST_CASE("tile ids follow the PMTiles spec")
{
    CHECK(PmTiles::tileId(0, 0, 0) == 0);
    CHECK(PmTiles::tileId(1, 0, 0) == 1);
    CHECK(PmTiles::tileId(1, 0, 1) == 2);
    CHECK(PmTiles::tileId(1, 1, 1) == 3);
    CHECK(PmTiles::tileId(1, 1, 0) == 4);
    CHECK(PmTiles::tileId(12, 3423, 1763) == 19078479);     // example of the reference implementation
}

TEST_CASE("tiles are found, missing ones are reported")
{
    PmTiles pack;
    REQUIRE(pack.open(kPack));
    QByteArray data;
    REQUIRE(pack.tile(15, 18117, 11458, &data));
    VectorTile tile;
    REQUIRE(tile.parse(data));
    const VectorLayer *roads = tile.layer("roads");
    REQUIRE(roads != 0);
    bool named = false;
    for (int i = 0; i < roads->features.size(); ++i) named = named || !roads->features.at(i).name.isEmpty();
    CHECK(named);
    CHECK_FALSE(pack.tile(15, 18118, 11458, &data));
    CHECK_FALSE(pack.tile(15, -1, 11458, &data));
    CHECK_FALSE(pack.tile(16, 0, 0, &data));
    CHECK_FALSE(pack.open(kFonts + QString("/map-Bold.ttf")));
}

TEST_CASE("drawing: day, night, street level and outside the pack")
{
    TileRenderer r;
    REQUIRE(r.loadFonts(kFonts));
    r.setPacks(QStringList(kPack));
    REQUIRE(r.hasPacks());
    const QImage day = r.render(15, 18117, 11458, false, true);
    REQUIRE(day.width() == 512);
    CHECK(countColor(day, 0xa8d1e6) > 5000);            // the Danube
    const QImage night = r.render(15, 18117, 11458, true, true);
    CHECK(countColor(night, 0x15232f) > 5000);
    CHECK_FALSE(r.render(18, 18116 << 3, 11457 << 3, false, true).isNull());
    CHECK(r.covers(18, 18116 << 3, 11457 << 3));
    CHECK_FALSE(r.covers(15, 100, 100));
    CHECK(r.render(15, 100, 100, false, true).isNull());
    CHECK(r.render(15, 100, 100, false, false).isNull());
    // z14 is not in this pack: the z13 tile stands in, but not as "detailed".
    CHECK(r.render(14, 9058, 5728, false, true).isNull());
    CHECK_FALSE(r.render(14, 9058, 5728, false, false).isNull());
}

TEST_CASE("damaged tiles neither crash nor hang")
{
    PmTiles pack;
    REQUIRE(pack.open(kPack));
    QByteArray good;
    REQUIRE(pack.tile(15, 18116, 11458, &good));
    unsigned seed = 1;
    for (int round = 0; round < 300; ++round) {
        QByteArray bad = good;
        for (int k = 0; k < 1 + round % 20; ++k) {
            seed = seed * 1103515245u + 12345u;
            bad[int((seed >> 8) % unsigned(bad.size()))] = char(seed >> 3);
        }
        if (round % 3 == 0) bad.truncate(int((seed >> 4) % unsigned(bad.size())));
        VectorTile tile;
        tile.parse(bad);
    }
    QFile f(kPack);
    REQUIRE(f.open(QIODevice::ReadOnly));
    const QByteArray whole = f.readAll();
    QTemporaryDir dir;
    const QString path = dir.path() + "/bad.pmtiles";
    for (int round = 0; round < 60; ++round) {
        QByteArray bad = whole;
        for (int k = 0; k < 40; ++k) {
            seed = seed * 1103515245u + 12345u;
            // Mostly the header and the directories in front of the tiles.
            bad[int((seed >> 8) % unsigned(k < 4 ? 400 : bad.size()))] = char(seed >> 3);
        }
        if (round % 4 == 0) bad.truncate(bad.size() / 2);
        QFile o(path);
        REQUIRE(o.open(QIODevice::WriteOnly | QIODevice::Truncate));
        o.write(bad);
        o.close();
        TileRenderer r;
        r.loadFonts(kFonts);
        r.setPacks(QStringList(path));
        r.render(15, 18116, 11457, false, false);
        r.render(17, 18117 << 2, 11458 << 2, true, false);
    }
}
