/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Style/Selector.h"

#include <mutex>
#include <shared_mutex>
#include <algorithm>
#include <cstdlib>
#include <unordered_set>

namespace Nidium {
namespace Style {

namespace {

bool IsSpace(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f';
}

char LowerChar(char c)
{
    return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
}

std::string LowerText(std::string_view text)
{
    std::string lower(text);

    for (char &c : lower) {
        c = LowerChar(c);
    }

    return lower;
}

bool IsHex(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

void AppendUTF8(std::string *out, uint32_t cp)
{
    if (cp < 0x80) {
        out->push_back(static_cast<char>(cp));
    } else if (cp < 0x800) {
        out->push_back(static_cast<char>(0xC0 | (cp >> 6)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else if (cp < 0x10000) {
        out->push_back(static_cast<char>(0xE0 | (cp >> 12)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    } else {
        out->push_back(static_cast<char>(0xF0 | (cp >> 18)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
        out->push_back(static_cast<char>(0x80 | (cp & 0x3F)));
    }
}

/* Shared by every thread : read under its lock */
struct Insensitive
{
    std::shared_mutex lock;
    std::unordered_set<Atom> names;
};

Insensitive &InsensitiveAttributes()
{
    static Insensitive *insensitive = new Insensitive();

    return *insensitive;
}

bool IsInsensitiveAttribute(Atom name)
{
    Insensitive &insensitive = InsensitiveAttributes();
    std::shared_lock<std::shared_mutex> guard(insensitive.lock);

    return insensitive.names.count(name) > 0;
}

} // namespace

// {{{ Parsing
class SelectorParser
{
public:
    explicit SelectorParser(std::string_view text) : m_Text(text)
    {
    }

    std::string m_Error;

    bool atEnd() const
    {
        return m_At >= m_Text.size();
    }

    /*
        A list of selectors, up to the end or to the ")" that closes what it's in. |forgiving| :
        one that isn't a selector is left out (":is()" and ":where()").
    */
    std::shared_ptr<Selector> list(bool relative, bool forgiving)
    {
        auto selector = std::make_shared<Selector>();

        for (;;) {
            this->skipSpace();

            Complex complex;

            if (this->complex(&complex, relative)) {
                selector->m_List.push_back(std::move(complex));
            } else if (forgiving) {
                m_Error.clear();
                this->skipToDelimiter();
            } else {
                return nullptr;
            }

            this->skipSpace();

            if (this->peek() != ',') {
                break;
            }

            m_At++;
        }

        if (selector->m_List.empty() && !forgiving) {
            this->fail("a selector is expected");
            return nullptr;
        }

        return selector;
    }

private:
    std::string_view m_Text;
    size_t m_At = 0;

    bool fail(const char *why)
    {
        if (m_Error.empty()) {
            m_Error = why;
        }

        return false;
    }

    char peek(size_t ahead = 0) const
    {
        return m_At + ahead < m_Text.size() ? m_Text[m_At + ahead] : '\0';
    }

    /* Spaces and comments. Returns true when there was a space */
    bool skipSpace()
    {
        bool space = false;

        for (;;) {
            if (IsSpace(this->peek())) {
                space = true;
                m_At++;
            } else if (this->peek() == '/' && this->peek(1) == '*') {
                size_t end = m_Text.find("*/", m_At + 2);

                m_At = end == std::string_view::npos ? m_Text.size() : end + 2;
            } else {
                return space;
            }
        }
    }

    /* To the "," that ends what isn't a selector, or to the ")" that closes the list */
    void skipToDelimiter()
    {
        int depth = 0;

        for (; !this->atEnd(); m_At++) {
            char c = this->peek();

            if (c == '"' || c == '\'') {
                std::string ignored;

                this->string(&ignored);
                m_At--;
            } else if (c == '\\') {
                m_At++;
            } else if (c == '(' || c == '[') {
                depth++;
            } else if (c == ')' || c == ']') {
                if (depth == 0) {
                    return;
                }

                depth--;
            } else if (c == ',' && depth == 0) {
                return;
            }
        }
    }

    static bool IsNameStart(char c)
    {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'
               || static_cast<unsigned char>(c) >= 0x80;
    }

    static bool IsName(char c)
    {
        return IsNameStart(c) || (c >= '0' && c <= '9') || c == '-';
    }

    bool startsIdent() const
    {
        char c = this->peek();

        if (c == '-') {
            char next = this->peek(1);

            return next == '-' || IsNameStart(next) || (next == '\\' && this->peek(2) != '\n');
        }

        return IsNameStart(c) || (c == '\\' && this->peek(1) != '\n' && m_At + 1 < m_Text.size());
    }

    /* After a backslash */
    bool escape(std::string *out)
    {
        m_At++;

        if (this->atEnd() || this->peek() == '\n') {
            return false;
        }

        if (!IsHex(this->peek())) {
            out->push_back(this->peek());
            m_At++;
            return true;
        }

        uint32_t cp = 0;

        for (int i = 0; i < 6 && IsHex(this->peek()); i++, m_At++) {
            char c = LowerChar(this->peek());

            cp = cp * 16 + (c >= 'a' ? c - 'a' + 10 : c - '0');
        }

        if (IsSpace(this->peek())) {
            m_At++;
        }

        if (cp == 0 || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
            cp = 0xFFFD;
        }

        AppendUTF8(out, cp);

        return true;
    }

    bool ident(std::string *out)
    {
        if (!this->startsIdent()) {
            return false;
        }

        out->clear();

        for (;;) {
            char c = this->peek();

            if (c == '\\') {
                if (!this->escape(out)) {
                    return false;
                }
            } else if (!this->atEnd() && IsName(c)) {
                out->push_back(c);
                m_At++;
            } else {
                break;
            }
        }

        return !out->empty();
    }

    bool string(std::string *out)
    {
        char quote = this->peek();

        m_At++;
        out->clear();

        while (!this->atEnd()) {
            char c = this->peek();

            if (c == quote) {
                m_At++;
                return true;
            }

            if (c == '\n') {
                return false;
            }

            if (c == '\\') {
                if (this->peek(1) == '\n') {
                    m_At += 2;
                } else if (m_At + 1 >= m_Text.size()) {
                    m_At++;
                } else if (!this->escape(out)) {
                    return false;
                }
            } else {
                out->push_back(c);
                m_At++;
            }
        }

        /* Not closed : it ends with the text */
        return true;
    }

    bool complex(Complex *out, bool relative)
    {
        Combinator pending = Combinator::kNone;

        this->skipSpace();

        if (relative) {
            /* What it's relative to comes first : the scope, which nothing else says */
            Compound scope;
            Simple simple;

            simple.kind   = Simple::kPseudo;
            simple.pseudo = Simple::kScope;
            scope.simples.push_back(simple);
            out->compounds.push_back(std::move(scope));

            pending = Combinator::kDescendant;

            if (this->combinator(&pending)) {
                this->skipSpace();
            }
        }

        for (;;) {
            Compound compound;

            compound.combinator = pending;

            if (!this->compound(&compound, out)) {
                return false;
            }

            out->compounds.push_back(std::move(compound));

            bool space = this->skipSpace();
            char c     = this->peek();

            if (this->combinator(&pending)) {
                this->skipSpace();
            } else if (space && c != ',' && c != ')' && !this->atEnd()) {
                pending = Combinator::kDescendant;
            } else {
                break;
            }

            if (out->pseudoElement) {
                return this->fail("nothing comes after a pseudo-element");
            }
        }

        uint32_t a = 0, b = 0, c = out->pseudoElement ? 1 : 0;

        for (const Compound &compound : out->compounds) {
            for (const Simple &simple : compound.simples) {
                this->count(simple, &a, &b, &c);
            }
        }

        out->specificity = Selector::Specificity(a, b, c);

        return true;
    }

    bool combinator(Combinator *out)
    {
        switch (this->peek()) {
            case '>': *out = Combinator::kChild; break;
            case '+': *out = Combinator::kNext; break;
            case '~': *out = Combinator::kSubsequent; break;
            default: return false;
        }

        m_At++;

        return true;
    }

    static void most(const std::shared_ptr<const Selector> &list, uint32_t *a, uint32_t *b, uint32_t *c)
    {
        uint32_t best = 0;

        if (list) {
            for (const Complex &complex : list->list()) {
                best = std::max(best, complex.specificity);
            }
        }

        *a += best >> 20;
        *b += (best >> 10) & 1023;
        *c += best & 1023;
    }

    void count(const Simple &simple, uint32_t *a, uint32_t *b, uint32_t *c)
    {
        switch (simple.kind) {
            case Simple::kId: (*a)++; break;
            case Simple::kClass:
            case Simple::kAttribute: (*b)++; break;
            case Simple::kType: (*c)++; break;
            case Simple::kUniversal: break;
            case Simple::kPseudo:
                switch (simple.pseudo) {
                    case Simple::kWhere: break;
                    case Simple::kIs:
                    case Simple::kNot:
                    case Simple::kHas: most(simple.list, a, b, c); break;
                    case Simple::kNthChild:
                    case Simple::kNthLastChild:
                        (*b)++;
                        most(simple.list, a, b, c);
                        break;
                    case Simple::kScope:
                        /* The one a relative selector starts with wasn't written */
                        if (simple.name) {
                            (*b)++;
                        }
                        break;
                    default: (*b)++; break;
                }
                break;
        }
    }

    bool compound(Compound *out, Complex *complex)
    {
        size_t count = 0;

        /* A namespace : any ("*|") or none ("|"), the only ones that need no declaration */
        if (this->peek() == '*' && this->peek(1) == '|' && this->peek(2) != '=') {
            m_At += 2;
        } else if (this->peek() == '|' && this->peek(1) != '=') {
            m_At++;
        }

        if (this->peek() == '*') {
            m_At++;
            count++;
        } else if (this->startsIdent()) {
            std::string name;

            if (!this->ident(&name)) {
                return this->fail("a name is expected");
            }

            if (this->peek() == '|' && this->peek(1) != '=') {
                return this->fail("a namespace that wasn't declared");
            }

            Simple simple;

            simple.kind  = Simple::kType;
            simple.name  = Intern(name);
            simple.lower = InternLower(name);
            out->simples.push_back(std::move(simple));
            count++;
        }

        while (!complex->pseudoElement) {
            /* A comment is nothing : what follows it is in the same compound */
            while (this->peek() == '/' && this->peek(1) == '*') {
                size_t end = m_Text.find("*/", m_At + 2);

                m_At = end == std::string_view::npos ? m_Text.size() : end + 2;
            }

            char c = this->peek();
            Simple simple;

            if (c == '#' || c == '.') {
                std::string name;

                m_At++;

                if (!this->ident(&name)) {
                    return this->fail(c == '#' ? "an id is expected" : "a class is expected");
                }

                simple.kind = c == '#' ? Simple::kId : Simple::kClass;
                simple.name = Intern(name);
                out->simples.push_back(std::move(simple));
            } else if (c == '[') {
                if (!this->attribute(&simple)) {
                    return false;
                }

                out->simples.push_back(std::move(simple));
            } else if (c == ':') {
                if (!this->pseudo(out, complex)) {
                    return false;
                }
            } else {
                break;
            }

            count++;
        }

        return count > 0 || this->fail("a selector is expected");
    }

    bool attribute(Simple *out)
    {
        std::string name;

        m_At++;
        this->skipSpace();

        if (this->peek() == '*' && this->peek(1) == '|' && this->peek(2) != '=') {
            m_At += 2;
        } else if (this->peek() == '|' && this->peek(1) != '=') {
            m_At++;
        }

        if (!this->ident(&name)) {
            return this->fail("the name of an attribute is expected");
        }

        if (this->peek() == '|' && this->peek(1) != '=') {
            return this->fail("a namespace that wasn't declared");
        }

        out->kind  = Simple::kAttribute;
        out->name  = Intern(name);
        out->lower = InternLower(name);
        this->skipSpace();

        char c = this->peek();

        if (c == ']') {
            m_At++;
            return true;
        }

        if (c == '=') {
            out->op = '=';
            m_At++;
        } else if ((c == '~' || c == '|' || c == '^' || c == '$' || c == '*') && this->peek(1) == '=') {
            out->op = c;
            m_At += 2;
        } else {
            return this->fail("an operator or ] is expected");
        }

        this->skipSpace();

        if (this->peek() == '"' || this->peek() == '\'') {
            if (!this->string(&out->value)) {
                return this->fail("a string that isn't closed");
            }
        } else if (!this->ident(&out->value)) {
            return this->fail("the value of an attribute is expected");
        }

        this->skipSpace();

        char flag = LowerChar(this->peek());

        if ((flag == 'i' || flag == 's') && (IsSpace(this->peek(1)) || this->peek(1) == ']')) {
            out->flag = flag;
            m_At++;
            this->skipSpace();
        }

        if (this->peek() != ']') {
            return this->fail("] is expected");
        }

        m_At++;

        return true;
    }

    bool pseudo(Compound *compound, Complex *complex)
    {
        bool element = false;
        std::string name;

        m_At++;

        if (this->peek() == ':') {
            element = true;
            m_At++;
        }

        if (!this->ident(&name)) {
            return this->fail("the name of a pseudo-class is expected");
        }

        name = LowerText(name);

        bool function = this->peek() == '(';

        /* The ones of CSS 2 can have one colon */
        if (element
            || (!function
                && (name == "before" || name == "after" || name == "first-line" || name == "first-letter"))) {
            if (function) {
                return this->fail("a pseudo-element that is a function");
            }

            complex->pseudoElement = Intern(name);

            return true;
        }

        Simple simple;

        simple.kind = Simple::kPseudo;
        simple.name = Intern(name);

        if (!function) {
            static const struct
            {
                const char *name;
                Simple::Pseudo pseudo;
            } known[] = { { "root", Simple::kRoot },
                          { "empty", Simple::kEmpty },
                          { "first-child", Simple::kFirstChild },
                          { "last-child", Simple::kLastChild },
                          { "only-child", Simple::kOnlyChild },
                          { "first-of-type", Simple::kFirstOfType },
                          { "last-of-type", Simple::kLastOfType },
                          { "only-of-type", Simple::kOnlyOfType },
                          { "scope", Simple::kScope } };

            for (const auto &one : known) {
                if (name == one.name) {
                    simple.pseudo = one.pseudo;
                }
            }

            compound->simples.push_back(std::move(simple));

            return true;
        }

        m_At++;

        if (name == "is" || name == "where" || name == "matches" || name == "-webkit-any" || name == "-moz-any") {
            simple.pseudo = name == "where" ? Simple::kWhere : Simple::kIs;
            simple.list   = this->list(false, true);
        } else if (name == "not" || name == "has") {
            simple.pseudo = name == "not" ? Simple::kNot : Simple::kHas;
            simple.list   = this->list(name == "has", false);

            if (!simple.list) {
                return false;
            }
        } else if (name == "nth-child" || name == "nth-last-child" || name == "nth-of-type"
                   || name == "nth-last-of-type") {
            bool ofType = name == "nth-of-type" || name == "nth-last-of-type";
            bool last   = name == "nth-last-child" || name == "nth-last-of-type";

            simple.pseudo = ofType ? (last ? Simple::kNthLastOfType : Simple::kNthOfType)
                                   : (last ? Simple::kNthLastChild : Simple::kNthChild);

            if (!this->nth(&simple, !ofType)) {
                return false;
            }
        } else {
            /* A state with what it's asked : ":lang(fr)" */
            size_t start = m_At;
            int depth    = 0;

            for (; !this->atEnd(); m_At++) {
                char c = this->peek();

                if (c == '(') {
                    depth++;
                } else if (c == ')') {
                    if (depth == 0) {
                        break;
                    }

                    depth--;
                }
            }

            std::string_view raw = m_Text.substr(start, m_At - start);

            while (!raw.empty() && IsSpace(raw.front())) {
                raw.remove_prefix(1);
            }

            while (!raw.empty() && IsSpace(raw.back())) {
                raw.remove_suffix(1);
            }

            simple.argument.assign(raw);
        }

        this->skipSpace();

        if (this->peek() != ')') {
            return this->fail(") is expected");
        }

        m_At++;
        compound->simples.push_back(std::move(simple));

        return true;
    }

    /* "2n+1", "odd", "-n + 3", "5", then "of a, b" where it can be */
    bool nth(Simple *out, bool selectors)
    {
        std::string text;

        this->skipSpace();

        for (; !this->atEnd() && this->peek() != ')'; m_At++) {
            char c = LowerChar(this->peek());

            /* "of" after a space : what follows is a list of selectors */
            if (c == 'o' && LowerChar(this->peek(1)) == 'f' && IsSpace(this->peek(2)) && m_At > 0
                && IsSpace(m_Text[m_At - 1])) {
                break;
            }

            if (!IsSpace(c)) {
                text.push_back(c);
            }
        }

        if (text == "odd") {
            out->a = 2;
            out->b = 1;
        } else if (text == "even") {
            out->a = 2;
            out->b = 0;
        } else {
            size_t n = text.find('n');
            auto number = [](const std::string &digits, int *value) {
                if (digits.empty()) {
                    return false;
                }

                size_t start = digits[0] == '+' || digits[0] == '-' ? 1 : 0;

                if (start == digits.size()) {
                    return false;
                }

                for (size_t i = start; i < digits.size(); i++) {
                    if (digits[i] < '0' || digits[i] > '9') {
                        return false;
                    }
                }

                /* A number nothing can count up to is as good as the biggest that is kept */
                long long big = 0;

                for (size_t i = start; i < digits.size() && big < 1000000000LL; i++) {
                    big = big * 10 + (digits[i] - '0');
                }

                big    = std::min(big, 1000000000LL);
                *value = static_cast<int>(digits[0] == '-' ? -big : big);

                return true;
            };

            if (n == std::string::npos) {
                if (!number(text, &out->b)) {
                    return this->fail("an+b is expected");
                }
            } else {
                std::string a = text.substr(0, n), b = text.substr(n + 1);

                if (a.empty() || a == "+") {
                    out->a = 1;
                } else if (a == "-") {
                    out->a = -1;
                } else if (!number(a, &out->a)) {
                    return this->fail("an+b is expected");
                }

                if (!b.empty() && ((b[0] != '+' && b[0] != '-') || !number(b, &out->b))) {
                    return this->fail("an+b is expected");
                }
            }
        }

        if (LowerChar(this->peek()) == 'o' && selectors) {
            m_At += 2;
            out->list = this->list(false, false);

            if (!out->list) {
                return false;
            }
        } else if (LowerChar(this->peek()) == 'o') {
            return this->fail("\"of\" isn't for this one");
        }

        return true;
    }
};

std::shared_ptr<const Selector> Selector::Parse(std::string_view text, std::string *error, bool relative)
{
    SelectorParser parser(text);
    std::shared_ptr<Selector> selector = parser.list(relative, false);

    if (selector && !parser.atEnd()) {
        selector.reset();
        parser.m_Error = "something follows the selector";
    }

    if (!selector && error) {
        *error = parser.m_Error.empty() ? "not a selector" : parser.m_Error;
    }

    return selector;
}

uint32_t Selector::Specificity(uint32_t a, uint32_t b, uint32_t c)
{
    return (std::min(a, 1023u) << 20) | (std::min(b, 1023u) << 10) | std::min(c, 1023u);
}

void Selector::SetInsensitiveAttributes(const std::vector<std::string> &names)
{
    Insensitive &insensitive = InsensitiveAttributes();
    std::unordered_set<Atom> set;

    for (const std::string &name : names) {
        set.insert(Intern(name));
    }

    std::unique_lock<std::shared_mutex> guard(insensitive.lock);

    insensitive.names = std::move(set);
}
// }}}

// {{{ Matching
namespace {

bool MatchFrom(const Node *node, const Complex &complex, size_t index, const Selector::Context &context);

bool EqualsFolded(std::string_view a, std::string_view b)
{
    if (a.size() != b.size()) {
        return false;
    }

    for (size_t i = 0; i < a.size(); i++) {
        if (LowerChar(a[i]) != LowerChar(b[i])) {
            return false;
        }
    }

    return true;
}

bool MatchAttribute(const Node *node, const Simple &simple)
{
    Atom name                = node->foldsCase() ? simple.lower : simple.name;
    const std::string *found = node->attribute(name);

    if (!found) {
        return false;
    }

    if (simple.op == 0) {
        return true;
    }

    bool folded = simple.flag == 'i'
                  || (simple.flag == 0 && node->foldsCase() && IsInsensitiveAttribute(name));
    std::string_view value(*found), wanted(simple.value);
    auto same = [folded](std::string_view a, std::string_view b) {
        return folded ? EqualsFolded(a, b) : a == b;
    };

    switch (simple.op) {
        case '=':
            return same(value, wanted);
        case '~': {
            if (wanted.empty() || wanted.find_first_of(" \t\n\r\f") != std::string_view::npos) {
                return false;
            }

            for (size_t at = 0; at < value.size();) {
                while (at < value.size() && IsSpace(value[at])) {
                    at++;
                }

                size_t start = at;

                while (at < value.size() && !IsSpace(value[at])) {
                    at++;
                }

                if (at > start && same(value.substr(start, at - start), wanted)) {
                    return true;
                }
            }

            return false;
        }
        case '|':
            return same(value, wanted)
                   || (value.size() > wanted.size() && value[wanted.size()] == '-'
                       && same(value.substr(0, wanted.size()), wanted));
        case '^':
            return !wanted.empty() && value.size() >= wanted.size() && same(value.substr(0, wanted.size()), wanted);
        case '$':
            return !wanted.empty() && value.size() >= wanted.size()
                   && same(value.substr(value.size() - wanted.size()), wanted);
        case '*':
            if (wanted.empty() || value.size() < wanted.size()) {
                return false;
            }

            for (size_t at = 0; at + wanted.size() <= value.size(); at++) {
                if (same(value.substr(at, wanted.size()), wanted)) {
                    return true;
                }
            }

            return false;
    }

    return false;
}

/* The place of |node| among its siblings, from 1 : the ones of its type, or the ones that match */
int IndexAmong(const Node *node, const Simple &simple, bool fromEnd, bool ofType,
               const Selector::Context &context)
{
    int index = 1;

    for (const Node *at = fromEnd ? node->next() : node->previous(); at; at = fromEnd ? at->next() : at->previous()) {
        if (ofType ? at->sameType(node) : (!simple.list || simple.list->match(at, context) >= 0)) {
            index++;
        }
    }

    return index;
}

bool MatchNth(int index, int a, int b)
{
    if (a == 0) {
        return index == b;
    }

    long long n = (static_cast<long long>(index) - b) / a;

    return n >= 0 && n * a + b == index;
}

bool OnlyOfType(const Node *node, bool before, bool after)
{
    if (before) {
        for (const Node *at = node->previous(); at; at = at->previous()) {
            if (at->sameType(node)) {
                return false;
            }
        }
    }

    if (after) {
        for (const Node *at = node->next(); at; at = at->next()) {
            if (at->sameType(node)) {
                return false;
            }
        }
    }

    return true;
}

bool MatchHas(const Node *node, const Selector &list, const Selector::Context &outer)
{
    Selector::Context context = outer;

    context.scope = node;

    for (const Complex &complex : list.list()) {
        if (complex.compounds.size() < 2) {
            continue;
        }

        Combinator lead = complex.compounds[1].combinator;
        size_t last     = complex.compounds.size() - 1;

        if (lead == Combinator::kDescendant || lead == Combinator::kChild) {
            /* Something it has */
            for (const Node *at = node->first(); at; at = at->following(node)) {
                if (MatchFrom(at, complex, last, context)) {
                    return true;
                }
            }
        } else {
            /* A sibling after it, or something one has */
            for (const Node *sibling = node->next(); sibling; sibling = sibling->next()) {
                for (const Node *at = sibling; at; at = at->following(sibling)) {
                    if (MatchFrom(at, complex, last, context)) {
                        return true;
                    }
                }
            }
        }
    }

    return false;
}

bool MatchSimple(const Node *node, const Simple &simple, const Selector::Context &context)
{
    switch (simple.kind) {
        case Simple::kUniversal:
            return true;
        case Simple::kType:
            return node->name() == (node->foldsCase() ? simple.lower : simple.name);
        case Simple::kId:
            return node->id() == simple.name;
        case Simple::kClass:
            return node->hasClass(simple.name);
        case Simple::kAttribute:
            return MatchAttribute(node, simple);
        case Simple::kPseudo:
            break;
    }

    switch (simple.pseudo) {
        case Simple::kRoot:
            return node->parent() == nullptr;
        case Simple::kEmpty:
            return node->first() == nullptr && !node->hasContent();
        case Simple::kFirstChild:
            return node->parent() && node->previous() == nullptr;
        case Simple::kLastChild:
            return node->parent() && node->next() == nullptr;
        case Simple::kOnlyChild:
            return node->parent() && node->previous() == nullptr && node->next() == nullptr;
        case Simple::kFirstOfType:
            return node->parent() && OnlyOfType(node, true, false);
        case Simple::kLastOfType:
            return node->parent() && OnlyOfType(node, false, true);
        case Simple::kOnlyOfType:
            return node->parent() && OnlyOfType(node, true, true);
        case Simple::kNthChild:
        case Simple::kNthLastChild:
            /* With "of S" the node is one of the ones that are counted */
            if (!node->parent() || (simple.list && simple.list->match(node, context) < 0)) {
                return false;
            }

            return MatchNth(IndexAmong(node, simple, simple.pseudo == Simple::kNthLastChild, false, context),
                            simple.a, simple.b);
        case Simple::kNthOfType:
        case Simple::kNthLastOfType:
            return node->parent()
                   && MatchNth(IndexAmong(node, simple, simple.pseudo == Simple::kNthLastOfType, true, context),
                               simple.a, simple.b);
        case Simple::kIs:
        case Simple::kWhere:
            return simple.list && simple.list->match(node, context) >= 0;
        case Simple::kNot:
            return !simple.list || simple.list->match(node, context) < 0;
        case Simple::kHas:
            return simple.list && MatchHas(node, *simple.list, context);
        case Simple::kScope:
            return context.scope ? node == context.scope : node->parent() == nullptr;
        case Simple::kState: {
            int known = node->state(simple.name);

            if (known >= 0) {
                return known == 1;
            }

            return context.state ? context.state(node, simple.name, simple.argument) : false;
        }
    }

    return false;
}

bool MatchCompound(const Node *node, const Compound &compound, const Selector::Context &context)
{
    for (const Simple &simple : compound.simples) {
        if (!MatchSimple(node, simple, context)) {
            return false;
        }
    }

    return true;
}

/* |node| is the compound |index|, and the ones before it are found where their combinators say */
bool MatchFrom(const Node *node, const Complex &complex, size_t index, const Selector::Context &context)
{
    const Compound &compound = complex.compounds[index];

    if (!MatchCompound(node, compound, context)) {
        return false;
    }

    if (index == 0) {
        return true;
    }

    switch (compound.combinator) {
        case Combinator::kChild:
            return node->parent() && MatchFrom(node->parent(), complex, index - 1, context);
        case Combinator::kDescendant:
            for (const Node *at = node->parent(); at; at = at->parent()) {
                if (MatchFrom(at, complex, index - 1, context)) {
                    return true;
                }
            }

            return false;
        case Combinator::kNext:
            return node->previous() && MatchFrom(node->previous(), complex, index - 1, context);
        case Combinator::kSubsequent:
            for (const Node *at = node->previous(); at; at = at->previous()) {
                if (MatchFrom(at, complex, index - 1, context)) {
                    return true;
                }
            }

            return false;
        case Combinator::kNone:
            break;
    }

    return false;
}

} // namespace

int Selector::match(const Node *node, const Context &context, bool pseudoElements) const
{
    if (!node) {
        return -1;
    }

    for (size_t i = 0; i < m_List.size(); i++) {
        const Complex &complex = m_List[i];

        if (complex.compounds.empty() || (complex.pseudoElement && !pseudoElements)) {
            continue;
        }

        if (MatchFrom(node, complex, complex.compounds.size() - 1, context)) {
            return static_cast<int>(i);
        }
    }

    return -1;
}

bool Selector::matchesAt(size_t index, const Node *node, const Context &context) const
{
    if (!node || index >= m_List.size() || m_List[index].compounds.empty()) {
        return false;
    }

    return MatchFrom(node, m_List[index], m_List[index].compounds.size() - 1, context);
}

const Node *Selector::closest(const Node *node, const Context &context) const
{
    for (; node; node = node->parent()) {
        if (this->match(node, context) >= 0) {
            return node;
        }
    }

    return nullptr;
}

const Node *Selector::first(const Node *root, const Context &context) const
{
    if (!root) {
        return nullptr;
    }

    for (const Node *at = root->first(); at; at = at->following(root)) {
        if (this->match(at, context) >= 0) {
            return at;
        }
    }

    return nullptr;
}

void Selector::all(const Node *root, std::vector<const Node *> &found, const Context &context) const
{
    if (!root) {
        return;
    }

    for (const Node *at = root->first(); at; at = at->following(root)) {
        if (this->match(at, context) >= 0) {
            found.push_back(at);
        }
    }
}
// }}}

} // namespace Style
} // namespace Nidium
