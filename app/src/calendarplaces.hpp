#ifndef CALENDARPLACES_HPP_
#define CALENDARPLACES_HPP_

#include <QString>
#include <QVariantList>

// Calendar events of today and the next 30 days whose title matches the text and that
// have a location. Same items as findContactPlaces(), with event = true instead of
// contact. Empty when the Calendar permission was refused. Nothing leaves the phone here.
QVariantList findCalendarPlaces(const QString &text);

#endif /* CALENDARPLACES_HPP_ */
