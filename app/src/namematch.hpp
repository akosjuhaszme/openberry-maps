#ifndef NAMEMATCH_HPP_
#define NAMEMATCH_HPP_

#include <QString>
#include <QStringList>

// True when every typed word starts a word of the name ("kis an" finds "Kis Anna").
inline bool nameMatches(const QString &name, const QString &text)
{
    const QStringList words = name.split(' ', QString::SkipEmptyParts);
    const QStringList typed = text.split(' ', QString::SkipEmptyParts);
    for (int t = 0; t < typed.size(); ++t) {
        bool found = false;
        for (int w = 0; w < words.size() && !found; ++w)
            found = words.at(w).startsWith(typed.at(t), Qt::CaseInsensitive);
        if (!found) return false;
    }
    return !typed.isEmpty();
}

#endif /* NAMEMATCH_HPP_ */
