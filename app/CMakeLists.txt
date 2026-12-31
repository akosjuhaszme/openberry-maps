cmake_minimum_required(VERSION 3.20)
project(OpenBerryMaps LANGUAGES C CXX)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/arm/o.le-v7-g")

include(BB10Qt4)

# mbedTLS 3.6 LTS from source (TLS 1.2 + 1.3), see third_party/mbedtls3/README.md.
set(MBEDTLS3_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/mbedtls3")
file(GLOB MBEDTLS3_SOURCES "${MBEDTLS3_DIR}/library/*.c")
add_library(mbedtls3 STATIC ${MBEDTLS3_SOURCES})
target_include_directories(mbedtls3 PUBLIC "${MBEDTLS3_DIR}/include" PRIVATE "${MBEDTLS3_DIR}/library" "${MBEDTLS3_DIR}")
target_compile_definitions(mbedtls3 PUBLIC "MBEDTLS_USER_CONFIG_FILE=\"openberrymaps_mbedtls_config.h\"")
target_include_directories(mbedtls3 PUBLIC "${MBEDTLS3_DIR}")
set_target_properties(mbedtls3 PROPERTIES C_STANDARD 99 C_EXTENSIONS ON)

add_subdirectory(../third_party/espeak-ng espeak-ng)

qt4_wrap_cpp(MOC_SOURCES
    src/beaconsubmitter.hpp
    src/bkkclient.hpp
    src/invokehandler.hpp
    src/Feedback.h
    src/keyboardpan.hpp
    src/locationservice.hpp
    src/bpscompass.hpp
    src/mapcontroller.hpp
    src/navigator.hpp
    src/trackrecorder.hpp
    src/networklocator.hpp
    src/offline/offlinemaps.hpp
    src/offline/offlinetiles.hpp
    src/osmnoteclient.hpp
    src/placesclient.hpp
    src/routeclient.hpp
    src/tilefetcher.hpp
    src/tilestore.hpp
    src/tls/tlsnetworkaccessmanager.hpp
    src/tls/tlsnetworkreply.hpp
    src/voiceguide.hpp
    src/cameraalert.hpp
    OPTIONS -DBBPORT_HAVE_NATIVE_TLS
)

set(TRANSLATION_TS_FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/translations/bbmaps_hu.ts"
    "${CMAKE_CURRENT_SOURCE_DIR}/translations/bbmaps_it.ts"
)
find_program(QT_LRELEASE_EXECUTABLE NAMES lrelease lrelease-qt4 lrelease-qt5
    HINTS /usr/lib/qt5/bin /usr/lib/x86_64-linux-gnu/qt5/bin /usr/lib/aarch64-linux-gnu/qt5/bin REQUIRED)
set(TRANSLATION_QM_FILES)
set(TRANSLATION_QRC_CONTENT "<RCC><qresource prefix=\"/translations\">")
foreach(TS_FILE ${TRANSLATION_TS_FILES})
    get_filename_component(LANGUAGE "${TS_FILE}" NAME_WE)
    set(QM_FILE "${CMAKE_CURRENT_BINARY_DIR}/${LANGUAGE}.qm")
    add_custom_command(
        OUTPUT "${QM_FILE}"
        COMMAND "${QT_LRELEASE_EXECUTABLE}" "${TS_FILE}" -qm "${QM_FILE}"
        DEPENDS "${TS_FILE}"
        VERBATIM
    )
    list(APPEND TRANSLATION_QM_FILES "${QM_FILE}")
    get_filename_component(QM_NAME "${QM_FILE}" NAME)
    set(TRANSLATION_QRC_CONTENT
        "${TRANSLATION_QRC_CONTENT}<file alias=\"${QM_NAME}\">${QM_FILE}</file>")
endforeach()
set(TRANSLATION_QRC_CONTENT "${TRANSLATION_QRC_CONTENT}</qresource></RCC>")
set(TRANSLATION_QRC "${CMAKE_CURRENT_BINARY_DIR}/translations.qrc")
file(WRITE "${TRANSLATION_QRC}" "${TRANSLATION_QRC_CONTENT}")
qt4_add_resources(TRANSLATION_RESOURCES "${TRANSLATION_QRC}")
add_custom_target(OpenBerryMapsTranslations DEPENDS ${TRANSLATION_QM_FILES})

# Built-in BKK FUTAR API key: injected by CI from the BKK_API_KEY repository
# secret (env OBM_BKK_API_KEY) into a generated header, never committed.
# Empty when the secret is absent (forks, local builds): users can still
# enter their own key in Settings.
set(OBM_BKK_KEY "$ENV{OBM_BKK_API_KEY}")
string(REGEX REPLACE "[^A-Za-z0-9-]" "" OBM_BKK_KEY "${OBM_BKK_KEY}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/generated/bkk_default_key.h"
    "#define OBM_BKK_DEFAULT_KEY \"${OBM_BKK_KEY}\"\n")

add_executable(OpenBerryMaps
    src/beaconsubmitter.cpp
    src/bkkclient.cpp
    src/bpscompass.cpp
    src/calendarplaces.cpp
    src/contactplaces.cpp
    src/invokehandler.cpp
    src/Feedback.cpp
    src/LogScrub.cpp
    src/gpsutils.cpp
    src/speedlimits.cpp
    src/speedcameras.cpp
    src/vignettes.cpp
    src/cameraalert.cpp
    src/trackfilter.cpp
    src/routebearing.cpp
    src/keyboardpan.cpp
    src/keyslide.cpp
    src/lanes.cpp
    src/locationservice.cpp
    src/main.cpp
    src/mapcontroller.cpp
    src/maplinks.cpp
    src/navigator.cpp
    src/trackrecorder.cpp
    src/networklocator.cpp
    src/offline/glyphs.cpp
    src/offline/offlinemaps.cpp
    src/offline/offlinetiles.cpp
    src/offline/pmtiles.cpp
    src/offline/tilerenderer.cpp
    src/offline/vectortile.cpp
    src/oggopusdecoder.cpp
    src/osmnoteclient.cpp
    src/placesclient.cpp
    src/polyline6.cpp
    src/routeclient.cpp
    src/tilefetcher.cpp
    src/tilestore.cpp
    src/timeformat.cpp
    src/gpxwriter.cpp
    src/tls/socketconnect.cpp
    src/tls/tlsnetworkaccessmanager.cpp
    src/tls/tlsnetworkreply.cpp
    src/streetclips.cpp
    src/streetname.cpp
    src/streetvoice.cpp
    src/voiceguide.cpp
    src/voiceprompt.cpp
    src/wificache.cpp
    ../third_party/qrcodegen/qrcodegen.c
    ${MOC_SOURCES}
    ${TRANSLATION_RESOURCES}
)
add_dependencies(OpenBerryMaps OpenBerryMapsTranslations)

target_compile_definitions(OpenBerryMaps PRIVATE BBPORT_HAVE_NATIVE_TLS)
target_compile_options(OpenBerryMaps PRIVATE -fno-use-cxa-atexit)
target_include_directories(OpenBerryMaps PRIVATE
    src
    "${CMAKE_CURRENT_BINARY_DIR}/generated"
    src/tls
    src/offline
    "$ENV{QNX_TARGET}/usr/include/qt4/QtGui"
    "$ENV{QNX_TARGET}/usr/include/qt4/QtNetwork"
    "$ENV{QNX_TARGET}/usr/include/qt4/QtMobility"
    ../third_party/opus/include
    ../third_party/qrcodegen
    ../third_party/stb
)

target_link_libraries(OpenBerryMaps PRIVATE
    bbcascades
    bb
    bbdata
    bbdevice
    bbsystem
    bbmultimedia
    bbpim
    QtDeclarative
    QtLocationSubset
    QtNetwork
    QtGui
    QtCore
    wifi
    bbplatform
    bps
    mbedtls3
    espeakng
    "${CMAKE_CURRENT_SOURCE_DIR}/../third_party/opus/lib/armv7/libopus.a"
    socket
    z
)
