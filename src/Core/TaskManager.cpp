/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Core/TaskManager.h"

#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <pthread.h>
#include <atomic>

#include "Core/Utils.h"

namespace Nidium {
namespace Core {

// {{{ Preamble
static pthread_key_t gManager = 0;

struct TaskManager::Queue
{
    std::mutex lock;
    /* Signaled each time a task of the object is done */
    std::condition_variable done;
    std::deque<Task *> tasks;
    /* A worker is executing a task of the object, which is not in |tasks| */
    bool running = false;
    /* In the list of the manager, or held by a worker */
    bool scheduled = false;
    /* Tasks added and not done yet. Written with the lock held */
    std::atomic<int> pending{0};

    /* The tasks that didn't start will never do */
    void dropTasks(std::unique_lock<std::mutex> &held)
    {
        std::deque<Task *> dropped;

        dropped.swap(tasks);
        pending -= static_cast<int>(dropped.size());

        /* The disposers are not called with the lock held */
        held.unlock();
        for (Task *task : dropped) {
            task->drop();
        }
        held.lock();
    }
};
// }}}

// {{{ TaskManager
TaskManager::TaskManager()
{
}

bool TaskManager::RunOne(Queue &queue)
{
    Task *task;

    {
        std::lock_guard<std::mutex> lock(queue.lock);

        if (queue.tasks.empty()) {
            /* Cancelled since the object was scheduled */
            queue.scheduled = false;
            return false;
        }

        task = queue.tasks.front();
        queue.tasks.pop_front();
        queue.running = true;
    }

    /*
        The object can't be destroyed while |running| is set : its
        destructor waits in cancelTasks().
    */
    Managed *managed = task->getObject();

    managed->lockTasks();
    task->getFunction()(task);
    managed->unlockTasks();

    delete task;

    std::lock_guard<std::mutex> lock(queue.lock);

    /* From here the object may be gone : only the queue is used */
    queue.running = false;
    queue.pending--;

    bool more = !queue.tasks.empty();
    if (!more) {
        queue.scheduled = false;
    }

    queue.done.notify_all();

    return more;
}

void TaskManager::work()
{
    std::unique_lock<std::mutex> lock(m_Lock);

    for (;;) {
        m_Cond.wait(lock, [this] { return m_Stop || !m_Ready.empty(); });

        if (m_Stop) {
            return;
        }

        std::shared_ptr<Queue> queue = std::move(m_Ready.front());
        m_Ready.pop_front();
        m_Busy++;

        lock.unlock();
        /* One task, then the object goes back to the end of the list */
        bool more = RunOne(*queue);
        lock.lock();

        m_Busy--;

        if (more) {
            m_Ready.push_back(std::move(queue));
        }
    }
}

void TaskManager::schedule(const std::shared_ptr<Queue> &queue)
{
    std::lock_guard<std::mutex> lock(m_Lock);

    if (m_Stop) {
        /* The task stays in its queue until its object cancels it */
        return;
    }

    m_Ready.push_back(queue);

    /*
        Each worker that isn't executing a task takes one object of the
        list : one more is needed when there are more objects than that.
    */
    size_t available = m_Workers.size() - m_Busy;

    if (m_Ready.size() > available
        && m_Workers.size() < NIDIUM_TASKMANAGER_MAX_THREAD) {
        m_Workers.emplace_back([this] { this->work(); });
    }

    m_Cond.notify_one();
}

void TaskManager::stopAll()
{
    std::vector<std::thread> workers;
    std::deque<std::shared_ptr<Queue>> ready;

    {
        std::lock_guard<std::mutex> lock(m_Lock);

        m_Stop = true;
        workers.swap(m_Workers);
        ready.swap(m_Ready);
    }

    m_Cond.notify_all();

    for (std::thread &worker : workers) {
        worker.join();
    }

    for (std::shared_ptr<Queue> &queue : ready) {
        std::unique_lock<std::mutex> lock(queue->lock);

        queue->scheduled = false;
        queue->dropTasks(lock);
    }
}

int TaskManager::workersCount()
{
    std::lock_guard<std::mutex> lock(m_Lock);

    return static_cast<int>(m_Workers.size());
}

TaskManager *TaskManager::GetManager()
{
    if (gManager == 0) {
        return NULL;
    }
    return static_cast<TaskManager *>(pthread_getspecific(gManager));
}

void TaskManager::CreateManager()
{
    /*
        Don't recreate if TaskManager
        if already setup in the current thread
    */
    if (GetManager()) {
        return;
    }
    TaskManager *manager = new TaskManager();
    if (gManager == 0) {
        pthread_key_create(&gManager, NULL);
    }
    pthread_setspecific(gManager, manager);
}

TaskManager::~TaskManager()
{
    this->stopAll();

    if (GetManager() == this) {
        pthread_setspecific(gManager, NULL);
    }
}
// }}}

// {{{ Managed
Managed::Managed()
{
    m_Manager = TaskManager::GetManager();
    pthread_mutex_init(&m_Lock, NULL);
}

Managed::~Managed()
{
    this->cancelTasks();
    pthread_mutex_destroy(&m_Lock);
}

void Managed::lockTasks()
{
    pthread_mutex_lock(&m_Lock);
}

void Managed::unlockTasks()
{
    pthread_mutex_unlock(&m_Lock);
}

int Managed::tasksQueued() const
{
    return m_Queue ? m_Queue->pending.load() : 0;
}

void Managed::cancelTasks()
{
    if (!m_Queue) {
        return;
    }

    std::unique_lock<std::mutex> lock(m_Queue->lock);

    m_Queue->dropTasks(lock);

    /* Wait for the task being executed, if any */
    m_Queue->done.wait(lock, [this] { return !m_Queue->running; });
}

void Managed::addTask(Task *task)
{
    if (m_Manager == NULL) {
        ndm_log(NDM_LOG_WARN, "TaskManager", "addTask() : Unknown manager");
        task->drop();
        return;
    }

    if (!m_Queue) {
        m_Queue = std::make_shared<TaskManager::Queue>();
    }

    task->setObject(this);

    bool schedule;

    {
        std::lock_guard<std::mutex> lock(m_Queue->lock);

        m_Queue->tasks.push_back(task);
        m_Queue->pending++;

        /* Otherwise the worker that has the queue sees the new task */
        schedule           = !m_Queue->scheduled;
        m_Queue->scheduled = true;
    }

    if (schedule) {
        m_Manager->schedule(m_Queue);
    }
}
// }}}

} // namespace Core
} // namespace Nidium
