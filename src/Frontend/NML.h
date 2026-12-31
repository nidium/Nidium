/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef frontend_nml_h__
#define frontend_nml_h__

#include <ape_netlib.h>

#include <rapidxml.hpp>

#include "Frontend/Assets.h"
#include "Binding/JSStream.h"
#include "Binding/NidiumJS.h"
#include <string>
#include <vector>
#include <utility>

#define XML_VP_MAX_WIDTH 8000
#define XML_VP_MAX_HEIGHT 8000
#define XML_VP_DEFAULT_WIDTH 980
#define XML_VP_DEFAULT_HEIGHT 700

namespace Nidium {
namespace Frontend {

class NML;

typedef void (*NMLLoadedCallback)(void *arg);

typedef struct _NMLTag
{
    const char *id;
    const char *tag;

    struct
    {
        const unsigned char *data;
        size_t len;
        bool isBinary;
    } content;
} NMLTag;

class NML : public Core::Messages
{
public:
    explicit NML(_ape_global *net);
    ~NML();

    typedef enum {
        NIDIUM_XML_OK,
        NIDIUM_XML_ERR_VIEWPORT_SIZE,
        NIDIUM_XML_ERR_IDENTIFIER_TOOLONG,
        NIDIUM_XML_ERR_META_MISSING,
        NIDIUM_XML_ERR_META_MULTIPLE
    } nidium_xml_ret_t;

    typedef nidium_xml_ret_t (NML::*tag_callback)(rapidxml::xml_node<> &node);

    void onMessage(const Core::SharedMessages::Message &msg);
    void loadFile(const char *filename, NMLLoadedCallback cb, void *arg);

    void loadDefaultItems();
    nidium_xml_ret_t loadAssets(rapidxml::xml_node<> &node);
    nidium_xml_ret_t loadMeta(rapidxml::xml_node<> &node);
    nidium_xml_ret_t parseNode(rapidxml::xml_node<> &node);

    void onAssetsItemReady(Assets::Item *item);
    void onAssetsBlockReady(Assets *asset);
    void onGetContent(const char *data, size_t len);

    const char *getMetaTitle() const
    {
        return m_Meta.title;
    }
    const char *getIdentifier() const
    {
        return m_Meta.identifier;
    }
    /* <icon> : the file of the icon, from the directory of the NML. Empty when it doesn't say */
    const std::string &getMetaIcon() const
    {
        return m_Icon;
    }
    int getMetaWidth() const
    {
        return m_Meta.size.width;
    }
    int getMetaHeight() const
    {
        return m_Meta.size.height;
    }
    bool getMetaResizable() const
    {
        return m_Meta.resizable;
    }
    /*
        <titlebar>hidden</titlebar> : the window has no title bar, what the application draws
        fills it, and the buttons of the system stay over it. <windowbuttons>20,24</windowbuttons>
        says where they are (the left of the first one and their top, in points : -1 when the
        file doesn't say).
    */
    bool getMetaTitleBarHidden() const
    {
        return m_Meta.titleBarHidden;
    }
    int getMetaButtonsX() const
    {
        return m_Meta.buttons.x;
    }
    int getMetaButtonsY() const
    {
        return m_Meta.buttons.y;
    }
    /* <corners>square</corners> : the corners of the window aren't rounded, where the system can (macOS) */
    bool getMetaSquareCorners() const
    {
        return m_Meta.squareCorners;
    }
    /* The smallest size the user can give the window, in points : 0 when the file doesn't say */
    int getMetaMinWidth() const
    {
        return m_Meta.min.width;
    }
    int getMetaMinHeight() const
    {
        return m_Meta.min.height;
    }
    /* <orientation> : kOrientation_* */
    enum Orientation {
        kOrientation_Any,
        kOrientation_Portrait,
        kOrientation_Landscape
    };
    Orientation getMetaOrientation() const
    {
        return m_Meta.orientation;
    }
    /*
        <statusbar>light</statusbar> : the status bar of a phone from the start, before a script says
        (window.statusBarText) : "dark" or "light" (the color of its text), "hidden"
    */
    enum StatusBar {
        kStatusBar_Default,
        kStatusBar_Dark,
        kStatusBar_Light,
        kStatusBar_Hidden
    };
    StatusBar getMetaStatusBar() const
    {
        return m_Meta.statusBar;
    }

    v8::Local<v8::Object> buildLST(rapidxml::xml_node<> &node);

    void setNJS(Binding::NidiumJS *js);

    /*
        str must be null-terminated.
        str is going to be modified
    */
    static v8::Local<v8::Object> BuildLST(v8::Isolate *cx, char *str);

private:
    static v8::Local<v8::Object> BuildLSTFromNode(v8::Isolate *cx,
                                      rapidxml::xml_node<> &node);

    bool loadData(char *data, size_t len, rapidxml::xml_document<> &doc);
    ape_global *m_Net;
    IO::Stream *m_Stream;
    Assets *m_Assets = nullptr;

    /* Define callbacks for tags in <application> */
    struct _nml_tags
    {
        const char *str;
        tag_callback cb; // Call : (this->*cb)()
        bool unique;
    } m_NmlTags[3] = { { "assets", &NML::loadAssets, false },
                       { "meta", &NML::loadMeta, true },
                       { NULL, &NML::parseNode, false} };

    Binding::NidiumJS *m_Njs;

    /*
        The module scripts of <assets> wait until the layout is made, as the
        deferred scripts of HTML (onAssetsBlockReady())
    */
    struct DeferredModule
    {
        std::string source;
        std::string name;
        bool isInline;
    };
    std::vector<DeferredModule> m_DeferredModules;

    struct
    {
        char *identifier;
        char *title;
        bool loaded;
        bool resizable;
        bool titleBarHidden;
        bool squareCorners;
        Orientation orientation;
        StatusBar statusBar;
        struct
        {
            int x;
            int y;
        } buttons;
        struct
        {
            int width;
            int height;
        } min;
        struct
        {
            int width;
            int height;
        } size;
    } m_Meta;

    std::string m_Icon;

    NMLLoadedCallback m_Loaded;
    void *m_LoadedArg;

    rapidxml::xml_node<> *m_LST = nullptr;
    /* A root : nothing traces the loader */
    JSPersistent<v8::Object> m_JSObjectLST;

    std::vector<std::pair<std::string, std::string>> m_AppAttr;

    bool m_DefaultItemsLoaded;
};

} // namespace Frontend
} // namespace Nidium

#endif
