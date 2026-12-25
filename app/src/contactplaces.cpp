#include "contactplaces.hpp"
#include "namematch.hpp"

#include <QStringList>
#include <QVariantMap>

#include <bb/pim/contacts/Contact>
#include <bb/pim/contacts/ContactPostalAddress>
#include <bb/pim/contacts/ContactSearchFilters>
#include <bb/pim/contacts/ContactService>

using namespace bb::pim::contacts;

namespace {

const int kMaxRows = 3;
const int kMaxContacts = 8;     // details are read one contact at a time

QString addressText(const ContactPostalAddress &a)
{
    QStringList parts;
    const QString street = (a.line1() + " " + a.line2()).simplified();
    const QString town = (a.postalCode() + " " + a.city()).simplified();
    if (!street.isEmpty()) parts << street;
    if (!town.isEmpty()) parts << town;
    if (parts.isEmpty()) return QString();   // a country alone is no destination
    if (!a.country().trimmed().isEmpty()) parts << a.country().trimmed();
    return parts.join(", ");
}

} // namespace

QVariantList findContactPlaces(const QString &text)
{
    QVariantList out;
    static ContactService *service = new ContactService();
    ContactSearchFilters filters;
    filters.setSearchValue(text);
    filters.setLimit(20);
    const QList<Contact> found = service->searchContacts(filters);
    int read = 0;
    for (int i = 0; i < found.size() && out.size() < kMaxRows && read < kMaxContacts; ++i) {
        const QString name = found.at(i).displayName().simplified();
        // The service also matches e-mail, company, ...: keep only matching names.
        if (!nameMatches(name, text)) continue;
        ++read;
        // Search results are partial; postal addresses need the full contact.
        const QList<ContactPostalAddress> addresses =
                service->contactDetails(found.at(i).id()).postalAddresses();
        for (int k = 0; k < addresses.size() && out.size() < kMaxRows; ++k) {
            const QString address = addressText(addresses.at(k));
            if (address.isEmpty()) continue;
            QVariantMap item;
            item["onPhone"] = true;
            item["contact"] = true;
            item["main"] = name;
            item["secondary"] = address;
            item["name"] = name;
            item["address"] = address;
            out << item;
        }
    }
    return out;
}
