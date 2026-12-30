/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Frontend/NML.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

#include "Binding/JSUtils.h"
#include "Core/Utils.h"

#include "Interface/SystemInterface.h"
#include "Interface/UIInterface.h"

#include "Binding/JSWindow.h"
#include "Binding/JSDocument.h"
#include "Binding/ThreadLocalContext.h"
#include "Core/Port.h"

using Nidium::Core::SharedMessages;
using Nidium::Core::Path;
using Nidium::IO::Stream;
using Nidium::Binding::NidiumJS;
using Nidium::Binding::JSUtils;
using Nidium::Binding::JSWindow;
using Nidium::Binding::JSDocument;
using Nidium::Binding::ClassMapper;
using Nidium::Binding::JSObjectBuilder;
using Nidium::Interface::SystemInterface;

namespace Nidium {
namespace Frontend {

// {{{ NML
static void NML_onAssetsItemRead(Assets::Item *item, void *arg);
static void NML_onAssetsReady(Assets *assets, void *arg);
/*@FIXME:: refractor the constructor, so that m_JSObjectLST get's
 * njs'javascript context*/
NML::NML(ape_global *net)
    : m_Net(net), m_Stream(NULL), m_Njs(NULL), m_Loaded(NULL),
      m_LoadedArg(NULL),
      m_DefaultItemsLoaded(false)
{
    m_Meta.title       = NULL;
    m_Meta.size.width  = 0;
    m_Meta.size.height = 0;
    m_Meta.identifier  = NULL;
    m_Meta.resizable   = false;

    memset(&m_Meta, 0, sizeof(m_Meta));

    m_Meta.buttons.x = -1;
    m_Meta.buttons.y = -1;
}

void NML::setNJS(NidiumJS *js)
{
    m_Njs = js;
    /*
    if (m_JSObjectLST.get()) {
        @FIXME: actually check that it is a context: even better: set the
    context here, and not in
    the constructor
        m_JSObjectLST.remove();
        m_JSObjectLST(js->getJSContext());
    }
    */
}

void NML::loadFile(const char *file, NMLLoadedCallback cb, void *arg)
{
    m_Loaded    = cb;
    m_LoadedArg = arg;

    Path path(file);

    nlogf("NML path : %s", path.path());

    m_Stream = Stream::Create(path);
    if (m_Stream == NULL) {
        Interface::__NidiumUI->applicationFailed("its file can't be opened");
        return;
    }
    /*
        Set the global working directory at the NML location
    */
    Path::CD(path.dir());
    Path::Chroot(path.dir());

    m_Stream->setListener(this);
    m_Stream->getContent();
}

void NML::loadDefaultItems()
{
    if (m_DefaultItemsLoaded) {
        return;
    }

    m_DefaultItemsLoaded = true;

    Assets::Item *preload = new Assets::Item("embed://preload.js",
                                             Assets::Item::ITEM_SCRIPT, m_Net);
    preload->setTagName("__NidiumPreload__");
    /* A module: it imports the DOM (src/Embed/dom) */
    preload->m_IsModule = true;

    if (!m_Assets->addToPendingList(preload)) {
        delete preload;
    }
}

/* The codes of nidium_xml_ret_t, in the words of whoever wrote the file */
static const char *NMLErrorString(NML::nidium_xml_ret_t ret)
{
    switch (ret) {
        case NML::NIDIUM_XML_ERR_VIEWPORT_SIZE:
            return "<viewport> is not a size (WIDTHxHEIGHT)";
        case NML::NIDIUM_XML_ERR_IDENTIFIER_TOOLONG:
            return "<identifier> is too long";
        case NML::NIDIUM_XML_ERR_META_MISSING:
            return "<meta> is missing";
        case NML::NIDIUM_XML_ERR_META_MULTIPLE:
            return "there is more than one <meta>";
        default:
            return "unknown error";
    }
}

bool callNMLCallback(NML *instance, NML::tag_callback cbk, rapidxml::xml_node<> *node)
{
    NML::nidium_xml_ret_t ret;

    if ((ret = (instance->*cbk)(*node)) != NML::NIDIUM_XML_OK) {
        char err[512];

        /* Which tag, and what about it : it was "NML ERROR" and a number until 2026-12-30 */
        snprintf(err, sizeof(err), "NML error in <%.*s> : %s",
                 (int)node->name_size(), node->name(), NMLErrorString(ret));

        SystemInterface::GetInstance()->alert(err,
                                              SystemInterface::ALERT_CRITIC);
        return false;
    }

    return true;
}

/*
    The ends of lines of XML : a parser gives "\n" for "\r\n" and for a "\r"
    alone, whatever the file has (XML 1.0, 2.11). rapidxml doesn't : the text
    of a file written on Windows had "\r\n" (the value of a <textarea>, whose
    offsets were off by one per line) until 2026-12-20. In place, as the
    parser works, and before it :
    the lines of a parse error are counted the same way.
*/
static void NormalizeLineEnds(char *text)
{
    char *out = text ? strchr(text, '\r') : nullptr;

    if (!out) {
        return;
    }

    for (const char *in = out; *in; in++) {
        if (*in == '\r') {
            *out++ = '\n';

            if (in[1] == '\n') {
                in++;
            }
        } else {
            *out++ = *in;
        }
    }

    *out = '\0';
}

static int findLine(const char *str, const char *originalStr, const char *chr)
{
    int line = 1;
    int i = 0;
    int pos = chr - str;
    while(originalStr[i] && i < pos) {
        if (originalStr[i] == '\n') line++;
        i++;
    }

    return line;
}

bool NML::loadData(char *data, size_t len, rapidxml::xml_document<> &doc)
{
    using namespace rapidxml;

    if (len == 0 || data == NULL) {
        SystemInterface::GetInstance()->alert("NML error : empty file",
                                              SystemInterface::ALERT_CRITIC);
        return false;
    }

    NormalizeLineEnds(data);

    char *originalStr = strdup(data);
    Core::PtrAutoDelete<char *> _str(originalStr, free);
    try {
        doc.parse<0>(data);
    } catch (rapidxml::parse_error &err) {
        char cerr[2048];
        int line = findLine(data, originalStr, err.where<char>());
        sprintf(cerr, "NML parse error at line %d %s\n", line, err.what());
        //sprintf(cerr, "NML error : %s", err.what());
        SystemInterface::GetInstance()->alert(cerr,
                                              SystemInterface::ALERT_CRITIC);
        return false;
    }

    xml_node<> *node = doc.first_node("application");
    if (node == NULL) {
        SystemInterface::GetInstance()->alert("<application> node not found",
                                              SystemInterface::ALERT_CRITIC);
        return false;
    }

    for (xml_attribute<> *attr = node->first_attribute();
         attr != NULL; attr = attr->next_attribute()) {

        m_AppAttr.push_back({attr->name(), attr->value()});
    }

    for (xml_node<> *child = node->first_node(); child != NULL;
         child = child->next_sibling()) {
        bool processed = false;

        for (int i = 0; m_NmlTags[i].str; i++) {
            /*
                The whole name has to match, not just its start : only as many characters as the
                child's name has were compared, so <a> was taken for <assets> and the scripts in
                it ran, <m> for <meta> (2026-12-30). What matches nothing is read as markup, by
                the last entry of the table, which has no name and is reached through `processed`.
            */
            if (strlen(m_NmlTags[i].str) == child->name_size()
                && !strncasecmp(m_NmlTags[i].str, child->name(),
                                child->name_size())) {
                if (callNMLCallback(this, m_NmlTags[i].cb, child)) {
                    processed = true;
                    break;
                } else {
                    return false;
                }
            }
        }

        if (!processed) {
            /*
                Everything that isn't <assets> nor <meta> is read as markup, so a <script> put
                next to them is an element of the layout and never runs : the scripts of an
                application are the ones in <assets>. nidium took them anywhere until 2017, and
                such a file still loads whole and shows its window, which leaves nothing to see
                but an application that does nothing -- hence this line (2026-12-30). A <script>
                deeper in the layout isn't looked for : only the one written where <assets> goes.
            */
            if (child->name_size() == 6
                && strncasecmp(child->name(), "script", 6) == 0) {

                ndm_logf(NDM_LOG_ERROR, "NML",
                         "<script> at line %d is ignored: the scripts of an "
                         "application go in <assets>",
                         findLine(data, originalStr, child->name()));
            }

            if (!callNMLCallback(this, m_NmlTags[2].cb, child)) {
                return false;
            }
        }
    }

    if (!m_Meta.loaded) {
        SystemInterface::GetInstance()->alert(
            "<meta> tag is missing in the NML file",
            SystemInterface::ALERT_CRITIC);
        return false;
    }

    m_Assets->endListUpdate(m_Net);

    return true;
}

v8::Local<v8::Object> NML::BuildLST(v8::Isolate *cx, char *str)
{
    using namespace rapidxml;

    NormalizeLineEnds(str);

    char *originalStr = strdup(str);

    Core::PtrAutoDelete<char *> _str(originalStr, free);

    rapidxml::xml_document<> doc;

    try {
        doc.parse<0>(str);
    } catch (rapidxml::parse_error &err) {
        int line = findLine(str, originalStr, err.where<char>());
        printf("NML parse error at line %d %s\n", line, err.what());
        return {};
    }

    return BuildLSTFromNode(cx, doc);
}

v8::Local<v8::Object> NML::BuildLSTFromNode(v8::Isolate *cx, rapidxml::xml_node<> &node)
{
#define NODE_PROP(where, name, val)         \
    JSUtils::DefineProperty(cx, where, name, val, \
                      JSPROP_PERMANENT | JSPROP_READONLY | JSPROP_ENUMERATE)

#define NODE_STR(data, len)         \
    JSUtils::NewStringWithEncoding( \
        cx, static_cast<const char *>(data), len, "utf8")

    using namespace rapidxml;

    v8::Local<v8::Object> input = JSUtils::NewArray(cx, 0);

    uint32_t idx = 0;
    for (xml_node<> *child = node.first_node(); child != NULL;
         child = child->next_sibling()) {
        v8::Local<v8::Object> obj = JSUtils::NewObject(cx);
        bool skip = false;

        switch (child->type()) {
            case node_data:
            case node_cdata: {
                v8::Local<v8::String> typeStr = NODE_STR("textNode", 8);
                v8::Local<v8::String> childStr = NODE_STR(child->value(), child->value_size());
                NODE_PROP(obj, "type", typeStr);
                NODE_PROP(obj, "text", childStr);
            } break;
            case node_element: {
                v8::Local<v8::String> typeStr = NODE_STR(child->name(), child->name_size());
                NODE_PROP(obj, "type", typeStr);

                v8::Local<v8::Object> obj_attr = JSUtils::NewObject(cx);
                NODE_PROP(obj, "attributes", obj_attr);
                for (xml_attribute<> *attr = child->first_attribute();
                     attr != NULL; attr = attr->next_attribute()) {
                    v8::Local<v8::String> str = NODE_STR(attr->value(), attr->value_size());
                    NODE_PROP(obj_attr, attr->name(), str);
                }

                v8::Local<v8::Object> objChildren = BuildLSTFromNode(cx, *child);
                NODE_PROP(obj, "children", objChildren);
            } break;
            default:
                skip = true;
                break;
        }

        if (skip) {
            continue;
        }
        /* push to input array */
        JSUtils::SetElement(cx, input, idx++, obj);
    }
    return input;
#undef NODE_PROP
}

/*
    <canvas>
        <next></next>
    </canvas>
    <foo></foo>
*/
v8::Local<v8::Object> NML::buildLST(rapidxml::xml_node<> &node)
{
    return BuildLSTFromNode(m_Njs->m_Cx, node);
}

static int delete_stream(void *arg)
{
    Stream *stream = static_cast<Stream *>(arg);

    delete stream;

    return 0;
}

void NML::onMessage(const SharedMessages::Message &msg)
{
    switch (msg.event()) {
        case Stream::kEvents_ReadBuffer: {
            buffer *buf = static_cast<buffer *>(msg.m_Args[0].toPtr());

            /*
                Some stream can have dynamic path (e.g http 301 or 302).
                We make sure to update the root path in that case
            */
            const char *streamPath = m_Stream->getPath();

            if (streamPath != NULL) {
                Path path(streamPath);
                Path::CD(path.dir());
                Path::Chroot(path.dir());
            }

            this->onGetContent((const char *)buf->data, buf->used);
            break;
        }
        case Stream::kEvents_Error: {
            Interface::__NidiumUI->applicationFailed("its file can't be read");
            break;
        }
        default:
            break;
    }
}

void NML::onGetContent(const char *data, size_t len)
{
    rapidxml::xml_document<> doc;

    char *data_nullterminated;
    bool needRelease = false;

    if (data[len] != '\0') {
        data_nullterminated = static_cast<char *>(malloc(len + 1));

        /*
            Nothing of the file can be read without it, so this ends the application the
            way a file that isn't NML does, a few lines down. Nothing is torn down here:
            `applicationFailed()` reaches `Core::Utils::Exit(1)`, which is `[[noreturn]]`,
            so the stream and the assets of the lines after it are never reached -- the
            `return` is there because `applicationFailed()` is virtual and its signature
            doesn't say so.
        */
        if (data_nullterminated == NULL) {
            Interface::__NidiumUI->applicationFailed(
                "there is no memory for its file");
            return;
        }

        memcpy(data_nullterminated, data, len);
        data_nullterminated[len] = '\0';
        needRelease              = true;
    } else {
        // TODO: new style cast
        data_nullterminated = (char *)(data);
    }

    m_Assets = new Assets(NML_onAssetsItemRead, NML_onAssetsReady, this);

    bool ret = this->loadData(data_nullterminated, len, doc);

    this->loadDefaultItems();

    m_Assets->endListUpdate(m_Net);

    if (ret) {
        if (m_LST) {
            m_JSObjectLST.set(m_Njs->getJSContext(), this->buildLST(*m_LST));
        }
    } else {
        /* Not a valid NML (what is wrong was written on the console) */
        Interface::__NidiumUI->applicationFailed("its file isn't a valid NML");
    }

    /* Invalidate LST node since memory pool is free'd */
    m_LST = NULL;
    /* Stream has ended */
    ape_global *ape = m_Net;
    timer_dispatch_async(delete_stream, m_Stream);
    m_Stream = NULL;

    if (needRelease) {
        free(data_nullterminated);
    }
}

NML::~NML()
{
    m_JSObjectLST.reset();

    if (m_Stream) {
        delete m_Stream;
    }

    if (m_Assets) {
        delete m_Assets;
    }

    if (m_Meta.title) {
        free(m_Meta.title);
    }

    Path::CD(NULL);
    Path::Chroot(NULL);
}
// }}}

// {{{ Assets
void NML::onAssetsItemReady(Assets::Item *item)
{
    NMLTag tag;
    memset(&tag, 0, sizeof(NMLTag));
    size_t len = 0;

    const unsigned char *data = item->get(&len);

    tag.tag              = item->getTagName();
    tag.id               = item->getName();
    tag.content.data     = data;
    tag.content.len      = len;
    tag.content.isBinary = false;

    if (data != NULL) {

        switch (item->m_FileType) {
            case Assets::Item::ITEM_SCRIPT: {
                const bool preload
                    = strcmp(item->getTagName(), "__NidiumPreload__") == 0;

                if (item->m_IsModule && !preload) {
                    m_DeferredModules.push_back({ std::string((const char *)data, len),
                                                  item->getName(),
                                                  item->m_IsInline });
                } else if (item->m_IsModule) {
                    m_Njs->LoadModuleContent((char *)data, len, item->getName(),
                                             item->m_IsInline);
                } else {
                    m_Njs->LoadScriptContent((char *)data, len,
                                             item->getName());
                }

                if (preload) {
                    v8::Isolate *cx = m_Njs->getJSContext();
                    v8::Local<v8::Object> gbl = cx->GetCurrentContext()->Global();
                    v8::Local<v8::Value> args[2];
                    JSObjectBuilder obj(cx);
                    v8::Local<v8::Value> rval;

                    args[0] = JSUtils::ObjectOrNullValue(cx, obj.obj());

                    for (auto &it : m_AppAttr) {
                        obj.set(it.first.c_str(), it.second.c_str());
                    }

                    args[1] = JSUtils::ObjectOrNullValue(cx, m_JSObjectLST);

                    JSUtils::CallFunctionName(cx, gbl, "__nidiumPreload", args,
                                        &rval);
                }

                break;
            }
            default:
                break;
        }
    }
    /* TODO: allow the callback to change content ? */

    JSWindow::GetObject(m_Njs)->assetReady(tag);
}

static void NML_onAssetsItemRead(Assets::Item *item, void *arg)
{
    class NML *nml = static_cast<class NML *>(arg);

    nml->onAssetsItemReady(item);
}

void NML::onAssetsBlockReady(Assets *asset)
{
    v8::Local<v8::Object> lstObj = m_JSObjectLST;
    JSWindow *window = JSWindow::GetObject(m_Njs);

    /* The layout is made */
    window->onReady(lstObj);

    /*
        Then the module scripts run, in order. The ones that import over HTTP
        or wait (top-level await) end later: nothing waits for them.
    */
    std::vector<DeferredModule> modules;
    modules.swap(m_DeferredModules);

    for (DeferredModule &module : modules) {
        m_Njs->LoadModuleContent(module.source.data(), module.source.size(),
                                 module.name.c_str(), module.isInline);
    }

    window->onLoaded();
}

static void NML_onAssetsReady(Assets *assets, void *arg)
{
    class NML *nml = static_cast<class NML *>(arg);

    nml->onAssetsBlockReady(assets);
}
// }}}

// {{{ xml
NML::nidium_xml_ret_t NML::loadMeta(rapidxml::xml_node<> &node)
{
    using namespace rapidxml;

    if (m_Meta.loaded) {
        return NIDIUM_XML_ERR_META_MULTIPLE;
    }

    for (xml_node<> *child = node.first_node(); child != NULL;
         child = child->next_sibling()) {
        /*
            The whole name : "titlebar" isn't "title" (the tags were told from their first
            letters, and <titlebar>hidden</titlebar> named the window "hidden")
        */
        auto is = [child](const char *name) {
            return child->name_size() == strlen(name) && strncasecmp(child->name(), name, child->name_size()) == 0;
        };

        if (is("title")) {
            if (m_Meta.title) free(m_Meta.title);

            m_Meta.title = static_cast<char *>(
                malloc(sizeof(char) * (child->value_size() + 1)));

            memcpy(m_Meta.title, child->value(), child->value_size());
            m_Meta.title[child->value_size()] = '\0';

        } else if (is("viewport")) {
            char *pos;
            if ((pos = static_cast<char *>(
                     memchr(child->value(), 'x', child->value_size())))
                == NULL) {

                return NIDIUM_XML_ERR_VIEWPORT_SIZE;
            }
            *pos      = '\0';
            int width = atoi(child->value());
            if (width < 1 || width > XML_VP_MAX_WIDTH) {
                return NIDIUM_XML_ERR_VIEWPORT_SIZE;
            }
            m_Meta.size.width = width;
            *static_cast<char *>(child->value() + child->value_size()) = '\0';

            int height = atoi(pos + 1);

            if (height < 0 || height > XML_VP_MAX_HEIGHT) {
                return NIDIUM_XML_ERR_VIEWPORT_SIZE;
            }
            m_Meta.size.height = height;
        } else if (is("identifier")) {
            if (child->value_size() > 128) {
                return NIDIUM_XML_ERR_IDENTIFIER_TOOLONG;
            }
            if (m_Meta.identifier) free(m_Meta.identifier);

            m_Meta.identifier = static_cast<char *>(
                malloc(sizeof(char) * (child->value_size() + 1)));

            memcpy(m_Meta.identifier, child->value(), child->value_size());
            m_Meta.identifier[child->value_size()] = '\0';
        } else if (is("icon")) {
            /* <icon>icon.png</icon> : see UIInterface::loadIcon() */
            std::string value(child->value(), child->value_size());
            const size_t first = value.find_first_not_of(" \t\n");

            m_Icon = first == std::string::npos
                         ? std::string()
                         : value.substr(first, value.find_last_not_of(" \t\n") - first + 1);
        } else if (is("titlebar")) {
            /*
                <titlebar>hidden</titlebar> : no title bar. What the application draws goes up to
                the top of the window, the buttons of the system stay over it, and the window is
                moved from what the application says (canvas.windowDrag, "app-region" in CSS).
                Where the system has it (macOS) : the title bar stays elsewhere.
            */
            m_Meta.titleBarHidden = child->value_size() == 6 && strncasecmp(child->value(), "hidden", 6) == 0;
        } else if (is("windowbuttons")) {
            /* <windowbuttons>20,24</windowbuttons> : the left of the first button and their top, in points */
            std::string value(child->value(), child->value_size());
            int x = 0, y = 0;

            if (sscanf(value.c_str(), "%d,%d", &x, &y) == 2 && x >= 0 && y >= 0 && x < 4096 && y < 4096) {
                m_Meta.buttons.x = x;
                m_Meta.buttons.y = y;
            }
        } else if (is("minsize")) {
            /*
                <minsize>900x600</minsize> : the smallest size the user can give a window that is
                resizable, in points. What a layout needs to stay readable : under it, flex items
                shrink below their content. Left alone when it isn't two numbers.
            */
            std::string value(child->value(), child->value_size());
            int width = 0, height = 0;

            if (sscanf(value.c_str(), "%dx%d", &width, &height) == 2 && width > 0 && height > 0
                && width <= XML_VP_MAX_WIDTH && height <= XML_VP_MAX_HEIGHT) {
                m_Meta.min.width  = width;
                m_Meta.min.height = height;
            }
        } else if (is("orientation")) {
            /*
                <orientation>landscape</orientation> : where the screen turns (a phone), the window
                only does in that one ("portrait", "landscape" ; anything else : both)
            */
            std::string value(child->value(), child->value_size());

            m_Meta.orientation = strcasecmp(value.c_str(), "landscape") == 0
                                     ? kOrientation_Landscape
                                 : strcasecmp(value.c_str(), "portrait") == 0
                                     ? kOrientation_Portrait
                                     : kOrientation_Any;
        } else if (is("statusbar")) {
            /* <statusbar>light</statusbar> : "dark", "light" (the color of its text) or "hidden" */
            std::string value(child->value(), child->value_size());

            m_Meta.statusBar
                = strcasecmp(value.c_str(), "dark") == 0    ? kStatusBar_Dark
                  : strcasecmp(value.c_str(), "light") == 0 ? kStatusBar_Light
                  : strcasecmp(value.c_str(), "hidden") == 0
                      ? kStatusBar_Hidden
                      : kStatusBar_Default;
        } else if (is("resizable")) {
            /*
                <resizable>true</resizable> : the user can resize the window
            */
            m_Meta.resizable = !(child->value_size() == 5
                && strncasecmp(child->value(), "false", 5) == 0);
        }
    }

    if (this->getMetaWidth() == 0) {
        m_Meta.size.width = XML_VP_DEFAULT_WIDTH;
    }
    if (this->getMetaHeight() == 0) {
        m_Meta.size.height = XML_VP_DEFAULT_HEIGHT;
    }

    m_Meta.loaded = true;

    m_Loaded(m_LoadedArg);

    return NIDIUM_XML_OK;
}

NML::nidium_xml_ret_t NML::loadAssets(rapidxml::xml_node<> &node)
{

    if (!m_Meta.loaded) return NIDIUM_XML_ERR_META_MISSING;

    using namespace rapidxml;

    this->loadDefaultItems();

    for (xml_node<> *child = node.first_node(); child != NULL;
         child               = child->next_sibling()) {
        xml_attribute<> *src = NULL;
        Assets::Item *item   = NULL;

        if (child->type() != node_element) {
            continue;
        }

        /* Only scripts are loaded : the stylesheets of a document are in its <layout> */
        if (child->name_size() != 6 || strncasecmp(child->name(), "script", 6) != 0) {
            ndm_logf(NDM_LOG_ERROR, "NML",
                     "<%.*s> in <assets> is ignored: only <script> goes there; a stylesheet is a "
                     "<link rel=\"stylesheet\" href=\"...\"/> or a <style> in <layout>",
                     static_cast<int>(child->name_size()), child->name());
            continue;
        }

        if ((src = child->first_attribute("src"))) {
            item = new Assets::Item(src->value(), Assets::Item::ITEM_UNKNOWN,
                                    m_Net);

            /* Name could be automatically changed afterward */
            item->setName(src->value());

            if (!m_Assets->addToPendingList(item)) {
                delete item;
                continue;
            }
        } else {
            item = new Assets::Item(NULL, Assets::Item::ITEM_UNKNOWN, m_Net);
            item->setName("inline"); /* TODO: NML name */
            item->m_IsInline = true;

            if (!m_Assets->addToPendingList(item)) {
                delete item;
                continue;
            }

            /*
                A script in a CDATA section can have what XML refuses (a < in the code), and one with a "]]>" is
                in several of them
            */
            std::string text;

            for (xml_node<> *part = child->first_node(); part; part = part->next_sibling()) {
                if (part->type() == node_cdata || part->type() == node_data) {
                    text.append(part->value(), part->value_size());
                }
            }

            item->setContent(text.data(), text.size(), true);
        }

        item->setTagName(child->name());

        xml_attribute<> *type = child->first_attribute("type");

        item->m_FileType = Assets::Item::ITEM_SCRIPT;
        item->m_IsModule = type && strcasecmp(type->value(), "module") == 0;
    }

    return NIDIUM_XML_OK;
}

NML::nidium_xml_ret_t NML::parseNode(rapidxml::xml_node<> &node)
{
    if (!m_Meta.loaded) return NIDIUM_XML_ERR_META_MISSING;

    if (!m_LST) {
        m_LST = node.document()->allocate_node(rapidxml::node_element);
    }

    m_LST->append_node(node.document()->clone_node(&node));

    return NIDIUM_XML_OK;
}

// }}}

} // namespace Frontend
} // namespace Nidium
