#ifndef KEYBOARDPAN_HPP_
#define KEYBOARDPAN_HPP_

#include "keyslide.hpp"

#include <QElapsedTimer>
#include <QObject>
#include <QPointer>

class MapController;
namespace bb { namespace cascades { class Control; class TouchKeyboardEvent; } }

// Moves the map by a finger sliding over the Passport's keys, as BB10's own
// lists scroll. Cascades sends such touches to the focused control and up its
// parents, so the map takes the focus whenever no text field needs it.
class KeyboardPan : public QObject
{
    Q_OBJECT
public:
    explicit KeyboardPan(MapController *map, QObject *parent = 0);

    // page: its "searching" property pauses this. root: the page's content.
    // host: the map's container inside it.
    Q_INVOKABLE void attach(QObject *page, QObject *root, QObject *host);
    Q_INVOKABLE void focusMap();

private slots:
    void onTouch(bb::cascades::TouchKeyboardEvent *event);

private:
    MapController *m_map;
    QPointer<QObject> m_page;
    QPointer<bb::cascades::Control> m_host;
    KeySlide m_slide;
    QElapsedTimer m_clock;
    bool m_sliding, m_logged;
};

#endif /* KEYBOARDPAN_HPP_ */
