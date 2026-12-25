/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <atomic>
#include "Core/Messages.h"

#include <stdbool.h>
#include <thread>

#include <assert.h>
#include <mutex>

#include <ape_netlib.h>
#include <ape_events_loop.h>

#include "Core/Events.h"

namespace Nidium {
namespace Core {

// {{{ Reader
/*
    One list for all the objects, read by the thread of the loop. It's
    created with the first reader and never deleted : a thread can post
    at any time, even while the reader goes away.
*/
static SharedMessages *g_MessagesList = nullptr;
static std::atomic<bool> g_ReaderActive{false};
static std::thread::id g_ReaderThread;
static SharedMessages::Message *g_PostingSyncMsg = nullptr;
/* The loop reading the messages, woken up when one is posted */
static std::atomic<ape_global *> g_MessagesLoop{nullptr};
static std::atomic<uint64_t> g_HandledCount{0};

static bool IsReaderThread()
{
    return g_ReaderActive && g_ReaderThread == std::this_thread::get_id();
}
// }}}

// {{{ Target
/*
    What the messages of an object are addressed to. Each message and each
    handle owns a reference : the target is still there when the object
    isn't.
*/
class Messages::Target
{
public:
    explicit Target(Messages *obj) : m_Genesis(std::this_thread::get_id()), m_Obj(obj)
    {
    }

    void ref()
    {
        m_Refs.fetch_add(1, std::memory_order_relaxed);
    }

    void unref()
    {
        if (m_Refs.fetch_sub(1, std::memory_order_acq_rel) == 1) {
            delete this;
        }
    }

    /*
        Adds the message to the list, unless the object doesn't accept
        messages anymore. Checking and adding is one step for close().
    */
    bool post(SharedMessages::Message *msg)
    {
        std::lock_guard<std::mutex> lock(m_Lock);

        if (!m_Open || !g_ReaderActive) {
            return false;
        }

        this->ref();
        msg->setDest(this);
        m_Pending++;

        g_MessagesList->postMessage(msg);

        return true;
    }

    /* After that no message is added for the object */
    void close()
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        m_Open = false;
    }

    bool isOpen()
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        return m_Open;
    }

    /* The object, as long as it can be given a message */
    Messages *receiver()
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        return m_Open ? m_Obj.load() : nullptr;
    }

    /*
        The object, as long as it exists : closed, it still releases what
        its lost messages refer to. Without the lock : it's called with
        the one of the list held, that post() takes after its own.
    */
    Messages *owner()
    {
        return m_Obj;
    }

    void ownerIsGone()
    {
        std::lock_guard<std::mutex> lock(m_Lock);
        m_Open = false;
        m_Obj  = nullptr;
    }

    /* Messages in the list */
    std::atomic<int32_t> m_Pending{0};
    /* The thread that created the object */
    const std::thread::id m_Genesis;

private:
    ~Target()
    {
    }

    std::atomic<int32_t> m_Refs{1};
    std::mutex m_Lock;
    bool m_Open = true;
    std::atomic<Messages *> m_Obj;
};
// }}}

uint64_t Messages::HandledCount()
{
    return g_HandledCount;
}

static void Messages_handle()
{
#define MAX_MSG_IN_ROW 256
    int nread        = 0;
    bool stopOnAsync = false;
    SharedMessages::Message *msg;

    while (++nread < MAX_MSG_IN_ROW
           && (msg = g_MessagesList->readMessage(stopOnAsync))) {

        Messages::Target *target = static_cast<Messages::Target *>(msg->dest());

        target->m_Pending--;

        g_HandledCount++;

        /*
            The object can be destroyed by its own onMessage() : the
            target isn't, the message has a reference.
        */
        if (Messages *obj = target->receiver()) {
            obj->onMessage(*msg);
        }

        delete msg;
        target->unref();

        if (g_PostingSyncMsg == msg) {
            /*
                Found the message being synchronously processed.
                After this message, any async message must be
                deffered to the next event loop.
            */
            stopOnAsync = true;
        }
    }

    /*
        Let the loop handle its other events, then read the remaining
        messages.
    */
    if (nread == MAX_MSG_IN_ROW) {
        if (ape_global *ape = g_MessagesLoop) {
            APE_loop_wakeup(ape);
        }
    }
}

static void Messages_wakeup(ape_global *ape, void *arg)
{
    Messages_handle();
}

/* A message removed from the list without being delivered */
static void Messages_lost(const SharedMessages::Message &msg)
{
    Messages::Target *target = static_cast<Messages::Target *>(msg.dest());

    target->m_Pending--;

    if (Messages *obj = target->owner()) {
        obj->onMessageLost(msg);
    }

    target->unref();
}

// {{{ Messages
Messages::Messages()
{
    m_GenesisThread = std::this_thread::get_id();
    m_Target        = new Target(this);
}

Messages::~Messages()
{
    cleanupMessages();

    m_Target->ownerIsGone();
    m_Target->unref();

    for (Events *const &sender : m_Listening_s) {
        sender->removeListener(this, false);
    }
}

void Messages::cleanupMessages()
{
    m_Target->close();

    /* Nothing can be added anymore : the list is only read when needed */
    if (m_Target->m_Pending != 0 && g_MessagesList) {
        g_MessagesList->delMessagesForDest(m_Target);
    }
}

bool Messages::hasPendingMessages() const
{
    return m_Target->m_Pending != 0;
}

Messages::Handle Messages::messagesHandle() const
{
    return Handle(m_Target);
}

/*
    Post message in a synchronous way.
    XXX : This method does not ensure FIFO with postMessage() queue
*/
void Messages::postMessageSync(SharedMessages::Message *msg, bool deleteMsg)
{
    this->onMessage(*msg);

    if (deleteMsg) {
        delete msg;
    }
}

void Messages::postMessageSync(void *dataptr, int event)
{
    SharedMessages::Message *msg = new SharedMessages::Message(dataptr, event);
    postMessageSync(msg);
}

static bool Messages_post(Messages::Target *target,
                          SharedMessages::Message *msg, bool forceAsync)
{
    /*
       Check if the message can be posted synchronously :
        - Must be sent by the thread of the object, which must be the reader
        - Must not recursively post sync message
        - Must not have forced async message in queue
    */
    bool sync = !forceAsync && target->m_Genesis == std::this_thread::get_id()
                && IsReaderThread() && !g_MessagesList->hasAsyncMessages()
                && !g_PostingSyncMsg;

    if (!sync && forceAsync) {
        msg->setForceAsync();
    }

    if (!target->post(msg)) {
        delete msg;
        return false;
    }

    if (sync) {
        g_PostingSyncMsg = msg;

        // Ensure that we don't break the FIFO rule.
        // The message is posted, read all the pending messages
        Messages_handle();

        g_PostingSyncMsg = nullptr;
    } else if (ape_global *ape = g_MessagesLoop) {
        /* Read by the loop, which may be waiting for events */
        APE_loop_wakeup(ape);
    }

    return true;
}

bool Messages::postMessage(void *dataptr, int event, bool forceAsync)
{
    return postMessage(new SharedMessages::Message(dataptr, event), forceAsync);
}

bool Messages::postMessage(uint64_t dataint, int event, bool forceAsync)
{
    return postMessage(new SharedMessages::Message(dataint, event), forceAsync);
}

bool Messages::postMessage(SharedMessages::Message *msg, bool forceAsync)
{
    return Messages_post(m_Target, msg, forceAsync);
}

void Messages::InitReader(ape_global *ape)
{
    if (g_MessagesList == nullptr) {
        g_MessagesList = new SharedMessages();
        g_MessagesList->setCleaner(Messages_lost);
    }

    g_ReaderThread = std::this_thread::get_id();
    g_MessagesLoop = ape;
    g_ReaderActive = true;

    APE_loop_add_wakeup_callback(ape, Messages_wakeup, nullptr);
}

void Messages::listenFor(Events *obj, bool enable)
{
    if (enable) {
        m_Listening_s.insert(obj);
    } else {
        m_Listening_s.erase(obj);
    }
}

void Messages::delMessages(int event)
{
    if (m_Target->m_Pending != 0 && g_MessagesList) {
        g_MessagesList->delMessagesForDest(m_Target, event);
    }
}

void Messages::DestroyReader()
{
    if (!g_ReaderActive) {
        return;
    }

    /* Nothing is posted after that */
    g_ReaderActive = false;

    if (ape_global *ape = g_MessagesLoop.exchange(nullptr)) {
        APE_loop_remove_wakeup_callback(ape, Messages_wakeup, nullptr);
    }

    /* Every message, whatever its object */
    g_MessagesList->delMessagesForDest(nullptr);
}
// }}}

// {{{ Handle
Messages::Handle::Handle(Target *target) : m_Target(target)
{
    if (m_Target) {
        m_Target->ref();
    }
}

Messages::Handle::Handle(const Handle &other) : Handle(other.m_Target)
{
}

Messages::Handle::~Handle()
{
    this->reset();
}

Messages::Handle &Messages::Handle::operator=(const Handle &other)
{
    if (this != &other) {
        Target *previous = m_Target;

        m_Target = other.m_Target;
        if (m_Target) {
            m_Target->ref();
        }
        if (previous) {
            previous->unref();
        }
    }

    return *this;
}

Messages::Handle &Messages::Handle::operator=(Handle &&other) noexcept
{
    if (this != &other) {
        this->reset();
        m_Target       = other.m_Target;
        other.m_Target = nullptr;
    }

    return *this;
}

void Messages::Handle::reset()
{
    if (m_Target) {
        m_Target->unref();
        m_Target = nullptr;
    }
}

bool Messages::Handle::isAlive() const
{
    return m_Target && m_Target->isOpen();
}

bool Messages::Handle::postMessage(void *dataptr, int event,
                                   bool forceAsync) const
{
    return postMessage(new SharedMessages::Message(dataptr, event), forceAsync);
}

bool Messages::Handle::postMessage(uint64_t dataint, int event,
                                   bool forceAsync) const
{
    return postMessage(new SharedMessages::Message(dataint, event), forceAsync);
}

bool Messages::Handle::postMessage(SharedMessages::Message *msg,
                                   bool forceAsync) const
{
    if (!m_Target) {
        delete msg;
        return false;
    }

    return Messages_post(m_Target, msg, forceAsync);
}
// }}}

} // namespace Core
} // namespace Nidium
