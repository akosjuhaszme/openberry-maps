#include "mapcontroller.hpp"
#include "tilestore.hpp"
#include "offlinemaps.hpp"
#include "locationservice.hpp"
#include "networklocator.hpp"
#include "beaconsubmitter.hpp"
#include "geo.hpp"
#include "bbportlog.hpp"

extern "C" {
#include "qrcodegen.h"
}

#include <QDateTime>
#include <QtGui/QImage>
#include <QtGui/QPainter>
#include <QtGui/QPainterPath>
#include <QSettings>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QVector>
#include <QUrl>
#include <QtCore/qmath.h>

#include <bb/ApplicationInfo>
#include <bb/platform/HomeScreen>
#include <bb/ImageData>
#include <bb/PixelFormat>
#include <bb/cascades/Image>
#include <bb/cascades/Window>
#include <bb/cascades/ScreenIdleMode>
#include <bb/cascades/AbsoluteLayout>
#include <bb/cascades/Application>
#include <bb/cascades/AbsoluteLayoutProperties>
#include <bb/cascades/Color>
#include <bb/cascades/Container>
#include <bb/cascades/ImageView>
#include <bb/cascades/ImageViewLoadEffect>
#include <bb/cascades/ImplicitAnimationController>
#include <bb/cascades/ScalingMethod>
#include <bb/cascades/StockCurve>
#include <bb/cascades/TranslateTransition>

#include <cmath>

using namespace bb::cascades;

namespace {

const float kRelayoutStep = geo::kTileSize / 2.0f;  // re-lay out tiles every half tile of drag
const float kMaxFling = 300.0f;   // px; stays within the 1-tile ring loaded around the view
const float kMinFlingSpeed = 0.3f; // px/ms

const int kLegalNotice = 1;   // raise it when the notice changes in substance: everyone is asked again

// Navigation camera.
const float kNavAnchor = 0.72f;          // the position sits at 72% of the height: more road ahead
const double kHeadingMinSpeed = 2.0;     // m/s; below this the GPS course is noise, keep the bearing
const double kBearingDeadband = 4.0;     // degrees not worth turning the map for
const int kZoomVotesNeeded = 4;          // fixes in a row before the automatic zoom changes
const int kTileRetryMs = 6000;            // first retry of failed tiles, doubled up to the next one
const int kTileRetryMaxMs = 60000;
const qint64 kManualZoomHoldMs = 20000;  // after the user zooms, leave the zoom alone this long

// Street level while slow, wider while fast (512 px tiles: z17 is street level).
// Hysteresis: zoom out above a band's upper speed, but back in only clearly
// below it, so town driving around 30 km/h doesn't flip 17 <-> 16 every few
// seconds (field test 2026-12-07).
int zoomForSpeed(double mps, int current)
{
    static const double kUp[3] = { 9.5, 17.5, 25.5 };   // ~34 / 63 / 92 km/h: zoom out
    static const double kDown[3] = { 6.5, 14.0, 22.0 }; // ~23 / 50 / 79 km/h: zoom back in
    int level = 0;   // 0 = z17 ... 3 = z14
    if (current <= 14) level = 3;
    else if (current == 15) level = 2;
    else if (current == 16) level = 1;
    while (level < 3 && mps > kUp[level]) ++level;
    while (level > 0 && mps < kDown[level - 1]) --level;
    return 17 - level;
}

// -180 < result <= 180
double angleDelta(double from, double to)
{
    double d = std::fmod(to - from, 360.0);
    if (d > 180) d -= 360;
    if (d <= -180) d += 360;
    return d;
}

// Sunrise/sunset (NOAA's simplified algorithm, a few minutes accuracy), in
// minutes after 00:00 UTC of `date`. Returns false when the sun doesn't
// rise/set that day (polar day/night); *alwaysUp tells which.
bool sunEvent(const QDate &date, double lat, double lon, bool rising, double *utcMinutes, bool *alwaysUp)
{
    const double rad = M_PI / 180.0;
    int n = date.dayOfYear();
    double lngHour = lon / 15.0;
    double t = n + ((rising ? 6.0 : 18.0) - lngHour) / 24.0;
    double m = 0.9856 * t - 3.289;
    double l = m + 1.916 * qSin(m * rad) + 0.020 * qSin(2 * m * rad) + 282.634;
    l = fmod(l + 360.0, 360.0);
    double ra = qAtan(0.91764 * qTan(l * rad)) / rad;
    ra = fmod(ra + 360.0, 360.0);
    ra += qFloor(l / 90.0) * 90.0 - qFloor(ra / 90.0) * 90.0;   // same quadrant as L
    ra /= 15.0;
    double sinDec = 0.39782 * qSin(l * rad);
    double cosDec = qCos(qAsin(sinDec));
    double cosH = (qCos(90.833 * rad) - sinDec * qSin(lat * rad)) / (cosDec * qCos(lat * rad));
    if (cosH > 1) { *alwaysUp = false; return false; }
    if (cosH < -1) { *alwaysUp = true; return false; }
    double hh = rising ? 360.0 - qAcos(cosH) / rad : qAcos(cosH) / rad;
    hh /= 15.0;
    double localT = hh + ra - 0.06571 * t - 6.622;
    double ut = fmod(localT - lngHour + 48.0, 24.0);
    *utcMinutes = ut * 60.0;
    return true;
}

bool isNight(double lat, double lon, const QDateTime &nowUtc)
{
    double rise = 0, set = 0;
    bool up = false;
    if (!sunEvent(nowUtc.date(), lat, lon, true, &rise, &up)) return !up;
    if (!sunEvent(nowUtc.date(), lat, lon, false, &set, &up)) return !up;
    double now = nowUtc.time().hour() * 60.0 + nowUtc.time().minute();
    if (rise < set) return now < rise || now > set;
    return now > set && now < rise;   // daylight spans midnight UTC (far east/west)
}

// Default view: Italy.
const double kDefaultLat = 42.5;
const double kDefaultLon = 12.5;
const int kDefaultZoom = 6;

} // namespace

MapController::MapController(QObject *parent) :
    QObject(parent),
    m_store(new TileStore(this)), m_offlineMaps(0),
    m_host(0), m_zoomLayer(0), m_rotLayer(0), m_panLayer(0), m_staleLayer(0), m_tileLayer(0), m_routeLayer(0), m_overlay(0),
    m_accuracyView(0), m_arrowView(0), m_dotView(0), m_dotGrey(false),
    m_pinView(0), m_hasPin(false), m_pinLat(0), m_pinLon(0), m_fling(0),
    m_cx(0), m_cy(0), m_originX(0), m_originY(0), m_z(kDefaultZoom), m_vw(720), m_vh(720), m_tx(0), m_ty(0),
    m_flinging(false), m_pinching(false), m_pinchX(0), m_pinchY(0), m_pinchScale(1),
    m_loc(new LocationService(this)), m_locating(false), m_following(false),
    m_fullscreen(true), m_awake(true), m_routeZoom(-1), m_navigating(false), m_headingUp(true), m_bearing(0), m_routeBearing(-1), m_anchorShift(0),
    m_zoomVotes(0), m_zoomVoteLevel(-1), m_manualZoomMs(0), m_night(false),
    m_tileRetryMs(kTileRetryMs), m_loading(false), m_lastToastMs(0), m_doneSeg(-1), m_doneFrac(0), m_doneMetres(0)
{
    QSettings s;
    double lat = s.value("map/lat", kDefaultLat).toDouble();
    double lon = s.value("map/lon", kDefaultLon).toDouble();
    m_z = qBound(geo::kMinZoom, s.value("map/zoom", kDefaultZoom).toInt(), geo::kMaxZoom);
    m_cx = geo::lonToX(lon, m_z);
    m_cy = geo::latToY(lat, m_z);

    connect(m_store, SIGNAL(tileReady(QString,QString,QByteArray)),
            this, SLOT(onTileReady(QString,QString,QByteArray)));
    connect(m_store, SIGNAL(statusChanged(QString)), this, SLOT(onStoreStatus(QString)));
    connect(m_store, SIGNAL(sourceChanged()), this, SLOT(onTileSourceChanged()));
    connect(m_store, SIGNAL(retryNeeded()), this, SLOT(onTileRetryNeeded()));
    m_tileRetryTimer.setSingleShot(true);
    connect(&m_tileRetryTimer, SIGNAL(timeout()), this, SLOT(onTileRetry()));
    m_status = m_store->status();
    m_settleTimer.setSingleShot(true);
    m_settleTimer.setInterval(1500);
    connect(&m_settleTimer, SIGNAL(timeout()), this, SLOT(onSettled()));
    m_loadingTimer.setSingleShot(true);
    m_loadingTimer.setInterval(3000);
    connect(&m_loadingTimer, SIGNAL(timeout()), this, SLOT(onLoadingTimeout()));

    m_resumeFollowTimer.setSingleShot(true);
    m_resumeFollowTimer.setInterval(8000);
    connect(&m_resumeFollowTimer, SIGNAL(timeout()), this, SLOT(onResumeFollow()));

    connect(m_loc, SIGNAL(updated()), this, SLOT(onLocationUpdated()));
    connect(m_loc, SIGNAL(statusChanged()), this, SIGNAL(locationStatusChanged()));
    connect(m_loc->networkLocator()->submitter(), SIGNAL(changed()), this, SIGNAL(contributeChanged()));
    // GPS while the screen is on, map visible or not (PROGETTO.md §6.4).
    Application *app = Application::instance();
    connect(app, SIGNAL(fullscreen()), this, SLOT(onAppFullscreen()));
    connect(app, SIGNAL(thumbnail()), this, SLOT(onAppBackground()));
    connect(app, SIGNAL(invisible()), this, SLOT(onAppBackground()));
    connect(app, SIGNAL(asleep()), this, SLOT(onAppAsleep()));
    connect(app, SIGNAL(awake()), this, SLOT(onAppAwake()));
    // Application::asleep() comes as soon as the app is minimized, so the
    // screen state is the lock state: BB10 locks when the screen goes off.
    bb::platform::HomeScreen *home = new bb::platform::HomeScreen(this);
    connect(home, SIGNAL(lockStateChanged(bb::platform::DeviceLockState::Type)),
            this, SLOT(onLockStateChanged(bb::platform::DeviceLockState::Type)));
    onLockStateChanged(home->lockState());
    m_headingUp = s.value("nav/headingUp", true).toBool();
    m_locating = s.value("location/on", false).toBool();
    m_loc->setWanted(m_locating);

    m_styleMode = s.value("map/styleMode", "auto").toString();
    m_styleTimer.setInterval(5 * 60 * 1000);   // sunset/sunrise check
    connect(&m_styleTimer, SIGNAL(timeout()), this, SLOT(updateStyle()));
    m_styleTimer.start();
    updateStyle();
}

QString MapController::attribution() const { return m_store->attribution(); }
QString MapController::tileSource() const { return m_store->tileSource(); }
QString MapController::customTileUrl() const { return m_store->customTileUrl(); }
QString MapController::customTileAttribution() const { return m_store->customTileAttribution(); }

void MapController::setTileSource(const QString &source)
{
    m_store->setTileSource(source);
}

void MapController::useOfflineMaps(OfflineMaps *maps)
{
    m_offlineMaps = maps;
    connect(maps, SIGNAL(packsChanged()), this, SLOT(onOfflinePacksChanged()));
    onOfflinePacksChanged();
}

void MapController::onOfflinePacksChanged()
{
    m_store->setOfflinePacks(m_offlineMaps->packs(), m_offlineMaps->stamp());
}

void MapController::configureCustomTileSource(const QString &url, const QString &attribution)
{
    m_store->setCustomTileSource(url, attribution);
}

void MapController::setStyleMode(const QString &mode)
{
    if (mode == m_styleMode) return;
    m_styleMode = mode;
    QSettings().setValue("map/styleMode", mode);
    updateStyle();
    emit styleChanged();
}

bool MapController::contributeData() const { return m_loc->networkLocator()->submitter()->enabled(); }
void MapController::setContributeData(bool on) { m_loc->networkLocator()->submitter()->setEnabled(on); }
int MapController::contributedCount() const { return m_loc->networkLocator()->submitter()->sentTotal(); }

void MapController::onResumeFollow()
{
    if (m_navigating && !m_following && m_loc->hasFix() && !m_pinching && !m_flinging) {
        setFollowing(true);
        centerOnLocation();
    }
}

void MapController::updateStyle()
{
    bool night = m_styleMode == "night";
    if (m_styleMode == "auto") {
        double lat, lon;
        if (m_loc->hasFix()) { lat = m_loc->latitude(); lon = m_loc->longitude(); }
        else { lat = geo::yToLat(m_cy, m_z); lon = geo::xToLon(m_cx, m_z); }
        night = isNight(lat, lon, QDateTime::currentDateTime().toUTC());
    }
    if (night == m_night && m_store->style() == (night ? "dark_all" : "voyager")) return;
    m_night = night;
    m_store->setStyle(night ? "dark_all" : "voyager");
    bbportLog(QString("[map] stile %1 (%2)").arg(night ? "notte" : "giorno").arg(m_styleMode));
    if (m_zoomLayer) {
        // Placeholder colour while the other style's tiles load.
        m_zoomLayer->setBackground(Color::fromARGB(night ? 0xff242f3e : 0xfff2efe9));
        dropStale();
        releaseAll();
        relayout();
    }
    emit styleChanged();
}

void MapController::attach(QObject *hostObj)
{
    m_host = qobject_cast<Container *>(hostObj);
    if (!m_host) {
        bbportLog("[map] ERRORE: contenitore mappa non valido");
        return;
    }
    m_zoomLayer = Container::create().layout(AbsoluteLayout::create());
    m_zoomLayer->setImplicitLayoutAnimationsEnabled(false);
    m_zoomLayer->setBackground(Color::fromARGB(m_night ? 0xff242f3e : 0xfff2efe9));   // land colour while tiles load
    // setViewport() may already have run (LayoutUpdateHandler fires early).
    m_zoomLayer->setPreferredSize(m_vw, m_vh);
    m_panLayer = Container::create().layout(AbsoluteLayout::create());
    m_panLayer->setImplicitLayoutAnimationsEnabled(false);
    m_tileLayer = Container::create().layout(AbsoluteLayout::create());
    m_tileLayer->setImplicitLayoutAnimationsEnabled(false);
    m_overlay = Container::create().layout(AbsoluteLayout::create());
    m_overlay->setImplicitLayoutAnimationsEnabled(false);
    m_routeLayer = Container::create().layout(AbsoluteLayout::create());
    m_routeLayer->setImplicitLayoutAnimationsEnabled(false);
    m_staleLayer = Container::create().layout(AbsoluteLayout::create());
    m_staleLayer->setImplicitLayoutAnimationsEnabled(false);
    // The turned, shifted navigation view also shows what lies left of and above
    // the origin of these layers, which they would cut off: blank map corners.
    Container *const layers[] = { m_panLayer, m_tileLayer, m_overlay, m_routeLayer, m_staleLayer };
    for (size_t i = 0; i < sizeof layers / sizeof layers[0]; ++i) layers[i]->setClipContentToBounds(false);
    m_panLayer->add(m_staleLayer);    // old zoom level, below everything else
    m_panLayer->add(m_tileLayer);
    m_panLayer->add(m_routeLayer);    // route line above the tiles...
    m_panLayer->add(m_overlay);       // ...and the location symbols above both
    // Viewport-sized: rotating it turns the map around the screen centre,
    // translating it moves that centre down (navigation camera).
    m_rotLayer = Container::create().layout(AbsoluteLayout::create());
    m_rotLayer->setImplicitLayoutAnimationsEnabled(false);
    m_rotLayer->setPreferredSize(m_vw, m_vh);
    m_rotLayer->setClipContentToBounds(false);   // turned: the screen corners lie outside its own bounds
    m_rotLayer->add(m_panLayer);
    m_zoomLayer->add(m_rotLayer);
    m_host->add(m_zoomLayer);
    // Bottom to top: accuracy circle, heading cone, dot.
    m_accuracyView = makeOverlayView("asset:///loc_accuracy.png", 256);
    m_arrowView = makeOverlayView("asset:///loc_arrow.png", 160);
    m_dotView = makeOverlayView("asset:///loc_dot.png", 48);
    m_pinView = makeOverlayView("asset:///pin.png", 56);   // on top of everything
    m_pinView->setPreferredSize(56, 80);

    m_fling = TranslateTransition::create(m_panLayer)
                  .duration(320)
                  .easingCurve(StockCurve::QuarticOut)
                  .autoDeleted(false);
    m_fling->setParent(this);
    connect(m_fling, SIGNAL(ended()), this, SLOT(onFlingEnded()));
    relayout();
}

void MapController::setViewport(float w, float h)
{
    if (w <= 0 || h <= 0 || (w == m_vw && h == m_vh && m_zoomLayer && m_zoomLayer->preferredWidth() == w)) return;
    m_vw = w;
    m_vh = h;
    if (m_zoomLayer) {
        m_zoomLayer->setPreferredSize(w, h);
        m_rotLayer->setPreferredSize(w, h);
        if (m_navigating) m_anchorShift = (kNavAnchor - 0.5f) * m_vh;
        applyCameraTransform();
        relayout();
    }
}

void MapController::setLayerTranslation(float x, float y)
{
    m_tx = x;
    m_ty = y;
    // Without this guard Cascades animates every translation change implicitly.
    ImplicitAnimationController guard = ImplicitAnimationController::create(m_panLayer).enabled(false);
    m_panLayer->setTranslation(x, y);
}

ImageView *MapController::makeOverlayView(const char *asset, float size)
{
    ImageView *iv = ImageView::create().preferredSize(size, size);
    iv->setScalingMethod(ScalingMethod::Fill);
    iv->setLoadEffect(ImageViewLoadEffect::None);
    iv->setImplicitLayoutAnimationsEnabled(false);
    iv->setLayoutProperties(AbsoluteLayoutProperties::create());
    iv->setImageSource(QUrl(asset));
    iv->setVisible(false);
    m_overlay->add(iv);
    return iv;
}

void MapController::normalizeCenter()
{
    double world = geo::worldSize(m_z);
    m_cx = fmod(m_cx, world);
    if (m_cx < 0) m_cx += world;
    double half = m_vh / 2.0;
    if (world > m_vh) m_cy = qBound(half, m_cy, world - half);
    else m_cy = world / 2.0;
}

ImageView *MapController::obtainView()
{
    if (!m_free.isEmpty()) return m_free.takeLast();
    ImageView *iv = ImageView::create().preferredSize(geo::kTileSize, geo::kTileSize);
    iv->setScalingMethod(ScalingMethod::Fill);
    // No fade-in: it would be an implicit animation per tile (60 fps redraws).
    iv->setLoadEffect(ImageViewLoadEffect::None);
    iv->setImplicitLayoutAnimationsEnabled(false);
    iv->setLayoutProperties(AbsoluteLayoutProperties::create());
    m_tileLayer->add(iv);
    return iv;
}

void MapController::retireForZoom(double factor)
{
    dropStale();   // a previous, still unfinished zoom: its leftovers go first
    const int T = geo::kTileSize;
    QHash<QString, ImageView *>::iterator it = m_active.begin();
    for (; it != m_active.end(); ++it) {
        ImageView *iv = it.value();
        AbsoluteLayoutProperties *lp = qobject_cast<AbsoluteLayoutProperties *>(iv->layoutProperties());
        if ((!m_shown.contains(it.key()) && !m_staleShown.contains(it.key())) || !lp) {
            iv->setVisible(false);
            iv->resetImage();
            m_free << iv;
            continue;
        }
        // Same map area at the new zoom: position and size scale by `factor`.
        StaleTile st;
        st.view = iv;
        st.wx = (lp->positionX() + m_originX) * factor;
        st.wy = (lp->positionY() + m_originY) * factor;
        st.size = T * factor;
        m_tileLayer->remove(iv);
        m_staleLayer->add(iv);
        iv->setPreferredSize(float(st.size), float(st.size));
        m_stale << st;
    }
    m_active.clear();
    m_shown.clear();
    m_staleShown.clear();
}

void MapController::dropStale()
{
    const int T = geo::kTileSize;
    for (int i = 0; i < m_stale.size(); ++i) {
        ImageView *iv = m_stale.at(i).view;
        m_staleLayer->remove(iv);
        iv->setVisible(false);
        iv->resetImage();
        iv->setPreferredSize(T, T);
        m_tileLayer->add(iv);
        m_free << iv;
    }
    m_stale.clear();
}

void MapController::releaseAll()
{
    QHash<QString, ImageView *>::iterator it = m_active.begin();
    for (; it != m_active.end(); ++it) {
        it.value()->setVisible(false);
        it.value()->resetImage();
        m_free << it.value();
    }
    m_active.clear();
    m_shown.clear();
    m_staleShown.clear();
}

void MapController::relayout()
{
    if (!m_tileLayer) return;
    normalizeCenter();
    const int T = geo::kTileSize;
    const int n = 1 << m_z;
    const double originX = m_cx - m_vw / 2.0;
    const double originY = m_cy - m_vh / 2.0;
    m_originX = originX;
    m_originY = originY;
    for (int i = 0; i < m_stale.size(); ++i) {
        AbsoluteLayoutProperties *lp = qobject_cast<AbsoluteLayoutProperties *>(m_stale.at(i).view->layoutProperties());
        if (lp) {
            lp->setPositionX(float(m_stale.at(i).wx - originX));
            lp->setPositionY(float(m_stale.at(i).wy - originY));
        }
    }
    // Screen corners in pan-layer coordinates: with the navigation camera the
    // visible area is a turned, shifted rectangle; its bounding box is loaded.
    double minLX = 0, maxLX = 0, minLY = 0, maxLY = 0;
    for (int c = 0; c < 4; ++c) {
        double lx, ly;
        screenToLayer((c & 1) ? m_vw - 1 : 0, (c & 2) ? m_vh - 1 : 0, &lx, &ly);
        if (c == 0 || lx < minLX) minLX = lx;
        if (c == 0 || lx > maxLX) maxLX = lx;
        if (c == 0 || ly < minLY) minLY = ly;
        if (c == 0 || ly > maxLY) maxLY = ly;
    }
    const int vx0 = geo::floorDiv(originX + minLX, T), vx1 = geo::floorDiv(originX + maxLX, T);
    const int vy0 = geo::floorDiv(originY + minLY, T), vy1 = geo::floorDiv(originY + maxLY, T);

    // Visible tiles plus a one-tile ring (covers dragging and flings up to kMaxFling).
    QHash<QString, QPair<int, int> > needed;   // wrapped key -> unwrapped (tx, ty)
    QHash<QString, int> priority;
    for (int ty = vy0 - 1; ty <= vy1 + 1; ++ty) {
        if (ty < 0 || ty >= n) continue;
        for (int tx = vx0 - 1; tx <= vx1 + 1; ++tx) {
            QString k = TileStore::key(m_z, geo::wrap(tx, n), ty);
            if (needed.contains(k)) continue;
            needed.insert(k, qMakePair(tx, ty));
            bool visible = tx >= vx0 && tx <= vx1 && ty >= vy0 && ty <= vy1;
            priority.insert(k, visible ? 0 : 1);
        }
    }

    // Release views whose tile is no longer needed.
    QList<QString> gone;
    for (QHash<QString, ImageView *>::const_iterator it = m_active.constBegin(); it != m_active.constEnd(); ++it)
        if (!needed.contains(it.key())) gone << it.key();
    foreach (const QString &k, gone) {
        ImageView *iv = m_active.take(k);
        iv->setVisible(false);
        iv->resetImage();
        m_shown.remove(k);
        m_staleShown.remove(k);
        m_free << iv;
    }

    QSet<QString> wanted;
    m_visible.clear();
    for (QHash<QString, QPair<int, int> >::const_iterator it = needed.constBegin(); it != needed.constEnd(); ++it) {
        const QString &k = it.key();
        wanted.insert(k);
        if (priority.value(k) == 0) m_visible.insert(k);
        ImageView *iv = m_active.value(k, 0);
        if (!iv) {
            iv = obtainView();
            m_active.insert(k, iv);
        }
        AbsoluteLayoutProperties *lp = qobject_cast<AbsoluteLayoutProperties *>(iv->layoutProperties());
        if (lp) {
            lp->setPositionX(float(it.value().first * T - originX));
            lp->setPositionY(float(it.value().second * T - originY));
        }
        iv->setVisible(true);
        if (!m_shown.contains(k)) {
            int z, x, y;
            QStringList p = k.split('/');
            z = p.at(0).toInt(); x = p.at(1).toInt(); y = p.at(2).toInt();
            QString url = m_store->freshTileUrl(z, x, y);
            if (!url.isEmpty()) {
                iv->setImageSource(QUrl(url));
                m_shown.insert(k);
            } else {
                // Expired copy on disk: show it now (offline it is all there
                // is) while the store revalidates it in the background.
                if (!m_staleShown.contains(k)) {
                    QString old = m_store->cachedTileUrl(z, x, y);
                    if (!old.isEmpty()) {
                        iv->setImageSource(QUrl(old));
                        m_staleShown.insert(k);
                    }
                }
                if (m_awake) m_store->request(z, x, y, priority.value(k));
            }
        }
    }
    // Phone locked: nobody is looking, so nothing is fetched until it is unlocked.
    m_store->setWanted(m_awake ? wanted : QSet<QString>());
    updateLoading();
    updateRouteOverlay(needed);
    updateLocationOverlay();
    updatePinOverlay();
    // Same event-loop turn as the new positions, so both land in one frame.
    setLayerTranslation(0, 0);
}

void MapController::onTileReady(const QString &key, const QString &fileUrl, const QByteArray &imageData)
{
    m_tileRetryMs = kTileRetryMs;   // the connection is back
    ImageView *iv = m_active.value(key, 0);
    if (!iv || m_shown.contains(key)) return;
    if (!imageData.isEmpty()) {
        QImage tile = QImage::fromData(imageData);
        if (tile.isNull()) return;
        QImage rgba = tile.convertToFormat(QImage::Format_ARGB32_Premultiplied).rgbSwapped();
        bb::ImageData data = bb::ImageData::fromPixels(rgba.constBits(), bb::PixelFormat::RGBA_Premultiplied,
                                                       rgba.width(), rgba.height(), rgba.bytesPerLine());
        iv->setImage(Image(data));
    } else if (!fileUrl.isEmpty()) {
        iv->setImageSource(QUrl(fileUrl));
    } else {
        return;
    }
    m_shown.insert(key);
    m_staleShown.remove(key);
    updateLoading();
}

// Tiles are asked for when the map moves. One that failed while the map stands still
// (no signal for a moment) stayed blank until the next touch.
void MapController::onTileRetryNeeded()
{
    if (!m_tileRetryTimer.isActive()) m_tileRetryTimer.start(m_tileRetryMs);
}

void MapController::onTileRetry()
{
    if (!m_awake || !m_fullscreen) {       // nobody is looking: no traffic
        m_tileRetryTimer.start(kTileRetryMaxMs);
        return;
    }
    m_tileRetryMs = qMin(kTileRetryMaxMs, m_tileRetryMs * 2);
    const QList<QString> keys = m_active.keys();
    foreach (const QString &k, keys) {
        if (m_shown.contains(k)) continue;
        const QStringList p = k.split('/');
        m_store->request(p.at(0).toInt(), p.at(1).toInt(), p.at(2).toInt(), m_visible.contains(k) ? 0 : 1);
    }
}

void MapController::panStart()
{
    m_settleTimer.stop();
    if (m_resumeFollowTimer.isActive()) m_resumeFollowTimer.start();
    setFollowing(false);   // the user takes over the map
}

void MapController::panBy(float dx, float dy)
{
    if (m_flinging || m_pinching || !m_tileLayer) return;
    rotateToLayer(&dx, &dy);   // screen drag -> map drag (turned map)
    m_cx -= dx;
    double before = m_cy;
    m_cy -= dy;
    normalizeCenter();
    float realDy = float(before - m_cy);   // vertical clamp at the poles
    float tx = m_tx + dx, ty = m_ty + realDy;
    if (qAbs(tx) > kRelayoutStep || qAbs(ty) > kRelayoutStep) relayout();
    else setLayerTranslation(tx, ty);
}

void MapController::panEnd(float vx, float vy)
{
    if (m_flinging || m_pinching || !m_tileLayer) return;
    float speed = qSqrt(vx * vx + vy * vy);
    rotateToLayer(&vx, &vy);
    if (speed < kMinFlingSpeed) {
        relayout();
        m_settleTimer.start();
        return;
    }
    // Distance ~ v * 250 ms, capped so the ring of preloaded tiles covers it.
    float dx = vx * 250.0f, dy = vy * 250.0f;
    float d = qSqrt(dx * dx + dy * dy);
    if (d > kMaxFling) { dx *= kMaxFling / d; dy *= kMaxFling / d; }
    m_cx -= dx;
    double before = m_cy;
    m_cy -= dy;
    normalizeCenter();
    dy = float(before - m_cy);
    m_flinging = true;
    m_fling->setFromX(m_tx);
    m_fling->setFromY(m_ty);
    m_fling->setToX(m_tx + dx);
    m_fling->setToY(m_ty + dy);
    m_tx += dx;
    m_ty += dy;
    m_fling->play();
}

void MapController::onTileSourceChanged()
{
    if (m_zoomLayer) {
        dropStale();
        releaseAll();
        relayout();
    }
    emit tileSourceChanged();
}

void MapController::onFlingEnded()
{
    m_flinging = false;
    relayout();
    m_settleTimer.start();
}

void MapController::pinchStart(float x, float y)
{
    if (m_flinging || !m_zoomLayer) return;
    relayout();               // commit any pending translation first
    m_pinching = true;
    if (m_resumeFollowTimer.isActive()) m_resumeFollowTimer.start();
    setFollowing(false);
    m_pinchX = x;
    m_pinchY = y;
    m_pinchScale = 1;
    ImplicitAnimationController guard = ImplicitAnimationController::create(m_zoomLayer).enabled(false);
    // Pivot is relative to the layer's center.
    m_zoomLayer->setPivot(x - m_vw / 2.0f, y - m_vh / 2.0f);
}

void MapController::pinchUpdate(float ratio)
{
    if (!m_pinching) return;
    m_pinchScale = qBound(0.125f, ratio, 8.0f);
    ImplicitAnimationController guard = ImplicitAnimationController::create(m_zoomLayer).enabled(false);
    m_zoomLayer->setScale(m_pinchScale);
}

void MapController::pinchEnd()
{
    if (!m_pinching) return;
    m_pinching = false;
    m_manualZoomMs = QDateTime::currentMSecsSinceEpoch();
    int dz = int(qFloor(qLn(m_pinchScale) / qLn(2.0) + 0.5));
    {
        ImplicitAnimationController guard = ImplicitAnimationController::create(m_zoomLayer).enabled(false);
        m_zoomLayer->setScale(1);
        m_zoomLayer->setPivot(0, 0);
    }
    applyZoom(m_z + dz, m_pinchX, m_pinchY);
}

void MapController::applyZoom(int newZoom, float focusX, float focusY)
{
    newZoom = qBound(geo::kMinZoom, newZoom, geo::kMaxZoom);
    if (newZoom == m_z) {
        relayout();
        return;
    }
    // Keep the map point under the focus (finger/pinch midpoint) in place.
    double lx, ly;
    screenToLayer(focusX, focusY, &lx, &ly);
    double fx = m_cx - m_vw / 2.0 + lx;
    double fy = m_cy - m_vh / 2.0 + ly;
    double factor = qPow(2.0, newZoom - m_z);
    m_cx = fx * factor - (lx - m_vw / 2.0);
    m_cy = fy * factor - (ly - m_vh / 2.0);
    m_z = newZoom;
    retireForZoom(factor);
    relayout();
    emit zoomChanged();
    if (m_following) centerOnLocation();   // zoom buttons/keys keep the dot centered
    m_settleTimer.start();
}

// Zoom buttons/keys zoom around the camera anchor (the position while navigating).
void MapController::zoomIn()
{
    if (m_flinging || m_pinching) return;
    m_manualZoomMs = QDateTime::currentMSecsSinceEpoch();
    applyZoom(m_z + 1, m_vw / 2, anchorY());
}
void MapController::zoomOut()
{
    if (m_flinging || m_pinching) return;
    m_manualZoomMs = QDateTime::currentMSecsSinceEpoch();
    applyZoom(m_z - 1, m_vw / 2, anchorY());
}
void MapController::zoomInAt(float x, float y)
{
    if (m_flinging || m_pinching) return;
    m_manualZoomMs = QDateTime::currentMSecsSinceEpoch();
    applyZoom(m_z + 1, x, y);
}

void MapController::onSettled()
{
    saveState();
}

void MapController::saveState()
{
    QSettings s;
    s.setValue("map/lat", geo::yToLat(m_cy, m_z));
    s.setValue("map/lon", geo::xToLon(m_cx, m_z));
    s.setValue("map/zoom", m_z);
}

void MapController::onStoreStatus(const QString &text)
{
    // Network trouble is transient: a toast with the fix, at most every 30 s.
    // Persistent tile-source configuration problems stay in the banner.
    if (text.startsWith(tr("Network unavailable:")) || text.startsWith(tr("Tile HTTP error"))) {
        qint64 now = QDateTime::currentMSecsSinceEpoch();
        if (now - m_lastToastMs > 30000) {
            m_lastToastMs = now;
            emit toast(text.startsWith(tr("Network unavailable:"))
                           ? tr("Map not updated: no connection. Check your Wi-Fi or mobile data.")
                           : tr("Map server is not responding. Retrying shortly."));
        }
        if (!m_status.isEmpty()) { m_status.clear(); emit statusChanged(); }
        return;
    }
    m_status = text;
    emit statusChanged();
}

QString MapController::recentLog() const
{
    QFile file(QDir::homePath() + "/openberrymaps.log");
    if (!file.open(QIODevice::ReadOnly)) return QString();
    const qint64 kTail = 64 * 1024;
    const bool cut = file.size() > kTail;
    if (cut) file.seek(file.size() - kTail);
    QStringList lines = QString::fromUtf8(file.readAll()).split('\n', QString::SkipEmptyParts);
    if (cut && !lines.isEmpty()) lines.removeFirst(); // half a line
    QStringList out;
    for (int i = lines.size() - 1; i >= 0; --i)
        // The start and end of every connection would push out everything else.
        if (!lines.at(i).contains("[BBport:tls] +") && !lines.at(i).contains("[BBport:tls] -")) out << lines.at(i);
    return out.join("\n");
}

QString MapController::version() const
{
    return bb::ApplicationInfo().version();
}

void MapController::updateLoading()
{
    bool missing = false;
    foreach (const QString &k, m_visible)
        if (!m_shown.contains(k) && !m_staleShown.contains(k)) { missing = true; break; }
    if (!missing) {
        if (!m_stale.isEmpty()) dropStale();   // the new zoom level is complete
        m_loadingTimer.stop();
        if (m_loading) { m_loading = false; emit loadingChanged(); }
    } else if (!m_loading && !m_loadingTimer.isActive()) {
        m_loadingTimer.start();
    }
}

void MapController::onLoadingTimeout()
{
    foreach (const QString &k, m_visible) {
        if (!m_shown.contains(k)) {
            m_loading = true;
            emit loadingChanged();
            return;
        }
    }
}


// ------------------------------------------------------------------ location

QString MapController::locationStatus() const
{
    return m_locating ? m_loc->status() : QString();
}

void MapController::setFollowing(bool on)
{
    if (on == m_following) return;
    m_following = on;
    bbportLog(QString("[map] follow %1").arg(on ? "on" : "off"));
    if (!on && m_navigating) m_resumeFollowTimer.start();
    else if (on) m_resumeFollowTimer.stop();
    updateForeground();   // 1 s updates while guiding or while the map follows the dot
    emit locationStateChanged();
}

void MapController::locateMe()
{
    if (m_locating && m_following && m_loc->hasFix()) {
        // Pressed while already following a known position: location off.
        // Before the first fix a press must not stop the search (repeated
        // "is it working?" taps restarted it every time on the Q5).
        m_locating = false;
        setFollowing(false);
        m_loc->setWanted(false);
    } else {
        m_locating = true;
        m_loc->setWanted(true);
        setFollowing(true);
        if (m_loc->hasFix()) centerOnLocation();
    }
    QSettings().setValue("location/on", m_locating);
    updateLocationOverlay();
    emit locationStateChanged();
    emit locationStatusChanged();
}

void MapController::centerOnLocation()
{
    if (!m_loc->hasFix() || m_flinging || m_pinching) return;
    m_cx = geo::lonToX(m_loc->longitude(), m_z);
    m_cy = geo::latToY(m_loc->latitude(), m_z);
    relayout();
    m_settleTimer.start();
}

void MapController::onLocationUpdated()
{
    if (m_navigating) updateNavCamera();
    if (m_following && !m_flinging && !m_pinching) centerOnLocation();   // relayout() updates the dot
    else updateLocationOverlay();
}

void MapController::updateLocationOverlay()
{
    if (!m_overlay) return;
    bool show = m_locating && m_loc->hasFix();
    if (!show) {
        m_dotView->setVisible(false);
        m_accuracyView->setVisible(false);
        m_arrowView->setVisible(false);
        return;
    }
    const double world = geo::worldSize(m_z);
    double wx = geo::lonToX(m_loc->longitude(), m_z);
    const double wy = geo::latToY(m_loc->latitude(), m_z);
    // Nearest copy of the world horizontally.
    const double centerX = m_originX + m_vw / 2.0;
    while (wx - centerX > world / 2) wx -= world;
    while (centerX - wx > world / 2) wx += world;
    const float px = float(wx - m_originX);
    const float py = float(wy - m_originY);
    const bool reliable = m_loc->reliable();

    // Grey dot when the position is old or imprecise (safety requirement).
    if (reliable == m_dotGrey) {
        m_dotGrey = !reliable;
        m_dotView->setImageSource(QUrl(m_dotGrey ? "asset:///loc_dot_grey.png" : "asset:///loc_dot.png"));
    }
    AbsoluteLayoutProperties *lp = qobject_cast<AbsoluteLayoutProperties *>(m_dotView->layoutProperties());
    if (lp) { lp->setPositionX(px - 24); lp->setPositionY(py - 24); }
    m_dotView->setVisible(true);

    // Accuracy circle: metres -> world pixels at this latitude.
    double metresPerPixel = 40075016.686 * qCos(m_loc->latitude() * M_PI / 180.0) / world;
    double r = m_loc->accuracy() > 0 ? m_loc->accuracy() / metresPerPixel : 0;
    if (r > 26 && r < 3000) {
        m_accuracyView->setPreferredSize(float(2 * r), float(2 * r));
        lp = qobject_cast<AbsoluteLayoutProperties *>(m_accuracyView->layoutProperties());
        if (lp) { lp->setPositionX(px - float(r)); lp->setPositionY(py - float(r)); }
        m_accuracyView->setVisible(true);
    } else {
        m_accuracyView->setVisible(false);
    }

    if (m_loc->headingValid() && reliable) {
        lp = qobject_cast<AbsoluteLayoutProperties *>(m_arrowView->layoutProperties());
        if (lp) { lp->setPositionX(px - 80); lp->setPositionY(py - 80); }
        ImplicitAnimationController guard = ImplicitAnimationController::create(m_arrowView).enabled(false);
        m_arrowView->setRotationZ(float(m_loc->heading()));
        m_arrowView->setVisible(true);
    } else {
        m_arrowView->setVisible(false);
    }
}

void MapController::updateForeground()
{
    // The GPS keeps running with the app minimized while the screen is on, so
    // the local Wi-Fi cache keeps learning (run_when_backgrounded), at 5 s
    // unless navigating; with the screen off only while navigating.
    m_loc->setForeground(m_awake || m_navigating);
    m_loc->setFast(m_navigating || (m_following && m_fullscreen));
}

void MapController::onAppFullscreen()
{
    bbportLog("[app] a schermo intero");
    m_fullscreen = true;
    updateForeground();
    if (QSettings().value("legal/accepted", 0).toInt() < kLegalNotice) emit legalNoticeNeeded();
}

void MapController::acceptLegalNotice()
{
    QSettings().setValue("legal/accepted", kLegalNotice);
    bbportLog(QString("[app] legal notice %1 accepted").arg(kLegalNotice));
}

void MapController::onAppBackground() { bbportLog("[app] ridotta"); m_fullscreen = false; updateForeground(); saveState(); }
void MapController::onAppAsleep() { bbportLog("[app] inattiva"); }
void MapController::onAppAwake() { bbportLog("[app] attiva"); }

void MapController::onLockStateChanged(bb::platform::DeviceLockState::Type state)
{
    bool unlocked = state != bb::platform::DeviceLockState::ScreenLocked
        && state != bb::platform::DeviceLockState::PasswordLocked;
    bbportLog(unlocked ? "[app] telefono sbloccato" : "[app] telefono bloccato (schermo spento)");
    const bool changed = unlocked != m_awake;
    m_awake = unlocked;
    updateForeground();
    if (!changed || !m_tileLayer) return;
    if (!m_awake) m_store->setWanted(QSet<QString>());   // drop the queued tiles too
    else if (!m_flinging && !m_pinching) relayout();     // fetch what is missing now
}

// ------------------------------------------------------------------ pin / search

void MapController::updatePinOverlay()
{
    if (!m_pinView) return;
    if (!m_hasPin) {
        m_pinView->setVisible(false);
        return;
    }
    const double world = geo::worldSize(m_z);
    double wx = geo::lonToX(m_pinLon, m_z);
    const double centerX = m_originX + m_vw / 2.0;
    while (wx - centerX > world / 2) wx -= world;
    while (centerX - wx > world / 2) wx += world;
    AbsoluteLayoutProperties *lp = qobject_cast<AbsoluteLayoutProperties *>(m_pinView->layoutProperties());
    if (lp) {
        // The pin's tip (bottom centre) sits on the place.
        lp->setPositionX(float(wx - m_originX) - 28);
        lp->setPositionY(float(geo::latToY(m_pinLat, m_z) - m_originY) - 78);
    }
    m_pinView->setVisible(true);
}

void MapController::showPin(double lat, double lon, bool center)
{
    m_hasPin = true;
    m_pinLat = lat;
    m_pinLon = lon;
    if (center && !m_flinging && !m_pinching) {
        setFollowing(false);
        if (m_z < 16) {
            const double factor = qPow(2.0, 16 - m_z);
            m_z = 16;
            retireForZoom(factor);
            emit zoomChanged();
        }
        m_cx = geo::lonToX(lon, m_z);
        m_cy = geo::latToY(lat, m_z);
        relayout();
        m_settleTimer.start();
    } else {
        updatePinOverlay();
    }
}

void MapController::clearPin()
{
    m_hasPin = false;
    updatePinOverlay();
}

QVariantMap MapController::centerLatLon() const
{
    QVariantMap m;
    m["lat"] = geo::yToLat(m_cy, m_z);
    m["lon"] = geo::xToLon(m_cx, m_z);
    return m;
}

QVariantMap MapController::screenToLatLon(float x, float y) const
{
    // m_cx/m_cy already include any drag in progress.
    QVariantMap m;
    double lx, ly;
    screenToLayer(x, y, &lx, &ly);
    m["lat"] = geo::yToLat(m_cy - m_vh / 2.0 + ly, m_z);
    double lon = geo::xToLon(m_cx - m_vw / 2.0 + lx, m_z);
    while (lon > 180) lon -= 360;
    while (lon < -180) lon += 360;
    m["lon"] = lon;
    return m;
}

double MapController::distanceTo(double lat, double lon) const
{
    if (!m_loc->hasFix()) return -1;
    const double r = 6371000.0, k = M_PI / 180.0;
    double dLat = (lat - m_loc->latitude()) * k, dLon = (lon - m_loc->longitude()) * k;
    double a = qSin(dLat / 2) * qSin(dLat / 2) +
               qCos(m_loc->latitude() * k) * qCos(lat * k) * qSin(dLon / 2) * qSin(dLon / 2);
    return 2 * r * qAtan2(qSqrt(a), qSqrt(1 - a));
}

// ------------------------------------------------------------------ route / navigation

bool MapController::hasFix() const
{
    return m_loc->hasFix();
}

bool MapController::hasGpsFix() const
{
    return m_loc->hasFix() && m_loc->reliable();
}

QVariantMap MapController::myPosition() const
{
    QVariantMap m;
    m["lat"] = m_loc->latitude();
    m["lon"] = m_loc->longitude();
    return m;
}

void MapController::setNavigating(bool on)
{
    if (on == m_navigating) return;
    m_navigating = on;
    if (!on) {
        setRouteProgress(-1, 0, 0);
        m_resumeFollowTimer.stop();
    }
    // Screen stays on while guiding; normal timeout afterwards.
    Application::instance()->mainWindow()->setScreenIdleMode(
        on ? ScreenIdleMode::KeepAwake : ScreenIdleMode::Normal);
    m_anchorShift = on ? (kNavAnchor - 0.5f) * m_vh : 0.0f;
    m_zoomVotes = 0;
    m_zoomVoteLevel = -1;
    if (!on) {
        m_bearing = 0;   // overview and browsing are north up
        m_routeBearing = -1;
    } else {
        // Every trip starts heading-up (Akos 2026-12-14), oriented along the
        // start of the route so an immediate turn shows as left/right.
        if (!m_headingUp) {
            m_headingUp = true;
            emit headingUpChanged();
        }
        if (m_loc->headingValid() && m_loc->speed() >= kHeadingMinSpeed) m_bearing = m_loc->heading();
        else if (m_routeBearing >= 0) m_bearing = m_routeBearing;
    }
    applyCameraTransform();
    if (on) {
        m_locating = true;
        m_loc->setWanted(true);
        setFollowing(true);
        m_loc->setFast(true);
        if (m_z < 17) {
            const double factor = qPow(2.0, 17 - m_z);
            m_z = 17;
            retireForZoom(factor);
            emit zoomChanged();
        }
        if (m_loc->hasFix()) centerOnLocation();
        else relayout();
    } else {
        relayout();
    }
    updateForeground();
    emit locationStateChanged();
}

void MapController::fitRoute(float bottomPx)
{
    if (m_route.size() < 2 || m_flinging || m_pinching) return;
    double minLon = m_route.at(0).x(), maxLon = minLon, minLat = m_route.at(0).y(), maxLat = minLat;
    for (int i = 1; i < m_route.size(); ++i) {
        const double lon = m_route.at(i).x(), lat = m_route.at(i).y();   // qreal is float on ARM
        minLon = qMin(minLon, lon);
        maxLon = qMax(maxLon, lon);
        minLat = qMin(minLat, lat);
        maxLat = qMax(maxLat, lat);
    }
    // Free area: the map above the panel, less a margin on every side.
    const double margin = 40;
    const double freeW = m_vw - 2 * margin;
    const double freeH = qMax(100.0, m_vh - bottomPx - 2 * margin);
    int z = qMin(17, geo::kMaxZoom);   // street level at most, even for a short route
    for (; z > geo::kMinZoom; --z) {
        double w = geo::lonToX(maxLon, z) - geo::lonToX(minLon, z);
        double h = geo::latToY(minLat, z) - geo::latToY(maxLat, z);
        if (w <= freeW && h <= freeH) break;
    }
    setFollowing(false);
    if (z != m_z) {
        const double factor = qPow(2.0, z - m_z);
        m_z = z;
        retireForZoom(factor);
        emit zoomChanged();
    }
    // Route centre in the middle of the free area: the view centre sits lower.
    m_cx = (geo::lonToX(minLon, z) + geo::lonToX(maxLon, z)) / 2;
    m_cy = (geo::latToY(maxLat, z) + geo::latToY(minLat, z)) / 2 + bottomPx / 2;
    relayout();
    m_settleTimer.start();
}

void MapController::setRoute(const QVector<QPointF> &lonLat, const QVector<QColor> &colors,
                             const QVector<bool> &walk)
{
    m_route = lonLat;
    m_routeColors = colors;
    m_routeWalk = walk;
    m_routeZoom = -1;
    m_doneSeg = -1;     // new geometry (reroute): nothing travelled on it yet
    clearRouteViews();
    relayout();
}

void MapController::setRouteProgress(int segment, double fraction, double metres)
{
    if (segment < 0) {
        if (m_doneSeg < 0) return;
        const int old = m_doneSeg;
        m_doneSeg = -1;
        invalidateRouteTiles(0, old);
        relayout();
        return;
    }
    // Redrawing route tiles is not free on the Passport: only when the
    // travelled part grew by 20 m, and at most every 2 s.
    if (m_doneSeg >= 0 && (qAbs(metres - m_doneMetres) < 20 ||
                           (m_doneTimer.isValid() && m_doneTimer.elapsed() < 2000))) return;
    const int old = m_doneSeg < 0 ? 0 : m_doneSeg;
    m_doneSeg = segment;
    m_doneFrac = qBound(0.0, fraction, 1.0);
    m_doneMetres = metres;
    m_doneTimer.start();
    invalidateRouteTiles(qMin(old, segment), qMax(old, segment));
    relayout();
}

// Drops the route images touched by segments fromSeg..toSeg; relayout()
// renders them again.
void MapController::invalidateRouteTiles(int fromSeg, int toSeg)
{
    if (m_routeZoom < 0 || m_routePx.size() < 2) return;
    const int T = geo::kTileSize;
    const double margin = 12;
    fromSeg = qMax(0, fromSeg);
    toSeg = qMin(m_routePx.size() - 2, toSeg);
    QSet<QString> keys;
    for (int i = fromSeg; i <= toSeg; ++i) {
        const WorldPx &a = m_routePx.at(i), &b = m_routePx.at(i + 1);
        int tx0 = int(qFloor((qMin(a.x, b.x) - margin) / T)), tx1 = int(qFloor((qMax(a.x, b.x) + margin) / T));
        int ty0 = int(qFloor((qMin(a.y, b.y) - margin) / T)), ty1 = int(qFloor((qMax(a.y, b.y) + margin) / T));
        if ((tx1 - tx0 + 1) * (ty1 - ty0 + 1) > 64) continue;   // absurd segment, skip
        for (int tx = tx0; tx <= tx1; ++tx)
            for (int ty = ty0; ty <= ty1; ++ty)
                keys.insert(QString("%1/%2").arg(tx).arg(ty));
    }
    foreach (const QString &k, keys) {
        ImageView *iv = m_routeViews.take(k);
        if (!iv) continue;
        m_routeLayer->remove(iv);
        iv->deleteLater();
    }
}

void MapController::clearRouteViews()
{
    QHash<QString, ImageView *>::iterator it = m_routeViews.begin();
    for (; it != m_routeViews.end(); ++it) {
        m_routeLayer->remove(it.value());
        it.value()->deleteLater();
    }
    m_routeViews.clear();
}

void MapController::updateRouteOverlay(const QHash<QString, QPair<int, int> > &needed)
{
    if (!m_routeLayer) return;
    if (m_route.size() < 2) {
        if (!m_routeViews.isEmpty()) clearRouteViews();
        return;
    }
    if (m_routeZoom != m_z) {
        // Project the route to world pixels once per zoom level.
        clearRouteViews();
        m_routePx.resize(m_route.size());
        for (int i = 0; i < m_route.size(); ++i) {
            m_routePx[i].x = geo::lonToX(m_route.at(i).x(), m_z);
            m_routePx[i].y = geo::latToY(m_route.at(i).y(), m_z);
        }
        m_routeZoom = m_z;
    }
    const int T = geo::kTileSize;
    QSet<QString> keep;
    for (QHash<QString, QPair<int, int> >::const_iterator it = needed.constBegin(); it != needed.constEnd(); ++it) {
        int tx = it.value().first, ty = it.value().second;
        QString k = QString("%1/%2").arg(tx).arg(ty);
        keep.insert(k);
        ImageView *iv = m_routeViews.value(k, 0);
        if (!iv) {
            iv = renderRouteTile(m_z, tx, ty);
            if (!iv) continue;          // route doesn't cross this tile
            m_routeViews.insert(k, iv);
        }
        AbsoluteLayoutProperties *lp = qobject_cast<AbsoluteLayoutProperties *>(iv->layoutProperties());
        if (lp) {
            lp->setPositionX(float(tx * T - m_originX));
            lp->setPositionY(float(ty * T - m_originY));
        }
    }
    QList<QString> gone;
    for (QHash<QString, ImageView *>::const_iterator it = m_routeViews.constBegin(); it != m_routeViews.constEnd(); ++it)
        if (!keep.contains(it.key())) gone << it.key();
    foreach (const QString &k, gone) {
        ImageView *iv = m_routeViews.take(k);
        m_routeLayer->remove(iv);
        iv->deleteLater();
    }
}

ImageView *MapController::renderRouteTile(int z, int tx, int ty)
{
    Q_UNUSED(z);
    const int T = geo::kTileSize;
    const double x0 = double(tx) * T, y0 = double(ty) * T;
    const double margin = 12;   // half the outline width
    // Segments whose bounding box touches this tile (with the pen margin).
    QVector<int> segs;
    for (int i = 0; i + 1 < m_routePx.size(); ++i) {
        const WorldPx &a = m_routePx.at(i), &b = m_routePx.at(i + 1);
        if (qMax(a.x, b.x) >= x0 - margin && qMin(a.x, b.x) <= x0 + T + margin &&
            qMax(a.y, b.y) >= y0 - margin && qMin(a.y, b.y) <= y0 + T + margin)
            segs.append(i);
    }
    if (segs.isEmpty()) return 0;

    QImage img(T, T, QImage::Format_ARGB32_Premultiplied);
    img.fill(0);
    {
        QPainter p(&img);
        p.setRenderHint(QPainter::Antialiasing, true);
        // Two passes so outlines never cover the core of a neighbouring segment.
        // Driving/walking/cycling: dark outline + blue core (clearly distinct
        // from the map, safety requirement). Transit: the line's own colour;
        // walking legs of a transit trip: grey dashes.
        for (int pass = 0; pass < 2; ++pass) {
            for (int s = 0; s < segs.size(); ++s) {
                int i = segs.at(s);
                QPointF a(m_routePx.at(i).x - x0, m_routePx.at(i).y - y0);
                QPointF b(m_routePx.at(i + 1).x - x0, m_routePx.at(i + 1).y - y0);
                bool walk = i < m_routeWalk.size() && m_routeWalk.at(i);
                QColor color = i < m_routeColors.size() ? m_routeColors.at(i) : QColor();
                // Travelled part (guidance): grey, the segment we are on is split.
                const QPen donePen = pass == 0 ? QPen(QColor(117, 117, 117), 16, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)
                                               : QPen(QColor(176, 176, 176), 10, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
                if (m_doneSeg >= 0 && i < m_doneSeg) {
                    p.setPen(donePen);
                    p.drawLine(a, b);
                    continue;
                }
                if (m_doneSeg >= 0 && i == m_doneSeg && m_doneFrac > 0) {
                    QPointF mid = a + (b - a) * m_doneFrac;
                    p.setPen(donePen);
                    p.drawLine(a, mid);
                    a = mid;
                }
                QPen pen;
                if (walk) {
                    pen = pass == 0 ? QPen(QColor(255, 255, 255), 11, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)
                                    : QPen(QColor(95, 99, 104), 7, Qt::DotLine, Qt::RoundCap, Qt::RoundJoin);
                } else if (color.isValid()) {
                    pen = pass == 0 ? QPen(color.darker(160), 16, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)
                                    : QPen(color, 10, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
                } else {
                    pen = pass == 0 ? QPen(QColor(11, 87, 208), 16, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin)
                                    : QPen(QColor(66, 133, 244), 10, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
                }
                p.setPen(pen);
                p.drawLine(a, b);
            }
        }
    }
    // QImage keeps 0xAARRGGBB words (BGRA bytes on ARM little endian);
    // rgbSwapped() gives the RGBA byte order Cascades expects. fromPixels copies.
    QImage rgba = img.rgbSwapped();
    bb::ImageData data = bb::ImageData::fromPixels(rgba.constBits(), bb::PixelFormat::RGBA_Premultiplied,
                                                   T, T, rgba.bytesPerLine());
    ImageView *iv = ImageView::create().preferredSize(T, T);
    iv->setScalingMethod(ScalingMethod::Fill);
    iv->setLoadEffect(ImageViewLoadEffect::None);
    iv->setImplicitLayoutAnimationsEnabled(false);
    iv->setLayoutProperties(AbsoluteLayoutProperties::create());
    iv->setImage(Image(data));
    m_routeLayer->add(iv);
    return iv;
}

// ------------------------------------------------------------------ navigation camera

void MapController::setRouteBearing(double deg)
{
    m_routeBearing = deg;
}

void MapController::setHeadingUp(bool on)
{
    if (on == m_headingUp) return;
    m_headingUp = on;
    if (!on) m_bearing = 0;
    else if (m_navigating && m_loc->headingValid()) m_bearing = m_loc->heading();
    if (m_navigating) {
        applyCameraTransform();
        relayout();
    }
    if (m_navigating && !m_following && m_loc->hasFix()) {
        setFollowing(true);
        centerOnLocation();
    }
    emit headingUpChanged();
}

void MapController::rotateToLayer(float *dx, float *dy) const
{
    if (m_bearing == 0) return;
    const double a = m_bearing * M_PI / 180.0, c = qCos(a), s = qSin(a);
    const double x = *dx, y = *dy;
    *dx = float(x * c - y * s);
    *dy = float(x * s + y * c);
}

void MapController::screenToLayer(float sx, float sy, double *lx, double *ly) const
{
    // The layer is turned by -bearing around the viewport centre and then
    // moved down by the anchor shift: undo both.
    float dx = sx - m_vw / 2.0f, dy = sy - anchorY();
    rotateToLayer(&dx, &dy);
    *lx = m_vw / 2.0 + dx;
    *ly = m_vh / 2.0 + dy;
}

void MapController::applyCameraTransform()
{
    if (!m_rotLayer) return;
    ImplicitAnimationController guard = ImplicitAnimationController::create(m_rotLayer).enabled(false);
    m_rotLayer->setPivot(0, 0);   // relative to the layer's centre
    m_rotLayer->setRotationZ(float(-m_bearing));
    m_rotLayer->setTranslationY(m_anchorShift);
}

void MapController::updateNavCamera()
{
    if (!m_loc->hasFix() || m_flinging || m_pinching) return;
    bool changed = false;
    const double speed = m_loc->speed();
    // Heading up: follow the GPS course while moving; standing still, keep the
    // last bearing (the compass jitters and points wherever the phone points).
    double target = -1;
    if (m_headingUp) {
        if (m_loc->headingValid() && speed >= kHeadingMinSpeed) target = m_loc->heading();
        else if (m_routeBearing >= 0) target = m_routeBearing;   // standing or walking: follow the route
    }
    if (target >= 0) {
        double d = angleDelta(m_bearing, target);
        if (qAbs(d) >= kBearingDeadband) {
            m_bearing += d * 0.6;   // ease into the turn over a few fixes
            m_bearing = std::fmod(m_bearing, 360.0);
            changed = true;
        }
    }
    if (changed) applyCameraTransform();

    // Zoom by speed, only after the same level was asked for a few fixes in a
    // row and not right after the user zoomed by hand.
    if (m_following && m_loc->reliable() &&
        QDateTime::currentMSecsSinceEpoch() - m_manualZoomMs > kManualZoomHoldMs) {
        const int want = qBound(geo::kMinZoom, zoomForSpeed(speed, m_z), geo::kMaxZoom);
        if (want == m_z) {
            m_zoomVotes = 0;
        } else {
            if (want == m_zoomVoteLevel) ++m_zoomVotes;
            else { m_zoomVoteLevel = want; m_zoomVotes = 1; }
            if (m_zoomVotes >= kZoomVotesNeeded) {
                m_zoomVotes = 0;
                bbportLog(QString("[nav] zoom %1 -> %2 (%3 km/h)").arg(m_z).arg(want).arg(qRound(speed * 3.6)));
                applyZoom(want, m_vw / 2, anchorY());   // re-centres on the position (following)
                return;
            }
        }
    }
    if (changed && !m_following) relayout();   // following: centerOnLocation() relays out next
}

// ------------------------------------------------------------------ QR code

QString MapController::qrCodeUrl(const QString &text) const
{
    const QByteArray utf8 = text.toUtf8();
    const QString path = QDir::homePath() + "/qr_" +
            QCryptographicHash::hash(utf8, QCryptographicHash::Md5).toHex() + ".png";
    if (QFile::exists(path)) return QUrl::fromLocalFile(path).toString();

    QVector<uint8_t> temp(qrcodegen_BUFFER_LEN_MAX), qr(qrcodegen_BUFFER_LEN_MAX);
    if (!qrcodegen_encodeText(utf8.constData(), temp.data(), qr.data(), qrcodegen_Ecc_MEDIUM,
                              qrcodegen_VERSION_MIN, qrcodegen_VERSION_MAX, qrcodegen_Mask_AUTO, true)) {
        bbportLog("[qr] encoding failed");
        return QString();
    }
    // Black on white with the standard 4-module quiet zone, crisp module edges.
    const int size = qrcodegen_getSize(qr.data()), border = 4, scale = 10;
    const int px = (size + 2 * border) * scale;
    QImage img(px, px, QImage::Format_RGB32);
    img.fill(0xffffffff);
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            if (qrcodegen_getModule(qr.data(), x, y))
                for (int dy = 0; dy < scale; ++dy)
                    for (int dx = 0; dx < scale; ++dx)
                        img.setPixel((x + border) * scale + dx, (y + border) * scale + dy, 0xff000000);
    if (!img.save(path, "PNG")) {
        bbportLog("[qr] cannot write " + path);
        return QString();
    }
    return QUrl::fromLocalFile(path).toString();
}
