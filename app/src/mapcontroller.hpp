#ifndef MAPCONTROLLER_HPP_
#define MAPCONTROLLER_HPP_

#include <QObject>
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QSet>
#include <QString>
#include <QByteArray>
#include <QTimer>
#include <QVariantMap>
#include <QPointF>
#include <QVector>
#include <QtGui/QColor>

#include <bb/platform/DeviceLockState>

namespace bb { namespace cascades { class Container; class ImageView; class TranslateTransition; } }
class TileStore;
class OfflineMaps;
class LocationService;

// Map engine (PROGETTO.md §5): a layer of 512 px tiles inside a viewport-sized
// container. Panning moves the layer with translationX/Y (GPU only, no layout
// pass) and every half tile the tiles are re-laid out around the new center,
// so there is never a visible "recenter" jump. Fling = TranslateTransition
// (runs on Cascades' render thread). Pinch = scale of the outer layer, then a
// snap to the nearest integer zoom. ImageViews are recycled from a pool.
class MapController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString attribution READ attribution NOTIFY tileSourceChanged)
    Q_PROPERTY(QString tileSource READ tileSource WRITE setTileSource NOTIFY tileSourceChanged)
    Q_PROPERTY(QString customTileUrl READ customTileUrl CONSTANT)
    Q_PROPERTY(QString customTileAttribution READ customTileAttribution CONSTANT)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(int zoom READ zoom NOTIFY zoomChanged)
    Q_PROPERTY(bool locating READ locating NOTIFY locationStateChanged)
    Q_PROPERTY(bool following READ following NOTIFY locationStateChanged)
    // Navigation camera: map turns with the direction of travel (else north up).
    Q_PROPERTY(bool headingUp READ headingUp WRITE setHeadingUp NOTIFY headingUpChanged)
    Q_PROPERTY(QString locationStatus READ locationStatus NOTIFY locationStatusChanged)
    // True only when visible tiles have been missing for more than 3 s
    // (BB10 guidelines: show an activity indicator only past 3 s of waiting).
    Q_PROPERTY(bool loading READ loading NOTIFY loadingChanged)
    Q_PROPERTY(QString version READ version CONSTANT)
    // Map style: "auto" (night between sunset and sunrise) | "day" | "night".
    Q_PROPERTY(QString styleMode READ styleMode WRITE setStyleMode NOTIFY styleChanged)
    Q_PROPERTY(bool night READ night NOTIFY styleChanged)
    // Optional: send good GPS fixes with the Wi-Fi/cell seen there to beaconDB.
    Q_PROPERTY(bool contributeData READ contributeData WRITE setContributeData NOTIFY contributeChanged)
    Q_PROPERTY(int contributedCount READ contributedCount NOTIFY contributeChanged)
public:
    explicit MapController(QObject *parent = 0);

    QString attribution() const;
    QString tileSource() const;
    QString customTileUrl() const;
    QString customTileAttribution() const;
    void setTileSource(const QString &source);
    void useOfflineMaps(OfflineMaps *maps);
    Q_INVOKABLE void configureCustomTileSource(const QString &url, const QString &attribution);
    QString status() const { return m_status; }
    int zoom() const { return m_z; }
    bool locating() const { return m_locating; }
    bool following() const { return m_following; }
    bool headingUp() const { return m_headingUp; }
    void setHeadingUp(bool on);
    QString locationStatus() const;
    bool loading() const { return m_loading; }
    QString version() const;
    // The end of the log for a feedback e-mail, newest line first.
    Q_INVOKABLE QString recentLog() const;
    QString styleMode() const { return m_styleMode; }
    void setStyleMode(const QString &mode);
    bool contributeData() const;
    void setContributeData(bool on);
    int contributedCount() const;
    bool night() const { return m_night; }

    Q_INVOKABLE void attach(QObject *host);
    Q_INVOKABLE void setViewport(float w, float h);
    Q_INVOKABLE void panStart();
    Q_INVOKABLE void panBy(float dx, float dy);
    Q_INVOKABLE void panEnd(float vx, float vy);      // px per ms
    Q_INVOKABLE void pinchStart(float x, float y);
    Q_INVOKABLE void pinchUpdate(float ratio);
    Q_INVOKABLE void pinchEnd();
    Q_INVOKABLE void zoomIn();
    Q_INVOKABLE void zoomOut();
    Q_INVOKABLE void zoomInAt(float x, float y);
    Q_INVOKABLE void saveState();
    // "My location" button / key M: off -> on + follow; after a manual pan,
    // follow again; pressed while already following it turns the GPS off.
    Q_INVOKABLE void locateMe();
    // Search results / long press (Fase 3).
    Q_INVOKABLE void showPin(double lat, double lon, bool center);
    Q_INVOKABLE void clearPin();
    // Zoom and centre so the whole route fits above a panel bottomPx tall.
    Q_INVOKABLE void fitRoute(float bottomPx);
    Q_INVOKABLE QVariantMap centerLatLon() const;
    Q_INVOKABLE QVariantMap screenToLatLon(float x, float y) const;
    // Metres from the current GPS position, -1 without a fix.
    Q_INVOKABLE double distanceTo(double lat, double lon) const;
    Q_INVOKABLE bool hasFix() const;
    Q_INVOKABLE bool hasGpsFix() const;   // fresh, precise GPS fix (not a network guess)
    Q_INVOKABLE QVariantMap myPosition() const;   // {lat, lon} of the last fix
    // file:// URL of a PNG QR code for `text` (cached in the app data folder),
    // empty if it can't be encoded. About page: support link for other phones.
    Q_INVOKABLE QString qrCodeUrl(const QString &text) const;
    // The legal notice was read and accepted: legalNoticeNeeded() stays silent from now on.
    Q_INVOKABLE void acceptLegalNotice();

    // Fase 4: route line + navigation mode (called from C++).
    // colors/walk are per segment (may be empty): transit line colours and
    // dashed walking legs of a public-transport route.
    // Guidance progress: the route before point (segment, fraction) is drawn
    // grey. metres = distance travelled, only used to throttle redraws.
    // segment < 0 clears it.
    void setRouteBearing(double deg);   // -1 = unknown
    void setRouteProgress(int segment, double fraction, double metres);
    void setRoute(const QVector<QPointF> &lonLat, const QVector<QColor> &colors = QVector<QColor>(),
                  const QVector<bool> &walk = QVector<bool>());
    void setNavigating(bool on);
    LocationService *locationService() const { return m_loc; }

signals:
    void statusChanged();
    void zoomChanged();
    void locationStateChanged();
    void locationStatusChanged();
    void loadingChanged();
    void styleChanged();
    void tileSourceChanged();
    void contributeChanged();
    void headingUpChanged();
    // Transient problems shown as a 3 s toast with a suggested fix (guidelines).
    void toast(const QString &text);
    void legalNoticeNeeded();

private slots:
    void onTileReady(const QString &key, const QString &fileUrl, const QByteArray &imageData);
    void onTileSourceChanged();
    void onOfflinePacksChanged();
    void onFlingEnded();
    void onStoreStatus(const QString &text);
    void onTileRetryNeeded();
    void onTileRetry();
    void onSettled();
    void onLocationUpdated();
    void onAppFullscreen();
    void onAppBackground();
    void onAppAsleep();
    void onAppAwake();
    void onLockStateChanged(bb::platform::DeviceLockState::Type state);
    void onLoadingTimeout();
    void updateStyle();
    void onResumeFollow();

private:
    void relayout();
    // Navigation camera (heading-up rotation, position low on screen, zoom by speed).
    void updateNavCamera();
    void applyCameraTransform();
    // Screen point -> pan-layer point (undoes the rotation and the anchor shift).
    void screenToLayer(float sx, float sy, double *lx, double *ly) const;
    void rotateToLayer(float *dx, float *dy) const;   // screen vector -> pan-layer vector
    float anchorY() const { return m_vh / 2.0f + m_anchorShift; }
    void setLayerTranslation(float x, float y);
    void applyZoom(int newZoom, float focusX, float focusY);
    void releaseAll();
    void retireForZoom(double factor);
    void dropStale();
    bb::cascades::ImageView *obtainView();
    void normalizeCenter();
    void updateLocationOverlay();
    void centerOnLocation();
    void setFollowing(bool on);
    void updateForeground();
    void updateLoading();
    void updatePinOverlay();
    void updateRouteOverlay(const QHash<QString, QPair<int, int> > &needed);
    void clearRouteViews();
    bb::cascades::ImageView *renderRouteTile(int z, int tx, int ty);
    bb::cascades::ImageView *makeOverlayView(const char *asset, float size);

    TileStore *m_store;
    OfflineMaps *m_offlineMaps;
    bb::cascades::Container *m_host;
    bb::cascades::Container *m_zoomLayer;   // viewport-sized, scaled during pinch
    bb::cascades::Container *m_rotLayer;    // rotated (heading up) and shifted down while navigating
    bb::cascades::Container *m_panLayer;    // translated during pan/fling
    bb::cascades::Container *m_staleLayer;  // previous zoom's tiles, scaled, under the new ones
    bb::cascades::Container *m_tileLayer;   // tiles (inside m_panLayer)
    bb::cascades::Container *m_routeLayer;  // route line images (inside m_panLayer, above tiles)
    bb::cascades::Container *m_overlay;     // location symbols (inside m_panLayer, above tiles)
    bb::cascades::ImageView *m_accuracyView;
    bb::cascades::ImageView *m_arrowView;
    bb::cascades::ImageView *m_dotView;
    bool m_dotGrey;
    bb::cascades::ImageView *m_pinView;
    bool m_hasPin;
    double m_pinLat, m_pinLon;
    bb::cascades::TranslateTransition *m_fling;

    double m_cx, m_cy;          // map center in world pixels at zoom m_z
    double m_originX, m_originY; // world pixel at the pan layer's (0,0), set by relayout()
    int m_z;
    float m_vw, m_vh;           // viewport size
    float m_tx, m_ty;           // current layer translation
    bool m_flinging;
    bool m_pinching;
    float m_pinchX, m_pinchY, m_pinchScale;

    QHash<QString, bb::cascades::ImageView *> m_active;  // wrapped key -> view
    QSet<QString> m_shown;                                // keys whose image is set
    QSet<QString> m_staleShown;                           // keys showing an expired cached copy
    QList<bb::cascades::ImageView *> m_free;
    // After a zoom change the old tiles stay visible (scaled) until the new
    // visible ones have loaded: no grey flash. World rect at the current zoom.
    struct StaleTile { bb::cascades::ImageView *view; double wx, wy, size; };
    QList<StaleTile> m_stale;

    QTimer m_settleTimer;       // saves the position once movement stops
    QString m_status;

    LocationService *m_loc;
    bool m_locating;            // user wants the dot (persisted)
    bool m_following;           // map recenters on each fix
    bool m_fullscreen;
    bool m_awake;               // device unlocked: screen on (not Application::asleep)

    QSet<QString> m_visible;    // keys of the tiles actually on screen

    QVector<QPointF> m_route;                 // (lon, lat)
    // World pixels at m_routeZoom. Not QPointF: its floats are 4 px apart at street level.
    struct WorldPx { WorldPx() : x(0), y(0) {} double x, y; };
    QVector<WorldPx> m_routePx;
    int m_routeZoom;
    QVector<QColor> m_routeColors;
    QVector<bool> m_routeWalk;
    int m_doneSeg;              // travelled part: segments < m_doneSeg, and
    double m_doneFrac;          // m_doneFrac of segment m_doneSeg
    double m_doneMetres;
    QElapsedTimer m_doneTimer;
    void invalidateRouteTiles(int fromSeg, int toSeg);
    QHash<QString, bb::cascades::ImageView *> m_routeViews;  // "unwrapped tx/ty" -> image
    bool m_navigating;
    bool m_headingUp;           // user setting (persisted)
    double m_bearing;           // degrees the map is turned (0 = north up); unbounded, no wrap jumps
    double m_routeBearing;   // route direction ahead, -1 = unknown
    float m_anchorShift;        // px the map centre sits below the screen centre
    int m_zoomVotes;            // consecutive fixes asking for the same automatic zoom
    int m_zoomVoteLevel;
    qint64 m_manualZoomMs;      // last zoom by the user: automatic zoom waits a while

    QString m_styleMode;
    bool m_night;
    QTimer m_styleTimer;
    QTimer m_loadingTimer;
    QTimer m_tileRetryTimer;    // asks again for tiles that failed while the map stands still
    int m_tileRetryMs;
    QTimer m_resumeFollowTimer;
    bool m_loading;
    qint64 m_lastToastMs;
};

#endif /* MAPCONTROLLER_HPP_ */
