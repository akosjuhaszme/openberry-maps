#ifndef GLYPHS_HPP_
#define GLYPHS_HPP_

#include <QByteArray>
#include <QHash>
#include <QString>
#include <QtGui/QPainterPath>

struct stbtt_fontinfo;

// Letter shapes of a TrueType font as painter paths. QFont needs a QApplication,
// which a Cascades app doesn't have; paths also rotate and take an outline freely.
class Glyphs
{
public:
    Glyphs();
    ~Glyphs();
    bool load(const QString &path);
    bool valid() const { return m_font != 0; }

    struct Glyph { QPainterPath path; float advance; };   // for a font size of 1 px, baseline at y = 0
    const Glyph &glyph(uint codepoint);
    float width(const QString &text);                     // for a font size of 1 px

private:
    Glyphs(const Glyphs &);
    Glyphs &operator=(const Glyphs &);
    QByteArray m_data;
    stbtt_fontinfo *m_font;
    float m_scale;
    QHash<uint, Glyph> m_glyphs;
};

#endif /* GLYPHS_HPP_ */
