/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_fontfaces_h__
#define graphics_fontfaces_h__

#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "include/core/SkFontStyle.h"
#include "include/core/SkRefCnt.h"
#include "include/core/SkString.h"
#include "include/core/SkTypeface.h"
#include "modules/skparagraph/include/FontCollection.h"

namespace Nidium {
namespace Graphics {

class DisplayTree;

/*
    The fonts of the application : the ones it loaded (document.loadFont()), and the ones its stylesheets declare
    (@font-face), which are only asked for once a text has a character they are for. The paragraphs look here
    before the fonts of the system. For the main thread.

    A family has faces, each for a range of weights, a style and some characters (unicode-range). The faces that
    have the same weights and style are the parts of one font : the ones that are the closest to the style of a text
    are the ones it has. A variable font gives the weight that is asked, within the ones its face is for.
*/
class FontFaces : public skia::textlayout::FontFaceSource
{
public:
    static FontFaces *Get();

    /* A font that is there, whatever its case |family| has */
    void add(sk_sp<SkTypeface> typeface, const std::string &family);

    /*
        The @font-face rules of a document, as the host of Stylo writes them (Doc::font_faces()). The ones it already
        had keep their font. Gives the families that aren't what they were, in lower case.
    */
    std::vector<std::string> declare(DisplayTree *owner, const std::string &rules);

    /* The document is gone, and its faces */
    void forget(DisplayTree *owner);
    /* The application ended : nothing is left */
    void clear();

    /* A face to download (or in a data: URL) : its number, for loaded(), and where it is */
    struct Wanted
    {
        uint32_t face;
        std::string url;
    };

    std::vector<Wanted> takeWanted(DisplayTree *owner);

    /*
        What was at the URL of a face, null when nothing could be read : its next source is then tried. True when the
        face has its font, and the texts of |family| have to be made again.
    */
    bool loaded(uint32_t face, const void *data, size_t length, std::string *family);

    /* A text of this style is about to be laid out : the faces its characters need are asked for */
    void need(const std::vector<SkString> &families, SkFontStyle style, const char16_t *text, size_t length);

    /* Whether a face was never asked for : need() has something to look for */
    bool waiting() const
    {
        return m_Idle > 0;
    }

    /* One font for a family, for what draws with one font (the 2D context) : null when there is none (yet) */
    sk_sp<SkTypeface> find(const std::string &family);

    bool match(const SkString &family, SkFontStyle style, std::vector<sk_sp<SkTypeface>> *faces) override;
    bool isPartial(const SkTypeface &face) const override;
    bool covers(const SkTypeface &face, SkUnichar character) const override;

private:
    struct Face;
    /* The faces of a family, and the ones each style has (the last declared first) */
    struct Family
    {
        std::vector<Face *> faces;
        std::unordered_map<uint32_t, std::vector<Face *>> parts;
    };

    static std::unique_ptr<Face> Parse(const std::string &rule);
    /* What the faces are found with, after some came or went */
    void index();
    Family *familyOf(const char *name);
    const std::vector<Face *> &partsOf(Family &family, SkFontStyle style);
    /* Its next source : a font of the system or a file of the application, which are there at once, or an URL that is then wanted */
    void ask(Face &face);
    /* The typeface of a face for a style : a variable font at its weight */
    sk_sp<SkTypeface> instance(Face &face, SkFontStyle style);

    std::vector<std::unique_ptr<Face>> m_Faces;
    std::unordered_map<std::string, Family> m_Families;
    /* The typefaces that are only for some characters */
    std::unordered_map<SkTypefaceID, const Face *> m_Partial;
    size_t m_Idle       = 0;
    uint32_t m_LastFace = 0;
};

} // namespace Graphics
} // namespace Nidium

#endif
