#include "calendarplaces.hpp"
#include "namematch.hpp"

#include <QDateTime>
#include <QStringList>
#include <QVariantMap>

#include <bb/pim/calendar/CalendarEvent>
#include <bb/pim/calendar/CalendarService>
#include <bb/pim/calendar/DetailLevel>
#include <bb/pim/calendar/EventSearchParameters>

using namespace bb::pim::calendar;

namespace {

const int kMaxRows = 2;
const int kDaysAhead = 30;
const int kCacheSeconds = 60;   // one calendar read serves the typing of a whole search

struct Place {
    QDateTime start;
    QDateTime end;
    bool allDay;
    QString title;
    QString location;
};

bool startsEarlier(const Place &a, const Place &b)
{
    return a.start < b.start;
}

// Links and call rooms are no destinations.
bool isOnline(const QString &location)
{
    return location.contains("://") || location.contains("www.", Qt::CaseInsensitive)
        || location.contains("Microsoft Teams", Qt::CaseInsensitive)
        || location.contains("Google Meet", Qt::CaseInsensitive);
}

QList<Place> readCalendar()
{
    static CalendarService *service = new CalendarService();
    const QDateTime midnight(QDate::currentDate(), QTime(0, 0, 0));
    EventSearchParameters range;
    range.setStart(midnight);
    range.setEnd(midnight.addDays(kDaysAhead + 1));
    range.setDetails(DetailLevel::Full);
    const QList<CalendarEvent> events = service->events(range);
    QList<Place> out;
    for (int i = 0; i < events.size(); ++i) {
        Place p;
        p.location = events.at(i).location().simplified();
        if (p.location.isEmpty() || isOnline(p.location)) continue;
        p.title = events.at(i).subject().simplified();
        p.start = events.at(i).startTime();
        p.end = events.at(i).endTime();
        p.allDay = events.at(i).isAllDay();
        out << p;
    }
    qSort(out.begin(), out.end(), startsEarlier);
    return out;
}

} // namespace

QVariantList findCalendarPlaces(const QString &text)
{
    // Heap objects: the toolchain has no destructors for static ones.
    static QList<Place> *places = new QList<Place>();
    static QDateTime *readAt = new QDateTime();
    const QDateTime now = QDateTime::currentDateTime();
    if (!readAt->isValid() || qAbs(readAt->secsTo(now)) > kCacheSeconds) {
        *places = readCalendar();
        *readAt = now;
    }

    QVariantList out;
    QStringList seen;       // a repeating event shows once, with its next date
    for (int i = 0; i < places->size() && out.size() < kMaxRows; ++i) {
        const Place &p = places->at(i);
        if (!p.allDay && p.end < now) continue;
        if (!nameMatches(p.title, text)) continue;
        const QString key = p.title + "\n" + p.location;
        if (seen.contains(key)) continue;
        seen << key;
        const QString when = p.allDay ? p.start.date().toString(Qt::DefaultLocaleShortDate)
                                      : p.start.toString(Qt::DefaultLocaleShortDate);
        QVariantMap item;
        item["onPhone"] = true;
        item["event"] = true;
        item["main"] = p.title;
        item["secondary"] = when + QString::fromUtf8(" · ") + p.location;
        item["name"] = p.title;
        item["address"] = p.location;
        out << item;
    }
    return out;
}
