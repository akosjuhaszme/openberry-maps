#define DOCTEST_CONFIG_IMPLEMENT_WITH_MAIN
#include "doctest.h"

#include "keyslide.hpp"

typedef KeySlide K;

TEST_CASE("typing does not move the map")
{
    K k;
    CHECK(k.touch(K::Down, 0, 700, 1600, 0).action == K::None);
    CHECK(k.touch(K::Move, 0, 730, 1620, 20).action == K::None);
    CHECK(k.touch(K::Up, 0, 730, 1620, 60).action == K::None);
}

TEST_CASE("a slide drags and flings")
{
    K k;
    k.touch(K::Down, 0, 700, 1600, 0);
    CHECK(k.touch(K::Move, 0, 780, 1600, 20).action == K::Start);
    K::Step s = k.touch(K::Move, 0, 800, 1590, 40);
    CHECK(s.action == K::Drag);
    CHECK(s.dx == doctest::Approx(30));
    CHECK(s.dy == doctest::Approx(-15));
    s = k.touch(K::Up, 0, 800, 1590, 50);
    CHECK(s.action == K::End);
    CHECK(s.vx > 0);
    CHECK(s.vy < 0);
}

TEST_CASE("resting before lifting: no fling")
{
    K k;
    k.touch(K::Down, 0, 0, 0, 0);
    k.touch(K::Move, 0, 100, 0, 20);
    k.touch(K::Move, 0, 200, 0, 40);
    K::Step s = k.touch(K::Up, 0, 200, 0, 400);
    CHECK(s.action == K::End);
    CHECK(s.vx == 0);
}

TEST_CASE("a second finger ends the slide until all are gone")
{
    K k;
    k.touch(K::Down, 0, 0, 0, 0);
    k.touch(K::Move, 0, 100, 0, 20);
    CHECK(k.touch(K::Down, 1, 900, 0, 30).action == K::End);
    CHECK(k.touch(K::Move, 0, 300, 0, 40).action == K::None);
    CHECK(k.touch(K::Up, 0, 300, 0, 50).action == K::None);
    CHECK(k.touch(K::Move, 1, 300, 0, 60).action == K::None);
    CHECK(k.touch(K::Up, 1, 300, 0, 70).action == K::None);
    k.touch(K::Down, 0, 0, 0, 100);
    CHECK(k.touch(K::Move, 0, 100, 0, 120).action == K::Start);
}

TEST_CASE("cancelled and lost fingers")
{
    K k;
    k.touch(K::Down, 0, 0, 0, 0);
    k.touch(K::Move, 0, 100, 0, 20);
    K::Step s = k.touch(K::Cancel, 0, 100, 0, 30);
    CHECK(s.action == K::End);
    CHECK(s.vx == 0);
    // An end that was never reported does not block the next slide.
    k.touch(K::Down, 0, 0, 0, 100);
    k.touch(K::Down, 1, 0, 0, 5000);
    CHECK(k.touch(K::Move, 1, 100, 0, 5020).action == K::Start);
}
