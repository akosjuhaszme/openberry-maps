#include "glyphs.hpp"

#include <QFile>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

Glyphs::Glyphs() : m_font(0), m_scale(1) {}

Glyphs::~Glyphs() { delete m_font; }

bool Glyphs::load(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return false;
    m_data = f.readAll();
    const unsigned char *d = reinterpret_cast<const unsigned char *>(m_data.constData());
    if (m_data.size() < 1000) return false;
    stbtt_fontinfo *font = new stbtt_fontinfo;
    if (!stbtt_InitFont(font, d, stbtt_GetFontOffsetForIndex(d, 0))) { delete font; return false; }
    delete m_font;
    m_font = font;
    m_scale = stbtt_ScaleForMappingEmToPixels(font, 1.0f);
    m_glyphs.clear();
    return true;
}

const Glyphs::Glyph &Glyphs::glyph(uint cp)
{
    QHash<uint, Glyph>::iterator it = m_glyphs.find(cp);
    if (it != m_glyphs.end()) return it.value();
    Glyph g;
    g.advance = 0;
    if (m_font) {
        const int index = stbtt_FindGlyphIndex(m_font, int(cp));
        int advance = 0, bearing = 0;
        stbtt_GetGlyphHMetrics(m_font, index, &advance, &bearing);
        g.advance = advance * m_scale;
        stbtt_vertex *v = 0;
        const int n = stbtt_GetGlyphShape(m_font, index, &v);
        const float s = m_scale;
        for (int i = 0; i < n; ++i) {
            if (v[i].type == STBTT_vmove) {
                if (i > 0) g.path.closeSubpath();
                g.path.moveTo(v[i].x * s, -v[i].y * s);
            } else if (v[i].type == STBTT_vline) {
                g.path.lineTo(v[i].x * s, -v[i].y * s);
            } else if (v[i].type == STBTT_vcurve) {
                g.path.quadTo(v[i].cx * s, -v[i].cy * s, v[i].x * s, -v[i].y * s);
            }
        }
        if (n > 0) g.path.closeSubpath();
        if (v) stbtt_FreeShape(m_font, v);
        g.path.setFillRule(Qt::WindingFill);
    }
    return m_glyphs.insert(cp, g).value();
}

float Glyphs::width(const QString &text)
{
    float w = 0;
    for (int i = 0; i < text.size(); ++i) w += glyph(text.at(i).unicode()).advance;
    return w;
}
