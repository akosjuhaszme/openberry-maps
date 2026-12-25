#ifndef PLACESCLIENT_HPP_
#define PLACESCLIENT_HPP_

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QTimer>
#include <QPointer>
#include <QDateTime>

class QNetworkAccessManager;
class QNetworkReply;

// Photon search and Nominatim geocoding (PROGETTO.md §21).
class PlacesClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList suggestions READ suggestions NOTIFY suggestionsChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QVariantList favorites READ favorites NOTIFY favoritesChanged)
public:
    explicit PlacesClient(QObject *parent = 0);

    QVariantList suggestions() const { return m_suggestions; }
    bool busy() const { return m_busy; }
    QVariantList favorites() const;

    // Map center used to bias suggestions towards the visible area.
    Q_INVOKABLE void setBias(double lat, double lon);
    Q_INVOKABLE void autocomplete(const QString &text);   // debounced
    Q_INVOKABLE void searchNow(const QString &text);      // immediate Nominatim search
    Q_INVOKABLE void choose(int index);                   // -> placeResolved()
    Q_INVOKABLE void cancel();                            // search closed
    Q_INVOKABLE void reverseGeocode(double lat, double lon); // -> placeResolved(), always
    // The point is no longer wanted (card closed, search opened): no placeResolved() for it.
    Q_INVOKABLE void cancelReverseGeocode();
    // Row the Enter key picks: the first place found for the text typed;
    // -1 = none yet (contacts and events need a tap).
    Q_INVOKABLE int firstPlaceIndex() const;
    // Address text -> coordinates (Photon) -> addressResolved().
    void geocodeAddress(const QString &address);

    // Favourites (Casa / Lavoro / others) are stored as coordinates and labels.
    // kind: "home" | "work" | "fav"
    Q_INVOKABLE void saveCurrent(const QString &kind, const QString &name, double lat, double lon);
    Q_INVOKABLE void removeFavorite(const QString &id);
    Q_INVOKABLE void openFavorite(const QString &id);   // -> placeResolved()

signals:
    void suggestionsChanged();
    void busyChanged();
    void placeResolved(const QString &name, const QString &address, double lat, double lon);
    void error(const QString &text);
    void favoritesChanged();
    void addressResolved(const QString &name, const QString &address, double lat, double lon);

private slots:
    void onTypingPaused();
    void sendAutocomplete();
    void onAutocompleteReply();
    void onAutocompleteTimeout();
    void onSearchReply();
    void sendReverseGeocode();
    void onGeocodeReply();
    void onForwardGeocodeReply();

private:
    void setBusy(bool busy);
    void dropAutocomplete();
    void dropSearch();
    QNetworkReply *startGeocode(const QString &address);
    QVariantList loadFavorites() const;
    void storeFavorites(const QVariantList &list);
    QVariantList loadRecent() const;
    void addRecent(const QString &name, const QString &address, double lat, double lon);

    QNetworkAccessManager *m_nam;
    QString m_pendingText;
    QTimer m_debounce;
    QTimer m_acTimeout;
    QTimer m_reverseTimer;
    QPointer<QNetworkReply> m_acReply;
    QPointer<QNetworkReply> m_searchReply;    // Enter: Nominatim
    QPointer<QNetworkReply> m_reverseReply;
    QPointer<QNetworkReply> m_onPhoneReply;   // geocoding the address of a chosen contact or event
    QVariantList m_onPhone;    // matching contacts and calendar events, always the first suggestions
    QString m_sentText;     // query of the request in flight
    QString m_placesFor;    // query the places in m_suggestions answer
    bool m_resend;          // newer text typed while it was running
    QVariantList m_suggestions;
    bool m_busy;
    double m_biasLat, m_biasLon;
    bool m_haveBias;
    double m_pendingReverseLat, m_pendingReverseLon;
    QDateTime m_lastNominatimRequest;
};

#endif /* PLACESCLIENT_HPP_ */
