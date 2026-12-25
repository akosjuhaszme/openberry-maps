#include "invokehandler.hpp"
#include "placesclient.hpp"
#include "maplinks.hpp"
#include "bbportlog.hpp"

#include <QRegExp>
#include <QStringList>
#include <QUrl>
#include <QVariantMap>

#include <bb/data/JsonDataAccess>
#include <bb/system/Clipboard>
#include <bb/system/InvokeManager>
#include <bb/system/InvokeRequest>

namespace {

bool validLatLon(double lat, double lon)
{
    return lat >= -90 && lat <= 90 && lon >= -180 && lon <= 180 && !(lat == 0 && lon == 0);
}

// "45.46,9.19" (optionally with spaces) -> coordinates.
bool parseLatLon(const QString &s, double *lat, double *lon)
{
    QRegExp re("^\\s*(-?\\d+(?:\\.\\d+)?)\\s*,\\s*(-?\\d+(?:\\.\\d+)?)");
    if (re.indexIn(s) < 0) return false;
    *lat = re.cap(1).toDouble();
    *lon = re.cap(2).toDouble();
    return validLatLon(*lat, *lon);
}

QString decodeComponent(const QString &s)
{
    QString t = s;
    t.replace('+', ' ');
    return QUrl::fromPercentEncoding(t.toUtf8()).trimmed();
}

} // namespace

InvokeHandler::InvokeHandler(PlacesClient *places, QObject *parent) :
    QObject(parent), m_invoke(new bb::system::InvokeManager(this)), m_places(places)
{
    connect(m_invoke, SIGNAL(invoked(const bb::system::InvokeRequest&)),
            this, SLOT(onInvoked(const bb::system::InvokeRequest&)));
    connect(m_places, SIGNAL(addressResolved(QString,QString,double,double)),
            this, SIGNAL(openPlace(QString,QString,double,double)));
}

void InvokeHandler::geocode(const QString &address)
{
    m_places->geocodeAddress(address);
}

void InvokeHandler::onInvoked(const bb::system::InvokeRequest &request)
{
    const QString mime = request.mimeType();
    const QByteArray data = request.data();
    QString uri = QString::fromUtf8(request.uri().toEncoded());
    bbportLog(QString("[invoke] %1 tipo=%2 uri=%3 dati=%4 byte")
                  .arg(request.action()).arg(mime).arg(uri.left(12)).arg(data.size()));

    if (mime == "application/vnd.blackberry.string.address") {
        // Contacts and others: a postal address, possibly on several lines.
        QString address = QString::fromUtf8(data).split('\n', QString::SkipEmptyParts).join(", ").simplified();
        if (!address.isEmpty()) geocode(address);
        return;
    }
    if (mime == "application/vnd.rim.map.action-v1") {
        bb::data::JsonDataAccess jda;
        QVariantMap m = jda.loadFromBuffer(data).toMap();
        QVariantMap c = m.value("center").toMap();
        if (c.isEmpty() && !m.value("locations").toList().isEmpty()) c = m.value("locations").toList().at(0).toMap();
        if (c.isEmpty()) c = m.value("placemark").toMap();
        double lat = c.value("latitude").toDouble(), lon = c.value("longitude").toDouble();
        QString name = c.value("name").toString();
        QString address = c.value("address").toString();
        if (validLatLon(lat, lon)) emit openPlace(name.isEmpty() ? tr("Shared location") : name, address, lat, lon);
        else if (!address.isEmpty()) geocode(address);
        else emit message(tr("Map request did not include a location."));
        return;
    }
    if (request.action() == "bb.action.SHARE" && mime == "text/plain") {
        openText(QString::fromUtf8(data));   // a message or a note
        return;
    }
    if (uri.isEmpty()) uri = QString::fromUtf8(data).split('\n').value(0).trimmed();
    if (!handleLink(uri)) emit message(tr("Unable to read this location."));
}

void InvokeHandler::openText(const QString &shared)
{
    const QString text = shared.split('\n', QString::SkipEmptyParts).join(", ").simplified();
    QRegExp link("(geo:|https?://)[^\\s,]+(,[^\\s,]+)*", Qt::CaseInsensitive);
    if (link.indexIn(text) >= 0) {
        if (!handleLink(link.cap(0))) emit message(tr("Unable to read this location."));
    } else if (!text.isEmpty() && text.size() <= 200) {
        geocode(text);
    } else {
        emit message(tr("Unable to read this location."));
    }
}

QString InvokeHandler::copiedPlace() const
{
    bb::system::Clipboard clipboard;
    const QString text = QString::fromUtf8(clipboard.value("text/plain")).split('\n', QString::SkipEmptyParts).join(", ").simplified();
    if (text.size() < 6 || text.size() > 200) return QString();
    const QString lower = text.toLower();
    if (lower.startsWith("geo:")) return text;
    if (lower.startsWith("http"))
        return lower.contains("maps.google.") || lower.contains("openstreetmap.org/") || (lower.contains("google.") && lower.contains("/maps")) ? text : QString();
    // An address has several words and a number; no e-mails, links or phone numbers.
    if (text.contains('@') || lower.contains("://") || !text.contains(' ')) return QString();
    int digits = 0, letters = 0;
    for (int i = 0; i < text.size(); ++i) {
        if (text.at(i).isDigit()) ++digits;
        else if (text.at(i).isLetter()) ++letters;
    }
    return digits > 0 && letters >= 4 ? text : QString();
}

bool InvokeHandler::handleLink(const QString &link)
{
    double lat = 0, lon = 0;
    if (link.startsWith("geo:", Qt::CaseInsensitive)) {
        // geo:lat,lon[,alt][;u=..][?q=lat,lon(label) | ?q=address]
        QString body = link.mid(4);
        QString query = body.section('?', 1);
        QString q;
        foreach (const QString &kv, query.split('&'))
            if (kv.startsWith("q=")) q = decodeComponent(kv.mid(2));
        if (!q.isEmpty()) {
            double qlat, qlon;
            if (parseLatLon(q, &qlat, &qlon)) {
                QRegExp label("\\(([^)]*)\\)");
                QString name = label.indexIn(q) >= 0 ? label.cap(1) : tr("Shared location");
                emit openPlace(name, QString(), qlat, qlon);
                return true;
            }
        }
        if (parseLatLon(body.section('?', 0, 0).section(';', 0, 0), &lat, &lon)) {
            emit openPlace(tr("Shared location"), QString(), lat, lon);
            return true;
        }
        if (!q.isEmpty()) { geocode(q); return true; }
        return false;
    }
    const QString lower = link.toLower();
    const std::string plain(link.toUtf8().constData());
    if (MapLinks::openStreetMap(plain, &lat, &lon)) {   // also what this app's Share sends
        emit openPlace(tr("Shared location"), QString(), lat, lon);
        return true;
    }
    if (lower.contains("maps.app.goo.gl") || lower.contains("goo.gl/maps")) {
        emit message(tr("Google Maps short links are not supported. Open the full link."));
        return true;
    }
    if (!lower.contains("google.") || (!lower.contains("/maps") && !lower.contains("maps.google"))) return false;

    QRegExp at("@(-?\\d+\\.\\d+),(-?\\d+\\.\\d+)");
    QRegExp place("/place/([^/@?]+)");
    QString name = place.indexIn(link) >= 0 ? decodeComponent(place.cap(1)) : QString();
    if (MapLinks::googlePlace(plain, &lat, &lon)) {
        emit openPlace(name.isEmpty() ? tr("Shared location") : name, QString(), lat, lon);
        return true;
    }
    if (at.indexIn(link) >= 0) {
        lat = at.cap(1).toDouble();
        lon = at.cap(2).toDouble();
        if (validLatLon(lat, lon)) {
            emit openPlace(name.isEmpty() ? tr("Shared location") : name, QString(), lat, lon);
            return true;
        }
    }
    QRegExp param("[?&](q|query|ll|daddr|destination)=([^&#]+)");
    if (param.indexIn(link) >= 0) {
        QString v = decodeComponent(param.cap(2));
        if (parseLatLon(v, &lat, &lon)) {
            emit openPlace(name.isEmpty() ? tr("Shared location") : name, QString(), lat, lon);
            return true;
        }
        geocode(v);
        return true;
    }
    if (!name.isEmpty()) { geocode(name); return true; }
    return false;
}
