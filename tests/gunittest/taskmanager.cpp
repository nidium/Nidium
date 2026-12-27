/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include <stdlib.h>
#include <string.h>

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>
#include <vector>

#include "unittest.h"

#include <Core/TaskManager.h>

using Nidium::Core::Managed;
using Nidium::Core::Task;
using Nidium::Core::TaskManager;

namespace {

/* What the tasks of the tests share with the test */
struct Shared
{
    std::mutex lock;
    std::condition_variable cond;
    std::vector<int> order;
    int done      = 0;
    int disposed  = 0;
    bool gate     = false;
    bool entered  = false;
    int running   = 0;
    int maxRunning = 0;

    void waitDone(int count)
    {
        std::unique_lock<std::mutex> held(lock);
        cond.wait(held, [&] { return done >= count; });
    }
};

class Object : public Managed
{
public:
    explicit Object(Shared *shared) : m_Shared(shared)
    {
    }

    ~Object()
    {
        this->cancelTasks();
        m_Alive = false;
    }

    void add(Task::task_func func, int value = 0)
    {
        Task *task = new Task();

        task->setFunction(func);
        task->setDisposer(Disposed);
        task->m_Args[0].set(static_cast<int64_t>(value));

        this->addTask(task);
    }

    static Object *Of(Task *task)
    {
        return static_cast<Object *>(task->getObject());
    }

    static void Disposed(Task *task)
    {
        Shared *shared = Of(task)->m_Shared;
        std::lock_guard<std::mutex> held(shared->lock);
        shared->disposed++;
    }

    /* Records its value */
    static void Record(Task *task)
    {
        Shared *shared = Of(task)->m_Shared;
        std::lock_guard<std::mutex> held(shared->lock);

        EXPECT_TRUE(Of(task)->m_Alive);
        shared->order.push_back(task->m_Args[0].toInt());
        shared->done++;
        shared->cond.notify_all();
    }

    /* Waits until the test opens the gate */
    static void Blocked(Task *task)
    {
        Shared *shared = Of(task)->m_Shared;
        std::unique_lock<std::mutex> held(shared->lock);

        shared->entered = true;
        shared->cond.notify_all();
        shared->cond.wait(held, [&] { return shared->gate; });

        EXPECT_TRUE(Of(task)->m_Alive);
        shared->done++;
        shared->cond.notify_all();
    }

    /* Two tasks of the same object must never run together */
    static void Exclusive(Task *task)
    {
        Object *obj = Of(task);

        EXPECT_EQ(obj->m_Inside.fetch_add(1), 0);
        std::this_thread::sleep_for(std::chrono::microseconds(50));
        obj->m_Sequence.push_back(task->m_Args[0].toInt());
        EXPECT_EQ(obj->m_Inside.fetch_sub(1), 1);

        Shared *shared = obj->m_Shared;
        std::lock_guard<std::mutex> held(shared->lock);
        shared->done++;
        shared->cond.notify_all();
    }

    std::vector<int> m_Sequence;

private:
    Shared *m_Shared;
    std::atomic<int> m_Inside{0};
    bool m_Alive = true;
};

class TaskManagerTest : public ::testing::Test
{
protected:
    void SetUp() override
    {
        /* The one of a previous test (a Context creates it and keeps it) */
        delete TaskManager::GetManager();

        TaskManager::CreateManager();
        m_Manager = TaskManager::GetManager();
    }

    void TearDown() override
    {
        /* Each test has its own workers */
        delete m_Manager;
    }

    TaskManager *m_Manager = nullptr;
};

} // namespace

TEST(TaskManager, Task)
{
    Task *task = new Task();

    EXPECT_TRUE(task->getFunction() == NULL);
    EXPECT_TRUE(task->getObject() == NULL);

    task->setFunction(Object::Record);
    EXPECT_TRUE(task->getFunction() == Object::Record);

    delete task;
}

TEST_F(TaskManagerTest, WorkersOnDemand)
{
    Shared shared;
    Object obj(&shared);

    EXPECT_EQ(m_Manager->workersCount(), 0);
    EXPECT_EQ(obj.tasksQueued(), 0);
    EXPECT_FALSE(obj.hasTaskOrMessagePending());

    obj.add(Object::Record, 1);
    shared.waitDone(1);

    EXPECT_EQ(m_Manager->workersCount(), 1);
}

TEST_F(TaskManagerTest, OrderOfAnObject)
{
    Shared shared;
    Object obj(&shared);

    for (int i = 0; i < 200; i++) {
        obj.add(Object::Record, i);
    }

    shared.waitDone(200);

    ASSERT_EQ(shared.order.size(), 200u);
    for (int i = 0; i < 200; i++) {
        EXPECT_EQ(shared.order[i], i);
    }

    /* The count is updated once the task returned */
    while (obj.tasksQueued() != 0) {
        std::this_thread::yield();
    }
}

TEST_F(TaskManagerTest, ABlockedObjectDoesNotDelayTheOthers)
{
    Shared shared;
    Object blocked(&shared);

    blocked.add(Object::Blocked);

    {
        std::unique_lock<std::mutex> held(shared.lock);
        shared.cond.wait(held, [&] { return shared.entered; });
    }

    /* Whatever the number of other objects, none waits behind |blocked| */
    std::vector<Object *> others;
    for (int i = 0; i < 32; i++) {
        others.push_back(new Object(&shared));
        others.back()->add(Object::Record, i);
    }

    shared.waitDone(32);

    EXPECT_EQ(blocked.tasksQueued(), 1);
    EXPECT_GE(m_Manager->workersCount(), 2);

    {
        std::lock_guard<std::mutex> held(shared.lock);
        shared.gate = true;
        shared.cond.notify_all();
    }

    shared.waitDone(33);

    for (Object *obj : others) {
        delete obj;
    }
}

TEST_F(TaskManagerTest, TasksOfAnObjectNeverRunTogether)
{
    Shared shared;
    std::vector<Object *> objects;

    for (int i = 0; i < 24; i++) {
        objects.push_back(new Object(&shared));
    }

    for (int n = 0; n < 40; n++) {
        for (Object *obj : objects) {
            obj->add(Object::Exclusive, n);
        }
    }

    shared.waitDone(24 * 40);

    EXPECT_LE(m_Manager->workersCount(), NIDIUM_TASKMANAGER_MAX_THREAD);

    for (Object *obj : objects) {
        /* Waits for the worker to leave the last task */
        delete obj;
    }

    /* m_Sequence can't be read after the delete : checked through a copy */
    Object last(&shared);
    for (int n = 0; n < 40; n++) {
        last.add(Object::Exclusive, n);
    }
    shared.waitDone(24 * 40 + 40);
    last.cancelTasks();

    ASSERT_EQ(last.m_Sequence.size(), 40u);
    for (int n = 0; n < 40; n++) {
        EXPECT_EQ(last.m_Sequence[n], n);
    }
}

TEST_F(TaskManagerTest, CancelDropsWhatDidNotStart)
{
    Shared shared;
    Object *obj = new Object(&shared);

    obj->add(Object::Blocked);

    {
        std::unique_lock<std::mutex> held(shared.lock);
        shared.cond.wait(held, [&] { return shared.entered; });
    }

    for (int i = 0; i < 10; i++) {
        obj->add(Object::Record, i);
    }

    EXPECT_EQ(obj->tasksQueued(), 11);

    /* The destructor waits for the task being executed */
    std::thread opener([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        std::lock_guard<std::mutex> held(shared.lock);
        shared.gate = true;
        shared.cond.notify_all();
    });

    delete obj;
    opener.join();

    std::lock_guard<std::mutex> held(shared.lock);

    EXPECT_EQ(shared.done, 1);
    EXPECT_EQ(shared.disposed, 10);
    EXPECT_TRUE(shared.order.empty());
}

TEST_F(TaskManagerTest, ObjectsDestroyedWhileTheirTasksRun)
{
    Shared shared;

    for (int round = 0; round < 200; round++) {
        Object *obj = new Object(&shared);

        for (int i = 0; i < 4; i++) {
            obj->add(Object::Record, i);
        }

        if (round % 2) {
            std::this_thread::yield();
        }

        /* Some of its tasks ran, one may be running : Record() checks the object */
        delete obj;
    }

    std::lock_guard<std::mutex> held(shared.lock);
    EXPECT_EQ(shared.done + shared.disposed, 800);
}

/* What is left to an object whose task runs while the manager stops */
TEST_F(TaskManagerTest, StopDropsTheTasksOfARunningObject)
{
    Shared shared;
    Object obj(&shared);

    obj.add(Object::Blocked);
    obj.add(Object::Record, 1);
    obj.add(Object::Record, 2);

    {
        std::unique_lock<std::mutex> held(shared.lock);
        shared.cond.wait(held, [&] { return shared.entered; });
    }

    std::thread opener([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        std::lock_guard<std::mutex> held(shared.lock);
        shared.gate = true;
        shared.cond.notify_all();
    });

    m_Manager->stopAll();
    opener.join();

    EXPECT_EQ(obj.tasksQueued(), 0);

    std::lock_guard<std::mutex> held(shared.lock);
    EXPECT_EQ(shared.done, 1);
    EXPECT_EQ(shared.disposed, 2);
}

TEST_F(TaskManagerTest, StopDropsTheTasks)
{
    Shared shared;
    Object blocked(&shared);
    Object waiting(&shared);

    /* All the workers are busy : the task of |waiting| can't start */
    std::vector<Object *> busy;
    for (int i = 0; i < NIDIUM_TASKMANAGER_MAX_THREAD; i++) {
        busy.push_back(new Object(&shared));
        busy.back()->add(Object::Blocked);
    }

    while (m_Manager->workersCount() < NIDIUM_TASKMANAGER_MAX_THREAD) {
        std::this_thread::yield();
    }

    waiting.add(Object::Record, 1);

    std::thread opener([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
        std::lock_guard<std::mutex> held(shared.lock);
        shared.gate = true;
        shared.cond.notify_all();
    });

    m_Manager->stopAll();
    opener.join();

    /* Nothing runs after that */
    waiting.add(Object::Record, 2);
    waiting.cancelTasks();

    for (Object *obj : busy) {
        delete obj;
    }

    std::lock_guard<std::mutex> held(shared.lock);
    EXPECT_TRUE(shared.order.empty());
    EXPECT_EQ(shared.done + shared.disposed, NIDIUM_TASKMANAGER_MAX_THREAD + 2);
}
