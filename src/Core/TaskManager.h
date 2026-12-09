/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef core_taskmanager_h__
#define core_taskmanager_h__

#include <stdio.h>
#include <pthread.h>
#include <atomic>

#include "Core/Messages.h"
#include "Core/SharedMessages.h"

namespace Nidium {
namespace Core {

#define NIDIUM_TASKMANAGER_MAX_IDLE_THREAD 8
#define NIDIUM_TASKMANAGER_MAX_THREAD 16

// {{{ TaskManager
class Task;
class Managed;
class TaskManager
{
public:
    class workerInfo
    {
    public:
        workerInfo();
        ~workerInfo();

        void *work();
        void stop();
        void run();
        void addTask(Task *task);
        void cancelTasksFor(Managed *obj);
        void waitTerminate();

        void setManager(TaskManager *manager)
        {
            m_Manager = manager;
        }

        SharedMessages *getMessages()
        {
            return &m_Messages;
        }

    private:
        pthread_t m_Handle;
        pthread_mutex_t m_Lock;
        /* Held while a task is taken from the queue and its object locked */
        pthread_mutex_t m_DispatchLock;
        pthread_cond_t m_Cond;
        bool m_Stop;
        TaskManager *m_Manager;
        SharedMessages m_Messages;
    };

    TaskManager();
    ~TaskManager();
    int createWorker(int count = 1);
    void stopAll();

    workerInfo *getAvailableWorker();
    static TaskManager *GetManager();
    static void CreateManager();

private:
    struct
    {
        int count;
        int size;

        workerInfo *worker;
    } m_Threadpool;
};
// }}}

// {{{ Task
class Managed;
class Task
{
#define MAX_ARG 8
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

    Managed *getObject() const
    {
        return m_Obj;
    }

    Args m_Args;

    friend class Managed;

private:
    void setObject(Managed *obj)
    {
        m_Obj = obj;
    }

    Managed *m_Obj;
    task_func m_Func;
#undef MAX_ARG
};
// }}}

// {{{ Managed
class Managed : public Messages
{
public:
    Managed() : m_TaskQueued(0), m_Worker(NULL)
    {
        m_Manager = TaskManager::GetManager();
        pthread_mutex_init(&m_Lock, NULL);
    }

    ~Managed()
    {
        this->cancelTasks();
        pthread_mutex_destroy(&m_Lock);
    };

    /*
        Drop the tasks that didn't start and wait for the one being
        executed. A class whose tasks use its members must call this at
        the beginning of its destructor (without holding the tasks lock) :
        when ~Managed() runs these members are already destroyed.
    */
    void cancelTasks();

    inline pthread_mutex_t &getManagedLock() {
        return m_Lock;
    }

    bool hasTaskOrMessagePending() const {
        return m_TaskQueued || _m_CountMessagePending;
    }

    void addTask(Task *task);
    void lockTasks();
    void unlockTasks();
    std::atomic<int32_t> m_TaskQueued;

private:
    TaskManager *m_Manager;
    TaskManager::workerInfo *m_Worker;
    pthread_mutex_t m_Lock;
};
// }}}


} // namespace Core
} // namespace Nidium

#endif
