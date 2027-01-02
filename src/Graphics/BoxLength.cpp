/*
   Copyright 2027 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/BoxLength.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>

#include <yoga/Yoga.h>

namespace Nidium {
namespace Graphics {

// {{{ Values
std::vector<std::string> Parts(const std::string &value, char separator)
{
    std::vector<std::string> parts;
    std::string part;
    int depth  = 0;
    char quote = 0;

    auto end = [&]() {
        const size_t from = part.find_first_not_of(" \t\n"),
                     to   = part.find_last_not_of(" \t\n");

        if (from != std::string::npos) {
            parts.push_back(part.substr(from, to - from + 1));
        }

        part.clear();
    };

    for (size_t i = 0; i < value.size(); i++) {
        const char c = value[i];

        if (quote) {
            part.push_back(c);

            if (c == '\\' && i + 1 < value.size()) {
                part.push_back(value[++i]);
            } else if (c == quote) {
                quote = 0;
            }

            continue;
        }

        if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '(') {
            depth++;
        } else if (c == ')') {
            depth--;
        }

        if (c == separator && depth == 0) {
            end();
        } else {
            part.push_back(c);
        }
    }

    end();

    return parts;
}

bool BoxLength::Parse(const std::string &text, BoxLength *out)
{
    if (text.rfind("calc(", 0) == 0 && text.back() == ')') {
        std::optional<BoxLength> sum;

        MathLength::Parse(text, &sum);

        if (sum) {
            *out = *sum;
        }

        return sum.has_value();
    }

    char *end          = nullptr;
    const float number = strtof(text.c_str(), &end);

    if (end == text.c_str() || !std::isfinite(number)) {
        return false;
    }

    const std::string unit(end);

    if (unit == "%") {
        *out = { 0, number };
    } else if (unit == "px" || (unit.empty() && number == 0)) {
        *out = { number, 0 };
    } else {
        return false;
    }

    return true;
}
// }}}

// {{{ MathLength
/* The numbers of the expressions, and who has each (null : free) */
static std::vector<const MathLength *> &Expressions()
{
    static auto *expressions = new std::vector<const MathLength *>();

    return *expressions;
}

static std::vector<uint32_t> &FreeExpressions()
{
    static auto *expressions = new std::vector<uint32_t>();

    return *expressions;
}

static float ResolveExpression(uint32_t id, float base)
{
    const MathLength *length
        = id < Expressions().size() ? Expressions()[id] : nullptr;

    return length ? length->resolve(base) : YGUndefined;
}

class MathParser
{
public:
    explicit MathParser(const std::string &text) : m_At(text.c_str())
    {
    }

    std::shared_ptr<const MathLength> parse(std::optional<BoxLength> *linear)
    {
        const Operand all = this->sum();

        if (!m_Valid || all.isNumber || *m_At) {
            return nullptr;
        }

        if (m_Nodes[all.node].kind == Node::kLinear) {
            *linear = m_Nodes[all.node].own;
            return nullptr;
        }

        return std::shared_ptr<const MathLength>(
            new MathLength(std::move(m_Nodes), all.node));
    }

private:
    using Node = MathLength::Node;

    struct Operand
    {
        bool isNumber;
        float number;
        int node;
    };

    static constexpr int kDeepest = 64;

    Operand add(Node node)
    {
        m_Nodes.push_back(node);

        return { false, 0, static_cast<int>(m_Nodes.size()) - 1 };
    }

    Operand fail()
    {
        m_Valid = false;

        return { true, 0, -1 };
    }

    void skip()
    {
        while (isspace(static_cast<unsigned char>(*m_At))) {
            m_At++;
        }
    }

    bool take(char c)
    {
        this->skip();

        if (*m_At != c) {
            return false;
        }

        m_At++;

        return true;
    }

    Operand scale(const Operand &value, float by)
    {
        if (value.isNumber) {
            return { true, value.number * by, -1 };
        }

        const Node node = m_Nodes[value.node];

        return node.kind == Node::kLinear
                   ? this->add({ Node::kLinear,
                                 { node.own.px * by, node.own.percent * by } })
                   : this->add({ Node::kScale, { by, 0 }, value.node });
    }

    /* Two values of the same kind : added, or the smallest, or the biggest */
    Operand both(Node::Kind kind, const Operand &one, const Operand &other)
    {
        if (!m_Valid || one.isNumber != other.isNumber) {
            return this->fail();
        }

        auto pick = [kind](float a, float b) {
            return kind == Node::kSum   ? a + b
                   : kind == Node::kMin ? std::min(a, b)
                                        : std::max(a, b);
        };

        if (one.isNumber) {
            return { true, pick(one.number, other.number), -1 };
        }

        const Node first = m_Nodes[one.node], second = m_Nodes[other.node];

        if (first.kind == Node::kLinear && second.kind == Node::kLinear
            && (kind == Node::kSum
                || first.own.percent == second.own.percent)) {
            const float percent = kind == Node::kSum
                                      ? first.own.percent + second.own.percent
                                      : first.own.percent;

            return this->add(
                { Node::kLinear,
                  { pick(first.own.px, second.own.px), percent } });
        }

        return this->add({ kind, {}, one.node, other.node });
    }

    Operand sum()
    {
        Operand all = this->product();

        while (m_Valid) {
            if (this->take('+')) {
                all = this->both(Node::kSum, all, this->product());
            } else if (this->take('-')) {
                all = this->both(Node::kSum, all,
                                 this->scale(this->product(), -1));
            } else {
                break;
            }
        }

        return all;
    }

    Operand product()
    {
        Operand all = this->value();

        while (m_Valid) {
            if (this->take('*')) {
                const Operand other = this->value();

                if (!all.isNumber && !other.isNumber) {
                    return this->fail();
                }

                all = all.isNumber ? this->scale(other, all.number)
                                   : this->scale(all, other.number);
            } else if (this->take('/')) {
                const Operand other = this->value();

                if (!other.isNumber || other.number == 0) {
                    return this->fail();
                }

                all = this->scale(all, 1 / other.number);
            } else {
                break;
            }
        }

        return all;
    }

    Operand value()
    {
        this->skip();

        if (!m_Valid || m_Depth >= kDeepest) {
            return this->fail();
        }

        if (*m_At == '(') {
            return this->inside("calc");
        }

        if (isalpha(static_cast<unsigned char>(*m_At))) {
            const char *from = m_At;

            while (isalpha(static_cast<unsigned char>(*m_At)) || *m_At == '-') {
                m_At++;
            }

            return this->inside(std::string(from, m_At - from));
        }

        char *end          = nullptr;
        const float number = strtof(m_At, &end);

        if (end == m_At || !std::isfinite(number)) {
            return this->fail();
        }

        m_At = end;

        if (*m_At == '%') {
            m_At++;

            return this->add({ Node::kLinear, { 0, number } });
        }

        if (m_At[0] == 'p' && m_At[1] == 'x') {
            m_At += 2;

            return this->add({ Node::kLinear, { number, 0 } });
        }

        return isalpha(static_cast<unsigned char>(*m_At))
                   ? this->fail()
                   : Operand{ true, number, -1 };
    }

    /* The arguments of a function, and what it gives */
    Operand inside(const std::string &name)
    {
        std::vector<std::optional<Operand>> args;

        if (!this->take('(')) {
            return this->fail();
        }

        m_Depth++;

        do {
            this->skip();

            if (name == "clamp" && strncmp(m_At, "none", 4) == 0) {
                m_At += 4;
                args.push_back(std::nullopt);
            } else {
                args.push_back(this->sum());
            }
        } while (m_Valid && this->take(','));

        m_Depth--;

        if (!m_Valid || !this->take(')')) {
            return this->fail();
        }

        if (name == "min" || name == "max") {
            Operand all = *args[0];

            for (size_t i = 1; i < args.size(); i++) {
                all = this->both(name == "min" ? Node::kMin : Node::kMax, all,
                                 *args[i]);
            }

            return all;
        }

        if (name == "clamp" && args.size() == 3 && args[1]) {
            /* The least wins over the most */
            Operand all = args[2] ? this->both(Node::kMin, *args[1], *args[2])
                                  : *args[1];

            return args[0] ? this->both(Node::kMax, *args[0], all) : all;
        }

        return name == "calc" && args.size() == 1 ? *args[0] : this->fail();
    }

    const char *m_At;
    std::vector<Node> m_Nodes;
    int m_Depth  = 0;
    bool m_Valid = true;
};

std::shared_ptr<const MathLength> MathLength::Parse(
    const std::string &text,
    std::optional<BoxLength> *linear)
{
    return MathParser(text).parse(linear);
}

MathLength::MathLength(std::vector<Node> nodes, int root)
    : m_Nodes(std::move(nodes)), m_Root(root)
{
    std::vector<uint32_t> &free = FreeExpressions();

    if (free.empty()) {
        if (Expressions().empty()) {
            YGSetCalcExpressionFunc(ResolveExpression);
        }

        m_Id = static_cast<uint32_t>(Expressions().size());
        Expressions().push_back(this);
    } else {
        m_Id = free.back();
        free.pop_back();
        Expressions()[m_Id] = this;
    }
}

MathLength::~MathLength()
{
    Expressions()[m_Id] = nullptr;
    FreeExpressions().push_back(m_Id);
}

float MathLength::resolve(float base) const
{
    return std::isnan(base) ? base : this->resolve(m_Nodes[m_Root], base);
}

float MathLength::resolve(const Node &node, float base) const
{
    switch (node.kind) {
        case Node::kLinear:
            return node.own.resolve(base);
        case Node::kScale:
            return node.own.px * this->resolve(m_Nodes[node.first], base);
        default:
            break;
    }

    const float first  = this->resolve(m_Nodes[node.first], base),
                second = this->resolve(m_Nodes[node.second], base);

    return node.kind == Node::kSum   ? first + second
           : node.kind == Node::kMin ? std::min(first, second)
                                     : std::max(first, second);
}
// }}}

// {{{ BoxCorners
void BoxCorners::set(int corner, const std::string &radii)
{
    const std::vector<std::string> both = Parts(radii, ' ');
    BoxLength length;

    if (both.empty() || !BoxLength::Parse(both[0], &length)) {
        across[corner] = along[corner] = BoxLength();
        return;
    }

    across[corner] = along[corner] = length;

    if (both.size() > 1 && BoxLength::Parse(both[1], &length)) {
        along[corner] = length;
    }
}

SkRRect BoxCorners::of(const SkRect &box) const
{
    if (!this->any() || box.isEmpty()) {
        return SkRRect::MakeRect(box);
    }

    SkVector radii[4];

    for (int i = 0; i < 4; i++) {
        radii[i] = { std::max(across[i].resolve(box.width()), 0.f),
                     std::max(along[i].resolve(box.height()), 0.f) };
    }

    SkRRect rounded;

    rounded.setRectRadii(box, radii);

    return rounded;
}

/* A rounded rectangle whose sides are moved by |by| (top, right, bottom, left), outwards */
static SkRRect Moved(const SkRRect &from, const float by[4])
{
    const SkRect &box = from.rect();
    /* Nothing is left : where its left and its top side are */
    const SkRect moved
        = SkRect::MakeLTRB(box.fLeft - by[3], box.fTop - by[0],
                           std::max(box.fRight + by[1], box.fLeft - by[3]),
                           std::max(box.fBottom + by[2], box.fTop - by[0]));

    if (from.isRect() || moved.isEmpty()) {
        return SkRRect::MakeRect(moved);
    }

    const SkVector sides[4] = {
        { by[3], by[0] }, { by[1], by[0] }, { by[1], by[2] }, { by[3], by[2] }
    };
    SkVector radii[4];

    for (int i = 0; i < 4; i++) {
        const SkVector own = from.radii(static_cast<SkRRect::Corner>(i));

        /* A square corner stays one */
        radii[i]
            = own.fX <= 0 || own.fY <= 0 ? SkVector{ 0, 0 } : own + sides[i];

        if (radii[i].fX <= 0 || radii[i].fY <= 0) {
            radii[i] = { 0, 0 };
        }
    }

    SkRRect rounded;

    rounded.setRectRadii(moved, radii);

    return rounded;
}

SkRRect BoxCorners::Inside(const SkRRect &box, const float insets[4])
{
    const float by[4] = { -insets[0], -insets[1], -insets[2], -insets[3] };

    return Moved(box, by);
}

SkRRect BoxCorners::Around(const SkRRect &box, float distance)
{
    const float by[4] = { distance, distance, distance, distance };

    return Moved(box, by);
}
// }}}

} // namespace Graphics
} // namespace Nidium
