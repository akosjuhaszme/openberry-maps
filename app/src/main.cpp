#include <QTextCodec>
#include "mapcontroller.hpp"
#include "Feedback.h"
#include "offlinemaps.hpp"
#include "placesclient.hpp"
#include "routeclient.hpp"
#include "navigator.hpp"
#include "trackrecorder.hpp"
#include "voiceguide.hpp"
#include "cameraalert.hpp"
#include "keyboardpan.hpp"
#include "invokehandler.hpp"
#include "osmnoteclient.hpp"
#include "bkkclient.hpp"
#include "bbportlog.hpp"

#include <bb/cascades/Application>
#include <bb/cascades/QmlDocument>
#include <bb/cascades/AbstractPane>
#include <QtDeclarative/QDeclarativeError>
#include <QLocale>
#include <QTranslator>

#include "psa/crypto.h"

using namespace bb::cascades;

static void logQmlErrors(QmlDocument *qml)
{
    if (!qml->hasErrors()) return;
    QList<QDeclarativeError> errs = qml->errors();
    for (int i = 0; i < errs.size(); ++i)
        bbportLog("[OpenBerry Maps] QML error: " + errs.at(i).toString());
}

Q_DECL_EXPORT int main(int argc, char **argv)
{
    Application app(argc, argv);
    // Sources are UTF-8: without this, Qt 4 reads tr()/C strings as Latin-1
    // and "…"/"±" show up garbled in the UI and the log.
    QTextCodec::setCodecForTr(QTextCodec::codecForName("UTF-8"));
    QTextCodec::setCodecForCStrings(QTextCodec::codecForName("UTF-8"));
    // mbedTLS 3 / TLS 1.3 uses PSA crypto, which must be initialised once
    // before any TLS connection (tile fetcher and TlsNetworkReply threads).
    psa_status_t psa = psa_crypto_init();
    QCoreApplication::setOrganizationName("OpenBerryMaps");
    QCoreApplication::setApplicationName("OpenBerry Maps");
    if (psa != PSA_SUCCESS) bbportLog(QString("[tls] psa_crypto_init failed: %1").arg(int(psa)));
    QTranslator translator;
    QString language = QLocale::system().name().left(2);
    if (translator.load(":/translations/bbmaps_" + language + ".qm"))
        app.installTranslator(&translator);
    bbportLog("===== OpenBerry Maps started =====");

    MapController map;
    OfflineMaps offline;
    map.useOfflineMaps(&offline);
    PlacesClient places;
    RouteClient routing;
    BkkClient bkk;
    QObject::connect(&routing, SIGNAL(bkkApiKeyChanged()), &bkk, SLOT(onKeyChanged()));
    Navigator nav(&routing, map.locationService(), &map);
    TrackRecorder track(&nav, map.locationService());
    VoiceGuide voice;
    nav.setVoice(&voice);
    CameraAlert cameraAlert(&nav, &routing, map.locationService(), &voice);
    KeyboardPan keyPan(&map);
    OsmNoteClient osmNotes;
    // Created before the event loop: an invocation that launched the app is delivered to it.
    InvokeHandler invoker(&places);

    Feedback feedback("akosjuhaszme+bb@gmail.com", "https://github.com/akosjuhaszme/openberry-maps/issues/new/choose");
    QmlDocument *qml = QmlDocument::create("asset:///main.qml").parent(&map);
    qml->setContextProperty("map", &map);
    qml->setContextProperty("_feedback", &feedback);
    qml->setContextProperty("offline", &offline);
    qml->setContextProperty("places", &places);
    qml->setContextProperty("routing", &routing);
    qml->setContextProperty("bkk", &bkk);
    qml->setContextProperty("nav", &nav);
    qml->setContextProperty("track", &track);
    qml->setContextProperty("voice", &voice);
    qml->setContextProperty("cameraAlert", &cameraAlert);
    qml->setContextProperty("keyPan", &keyPan);
    qml->setContextProperty("invoker", &invoker);
    qml->setContextProperty("osmNotes", &osmNotes);
    logQmlErrors(qml);
    AbstractPane *root = qml->createRootObject<AbstractPane>();
    if (!root) {
        // Otherwise just a black screen with no trace anywhere.
        bbportLog("[OpenBerry Maps] FATAL: main.qml failed to create the root object");
        logQmlErrors(qml);
    }
    Application::instance()->setScene(root);

    int rc = Application::exec();
    map.saveState();
    bbportLog(QString("[OpenBerry Maps] exited with code %1").arg(rc));
    return rc;
}
