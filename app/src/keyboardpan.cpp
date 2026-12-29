#include "keyboardpan.hpp"
#include "mapcontroller.hpp"
#include "bbportlog.hpp"

#include <QVariant>

#include <bb/cascades/Control>
#include <bb/cascades/Navigation>
#include <bb/cascades/TouchKeyboardEvent>
#include <bb/cascades/TouchKeyboardHandler>
#include <bb/cascades/TouchType>

using namespace bb::cascades;

KeyboardPan::KeyboardPan(MapController *map, QObject *parent) :
    QObject(parent), m_map(map), m_sliding(false), m_logged(false)
{
    m_clock.start();
}

void KeyboardPan::attach(QObject *page, QObject *root, QObject *host)
{
    Control *content = qobject_cast<Control *>(root);
    m_page = page;
    m_host = qobject_cast<Control *>(host);
    if (!content || !m_host) return;
    TouchKeyboardHandler *handler = new TouchKeyboardHandler();
    connect(handler, SIGNAL(touch(bb::cascades::TouchKeyboardEvent*)),
            this, SLOT(onTouch(bb::cascades::TouchKeyboardEvent*)));
    content->addEventHandler(handler);      // takes ownership
    m_host->navigation()->setDefaultHighlightEnabled(false);
    focusMap();
}

void KeyboardPan::focusMap()
{
    if (m_host) m_host->requestFocus();
}

void KeyboardPan::onTouch(TouchKeyboardEvent *event)
{
    KeySlide::Phase phase = KeySlide::Cancel;
    if (event->touchType() == TouchType::Down) phase = KeySlide::Down;
    else if (event->touchType() == TouchType::Move) phase = KeySlide::Move;
    else if (event->touchType() == TouchType::Up) phase = KeySlide::Up;
    // While the search is open the keys belong to its text field and list.
    if (m_page && m_page->property("searching").toBool()) phase = KeySlide::Cancel;

    const KeySlide::Step s = m_slide.touch(phase, event->fingerId(), event->screenX(), event->screenY(),
                                           long(m_clock.elapsed()));
    if (s.action == KeySlide::Start) {
        m_sliding = true;
        m_map->panStart();
        // Never where the finger is: on a keyboard that is what is typed.
        if (!m_logged) bbportLog("[keys] map moved by sliding on the keyboard");
        m_logged = true;
    } else if (s.action == KeySlide::Drag && m_sliding) {
        m_map->panBy(s.dx, s.dy);
    } else if (s.action == KeySlide::End && m_sliding) {
        m_sliding = false;
        m_map->panEnd(s.vx, s.vy);
    }
}
