/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef frontend_assets_h__
#define frontend_assets_h__

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <optional>
#include <string>

#include <ape_hash.h>
#include <ape_netlib.h>

#include "IO/Stream.h"
#include "Core/Messages.h"

namespace Nidium {
namespace Frontend {

class Assets
{
public:
    class Item : public Core::Messages
    {
        friend class Assets;

    public:
        enum FileType
        {
            ITEM_UNKNOWN,
            ITEM_SCRIPT,
            ITEM_IMG
        } m_FileType;

        /* <script type="module"> */
        bool m_IsModule = false;
        bool m_IsInline = false;

        Item(const char *url, FileType t, ape_global *net);
        ~Item();
        void download();
        const unsigned char *get(size_t *size)
        {
            if (size != NULL) {
                *size = m_Data.len;
            }
            return m_Data.data;
        }

        void setContent(const char *data, size_t len, bool async = false);

        enum
        {
            ITEM_LOADING,
            ITEM_LOADED
        } m_State;

        const char *getName() const
        {
            return m_Name.c_str();
        }
        const char *getTagName() const
        {
            return m_Tagname.c_str();
        }

        /*
            Both keep their own copy : they are set again when a name is
            forged (Item::download()) or when a tag is read twice, and an
            item that was never named gives "" rather than nullptr, which
            every caller would dereference (NML::onAssetsItemReady()).
        */
        void setName(const char *name)
        {
            Item::Assign(m_Name, name);
        }

        void setTagName(const char *name)
        {
            Item::Assign(m_Tagname, name);
        }

        IO::Stream *m_Stream;
        void onMessage(const Core::SharedMessages::Message &msg);

    private:
        /*
            Its characters are its own : `src->value()` points into the
            buffer rapidxml parsed in place, and the `xml_document` of
            `NML::loadData()` and `NML::onGetContent()` is a local that
            dies with the parse, while an item outlives it (it is deleted
            from a turn of the loop, `Assets_deleteItem()`). Empty and
            absent differ: an inline script is built with no URL at all
            and must not be downloaded, while `src=""` is a URL that
            fails to open, which ends the item instead of leaving the
            list of `Assets` waiting for it for ever.
        */
        std::optional<std::string> m_Url;
        ape_global *m_Net;
        Assets *m_Assets;
        std::string m_Name;
        std::string m_Tagname;

        /* `from` may be the buffer of `to` itself, and may be null */
        static void Assign(std::string &to, const char *from)
        {
            if (from == nullptr) {
                to.clear();
            } else if (from != to.c_str()) {
                to.assign(from);
            }
        }

        struct
        {
            unsigned char *data;
            size_t len;
        } m_Data;
    };

    typedef void (*readyItem)(Assets::Item *item, void *arg);
    typedef void (*readyAssets)(Assets *m_Assets, void *arg);

    void addToPendingList(Item *item);

    Assets(readyItem cb, readyAssets rcb, void *arg);
    ~Assets();

    readyItem m_ItemReady;
    readyAssets m_AssetsReady;
    void *m_ReadyArg;
    void pendingListUpdate();
    void endListUpdate(ape_global *net);

private:
    uint32_t m_Nitems;
    struct item_list
    {
        Item *item;

        struct item_list *next;
    };

    struct
    {
        struct item_list *head;
        struct item_list *foot;
    } m_Pending_list;

    bool m_LoadingBarrier = false;
};

} // namespace Frontend
} // namespace Nidium

#endif
