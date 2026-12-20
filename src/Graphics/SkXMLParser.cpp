/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    The XML parser of skia (what SkDOM, and so the svg module, reads a
    document with), on rapidxml : the one of skia is on expat, which nidium
    doesn't have. cmake/skia builds src/xml without its SkXMLParser.cpp.
*/
#include "src/xml/SkXMLParser.h"

#include <string>
#include <vector>

#include <rapidxml.hpp>

#include "include/core/SkStream.h"
#include "include/core/SkString.h"

// {{{ SkXMLParserError
SkXMLParserError::SkXMLParserError()
    : fCode(kNoError), fLineNumber(-1), fNativeCode(-1)
{
    reset();
}

SkXMLParserError::~SkXMLParserError()
{
}

void SkXMLParserError::getErrorString(SkString *str) const
{
    static const char *const kMessages[] = { "",
                                             "empty or missing file ",
                                             "unknown element ",
                                             "unknown attribute name ",
                                             "error in attribute value ",
                                             "duplicate ID ",
                                             "unknown error " };

    SkASSERT(str);

    if (fCode != kNoError
        && static_cast<size_t>(fCode)
               < sizeof(kMessages) / sizeof(kMessages[0])) {
        str->set(kMessages[fCode]);
    } else {
        str->reset();
    }

    if (fNoun.size() > 0) {
        str->append(fNoun.c_str());
    }
}

void SkXMLParserError::reset()
{
    fCode       = kNoError;
    fLineNumber = -1;
    fNativeCode = -1;
}
// }}}

// {{{ SkXMLParser
SkXMLParser::SkXMLParser(SkXMLParserError *parserError)
    : fParser(nullptr), fError(parserError)
{
}

SkXMLParser::~SkXMLParser()
{
}

/* An element, its attributes, then what it has, in the order of the document */
static void Walk(SkXMLParser *parser, const rapidxml::xml_node<> *node)
{
    parser->startElement(node->name());

    for (const rapidxml::xml_attribute<> *attr = node->first_attribute(); attr;
         attr                                  = attr->next_attribute()) {
        parser->addAttribute(attr->name(), attr->value());
    }

    for (const rapidxml::xml_node<> *child = node->first_node(); child;
         child                             = child->next_sibling()) {
        switch (child->type()) {
            case rapidxml::node_element:
                Walk(parser, child);
                break;
            case rapidxml::node_data:
            case rapidxml::node_cdata:
                if (child->value_size() > 0) {
                    parser->text(child->value(),
                                 static_cast<int>(child->value_size()));
                }
                break;
            default:
                break;
        }
    }

    parser->endElement(node->name());
}

bool SkXMLParser::parse(const char doc[], size_t len)
{
    /* rapidxml reads a string it can write in, that ends with a zero */
    std::vector<char> text(doc, doc + len);
    rapidxml::xml_document<> document;

    text.push_back('\0');

    try {
        document.parse<0>(text.data());
    } catch (rapidxml::parse_error &err) {
        if (fError) {
            fError->fCode = SkXMLParserError::kUnknownError;
            fError->setNoun(err.what());
        }

        return false;
    }

    const rapidxml::xml_node<> *root = document.first_node();

    while (root && root->type() != rapidxml::node_element) {
        root = root->next_sibling();
    }

    if (!root) {
        if (fError) {
            fError->fCode = SkXMLParserError::kEmptyFile;
        }

        return false;
    }

    Walk(this, root);

    return true;
}

bool SkXMLParser::parse(SkStream &docStream)
{
    std::string text;
    char buffer[4096];
    size_t got;

    while ((got = docStream.read(buffer, sizeof(buffer))) > 0) {
        text.append(buffer, got);
    }

    return this->parse(text.data(), text.size());
}

void SkXMLParser::GetNativeErrorString(int error, SkString *str)
{
}

bool SkXMLParser::startElement(const char elem[])
{
    return this->onStartElement(elem);
}

bool SkXMLParser::addAttribute(const char name[], const char value[])
{
    return this->onAddAttribute(name, value);
}

bool SkXMLParser::endElement(const char elem[])
{
    return this->onEndElement(elem);
}

bool SkXMLParser::text(const char text[], int len)
{
    return this->onText(text, len);
}

bool SkXMLParser::onStartElement(const char elem[])
{
    return false;
}

bool SkXMLParser::onAddAttribute(const char name[], const char value[])
{
    return false;
}

bool SkXMLParser::onEndElement(const char elem[])
{
    return false;
}

bool SkXMLParser::onText(const char text[], int len)
{
    return false;
}
// }}}
