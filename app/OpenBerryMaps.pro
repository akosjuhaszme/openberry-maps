APP_NAME = OpenBerryMaps

# OpenBerry Maps, Fase 1: map engine (see ../PROGETTO.md). Configurable OSM/CARTO
# tiles over a keep-alive TLS pool, with a source-specific disk cache.

CONFIG += qt warn_on cascades10 mobility
QT += network
LIBS += -lQtGui -lbb -lbbdata -lbbdevice -lbbsystem -lbbmultimedia -lbbpim -lQtLocationSubset -lwifi -lbbplatform -lbps

INCLUDEPATH += src src/tls

SOURCES += src/main.cpp \
           src/tilefetcher.cpp \
           src/tilestore.cpp \
           src/mapcontroller.cpp src/locationservice.cpp src/bpscompass.cpp src/networklocator.cpp src/wificache.cpp src/beaconsubmitter.cpp src/bkkclient.cpp src/calendarplaces.cpp src/contactplaces.cpp src/placesclient.cpp src/routeclient.cpp src/navigator.cpp src/voiceguide.cpp src/voiceprompt.cpp src/oggopusdecoder.cpp src/invokehandler.cpp src/maplinks.cpp src/osmnoteclient.cpp src/lanes.cpp src/gpsutils.cpp src/polyline6.cpp src/timeformat.cpp src/gpxwriter.cpp \
           src/tls/socketconnect.cpp src/tls/tlsnetworkaccessmanager.cpp src/tls/tlsnetworkreply.cpp

HEADERS += src/geo.hpp \
           src/tilefetcher.hpp \
           src/tilestore.hpp \
           src/mapcontroller.hpp src/locationservice.hpp src/bpscompass.hpp src/networklocator.hpp src/wificache.hpp src/beaconsubmitter.hpp src/bkkclient.hpp src/calendarplaces.hpp src/contactplaces.hpp src/namematch.hpp src/placesclient.hpp src/routeclient.hpp src/navigator.hpp src/offroute.hpp src/detourwatch.hpp src/polyline.hpp src/voiceguide.hpp src/voiceprompt.hpp src/oggopusdecoder.hpp src/invokehandler.hpp src/maplinks.hpp src/osmnoteclient.hpp src/lanes.hpp src/gpsutils.hpp src/polyline6.hpp src/timeformat.hpp src/gpxwriter.hpp \
           src/tls/socketconnect.hpp src/tls/tlsnetworkaccessmanager.hpp src/tls/tlsnetworkreply.hpp \
           src/tls/bbportlog.hpp

# Native TLS 1.2 (mbedTLS) vendored in this repository.
MBEDTLS_DIR = $$quote($$_PRO_FILE_PWD_/../third_party/mbedtls)
device {
    DEFINES += BBPORT_HAVE_NATIVE_TLS
    INCLUDEPATH += $$quote($$MBEDTLS_DIR/include)
    LIBS += $$quote($$MBEDTLS_DIR/lib/armv7/libmbedtls_all.a)
}

OTHER_FILES += assets/main.qml assets/cacert.pem bar-descriptor.xml
TRANSLATIONS += translations/bbmaps_hu.ts translations/bbmaps_it.ts

translation.input = TRANSLATIONS
translation.output = $$OUT_PWD/${QMAKE_FILE_BASE}.qm
translation.commands = lrelease ${QMAKE_FILE_IN} -qm ${QMAKE_FILE_OUT}
translation.CONFIG += no_link target_predeps
QMAKE_EXTRA_COMPILERS += translation

TRANSLATION_QRC_CONTENT = "<RCC><qresource prefix=\"/translations\">"
TRANSLATION_QRC_CONTENT += "<file alias=\"bbmaps_hu.qm\">bbmaps_hu.qm</file>"
TRANSLATION_QRC_CONTENT += "<file alias=\"bbmaps_it.qm\">bbmaps_it.qm</file>"
TRANSLATION_QRC_CONTENT += "</qresource></RCC>"
TRANSLATION_QRC = $$OUT_PWD/translations.qrc
write_file($$TRANSLATION_QRC, TRANSLATION_QRC_CONTENT)
RESOURCES += $$TRANSLATION_QRC

# Voice prompts: Ogg/Opus from the BerryAssistant server decoded with libopus
# (static armv7 build vendored from BBport via Berry Bridge / BerryAssistant).
INCLUDEPATH += $$quote($$_PRO_FILE_PWD_/../third_party/opus/include)
LIBS += $$quote($$_PRO_FILE_PWD_/../third_party/opus/lib/armv7/libopus.a)

# QR codes (About page support link): Nayuki qrcodegen, MIT, vendored.
INCLUDEPATH += $$quote($$_PRO_FILE_PWD_/../third_party/qrcodegen)
SOURCES += ../third_party/qrcodegen/qrcodegen.c
