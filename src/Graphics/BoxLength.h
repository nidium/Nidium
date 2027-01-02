/*
   Copyright 2027 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_boxlength_h__
#define graphics_boxlength_h__

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "include/core/SkRRect.h"

namespace Nidium {
namespace Graphics {

/* The parts of a value between |separator|, out of any parentheses or quotes, without what is empty */
std::vector<std::string> Parts(const std::string &value, char separator);

/* A length of CSS : pixels and a percentage of what it's in */
struct BoxLength
{
    float px = 0, percent = 0;

    bool operator==(const BoxLength &other) const = default;

    float resolve(float base) const
    {
        return px + percent * base / 100;
    }

    /* "10px", "50%", "0" or "calc(50% + 10px)", as Stylo computes them : false for anything else */
    static bool Parse(const std::string &text, BoxLength *out);
};

/*
    min(), max(), clamp()... of lengths and percentages, which Yoga asks the value of (YGCalcExpression) : it knows it by a number, that is the one
    of another once this is destroyed. Who lays a node out with it keeps it. For the thread of the window only.
*/
class MathLength
{
public:
    /* What a math function of CSS is, as Stylo computes it. Null, with |linear|, when it's only pixels and a percentage ; null for what isn't known */
    static std::shared_ptr<const MathLength> Parse(
        const std::string &text,
        std::optional<BoxLength> *linear);

    ~MathLength();

    MathLength(const MathLength &)            = delete;
    MathLength &operator=(const MathLength &) = delete;

    /* NaN when |base| is */
    float resolve(float base) const;

    uint32_t id() const
    {
        return m_Id;
    }

private:
    struct Node
    {
        enum Kind : uint8_t {
            kLinear,
            kSum,
            /* |own.px| times |first| */
            kScale,
            kMin,
            kMax
        } kind;
        BoxLength own;
        int first = -1, second = -1;
    };

    friend class MathParser;

    explicit MathLength(std::vector<Node> nodes, int root);

    float resolve(const Node &node, float base) const;

    std::vector<Node> m_Nodes;
    int m_Root;
    uint32_t m_Id;
};

/* The ones of a node of Yoga */
using MathLengths = std::vector<std::shared_ptr<const MathLength>>;

/* How a border, or an outline, is drawn */
enum BoxLine : uint8_t { kSolid_BoxLine, kDashed_BoxLine, kDotted_BoxLine };

inline constexpr BoxLine kSolidLines[4]
    = { kSolid_BoxLine, kSolid_BoxLine, kSolid_BoxLine, kSolid_BoxLine };

/* border-radius : how far each corner is round, across and along. The percentages are the ones of the width and the height of the box */
struct BoxCorners
{
    /* Top left, top right, bottom right, bottom left */
    BoxLength across[4], along[4];

    bool operator==(const BoxCorners &other) const = default;

    bool any() const
    {
        return *this != BoxCorners();
    }

    /* "10px", or "10px 50%" : across, then along */
    void set(int corner, const std::string &radii);

    /* The shape of a box : corners that are too big for it are all made smaller, as CSS says */
    SkRRect of(const SkRect &box) const;

    /* The shape of what is inside the borders of such a box, or inside its paddings too : |insets| in the order top, right, bottom, left */
    static SkRRect Inside(const SkRRect &box, const float insets[4]);
    /* The one around it at this distance (a shadow, an outline), which can be inside */
    static SkRRect Around(const SkRRect &box, float distance);
};

} // namespace Graphics
} // namespace Nidium

#endif
