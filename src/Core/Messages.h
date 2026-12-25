/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_messages_h__
#define core_messages_h__

#include <thread>
#include <atomic>
#include <set>

#include "Core/SharedMessages.h"
#include "Core/Hash.h"

typedef struct _ape_global ape_global;

namespace Nidium {
namespace Core {

class Events;

#define CREATE_MESSAGE(var, ev)                \
    Nidium::Core::SharedMessages::Message *var \
        = new Nidium::Core::SharedMessages::Message(ev);

/*
    An object that receives messages : posted from any thread, they are
    given to onMessage() by the thread of the loop (the reader).

    A message is never addressed to the object itself but to its target,
    a small block shared by the object, its messages and its handles, that
    knows if the object still exists. A thread whose life isn't bound to
    the one of the object keeps a Handle instead of a pointer : posting
    through it is always valid, and fails once the object is gone.
*/
class Messages
{
public:
    friend class Events;

    class Target;

    /* A weak reference to an object, to post messages to it */
    class Handle
    {
    public:
        Handle() = default;
        Handle(const Handle &other);
        Handle(Handle &&other) noexcept : m_Target(other.m_Target)
        {
            other.m_Target = nullptr;
        }
        ~Handle();

        Handle &operator=(const Handle &other);
        Handle &operator=(Handle &&other) noexcept;

        /*
            Same as the methods of Messages. They return false when the
            object doesn't exist anymore (or never did) : the message is
            deleted, what it refers to is left to the caller.
        */
        bool postMessage(void *dataptr, int event, bool forceAsync = false) const;
        bool postMessage(uint64_t dataint, int event, bool forceAsync = false) const;
        bool postMessage(SharedMessages::Message *msg, bool forceAsync = false) const;

        /* True as long as the object accepts messages */
        bool isAlive() const;

        /* Refers to an object, alive or not */
        explicit operator bool() const
        {
            return m_Target != nullptr;
        }

        void reset();

    private:
        friend class Messages;
        explicit Handle(Target *target);

        Target *m_Target = nullptr;
    };

    Messages();
    virtual ~Messages() = 0;

    /* The target belongs to one object */
    Messages(const Messages &) = delete;
    Messages &operator=(const Messages &) = delete;

    /*
        Derived classes must implement this in order to catch messages
    */
    virtual void onMessage(const SharedMessages::Message &msg)
    {
    }
    /*
        A message that will never be delivered (the object is destroyed, or
        asked for it with delMessages()) : release what it refers to
    */
    virtual void onMessageLost(const SharedMessages::Message &msg)
    {
    }

    /* Number of messages delivered so far, by all the threads */
    static uint64_t HandledCount();

    /*
        They return false when the message can't be delivered (the object
        is being destroyed, the reader is gone) : it's deleted, what it
        refers to is left to the caller.
    */
    bool postMessage(void *dataptr, int event, bool forceAsync = false);
    bool postMessage(uint64_t dataint, int event, bool forceAsync = false);
    bool postMessage(SharedMessages::Message *msg, bool forceAsync = false);

    void postMessageSync(void *dataptr, int event);
    void postMessageSync(SharedMessages::Message *msg, bool deleteMsg = true);
    void delMessages(int event = -1);

    /* For the threads that can outlive the object */
    Handle messagesHandle() const;

    /* Is it the thread that created the object */
    bool isGenesisThread() const {
        return m_GenesisThread == std::this_thread::get_id();
    }

    /* Messages posted and not delivered yet */
    bool hasPendingMessages() const;

    /* The calling thread becomes the reader : the one of the loop */
    static void InitReader(ape_global *ape);
    static void DestroyReader();

protected:
    /*
        No message is accepted anymore, and the ones that wait are given
        to onMessageLost(). A class that implements it calls this in its
        destructor : ~Messages() is too late to call it.
    */
    void cleanupMessages();

private:
    void listenFor(Events *obj, bool enable);
    std::thread::id m_GenesisThread;
    Target *m_Target;

    /* Keep track on which objects we are listening events */
    std::set<Events *> m_Listening_s;

};

} // namespace Core
} // namespace Nidium

#endif
