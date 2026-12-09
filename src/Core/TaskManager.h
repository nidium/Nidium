/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_taskmanager_h__
#define core_taskmanager_h__

#include <stdio.h>
#include <pthread.h>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "Core/Messages.h"
#include "Core/SharedMessages.h"

namespace Nidium {
namespace Core {

#define NIDIUM_TASKMANAGER_MAX_THREAD 8

// {{{ TaskManager
class Task;
class Managed;

/*
    Runs the tasks of the Managed objects on worker threads.

    The tasks of an object are executed one after the other, in the order
    they were added, but not always by the same thread : an object with
    tasks waits in one list shared by all the workers, so an object whose
    task takes time never delays another one while a worker is free.
    The workers are created when they are needed.
*/
class TaskManager
{
public:
    /* The tasks of an object. It outlives the object while a worker has it */
    struct Queue;

    TaskManager();
    ~TaskManager();

    /*
        Stops the workers once their current task is done, and drops the
        tasks that didn't start. Nothing is executed after that.
    */
    void stopAll();

    /* Number of worker threads created so far */
    int workersCount();

    static TaskManager *GetManager();
    static void CreateManager();

private:
    friend class Managed;

    /* An object has (again) tasks to execute */
    void schedule(const std::shared_ptr<Queue> &queue);
    void work();
    /* Returns true if the object still has tasks */
    static bool RunOne(Queue &queue);

    std::mutex m_Lock;
    std::condition_variable m_Cond;
    /* The objects with tasks that no worker is executing */
    std::deque<std::shared_ptr<Queue>> m_Ready;
    std::vector<std::thread> m_Workers;
    /* Workers executing a task */
    int m_Busy   = 0;
    bool m_Stop  = false;
};
// }}}

// {{{ Task
class Task
{
public:
    typedef void (*task_func)(Task *arg);
    Task() : m_Obj(NULL), m_Func(NULL)
    {
    }

    void setFunction(task_func func)
    {
        m_Func = func;
    }

    task_func getFunction() const
    {
        return m_Func;
    }

    /*
        Called instead of the function when the task is dropped (its
        object cancelled it, or the manager stopped) : releases what the
        arguments own.
    */
    void setDisposer(task_func func)
    {
        m_Disposer = func;
    }

    Managed *getObject() const
    {
        return m_Obj;
    }

    Args m_Args;

    friend class Managed;
    friend class TaskManager;

private:
    void setObject(Managed *obj)
    {
        m_Obj = obj;
    }

    /* Deletes a task that won't be executed */
    void drop()
    {
        if (m_Disposer) {
            m_Disposer(this);
        }
        delete this;
    }

    Managed *m_Obj;
    task_func m_Func;
    task_func m_Disposer = nullptr;
};
// }}}

// {{{ Managed
class Managed : public Messages
{
public:
    Managed();
    ~Managed();

    /*
        Drop the tasks that didn't start and wait for the one being
        executed. A class whose tasks use its members must call this at
        the beginning of its destructor (without holding the tasks lock) :
        when ~Managed() runs these members are already destroyed.
        Never call it from a task of the object.
    */
    void cancelTasks();

    /* Held by the worker while it executes a task of the object */
    inline pthread_mutex_t &getManagedLock() {
        return m_Lock;
    }

    /* Number of tasks that aren't done */
    int tasksQueued() const;

    bool hasTaskOrMessagePending() const {
        return tasksQueued() || hasPendingMessages();
    }

    void addTask(Task *task);
    void lockTasks();
    void unlockTasks();

private:
    TaskManager *m_Manager;
    /* Created with the first task */
    std::shared_ptr<TaskManager::Queue> m_Queue;
    pthread_mutex_t m_Lock;
};
// }}}


} // namespace Core
} // namespace Nidium

#endif
