/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Frontend/Assets.h"

#include <stdlib.h>
#include <stdbool.h>
#include <string.h>

using Nidium::Core::SharedMessages;
using Nidium::Core::Path;
using Nidium::IO::Stream;

namespace Nidium {
namespace Frontend {

Assets::Assets(readyItem cb, readyAssets rcb, void *arg)
    : m_ItemReady(cb), m_AssetsReady(rcb), m_ReadyArg(arg), m_Nitems(0)
{
    m_Pending_list.head = NULL;
    m_Pending_list.foot = NULL;
}

Assets::~Assets()
{
    struct item_list *il = m_Pending_list.head, *ilnext;
    while (il != NULL) {
        ilnext = il->next;
        delete il->item;
        free(il);
        il = ilnext;
    }
}

Assets::Item::Item(const char *url, FileType t, ape_global *net)
    : m_FileType(t), m_State(ITEM_LOADING), m_Stream(NULL),
      m_Url(url != NULL ? std::optional<std::string>(url) : std::nullopt),
      m_Net(net), m_Assets(NULL)
{
    m_Data.data = NULL;
    m_Data.len  = 0;
}

void Assets::Item::onMessage(const SharedMessages::Message &msg)
{
    switch (msg.event()) {
        case Stream::kEvents_ReadBuffer: {
            buffer *buf = static_cast<buffer *>(msg.m_Args[0].toPtr());
            this->setContent((const char *)(buf->data), buf->used);
            break;
        }
        case Stream::kEvents_Error: {
            this->setContent(NULL, 0);
            break;
        }
        default:
            break;
    }
}

Assets::Item::~Item()
{
    if (m_Data.data) {
        free(m_Data.data);
    }

    if (m_Stream) {
        delete m_Stream;
    }
}

void Assets::Item::download()
{
    /* An inline script has no URL to read : it is given its content */
    if (!m_Url) {
        return;
    }

    m_Stream = Stream::Create(Path(m_Url->c_str()));

    if (m_Stream == NULL) {
        this->setName(m_Url->c_str());

        /*
            setContent to NULL .
            In async way (3rd param) so that Context
            has time to set setNJS().
        */
        this->setContent(NULL, 0, true);
        return;
    }

    Path url(m_Url->c_str());

    if (url.path() && url.GetScheme()->keepPrefix) {
        /*
            What is read in the executable (embed:// when it's packaged)
            keeps its URL as a name : the location of its stream is a path
            in the image, that a module would resolve its imports against
            as if it was one of the disk.
        */
        this->setName(url.path());
    } else {
        /* Reset the name with the new location forged by Stream*/
        this->setName(m_Stream->getLocation());
    }

    m_Stream->setListener(this);
    m_Stream->getContent();
}

static int Assets_pendingListUpdate(void *arg)
{
    Assets *assets = static_cast<Assets *>(arg);

    assets->pendingListUpdate();

    return 0;
}

void Assets::Item::setContent(const char *data, size_t len, bool async)
{
    m_State = ITEM_LOADED;

    /*
        Called again when a stream delivers twice, or delivers and then fails
        (`onMessage()` turns kEvents_Error into a call with no content too):
        what the call before kept is freed instead of being lost. An item
        without content keeps a null `m_Data.data`, which
        `NML::onAssetsItemReady()` reads to leave it alone.
    */
    free(m_Data.data);
    m_Data.data = NULL;
    m_Data.len  = 0;

    if (len != 0 && data != NULL) {
        m_Data.data = static_cast<unsigned char *>(malloc(len));
        memcpy(m_Data.data, data, len);
        m_Data.len = len;
    }
    if (m_Assets) {
        if (async) {
            ape_global *ape = m_Net;
            timer_dispatch_async_unprotected(Assets_pendingListUpdate,
                                             m_Assets);
        } else {
            m_Assets->pendingListUpdate();
        }
    }
}

bool Assets::addToPendingList(Item *item)
{
    struct item_list *il = (struct item_list *)malloc(sizeof(*il));

    /*
        An item is taken only once it has a node, and until then it is still
        the caller's: `m_Nitems` counts what is waited for and only
        `pendingListUpdate()` brings it back down, walking these nodes, so
        counting one that has none would hold the count above zero for ever
        and `m_AssetsReady()` would never be called -- the application would
        wait instead of starting without the asset. Nothing is deleted here:
        `NML::loadAssets()` goes on reading its item after this call, so the
        caller is the one that drops it.
    */
    if (il == NULL) {
        return false;
    }

    m_Nitems++;
    il->item       = item;
    il->next       = NULL;
    item->m_State  = Assets::Item::ITEM_LOADING;
    item->m_Assets = this;

    if (m_Pending_list.head == NULL) {
        m_Pending_list.head = il;
    }

    if (m_Pending_list.foot != NULL) {
        m_Pending_list.foot->next = il;
    }

    m_Pending_list.foot = il;

    if (item->m_Url) {
        item->download();
    }

    return true;
}

static int Assets_deleteItem(void *arg)
{
    Assets::Item *item = (Assets::Item *)arg;

    delete item;

    return 0;
}

void Assets::endListUpdate(ape_global *ape)
{
    if (m_Nitems == 0) {
        timer_dispatch_async_unprotected(Assets_pendingListUpdate, this);
    }
}

void Assets::pendingListUpdate()
{
    bool worked          = false;
    struct item_list *il = m_Pending_list.head, *ilnext;

    if (m_LoadingBarrier) {
        return;
    }

    m_LoadingBarrier = true;

    while (il != NULL && il->item->m_State == Assets::Item::ITEM_LOADED) {
        m_Nitems--;

        m_ItemReady(il->item, m_ReadyArg);

        m_Pending_list.head = il->next;

        if (il->next == NULL) {
            m_Pending_list.foot = NULL;
        }

        ilnext          = il->next;
        ape_global *ape = il->item->m_Net;

        timer_dispatch_async_unprotected(Assets_deleteItem, il->item);
        free(il);

        il = ilnext;

        worked = true;
    }

    if (m_Nitems == 0 && worked) {
        m_AssetsReady(this, m_ReadyArg);
    }

    m_LoadingBarrier = false;
}

} // namespace Frontend
} // namespace Nidium
