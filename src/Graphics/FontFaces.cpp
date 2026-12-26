/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/FontFaces.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <tuple>

#include "include/core/SkFontArguments.h"
#include "include/core/SkFontMgr.h"
#include "include/core/SkFontParameters.h"

#include "Core/Path.h"
#include "Core/Utils.h"
#include "Graphics/DisplayTree.h"
#include "Graphics/Paragraph.h"
#include "Graphics/SkiaContext.h"
#include "IO/Stream.h"

namespace Nidium {
namespace Graphics {

// {{{ Face
struct FontFaces::Face
{
    enum State
    {
        /* No text needed it yet */
        kIdle,
        /* takeWanted() gives it */
        kWanted,
        kLoading,
        kLoaded,
        kFailed
    };

    enum Slant
    {
        kNormal,
        kItalic,
        kOblique
    };

    uint32_t number    = 0;
    DisplayTree *owner = nullptr;
    /* The text of its rule, which tells it from another one */
    std::string rule;
    /* In lower case */
    std::string family;
    float minWeight = 400, maxWeight = 400;
    /* Its rule doesn't say : a variable font then has all its weights */
    bool anyWeight = false;
    Slant slant    = kNormal;
    /* Degrees, of an oblique one */
    float minAngle = 0, maxAngle = 0;
    /* Percents : nidium has no font-stretch, the one that is the closest to the normal width is taken */
    float minWidth = 100, maxWidth = 100;
    /* Sorted, the first and the last character of each. Empty : it's for all of them */
    std::vector<std::pair<uint32_t, uint32_t>> ranges;
    std::vector<std::string> sources;
    size_t source = 0;
    State state   = kIdle;
    sk_sp<SkTypeface> typeface;
    /* The typeface is one of the system */
    bool local = false;
    /* By weight, and by slant : see instance() */
    std::unordered_map<uint32_t, sk_sp<SkTypeface>> instances;

    /*
        Whether this typeface of it is only for its characters. One of the system that isn't a copy is the one of any
        other text too : it's then for all of them.
    */
    bool limits(const SkTypeface &made) const
    {
        return !this->ranges.empty() && !(this->local && made.uniqueID() == this->typeface->uniqueID());
    }

    bool covers(uint32_t character) const
    {
        if (this->ranges.empty()) {
            return true;
        }

        auto after = std::upper_bound(this->ranges.begin(), this->ranges.end(), character,
                                      [](uint32_t value, const auto &range) { return value < range.first; });

        return after != this->ranges.begin() && character <= std::prev(after)->second;
    }

    /* The faces of a same font, each with some of its characters */
    bool sameFont(const Face &other) const
    {
        return std::tie(minWeight, maxWeight, slant, minAngle, maxAngle, minWidth, maxWidth)
               == std::tie(other.minWeight, other.maxWeight, other.slant, other.minAngle, other.maxAngle,
                           other.minWidth, other.maxWidth);
    }

    /*
        How far it is from a style, the least is the closest : the width, then the style, then the weight
        (https://drafts.csswg.org/css-fonts-4/#font-style-matching)
    */
    std::tuple<float, int, int, float> distance(SkFontStyle style) const
    {
        const float width  = minWidth > 100 ? minWidth - 100 : maxWidth < 100 ? 100 - maxWidth : 0;
        const float weight = style.weight();
        const bool slanted = style.slant() != SkFontStyle::kUpright_Slant;
        const int slants   = slanted ? (slant == kItalic ? 0 : slant == kOblique ? 1 : 2)
                             : slant == kNormal || (slant == kOblique && minAngle <= 0 && maxAngle >= 0) ? 0
                             : slant == kOblique ? 1 : 2;

        if (weight >= minWeight && weight <= maxWeight) {
            return { width, slants, 0, 0 };
        }

        const bool heavier = minWeight > weight;
        const float far    = heavier ? minWeight - weight : weight - maxWeight;
        int order;

        if (weight >= 400 && weight <= 500) {
            /* Up to 500, then the lighter ones, then the heavier ones */
            order = heavier ? (minWeight <= 500 ? 1 : 3) : 2;
        } else {
            order = heavier == (weight > 500) ? 1 : 2;
        }

        return { width, slants, order, far };
    }
};

static std::string Lower(std::string text)
{
    for (char &c : text) {
        c = tolower(static_cast<unsigned char>(c));
    }

    return text;
}

static std::vector<std::string> Pieces(const std::string &text, char end)
{
    std::vector<std::string> pieces;
    size_t at = 0;

    while (at < text.size()) {
        const size_t next = std::min(text.find(end, at), text.size());

        pieces.push_back(text.substr(at, next - at));
        at = next + 1;
    }

    return pieces;
}

/* The axis of a variable font with this tag : false when it has none */
static bool AxisOf(const SkTypeface &typeface, SkFourByteTag tag, SkFontParameters::Variation::Axis *axis)
{
    const int count = typeface.getVariationDesignParameters({});

    if (count <= 0) {
        return false;
    }

    std::vector<SkFontParameters::Variation::Axis> axes(count);

    typeface.getVariationDesignParameters(axes);

    for (const auto &one : axes) {
        if (one.tag == tag) {
            *axis = one;

            return true;
        }
    }

    return false;
}

/* A font of the system, as Skia looks for it : matchFamilyStyle() doesn't have the one of macOS (system-ui) */
static sk_sp<SkTypeface> SystemFont(const SkString &name, SkFontStyle style)
{
    sk_sp<SkFontStyleSet> set = SkiaContext::GetFontMgr()->matchFamily(name.c_str());

    return set && set->count() > 0 ? set->matchStyle(style) : nullptr;
}

static constexpr SkFourByteTag kWeight = SkSetFourByteTag('w', 'g', 'h', 't'),
                               kSlant  = SkSetFourByteTag('s', 'l', 'n', 't'),
                               kItalicAxis = SkSetFourByteTag('i', 't', 'a', 'l');
// }}}

// {{{ The faces there are
FontFaces *FontFaces::Get()
{
    static sk_sp<FontFaces> faces = sk_make_sp<FontFaces>();

    return faces.get();
}

void FontFaces::index()
{
    m_Families.clear();
    m_Partial.clear();
    m_Idle = 0;

    for (const auto &face : m_Faces) {
        m_Families[face->family].faces.push_back(face.get());
        m_Idle += face->state == Face::kIdle;

        for (const auto &instance : face->instances) {
            if (face->limits(*instance.second)) {
                m_Partial[instance.second->uniqueID()] = face.get();
            }
        }
    }

    /* What was found (or not) for these names isn't true anymore */
    Paragraph::Fonts()->clearCaches();
}

void FontFaces::add(sk_sp<SkTypeface> typeface, const std::string &family)
{
    auto face               = std::make_unique<Face>();
    const SkFontStyle style = typeface->fontStyle();
    SkFontParameters::Variation::Axis axis;

    face->number    = ++m_LastFace;
    face->family    = Lower(family);
    face->minWeight = face->maxWeight = style.weight();
    face->slant     = style.slant() == SkFontStyle::kUpright_Slant  ? Face::kNormal
                      : style.slant() == SkFontStyle::kItalic_Slant ? Face::kItalic
                                                                    : Face::kOblique;
    face->minAngle = face->maxAngle = face->slant == Face::kOblique ? 14 : 0;

    if (AxisOf(*typeface, kWeight, &axis) && axis.max > 1) {
        face->minWeight = axis.min;
        face->maxWeight = axis.max;
    }

    face->typeface = std::move(typeface);
    face->state    = Face::kLoaded;
    m_Faces.push_back(std::move(face));
    this->index();
}

std::unique_ptr<FontFaces::Face> FontFaces::Parse(const std::string &rule)
{
    const std::vector<std::string> values = Pieces(rule, '\x1F');
    auto face                             = std::make_unique<Face>();

    if (values.size() < 10) {
        return nullptr;
    }

    face->rule      = rule;
    face->family    = Lower(values[0]);
    face->anyWeight = values[1].empty();

    if (!face->anyWeight) {
        face->minWeight = strtof(values[1].c_str(), nullptr);
        face->maxWeight = strtof(values[2].c_str(), nullptr);
    }

    face->slant    = values[3] == "italic" ? Face::kItalic : values[3] == "oblique" ? Face::kOblique : Face::kNormal;
    face->minAngle = strtof(values[4].c_str(), nullptr);
    face->maxAngle = strtof(values[5].c_str(), nullptr);

    if (!values[6].empty()) {
        face->minWidth = strtof(values[6].c_str(), nullptr);
        face->maxWidth = strtof(values[7].c_str(), nullptr);
    }

    for (const std::string &range : Pieces(values[8], ' ')) {
        char *end            = nullptr;
        const uint32_t first = strtoul(range.c_str(), &end, 10);

        face->ranges.emplace_back(first, *end == '-' ? strtoul(end + 1, nullptr, 10) : first);
    }

    /* In order, and none in another : covers() looks at one */
    std::sort(face->ranges.begin(), face->ranges.end());

    size_t kept = 0;

    for (const auto &range : face->ranges) {
        if (kept > 0 && range.first <= face->ranges[kept - 1].second + 1) {
            face->ranges[kept - 1].second = std::max(face->ranges[kept - 1].second, range.second);
        } else {
            face->ranges[kept++] = range;
        }
    }

    face->ranges.resize(kept);

    if (kept == 1 && face->ranges[0].first == 0 && face->ranges[0].second >= 0x10FFFF) {
        face->ranges.clear();
    }

    face->sources.assign(values.begin() + 9, values.end());

    return face;
}

std::vector<std::string> FontFaces::declare(DisplayTree *owner, const std::string &rules)
{
    std::vector<std::unique_ptr<Face>> before, others;
    std::vector<std::string> changed;

    for (auto &face : m_Faces) {
        (face->owner == owner ? before : others).push_back(std::move(face));
    }

    m_Faces = std::move(others);

    for (const std::string &rule : Pieces(rules, '\x1E')) {
        auto same = std::ranges::find_if(before, [&](const auto &face) { return face && face->rule == rule; });

        if (same != before.end()) {
            m_Faces.push_back(std::move(*same));
        } else if (std::unique_ptr<Face> face = Parse(rule)) {
            face->number = ++m_LastFace;
            face->owner  = owner;
            changed.push_back(face->family);
            m_Faces.push_back(std::move(face));
        }
    }

    for (const auto &face : before) {
        if (face) {
            changed.push_back(face->family);
        }
    }

    std::ranges::sort(changed);
    changed.erase(std::unique(changed.begin(), changed.end()), changed.end());

    /* The same ones in another order too : the last one is the first that is looked at */
    if (!m_Faces.empty() || !changed.empty()) {
        this->index();
    }

    return changed;
}

void FontFaces::forget(DisplayTree *owner)
{
    if (std::erase_if(m_Faces, [owner](const auto &face) { return face->owner == owner; }) > 0) {
        this->index();
    }
}

void FontFaces::clear()
{
    if (!m_Faces.empty()) {
        m_Faces.clear();
        this->index();
    }
}
// }}}

// {{{ Loading
/* The font at a file: URL, null when it can't be read : what File.readSync() reads for the stylesheets */
static sk_sp<SkTypeface> ReadFile(const std::string &url)
{
    std::string path;
    size_t at = strlen("file:");

    /* No host */
    if (url.compare(at, 2, "//") == 0) {
        at = std::min(url.find('/', at + 2), url.size());
    }

    for (const size_t end = std::min(url.find_first_of("?#", at), url.size()); at < end; at++) {
        if (url[at] == '%' && at + 2 < end && isxdigit(static_cast<unsigned char>(url[at + 1]))
            && isxdigit(static_cast<unsigned char>(url[at + 2]))) {
            path += static_cast<char>(std::stoi(url.substr(at + 1, 2), nullptr, 16));
            at += 2;
        } else {
            path += url[at];
        }
    }

    Core::Path file(path.c_str());

    if (!file.GetScheme() || !file.GetScheme()->AllowSyncStream()) {
        return nullptr;
    }

    Core::PtrAutoDelete<IO::Stream *> stream(file.CreateStream());
    char *data = nullptr;
    size_t length;

    if (!stream.ptr() || !stream.ptr()->getContentSync(&data, &length)) {
        return nullptr;
    }

    sk_sp<SkTypeface> typeface = SkiaContext::CreateTypeface(data, length);

    free(data);

    return typeface;
}

void FontFaces::ask(Face &face)
{
    if (face.state == Face::kIdle) {
        m_Idle--;
    }

    for (; face.source < face.sources.size(); face.source++) {
        const std::string &source = face.sources[face.source];

        if (source.starts_with("url file:")) {
            /* Of the application : here at once, so that no text is ever laid out without it */
            face.typeface = ReadFile(source.substr(strlen("url ")));

            if (face.typeface) {
                face.state = Face::kLoaded;
                Paragraph::Fonts()->clearCaches();

                return;
            }

            continue;
        }

        if (source.starts_with("url ")) {
            face.state = Face::kWanted;

            if (face.owner) {
                face.owner->requestFrame();
            }

            return;
        }

        /* "local " : some systems give another font for a name they don't have */
        const std::string name      = source.substr(strlen("local "));
        sk_sp<SkTypeface> typeface = SkiaContext::GetFontMgr()->matchFamilyStyle(
            name.c_str(), SkFontStyle(static_cast<int>(face.minWeight), SkFontStyle::kNormal_Width,
                                      face.slant == Face::kNormal ? SkFontStyle::kUpright_Slant : SkFontStyle::kItalic_Slant));
        SkString found;

        if (typeface) {
            typeface->getFamilyName(&found);
        }

        if (typeface && Lower(found.c_str()) == Lower(name)) {
            face.typeface = std::move(typeface);
            face.local    = true;
            face.state    = Face::kLoaded;
            Paragraph::Fonts()->clearCaches();

            return;
        }
    }

    face.state = Face::kFailed;

    /* Its family may have another one that is as close */
    if (Family *family = this->familyOf(face.family.c_str())) {
        family->parts.clear();
    }

    Paragraph::Fonts()->clearCaches();
}

std::vector<FontFaces::Wanted> FontFaces::takeWanted(DisplayTree *owner)
{
    std::vector<Wanted> wanted;

    for (const auto &face : m_Faces) {
        if (face->state == Face::kWanted && face->owner == owner) {
            face->state = Face::kLoading;
            wanted.push_back({ face->number, face->sources[face->source].substr(strlen("url ")) });
        }
    }

    return wanted;
}

bool FontFaces::loaded(uint32_t number, const void *data, size_t length, std::string *family)
{
    auto found = std::ranges::find_if(m_Faces, [number](const auto &face) { return face->number == number; });

    /* The sheet that declared it can be gone */
    if (found == m_Faces.end() || (*found)->state != Face::kLoading) {
        return false;
    }

    Face &face = **found;

    if (data && length > 0) {
        face.typeface = SkiaContext::CreateTypeface(data, length);
    }

    if (!face.typeface) {
        face.source++;
        this->ask(face);
    } else {
        face.state = Face::kLoaded;
        Paragraph::Fonts()->clearCaches();
    }

    *family = face.family;

    /* One that failed too : its characters are looked for in the next families, which may have to be asked */
    return face.state == Face::kLoaded || face.state == Face::kFailed;
}

void FontFaces::need(const std::vector<SkString> &families, SkFontStyle style, const char16_t *text, size_t length)
{
    struct Choice
    {
        /* Of the application, else |system|, which is only looked for when a character gets there (0.1 ms) */
        const std::vector<Face *> *parts;
        sk_sp<SkTypeface> system;
        bool looked = false;
    };

    std::vector<Choice> choices;
    bool declared = false;

    for (const SkString &name : families) {
        if (Family *family = this->familyOf(name.c_str())) {
            choices.push_back({ &this->partsOf(*family, style), nullptr });
            declared = declared || std::ranges::any_of(*choices.back().parts,
                                                       [](const Face *face) { return face->state == Face::kIdle; });
        } else {
            choices.push_back({ nullptr, nullptr });
        }
    }

    if (!declared) {
        return;
    }

    /* The face the last character needed : most often the one of the next too */
    const Face *last = nullptr;

    for (size_t i = 0; i < length; i++) {
        SkUnichar character = text[i];

        if (character >= 0xD800 && character < 0xDC00 && i + 1 < length && text[i + 1] >= 0xDC00 && text[i + 1] < 0xE000) {
            character = 0x10000 + ((character - 0xD800) << 10) + (text[++i] - 0xDC00);
        }

        /* Controls, joiners, variation selectors : they are drawn with what is before */
        if (character < 0x20 || (character >= 0x200C && character <= 0x200F) || (character >= 0xFE00 && character <= 0xFE0F)) {
            continue;
        }

        if (last && last->covers(character)
            && (last->state != Face::kLoaded || last->typeface->unicharToGlyph(character) != 0)) {
            continue;
        }

        last = nullptr;

        for (size_t j = 0; j < choices.size() && !last; j++) {
            Choice &choice = choices[j];

            if (!choice.parts) {
                if (!choice.looked) {
                    choice.system = SystemFont(families[j], style);
                    choice.looked = true;
                }

                if (choice.system && choice.system->unicharToGlyph(character) != 0) {
                    break;
                }

                continue;
            }

            for (Face *face : *choice.parts) {
                if (!face->covers(character)) {
                    continue;
                }

                if (face->state == Face::kIdle) {
                    this->ask(*face);

                    if (face->state == Face::kFailed) {
                        /* |parts| was made again without it : once more, from the first character */
                        this->need(families, style, text, length);

                        return;
                    }
                }

                if (face->state != Face::kLoaded || face->typeface->unicharToGlyph(character) != 0) {
                    /* It has it, or will tell : what is after it isn't needed yet */
                    last = face;
                    break;
                }
            }
        }

        /* Only what is the first choice of a character says something of the next one */
        if (last && (!choices[0].parts || std::ranges::find(*choices[0].parts, last) != choices[0].parts->begin())) {
            last = nullptr;
        }
    }
}
// }}}

// {{{ Finding
FontFaces::Family *FontFaces::familyOf(const char *name)
{
    if (m_Families.empty()) {
        return nullptr;
    }

    auto found = m_Families.find(Lower(name));

    return found == m_Families.end() ? nullptr : &found->second;
}

const std::vector<FontFaces::Face *> &FontFaces::partsOf(Family &family, SkFontStyle style)
{
    const uint32_t key = style.weight() | (style.slant() != SkFontStyle::kUpright_Slant ? 1 << 16 : 0);
    auto [entry, added] = family.parts.try_emplace(key);

    if (!added) {
        return entry->second;
    }

    const Face *best = nullptr;

    for (const Face *face : family.faces) {
        if (face->state != Face::kFailed && (!best || face->distance(style) <= best->distance(style))) {
            best = face;
        }
    }

    for (auto face = family.faces.rbegin(); best && face != family.faces.rend(); ++face) {
        if ((*face)->state != Face::kFailed && (*face)->sameFont(*best)) {
            entry->second.push_back(*face);
        }
    }

    return entry->second;
}

sk_sp<SkTypeface> FontFaces::instance(Face &face, SkFontStyle style)
{
    const bool slanted = style.slant() != SkFontStyle::kUpright_Slant;
    sk_sp<SkTypeface> &made = face.instances[style.weight() | (slanted ? 1 << 16 : 0)];

    if (made) {
        return made;
    }

    SkFontArguments::VariationPosition::Coordinate values[3];
    int count = 0;
    SkFontParameters::Variation::Axis axis;

    if (AxisOf(*face.typeface, kWeight, &axis)) {
        const float asked = style.weight();

        values[count++] = { kWeight, std::clamp(face.anyWeight ? asked : std::clamp(asked, face.minWeight, face.maxWeight),
                                                axis.min, axis.max) };
    }

    if (face.slant == Face::kOblique && AxisOf(*face.typeface, kSlant, &axis)) {
        /* The other way round : a positive angle of CSS leans to the right, as a negative one of the font */
        values[count++] = { kSlant, std::clamp(-std::clamp(slanted ? 14.f : 0.f, face.minAngle, face.maxAngle),
                                               axis.min, axis.max) };
    }

    if (face.slant == Face::kItalic && AxisOf(*face.typeface, kItalicAxis, &axis)) {
        values[count++] = { kItalicAxis, axis.max };
    }

    if (count > 0) {
        SkFontArguments arguments;

        arguments.setVariationDesignPosition({ values, count });
        made = face.typeface->makeClone(arguments);
    }

    if (!made) {
        made = face.typeface;
    }

    if (face.limits(*made)) {
        m_Partial[made->uniqueID()] = &face;
    }

    return made;
}

/*
    The system lists the weights that a variable font names (400, 500...) : for one between two, it gives the closest.
    False for a font that isn't variable, which is found as any other.
*/
static bool SystemWeight(const SkString &name, SkFontStyle style, std::vector<sk_sp<SkTypeface>> *faces)
{
    sk_sp<SkTypeface> typeface = SystemFont(name, style);
    SkFontParameters::Variation::Axis axis;

    if (!typeface || !AxisOf(*typeface, kWeight, &axis)) {
        return false;
    }

    const SkFontArguments::VariationPosition::Coordinate value
        = { kWeight, std::clamp<float>(style.weight(), axis.min, axis.max) };
    SkFontArguments arguments;

    arguments.setVariationDesignPosition({ &value, 1 });
    typeface = typeface->makeClone(arguments);

    if (!typeface) {
        return false;
    }

    faces->push_back(std::move(typeface));

    return true;
}

bool FontFaces::match(const SkString &name, SkFontStyle style, std::vector<sk_sp<SkTypeface>> *faces)
{
    Family *family = this->familyOf(name.c_str());

    if (!family) {
        return style.weight() % 100 != 0 && SystemWeight(name, style, faces);
    }

    for (Face *face : this->partsOf(*family, style)) {
        if (face->state == Face::kLoaded) {
            faces->push_back(this->instance(*face, style));
        }
    }

    return true;
}

bool FontFaces::isPartial(const SkTypeface &face) const
{
    return !m_Partial.empty() && m_Partial.count(face.uniqueID()) != 0;
}

bool FontFaces::covers(const SkTypeface &face, SkUnichar character) const
{
    auto found = m_Partial.find(face.uniqueID());

    return found == m_Partial.end() || found->second->covers(character);
}

sk_sp<SkTypeface> FontFaces::find(const std::string &name)
{
    Family *family = this->familyOf(name.c_str());

    if (!family) {
        return nullptr;
    }

    /* The part that has the letters of English, when the font has several */
    if (this->waiting()) {
        this->need({ SkString(name.c_str()) }, SkFontStyle(), u"A", 1);
    }

    sk_sp<SkTypeface> first;

    for (Face *face : this->partsOf(*family, SkFontStyle())) {
        if (face->state == Face::kLoaded) {
            if (face->covers('A')) {
                return this->instance(*face, SkFontStyle());
            }

            if (!first) {
                first = this->instance(*face, SkFontStyle());
            }
        }
    }

    return first;
}
// }}}

} // namespace Graphics
} // namespace Nidium
