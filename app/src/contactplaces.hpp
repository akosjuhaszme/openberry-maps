#ifndef CONTACTPLACES_HPP_
#define CONTACTPLACES_HPP_

#include <QString>
#include <QVariantList>

// Contacts of the phone whose name matches the text and that have a postal address.
// Items look like the other search suggestions, plus onPhone = true and contact = true; they
// have no coordinates yet (the address is geocoded only when the user picks one).
// Empty when the Contacts permission was refused. Nothing leaves the phone here.
QVariantList findContactPlaces(const QString &text);

#endif /* CONTACTPLACES_HPP_ */
