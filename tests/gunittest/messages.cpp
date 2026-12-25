/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <mutex>
#include <thread>
#include <vector>

#include "unittest.h"

#include <ape_netlib.h>
#include <ape_events_loop.h>
#include <ape_timers_next.h>

#include <Core/Messages.h>

using Nidium::Core::Messages;
using Nidium::Core::SharedMessages;

namespace {

/* Payloads allocated and not released : 0 when no message leaked */
std::atomic<int> g_Payloads{0};

int *NewPayload(int value)
{
    g_Payloads++;
    return new int(value);
}

void FreePayload(void *payload)
{
    g_Payloads--;
    delete static_cast<int *>(payload);
}

struct Stats
{
    std::atomic<int> delivered{0};
    std::atomic<int> lost{0};
    /* Only written by the reader */
    std::vector<int> values;
    bool wrongThread = false;
};

class Receiver : public Messages
{
public:
    enum {
        kPayload = 1,
        kStop,
        kDeleteMe,
        kOther
    };

    explicit Receiver(Stats *stats)
        : m_Stats(stats), m_Thread(std::this_thread::get_id())
    {
    }

    ~Receiver()
    {
        this->cleanupMessages();
    }

    void onMessage(const SharedMessages::Message &msg) override
    {
        if (m_Thread != std::this_thread::get_id()) {
            m_Stats->wrongThread = true;
        }

        m_Stats->delivered++;

        switch (msg.event()) {
            case kPayload:
            case kOther:
                m_Stats->values.push_back(*static_cast<int *>(msg.dataPtr()));
                FreePayload(msg.dataPtr());
                break;
            case kStop:
                APE_loop_stop();
                break;
            case kDeleteMe:
                delete this;
                break;
        }
    }

    void onMessageLost(const SharedMessages::Message &msg) override
    {
        m_Stats->lost++;

        if (msg.event() == kPayload || msg.event() == kOther) {
            FreePayload(msg.dataPtr());
        }
    }

private:
    Stats *m_Stats;
    std::thread::id m_Thread;
};

class MessagesTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        g_Payloads = 0;
        ape        = APE_init();
        Messages::InitReader(ape);
    }

    void TearDown() override
    {
        Messages::DestroyReader();
        APE_destroy(ape);
        ape_running = 1;

        EXPECT_EQ(g_Payloads, 0);
    }

    /* Until a Receiver gets kStop */
    void run()
    {
        ape_running = 1;
        APE_loop_run(ape);
        ape_running = 1;
    }

    ape_global *ape = nullptr;
};

} // namespace

TEST_F(MessagesTest, DeliveredAtOnceOnTheReaderThread)
{
    Stats stats;
    Receiver receiver(&stats);

    EXPECT_FALSE(receiver.hasPendingMessages());
    EXPECT_TRUE(receiver.postMessage(NewPayload(1), Receiver::kPayload));

    /* No loop needed : the thread that posts is the one that reads */
    EXPECT_EQ(stats.delivered, 1);
    EXPECT_FALSE(receiver.hasPendingMessages());

    /* Unless it asks not to */
    EXPECT_TRUE(receiver.postMessage(NewPayload(2), Receiver::kPayload, true));
    EXPECT_EQ(stats.delivered, 1);
    EXPECT_TRUE(receiver.hasPendingMessages());

    receiver.postMessage(static_cast<void *>(nullptr), Receiver::kStop, true);
    run();

    EXPECT_EQ(stats.delivered, 3);
    EXPECT_EQ(stats.values, (std::vector<int>{ 1, 2 }));
    EXPECT_FALSE(receiver.hasPendingMessages());
}

TEST_F(MessagesTest, FromAnotherThread)
{
    Stats stats;
    Receiver receiver(&stats);

    std::thread poster([&] {
        for (int i = 0; i < 1000; i++) {
            EXPECT_TRUE(receiver.postMessage(NewPayload(i), Receiver::kPayload));
        }
        receiver.postMessage(static_cast<void *>(nullptr), Receiver::kStop);
    });

    run();
    poster.join();

    EXPECT_FALSE(stats.wrongThread);
    ASSERT_EQ(stats.values.size(), 1000u);
    for (int i = 0; i < 1000; i++) {
        EXPECT_EQ(stats.values[i], i);
    }
}

TEST_F(MessagesTest, LostMessages)
{
    Stats stats;
    Receiver *receiver = new Receiver(&stats);

    receiver->postMessage(NewPayload(1), Receiver::kPayload, true);
    receiver->postMessage(NewPayload(2), Receiver::kOther, true);
    receiver->postMessage(NewPayload(3), Receiver::kPayload, true);

    /* Only the messages of one event */
    receiver->delMessages(Receiver::kOther);
    EXPECT_EQ(stats.lost, 1);
    EXPECT_TRUE(receiver->hasPendingMessages());

    /* The others are lost with the object */
    delete receiver;
    EXPECT_EQ(stats.lost, 3);
    EXPECT_EQ(stats.delivered, 0);
}

TEST_F(MessagesTest, HandleOfADestroyedObject)
{
    Stats stats;
    Receiver *receiver = new Receiver(&stats);
    Messages::Handle none, handle = receiver->messagesHandle();

    EXPECT_FALSE(none);
    EXPECT_FALSE(none.isAlive());
    EXPECT_FALSE(none.postMessage(static_cast<void *>(nullptr), Receiver::kStop));

    EXPECT_TRUE(handle);
    EXPECT_TRUE(handle.isAlive());

    EXPECT_TRUE(handle.postMessage(NewPayload(1), Receiver::kPayload));
    EXPECT_EQ(stats.delivered, 1);

    delete receiver;

    /* Still a handle, of nothing */
    EXPECT_TRUE(handle);
    EXPECT_FALSE(handle.isAlive());

    int *payload = NewPayload(2);
    EXPECT_FALSE(handle.postMessage(payload, Receiver::kPayload));
    /* What the message referred to is still the caller's */
    FreePayload(payload);

    Messages::Handle copy = handle;
    handle.reset();
    EXPECT_FALSE(handle);
    EXPECT_FALSE(copy.postMessage(static_cast<void *>(nullptr), Receiver::kStop));

    EXPECT_EQ(stats.delivered, 1);
    EXPECT_EQ(stats.lost, 0);
}

TEST_F(MessagesTest, ObjectDeletedByItsMessage)
{
    Stats stats;
    Receiver stopper(&stats);
    Receiver *receiver = new Receiver(&stats);

    receiver->postMessage(NewPayload(1), Receiver::kPayload, true);
    receiver->postMessage(static_cast<void *>(nullptr), Receiver::kDeleteMe, true);
    /* Never delivered : the object is gone */
    receiver->postMessage(NewPayload(2), Receiver::kPayload, true);
    receiver->postMessage(NewPayload(3), Receiver::kPayload, true);
    stopper.postMessage(static_cast<void *>(nullptr), Receiver::kStop, true);

    run();

    EXPECT_EQ(stats.values, (std::vector<int>{ 1 }));
    EXPECT_EQ(stats.delivered, 3);
    EXPECT_EQ(stats.lost, 2);
}

TEST_F(MessagesTest, ThreadsPostingToObjectsBeingDestroyed)
{
    static const int kObjects = 64, kRounds = 300, kThreads = 4;

    Stats stats;
    Receiver stopper(&stats);

    std::vector<Receiver *> objects(kObjects);
    /* What the threads have : never the objects */
    std::vector<Messages::Handle> handles(kObjects);
    std::mutex handlesLock;

    for (int i = 0; i < kObjects; i++) {
        objects[i] = new Receiver(&stats);
        handles[i] = objects[i]->messagesHandle();
    }

    std::atomic<bool> stop{false};
    std::atomic<int> accepted{0}, refused{0};
    std::vector<std::thread> threads;

    for (int t = 0; t < kThreads; t++) {
        threads.emplace_back([&, t] {
            unsigned int n = t;

            while (!stop) {
                Messages::Handle handle;
                {
                    std::lock_guard<std::mutex> lock(handlesLock);
                    handle = handles[n++ % kObjects];
                }

                int *payload = NewPayload(n);

                if (handle.postMessage(payload, Receiver::kPayload)) {
                    accepted++;
                } else {
                    FreePayload(payload);
                    refused++;
                }
            }
        });
    }

    struct Round
    {
        std::vector<Receiver *> *objects;
        std::vector<Messages::Handle> *handles;
        std::mutex *lock;
        Stats *stats;
        Receiver *stopper;
        int round = 0;
    } round{ &objects, &handles, &handlesLock, &stats, &stopper };

    /* The reader destroys and replaces the objects while they are posted to */
    APE_timer_create(ape, 1, [](void *arg) -> int {
        Round *r = static_cast<Round *>(arg);

        for (int i = r->round % 3; i < kObjects; i += 3) {
            delete (*r->objects)[i];
            (*r->objects)[i] = new Receiver(r->stats);

            std::lock_guard<std::mutex> lock(*r->lock);
            (*r->handles)[i] = (*r->objects)[i]->messagesHandle();
        }

        if (++r->round == kRounds) {
            r->stopper->postMessage(static_cast<void *>(nullptr), Receiver::kStop, true);
            return 0;
        }

        return 1;
    }, &round);

    run();

    stop = true;
    for (std::thread &thread : threads) {
        thread.join();
    }

    for (Receiver *obj : objects) {
        delete obj;
    }

    EXPECT_FALSE(stats.wrongThread);
    EXPECT_GT(accepted, 0);
    /* Each accepted message was delivered or lost, once (kStop is the +1) */
    EXPECT_EQ(stats.delivered + stats.lost, accepted + 1);
}

TEST_F(MessagesTest, NoReader)
{
    Stats stats;
    Receiver receiver(&stats);
    Messages::Handle handle = receiver.messagesHandle();

    Messages::DestroyReader();

    int *payload = NewPayload(1);
    EXPECT_FALSE(receiver.postMessage(payload, Receiver::kPayload));
    EXPECT_FALSE(handle.postMessage(payload, Receiver::kPayload));
    FreePayload(payload);

    /* Messages posted before are lost with the reader */
    Messages::InitReader(ape);
    EXPECT_TRUE(receiver.postMessage(NewPayload(2), Receiver::kPayload, true));
    Messages::DestroyReader();
    EXPECT_EQ(stats.lost, 1);
    EXPECT_FALSE(receiver.hasPendingMessages());

    Messages::InitReader(ape);
}
