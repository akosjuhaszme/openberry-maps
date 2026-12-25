#include "placesclient.hpp"
#include "gpsutils.hpp"
#include "calendarplaces.hpp"
#include "contactplaces.hpp"
#include "bbportlog.hpp"
#ifdef BBPORT_HAVE_NATIVE_TLS
#include "tlsnetworkaccessmanager.hpp"
#endif

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QCoreApplication>
#include <QLocale>
#include <QSettings>
#include <QStringList>
#include <QUrl>
#include <QUuid>

#include <bb/data/JsonDataAccess>

namespace {

const int kDebounceMs = 400;
const int kMinChars = 2;
const char *kUserAgent = "OpenBerryMaps/0.1 (BlackBerry 10; https://github.com/akosjuhaszme/openberry-maps)";
const char *kPhotonUrl = "https://photon.komoot.io/api/";
const char *kNominatimUrl = "https://nominatim.openstreetmap.org";

QVariantMap parseJson(const QByteArray &body)
{
    bb::data::JsonDataAccess jda;
    return jda.loadFromBuffer(body).toMap();
}

QString networkMessage(QNetworkReply *r)
{
    int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status == 0) return QCoreApplication::translate("PlacesClient", "Search service unavailable. Check your Wi-Fi or mobile data connection.");
    if (status == 429) return QCoreApplication::translate("PlacesClient", "Too many requests. Wait a moment and try again.");
    return QCoreApplication::translate("PlacesClient", "Search failed (HTTP %1). Try again.").arg(status);
}

QString normalizedBaseUrl(const QString &setting, const char *defaultUrl)
{
    QString url = QSettings().value(setting, defaultUrl).toString().trimmed();
    if (url.isEmpty()) url = defaultUrl;
    while (url.endsWith("/")) url.chop(1);
    return url;
}

QVariantMap nominatimFeature(const QVariantMap &res)
{
    QString displayName = res.value("display_name").toString();
    QString name = res.value("name").toString();
    if (name.isEmpty()) name = displayName.section(',', 0, 0).trimmed();
    QString address = displayName.section(',', 1).trimmed();

    QVariantMap result;
    result["main"] = name;
    result["secondary"] = address;
    result["name"] = name;
    result["address"] = displayName;
    result["lat"] = res.value("lat").toDouble();
    result["lon"] = res.value("lon").toDouble();
    result["osm_type"] = res.value("osm_type");
    result["osm_id"] = res.value("osm_id");
    return result;
}

QVariantMap photonFeature(const QVariantMap &feature)
{
    QVariantMap properties = feature.value("properties").toMap();
    QVariantList coordinates = feature.value("geometry").toMap().value("coordinates").toList();
    if (coordinates.size() < 2) return QVariantMap();

    QString name = properties.value("name").toString().trimmed();
    QString street = properties.value("street").toString().trimmed();
    QString houseNumber = properties.value("housenumber").toString().trimmed();
    QString postcode = properties.value("postcode").toString().trimmed();
    QString city = properties.value("city").toString().trimmed();
    QString country = properties.value("country").toString().trimmed();
    QString streetAddress = street;
    if (!houseNumber.isEmpty())
        streetAddress = streetAddress.isEmpty() ? houseNumber : houseNumber + " " + streetAddress;

    QStringList addressParts;
    if (!streetAddress.isEmpty()) addressParts << streetAddress;
    QString locality = postcode;
    if (!city.isEmpty()) locality += (locality.isEmpty() ? QString() : " ") + city;
    if (!locality.isEmpty()) addressParts << locality;
    if (!country.isEmpty()) addressParts << country;
    QString address = addressParts.join(", ");
    if (address.isEmpty()) address = name;

    QVariantMap result;
    result["main"] = name.isEmpty() ? address : name;
    result["secondary"] = address == name ? QString() : address;
    result["name"] = name.isEmpty() ? address : name;
    result["address"] = address;
    result["lat"] = coordinates.at(1).toDouble();
    result["lon"] = coordinates.at(0).toDouble();
    result["osm_type"] = properties.value("osm_type");
    result["osm_id"] = properties.value("osm_id");
    return result;
}

QString compassText(double deg)
{
    switch (GpsUtils::compassPoint(deg)) {
    case 0: return QCoreApplication::translate("PlacesClient", "north");
    case 1: return QCoreApplication::translate("PlacesClient", "north-east");
    case 2: return QCoreApplication::translate("PlacesClient", "east");
    case 3: return QCoreApplication::translate("PlacesClient", "south-east");
    case 4: return QCoreApplication::translate("PlacesClient", "south");
    case 5: return QCoreApplication::translate("PlacesClient", "south-west");
    case 6: return QCoreApplication::translate("PlacesClient", "west");
    case 7: return QCoreApplication::translate("PlacesClient", "north-west");
    default: return QString();
    }
}

// "1.2 km · north-east" from the search bias point to the result; "" when the bias is unknown (0,0).
QString distancePrefix(double fromLat, double fromLon, double lat, double lon)
{
    if (fromLat == 0 && fromLon == 0) return QString();
    double m = GpsUtils::haversineMeters(fromLat, fromLon, lat, lon);
    char buf[32];
    GpsUtils::formatDistance(m, QLocale::system().decimalPoint().toLatin1(), buf, sizeof(buf));
    double b = GpsUtils::bearingDegrees(fromLat, fromLon, lat, lon);
    return QString::fromUtf8(buf) + QString::fromUtf8(" · ") +
           compassText(b);
}

} // namespace

PlacesClient::PlacesClient(QObject *parent) :
    QObject(parent), m_nam(0), m_busy(false), m_biasLat(0), m_biasLon(0),
    m_haveBias(false), m_resend(false), m_pendingReverseLat(0), m_pendingReverseLon(0)
{
#ifdef BBPORT_HAVE_NATIVE_TLS
    m_nam = new TlsNetworkAccessManager(this);
#else
    m_nam = new QNetworkAccessManager(this);
#endif
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(kDebounceMs);
    connect(&m_debounce, SIGNAL(timeout()), this, SLOT(onTypingPaused()));
    m_acTimeout.setSingleShot(true);
    m_acTimeout.setInterval(6000);
    connect(&m_acTimeout, SIGNAL(timeout()), this, SLOT(onAutocompleteTimeout()));
    m_reverseTimer.setSingleShot(true);
    connect(&m_reverseTimer, SIGNAL(timeout()), this, SLOT(sendReverseGeocode()));
}

void PlacesClient::setBusy(bool busy)
{
    if (busy == m_busy) return;
    m_busy = busy;
    emit busyChanged();
}

// An aborted reply still finishes later (its worker has to notice first), so the
// pointer is cleared here: that late answer is then ignored, and it no longer
// holds up the next query.
void PlacesClient::dropAutocomplete()
{
    m_acTimeout.stop();
    m_resend = false;
    QNetworkReply *r = m_acReply;
    m_acReply = 0;
    if (r) r->abort();
}

void PlacesClient::dropSearch()
{
    QNetworkReply *r = m_searchReply;
    m_searchReply = 0;
    if (r) r->abort();
}

void PlacesClient::setBias(double lat, double lon)
{
    m_biasLat = lat;
    m_biasLon = lon;
    m_haveBias = true;
}

void PlacesClient::autocomplete(const QString &text)
{
    m_pendingText = text.trimmed();
    if (m_pendingText.size() < kMinChars) {
        dropAutocomplete();
        dropSearch();
        m_debounce.stop();
        setBusy(false);
        m_onPhone.clear();
        m_suggestions.clear();
        emit suggestionsChanged();
        return;
    }
    m_debounce.start();
}

// Contacts and calendar events are on the phone, so they show at once, above the places of the last
// answer; the places are replaced when the new answer arrives.
void PlacesClient::onTypingPaused()
{
    QVariantList places;
    for (int i = 0; i < m_suggestions.size(); ++i)
        if (!m_suggestions.at(i).toMap().value("onPhone").toBool()) places << m_suggestions.at(i);
    const QVariantList before = m_onPhone;
    m_onPhone = findContactPlaces(m_pendingText) + findCalendarPlaces(m_pendingText);
    if (m_onPhone != before) {
        m_suggestions = m_onPhone + places;
        emit suggestionsChanged();
    }
    sendAutocomplete();
}

int PlacesClient::firstPlaceIndex() const
{
    // Typed on since: Enter must not open a place found for the shorter text.
    if (m_placesFor != m_pendingText) return -1;
    for (int i = 0; i < m_suggestions.size(); ++i)
        if (!m_suggestions.at(i).toMap().value("onPhone").toBool()) return i;
    return -1;
}

void PlacesClient::sendAutocomplete()
{
    // On a slow connection aborting the running query at every keystroke
    // means no answer ever arrives. Let it finish (its results are shown,
    // better than nothing) and send the latest text right after.
    if (m_acReply && m_acReply->isRunning()) {
        m_resend = true;
        return;
    }
    m_resend = false;
    m_sentText = m_pendingText;
    dropSearch();

    QUrl url(normalizedBaseUrl("services/photonBaseUrl", kPhotonUrl));
    url.addQueryItem("q", m_pendingText);
    if (m_haveBias) {
        url.addQueryItem("lat", QString::number(m_biasLat, 'f', 6));
        url.addQueryItem("lon", QString::number(m_biasLon, 'f', 6));
    }
    url.addQueryItem("limit", "8");
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", kUserAgent);
    m_acReply = m_nam->get(req);
    connect(m_acReply, SIGNAL(finished()), this, SLOT(onAutocompleteReply()));
    m_acTimeout.start();
    setBusy(true);
}

void PlacesClient::onAutocompleteReply()
{
    QNetworkReply *r = qobject_cast<QNetworkReply *>(sender());
    if (!r) return;
    r->deleteLater();
    if (r != m_acReply) return;          // superseded by a newer query
    m_acReply = 0;
    m_acTimeout.stop();
    if (r->error() == QNetworkReply::OperationCanceledError) {
        setBusy(false);
        return;
    }
    const QString answered = m_sentText;
    const bool again = m_resend && m_pendingText != m_sentText && m_pendingText.size() >= kMinChars;
    if (again) sendAutocomplete();       // the user typed on meanwhile
    else setBusy(false);
    int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 200) {
        if (!again) emit error(networkMessage(r));
        return;
    }
    if (m_pendingText.size() < kMinChars) return;   // field cleared meanwhile
    QVariantList list = parseJson(r->readAll()).value("features").toList();
    m_placesFor = answered;
    m_suggestions = m_onPhone;
    for (int i = 0; i < list.size(); ++i) {
        QVariantMap item = photonFeature(list.at(i).toMap());
        if (!item.isEmpty()) {
            QString pre = distancePrefix(m_biasLat, m_biasLon, item.value("lat").toDouble(), item.value("lon").toDouble());
            if (!pre.isEmpty()) {
                QString sec = item.value("secondary").toString();
                item["secondary"] = sec.isEmpty() ? pre : pre + QString::fromUtf8(" · ") + sec;
            }
            m_suggestions << item;
        }
    }
    emit suggestionsChanged();
}

void PlacesClient::onAutocompleteTimeout()
{
    if (m_acReply && m_acReply->isRunning()) {
        dropAutocomplete();
        setBusy(false);
        emit error(tr("The search service is slow. Press Enter to search."));
    }
}

void PlacesClient::searchNow(const QString &text)
{
    QString q = text.trimmed();
    if (q.isEmpty()) return;

    if (m_lastNominatimRequest.isValid()) {
        qint64 elapsed = m_lastNominatimRequest.msecsTo(QDateTime::currentDateTime());
        if (elapsed < 1000) return;
    }

    m_debounce.stop();
    dropAutocomplete();
    dropSearch();
    m_pendingText = q;
    m_onPhone = findContactPlaces(q) + findCalendarPlaces(q);   // Enter can come before the pause in typing

    QUrl url(normalizedBaseUrl("services/nominatimBaseUrl", kNominatimUrl) + "/search");
    url.addQueryItem("q", q);
    url.addQueryItem("format", "jsonv2");
    url.addQueryItem("limit", "5");
    url.addQueryItem("addressdetails", "1");
    if (m_haveBias) {
        QString viewbox = QString("%1,%2,%3,%4")
                .arg(m_biasLon - 0.5).arg(m_biasLat + 0.5)
                .arg(m_biasLon + 0.5).arg(m_biasLat - 0.5);
        url.addQueryItem("viewbox", viewbox);
    }

    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", kUserAgent);
    m_lastNominatimRequest = QDateTime::currentDateTime();
    m_searchReply = m_nam->get(req);
    m_searchReply->setProperty("query", q);
    connect(m_searchReply, SIGNAL(finished()), this, SLOT(onSearchReply()));
    setBusy(true);
}

void PlacesClient::onSearchReply()
{
    QNetworkReply *r = qobject_cast<QNetworkReply *>(sender());
    if (!r) return;
    r->deleteLater();
    if (r != m_searchReply) return;      // search closed, or the text changed
    m_searchReply = 0;
    setBusy(false);
    int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 200) {
        emit error(networkMessage(r));
        return;
    }
    bb::data::JsonDataAccess jda;
    QVariantList list = jda.loadFromBuffer(r->readAll()).toList();
    m_placesFor = r->property("query").toString();
    if (list.isEmpty()) emit error(tr("Nothing found for \"%1\"").arg(m_placesFor));
    m_suggestions = m_onPhone;
    for (int i = 0; i < list.size(); ++i) {
        QVariantMap item = nominatimFeature(list.at(i).toMap());
        if (!item.isEmpty()) {
            QString pre = distancePrefix(m_biasLat, m_biasLon, item.value("lat").toDouble(), item.value("lon").toDouble());
            if (!pre.isEmpty()) {
                QString sec = item.value("secondary").toString();
                item["secondary"] = sec.isEmpty() ? pre : pre + QString::fromUtf8(" · ") + sec;
            }
            m_suggestions << item;
        }
    }
    emit suggestionsChanged();
}

void PlacesClient::choose(int index)
{
    if (index < 0 || index >= m_suggestions.size()) return;
    m_debounce.stop();
    dropAutocomplete();
    dropSearch();
    setBusy(false);
    QVariantMap item = m_suggestions.at(index).toMap();
    if (item.value("onPhone").toBool()) {
        // The list stays until the address is found, so a failure is not a dead end.
        if (m_onPhoneReply) return;
        m_onPhoneReply = startGeocode(item.value("address").toString());
        m_onPhoneReply->setProperty("onPhoneName", item.value("name"));
        return;
    }
    m_onPhone.clear();
    m_suggestions.clear();
    emit suggestionsChanged();
    setBusy(false);
    addRecent(item.value("name").toString(), item.value("address").toString(),
              item.value("lat").toDouble(), item.value("lon").toDouble());
    emit placeResolved(item.value("name").toString(), item.value("address").toString(),
                       item.value("lat").toDouble(), item.value("lon").toDouble());
}

void PlacesClient::cancel()
{
    m_debounce.stop();
    dropAutocomplete();
    dropSearch();
    if (m_onPhoneReply) {
        QNetworkReply *r = m_onPhoneReply;
        m_onPhoneReply = 0;
        r->abort();
    }
    m_onPhone.clear();
    m_suggestions.clear();
    emit suggestionsChanged();
    setBusy(false);
}

void PlacesClient::cancelReverseGeocode()
{
    const bool waiting = m_reverseTimer.isActive() || m_reverseReply;
    m_reverseTimer.stop();
    QNetworkReply *r = m_reverseReply;
    m_reverseReply = 0;
    if (r) r->abort();
    if (waiting) setBusy(false);
}

void PlacesClient::reverseGeocode(double lat, double lon)
{
    cancelReverseGeocode();   // only the newest point counts
    m_pendingReverseLat = lat;
    m_pendingReverseLon = lon;
    qint64 elapsed = m_lastNominatimRequest.isValid()
                   ? m_lastNominatimRequest.msecsTo(QDateTime::currentDateTime()) : 1000;
    if (elapsed < 1000) {
        m_reverseTimer.start(elapsed < 0 ? 1000 : int(1000 - elapsed));
        setBusy(true);
        return;
    }
    sendReverseGeocode();
}

void PlacesClient::sendReverseGeocode()
{
    if (m_lastNominatimRequest.isValid()) {
        qint64 elapsed = m_lastNominatimRequest.msecsTo(QDateTime::currentDateTime());
        if (elapsed < 1000) {
            m_reverseTimer.start(elapsed < 0 ? 1000 : int(1000 - elapsed));
            return;
        }
    }
    QUrl url(normalizedBaseUrl("services/nominatimBaseUrl", kNominatimUrl) + "/reverse");
    url.addQueryItem("format", "jsonv2");
    url.addQueryItem("lat", QString::number(m_pendingReverseLat, 'f', 6));
    url.addQueryItem("lon", QString::number(m_pendingReverseLon, 'f', 6));
    url.addQueryItem("addressdetails", "1");
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", kUserAgent);
    m_lastNominatimRequest = QDateTime::currentDateTime();
    QNetworkReply *r = m_nam->get(req);
    m_reverseReply = r;
    r->setProperty("lat", m_pendingReverseLat);
    r->setProperty("lon", m_pendingReverseLon);
    connect(r, SIGNAL(finished()), this, SLOT(onGeocodeReply()));
    setBusy(true);
}

void PlacesClient::onGeocodeReply()
{
    QNetworkReply *r = qobject_cast<QNetworkReply *>(sender());
    if (!r) return;
    r->deleteLater();
    if (r != m_reverseReply) return;     // no longer wanted
    m_reverseReply = 0;
    setBusy(false);
    const double lat = r->property("lat").toDouble(), lon = r->property("lon").toDouble();
    int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    QString address;
    if (status == 200) {
        address = parseJson(r->readAll()).value("display_name").toString();
        if (address.isEmpty()) address = tr("No address found here");
    } else {
        // The point is usable without its address: show the coordinates.
        emit error(networkMessage(r));
        address = QString::number(lat, 'f', 5) + ", " + QString::number(lon, 'f', 5);
    }
    emit placeResolved(tr("Selected place"), address, lat, lon);
}

// ------------------------------------------------------------------ favourites

QVariantList PlacesClient::loadFavorites() const
{
    QSettings s;
    QVariantList list;
    int n = s.beginReadArray("favorites");
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        QVariantMap f;
        f["id"] = s.value("id");
        f["kind"] = s.value("kind");
        f["name"] = s.value("name");
        f["lat"] = s.value("lat");
        f["lon"] = s.value("lon");
        list << f;
    }
    s.endArray();
    return list;
}

void PlacesClient::storeFavorites(const QVariantList &list)
{
    QSettings s;
    s.remove("favorites");
    s.beginWriteArray("favorites", list.size());
    for (int i = 0; i < list.size(); ++i) {
        s.setArrayIndex(i);
        QVariantMap f = list.at(i).toMap();
        s.setValue("id", f.value("id"));
        s.setValue("kind", f.value("kind"));
        s.setValue("name", f.value("name"));
        s.setValue("lat", f.value("lat"));
        s.setValue("lon", f.value("lon"));
    }
    s.endArray();
    emit favoritesChanged();
}

// Last places chosen in search, newest first, at most 6 (QSettings array "recent").
QVariantList PlacesClient::loadRecent() const
{
    QSettings s;
    QVariantList list;
    int n = s.beginReadArray("recent");
    for (int i = 0; i < n; ++i) {
        s.setArrayIndex(i);
        QVariantMap f;
        f["name"] = s.value("name");
        f["address"] = s.value("address");
        f["lat"] = s.value("lat");
        f["lon"] = s.value("lon");
        list << f;
    }
    s.endArray();
    return list;
}

void PlacesClient::addRecent(const QString &name, const QString &address, double lat, double lon)
{
    QVariantList list = loadRecent();
    for (int i = list.size() - 1; i >= 0; --i) {
        QVariantMap f = list.at(i).toMap();
        if (qAbs(f.value("lat").toDouble() - lat) < 0.0002 && qAbs(f.value("lon").toDouble() - lon) < 0.0002)
            list.removeAt(i);
    }
    QVariantMap f;
    f["name"] = name;
    f["address"] = address;
    f["lat"] = lat;
    f["lon"] = lon;
    list.prepend(f);
    while (list.size() > 6) list.removeLast();
    QSettings s;
    s.remove("recent");
    s.beginWriteArray("recent", list.size());
    for (int i = 0; i < list.size(); ++i) {
        s.setArrayIndex(i);
        QVariantMap g = list.at(i).toMap();
        s.setValue("name", g.value("name"));
        s.setValue("address", g.value("address"));
        s.setValue("lat", g.value("lat"));
        s.setValue("lon", g.value("lon"));
    }
    s.endArray();
    emit favoritesChanged();
}

// For the list: Casa, Lavoro, then the others, with a display label.
QVariantList PlacesClient::favorites() const
{
    QVariantList all = loadFavorites(), out;
    const char *order[3] = { "home", "work", "fav" };
    for (int k = 0; k < 3; ++k) {
        for (int i = 0; i < all.size(); ++i) {
            QVariantMap f = all.at(i).toMap();
            if (f.value("kind").toString() != order[k]) continue;
            f["label"] = k == 0 ? tr("Home") : k == 1 ? tr("Work") : f.value("name").toString();
            f["detail"] = k < 2 ? QString() : tr("Favorite");
            out << f;
        }
    }
    QVariantList recent = loadRecent();
    for (int i = 0; i < recent.size(); ++i) {
        QVariantMap r = recent.at(i).toMap();
        QVariantMap f;
        f["id"] = QString("recent%1").arg(i);
        f["kind"] = QString("recent");
        f["label"] = r.value("name").toString();
        QString addr = r.value("address").toString();
        f["detail"] = addr.isEmpty() ? tr("Recent") : tr("Recent") + QString::fromUtf8(" · ") + addr;
        f["lat"] = r.value("lat");
        f["lon"] = r.value("lon");
        out << f;
    }
    return out;
}

void PlacesClient::saveCurrent(const QString &kind, const QString &name, double lat, double lon)
{
    QVariantList list = loadFavorites();
    if (kind == "home" || kind == "work") {   // only one Casa / Lavoro
        for (int i = list.size() - 1; i >= 0; --i)
            if (list.at(i).toMap().value("kind").toString() == kind) list.removeAt(i);
    }
    QVariantMap f;
    f["id"] = QUuid::createUuid().toString().mid(1, 8);
    f["kind"] = kind;
    f["name"] = kind == "home" ? tr("Home")
              : kind == "work" ? tr("Work") : name;
    f["lat"] = lat;
    f["lon"] = lon;
    list << f;
    storeFavorites(list);
}

void PlacesClient::removeFavorite(const QString &id)
{
    if (id.startsWith("recent")) {
        int idx = id.mid(6).toInt();
        QVariantList list = loadRecent();
        if (idx >= 0 && idx < list.size()) {
            QSettings().remove("recent");
            list.removeAt(idx);
            QSettings s;
            s.beginWriteArray("recent", list.size());
            for (int i = 0; i < list.size(); ++i) {
                s.setArrayIndex(i);
                QVariantMap g = list.at(i).toMap();
                s.setValue("name", g.value("name"));
                s.setValue("address", g.value("address"));
                s.setValue("lat", g.value("lat"));
                s.setValue("lon", g.value("lon"));
            }
            s.endArray();
        }
        emit favoritesChanged();
        return;
    }
    QVariantList list = loadFavorites();
    for (int i = list.size() - 1; i >= 0; --i)
        if (list.at(i).toMap().value("id").toString() == id) list.removeAt(i);
    storeFavorites(list);
}

void PlacesClient::openFavorite(const QString &id)
{
    QVariantList list = favorites();
    for (int i = 0; i < list.size(); ++i) {
        QVariantMap f = list.at(i).toMap();
        if (f.value("id").toString() != id) continue;
        QString label = f.value("label").toString();
        if (!f.value("lat").isValid() || !f.value("lon").isValid()) {
            emit error(tr("This favorite has no saved coordinates. Choose the place again and save it."));
            return;
        }
        emit placeResolved(label, QString(), f.value("lat").toDouble(), f.value("lon").toDouble());
        return;
    }
}

// ------------------------------------------------------------------ forward geocoding

void PlacesClient::geocodeAddress(const QString &address)
{
    startGeocode(address);
}

QNetworkReply *PlacesClient::startGeocode(const QString &address)
{
    QUrl url(normalizedBaseUrl("services/photonBaseUrl", kPhotonUrl));
    url.addQueryItem("q", address);
    if (m_haveBias) {
        url.addQueryItem("lat", QString::number(m_biasLat, 'f', 6));
        url.addQueryItem("lon", QString::number(m_biasLon, 'f', 6));
    }
    url.addQueryItem("limit", "8");
    QNetworkRequest req(url);
    req.setRawHeader("User-Agent", kUserAgent);
    QNetworkReply *r = m_nam->get(req);
    r->setProperty("query", address);
    connect(r, SIGNAL(finished()), this, SLOT(onForwardGeocodeReply()));
    setBusy(true);
    return r;
}

void PlacesClient::onForwardGeocodeReply()
{
    QNetworkReply *r = qobject_cast<QNetworkReply *>(sender());
    if (!r) return;
    r->deleteLater();
    const QString onPhoneName = r->property("onPhoneName").toString();
    if (!onPhoneName.isEmpty() && r != m_onPhoneReply) return;   // search closed
    if (r == m_onPhoneReply) m_onPhoneReply = 0;
    setBusy(false);
    int status = r->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    if (status != 200) {
        emit error(networkMessage(r));
        return;
    }
    QVariantList results = parseJson(r->readAll()).value("features").toList();
    if (results.isEmpty()) {
        emit error(tr("Address not found: %1").arg(r->property("query").toString()));
        return;
    }
    QVariantMap place = photonFeature(results.at(0).toMap());
    if (place.isEmpty()) {
        emit error(tr("Address not found: %1").arg(r->property("query").toString()));
        return;
    }
    if (!onPhoneName.isEmpty()) {
        const double lat = place.value("lat").toDouble(), lon = place.value("lon").toDouble();
        // The address on the contact, not Photon's: a wrong match is then visible on the map.
        const QString address = r->property("query").toString();
        addRecent(onPhoneName, address, lat, lon);
        emit placeResolved(onPhoneName, address, lat, lon);
        return;
    }
    emit addressResolved(r->property("query").toString(), place.value("address").toString(),
                         place.value("lat").toDouble(), place.value("lon").toDouble());
}
