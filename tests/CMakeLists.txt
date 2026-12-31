cmake_minimum_required(VERSION 3.20)
project(OpenBerryMapsHostTests LANGUAGES C CXX)

enable_testing()

add_executable(polyline_tests polyline_tests.cpp)
target_compile_features(polyline_tests PRIVATE cxx_std_11)
target_include_directories(polyline_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/qt_shim"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME polyline_tests COMMAND polyline_tests)

add_executable(voiceprompt_tests voiceprompt_tests.cpp ../app/src/voiceprompt.cpp)
target_compile_features(voiceprompt_tests PRIVATE cxx_std_11)
target_include_directories(voiceprompt_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)
target_compile_definitions(voiceprompt_tests PRIVATE
    OBM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/.."
)

add_test(NAME voiceprompt_tests COMMAND voiceprompt_tests)

add_executable(lanes_tests lanes_tests.cpp ../app/src/lanes.cpp)
target_compile_features(lanes_tests PRIVATE cxx_std_11)
target_include_directories(lanes_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME lanes_tests COMMAND lanes_tests)

add_executable(gpsutils_tests gpsutils_tests.cpp ../app/src/gpsutils.cpp)
target_compile_features(gpsutils_tests PRIVATE cxx_std_11)
target_include_directories(gpsutils_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME gpsutils_tests COMMAND gpsutils_tests)

add_executable(routebearing_tests routebearing_tests.cpp ../app/src/routebearing.cpp ../app/src/gpsutils.cpp)
target_compile_features(routebearing_tests PRIVATE cxx_std_11)
target_include_directories(routebearing_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME routebearing_tests COMMAND routebearing_tests)

add_executable(polyline6_tests polyline6_tests.cpp ../app/src/polyline6.cpp)
target_compile_features(polyline6_tests PRIVATE cxx_std_11)
target_include_directories(polyline6_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME polyline6_tests COMMAND polyline6_tests)

add_executable(timeformat_tests timeformat_tests.cpp ../app/src/timeformat.cpp)
target_compile_features(timeformat_tests PRIVATE cxx_std_11)
target_include_directories(timeformat_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME timeformat_tests COMMAND timeformat_tests)

add_executable(gpxwriter_tests gpxwriter_tests.cpp ../app/src/gpxwriter.cpp)
target_compile_features(gpxwriter_tests PRIVATE cxx_std_11)
target_include_directories(gpxwriter_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME gpxwriter_tests COMMAND gpxwriter_tests)

add_executable(trackfilter_tests trackfilter_tests.cpp ../app/src/trackfilter.cpp ../app/src/gpsutils.cpp)
target_compile_features(trackfilter_tests PRIVATE cxx_std_11)
target_include_directories(trackfilter_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME trackfilter_tests COMMAND trackfilter_tests)

add_executable(speedlimits_tests speedlimits_tests.cpp ../app/src/speedlimits.cpp)
target_compile_features(speedlimits_tests PRIVATE cxx_std_11)
target_include_directories(speedlimits_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME speedlimits_tests COMMAND speedlimits_tests)

add_executable(offroute_tests offroute_tests.cpp)
target_compile_features(offroute_tests PRIVATE cxx_std_11)
target_include_directories(offroute_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME offroute_tests COMMAND offroute_tests)

add_executable(detourwatch_tests detourwatch_tests.cpp)
target_compile_features(detourwatch_tests PRIVATE cxx_std_11)
target_include_directories(detourwatch_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME detourwatch_tests COMMAND detourwatch_tests)

add_executable(socketconnect_tests socketconnect_tests.cpp ../app/src/tls/socketconnect.cpp)
target_compile_features(socketconnect_tests PRIVATE cxx_std_11)
target_include_directories(socketconnect_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME socketconnect_tests COMMAND socketconnect_tests)

add_executable(maplinks_tests maplinks_tests.cpp ../app/src/maplinks.cpp)
target_compile_features(maplinks_tests PRIVATE cxx_std_11)
target_include_directories(maplinks_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME maplinks_tests COMMAND maplinks_tests)

# The offline map draws with QtGui; the app has Qt 4.8, the host test uses Qt 5.
find_package(Qt5 QUIET COMPONENTS Core Gui)
find_package(ZLIB QUIET)
if(Qt5_FOUND AND ZLIB_FOUND)
    set(OFFLINE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../app/src/offline")
    add_executable(offline_tests offline_tests.cpp
        ${OFFLINE_DIR}/glyphs.cpp ${OFFLINE_DIR}/pmtiles.cpp ${OFFLINE_DIR}/tilerenderer.cpp ${OFFLINE_DIR}/vectortile.cpp)
    target_include_directories(offline_tests PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
        "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/stb"
        "${OFFLINE_DIR}"
    )
    target_compile_definitions(offline_tests PRIVATE OBM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
    target_link_libraries(offline_tests PRIVATE Qt5::Core Qt5::Gui ZLIB::ZLIB)
    add_test(NAME offline_tests COMMAND offline_tests)
else()
    message(WARNING "Qt 5 or zlib not found: offline_tests is not built")
endif()
# With the real synthesizer and the data that ships in the app.
add_subdirectory(../third_party/espeak-ng espeak-ng)
add_executable(streetname_tests streetname_tests.cpp ../app/src/streetclips.cpp ../app/src/streetname.cpp ../app/src/streetvoice.cpp)
target_compile_features(streetname_tests PRIVATE cxx_std_11)
target_include_directories(streetname_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)
target_compile_definitions(streetname_tests PRIVATE
    OBM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/.."
)
target_link_libraries(streetname_tests PRIVATE espeakng m)

add_test(NAME streetname_tests COMMAND streetname_tests)

add_executable(keyslide_tests keyslide_tests.cpp ../app/src/keyslide.cpp)
target_compile_features(keyslide_tests PRIVATE cxx_std_11)
target_include_directories(keyslide_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)

add_test(NAME keyslide_tests COMMAND keyslide_tests)

add_executable(speedcameras_tests speedcameras_tests.cpp ../app/src/speedcameras.cpp ../app/src/gpsutils.cpp)
target_compile_features(speedcameras_tests PRIVATE cxx_std_11)
target_include_directories(speedcameras_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)
target_compile_definitions(speedcameras_tests PRIVATE OBM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME speedcameras_tests COMMAND speedcameras_tests)

add_executable(vignettes_tests vignettes_tests.cpp ../app/src/vignettes.cpp)
target_compile_features(vignettes_tests PRIVATE cxx_std_11)
target_include_directories(vignettes_tests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest"
    "${CMAKE_CURRENT_SOURCE_DIR}/../app/src"
)
target_compile_definitions(vignettes_tests PRIVATE OBM_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}/..")
add_test(NAME vignettes_tests COMMAND vignettes_tests)

add_executable(logscrub_tests test_logscrub.cpp ../app/src/LogScrub.cpp)
target_compile_features(logscrub_tests PRIVATE cxx_std_11)
add_test(NAME logscrub_tests COMMAND logscrub_tests)
