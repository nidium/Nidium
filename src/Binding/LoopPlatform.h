/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_loopplatform_h__
#define binding_loopplatform_h__

#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <vector>

#include "Binding/JSApi.h"
#include <libplatform/libplatform.h>

typedef struct _ape_global ape_global;

namespace Nidium {
namespace Binding {

class LoopTaskRunner;

/*
    The platform V8 is given : the default one of libplatform, which it
    forwards everything to, and which runs the tasks of an isolate on its
    thread when asked (v8::platform::PumpMessageLoop(), at the end of each
    turn of the loop : NidiumJS::RunPlatformTasks()).

    What it adds : when V8 posts a task for an isolate that has a loop
    (attach()), the loop is woken up (APE_loop_wakeup(), from any thread), so
    the task runs at the end of the turn that follows, instead of whenever
    something else makes the loop turn (up to a second for an idle
    application). For a delayed task, the loop of the isolate arms a timer at
    its time (armDelayed(), at the end of each turn).

    An isolate without a loop (a Thread) has its tasks run as before.
*/
class LoopPlatform : public v8::Platform
{
public:
    explicit LoopPlatform(std::unique_ptr<v8::Platform> platform);

    /* What PumpMessageLoop() and NotifyIsolateShutdown() are given */
    v8::Platform *defaultPlatform() const
    {
        return m_Default.get();
    }

    /* From the thread of the isolate : it runs |ape|, which can be woken up */
    void attach(v8::Isolate *isolate, ape_global *ape);
    /* From the thread of the isolate, before it's disposed */
    void forget(v8::Isolate *isolate);
    /* From the loop of the isolate, once its tasks ran : a timer for the next delayed one */
    void armDelayed(v8::Isolate *isolate);

    // {{{ v8::Platform : forwarded
    v8::PageAllocator *GetPageAllocator() override
    {
        return m_Default->GetPageAllocator();
    }

    v8::ThreadIsolatedAllocator *GetThreadIsolatedAllocator() override
    {
        return m_Default->GetThreadIsolatedAllocator();
    }

    size_t GetZeroSegmentSize() override
    {
        return m_Default->GetZeroSegmentSize();
    }

    void OnCriticalMemoryPressure() override
    {
        m_Default->OnCriticalMemoryPressure();
    }

    int NumberOfWorkerThreads() override
    {
        return m_Default->NumberOfWorkerThreads();
    }

    std::shared_ptr<v8::TaskRunner> GetForegroundTaskRunner(
        v8::Isolate *isolate,
        v8::TaskPriority priority) override;

    bool IdleTasksEnabled(v8::Isolate *isolate) override
    {
        return m_Default->IdleTasksEnabled(isolate);
    }

    std::unique_ptr<v8::ScopedBoostablePriority> CreateBoostablePriorityScope()
        override
    {
        return m_Default->CreateBoostablePriorityScope();
    }

    std::unique_ptr<v8::ScopedBlockingCall> CreateBlockingScope(
        v8::BlockingType type) override
    {
        return m_Default->CreateBlockingScope(type);
    }

    double MonotonicallyIncreasingTime() override
    {
        return m_Default->MonotonicallyIncreasingTime();
    }

    int64_t CurrentClockTimeMilliseconds() override
    {
        return m_Default->CurrentClockTimeMilliseconds();
    }

    double CurrentClockTimeMillis() override
    {
        return m_Default->CurrentClockTimeMillis();
    }

    double CurrentClockTimeMillisecondsHighResolution() override
    {
        return m_Default->CurrentClockTimeMillisecondsHighResolution();
    }

    StackTracePrinter GetStackTracePrinter() override
    {
        return m_Default->GetStackTracePrinter();
    }

    v8::TracingController *GetTracingController() override
    {
        return m_Default->GetTracingController();
    }

    void DumpWithoutCrashing() override
    {
        m_Default->DumpWithoutCrashing();
    }

    v8::HighAllocationThroughputObserver *GetHighAllocationThroughputObserver()
        override
    {
        return m_Default->GetHighAllocationThroughputObserver();
    }

protected:
    std::unique_ptr<v8::JobHandle> CreateJobImpl(
        v8::TaskPriority priority,
        std::unique_ptr<v8::JobTask> task,
        const v8::SourceLocation &location) override
    {
        return m_Default->CreateJob(priority, std::move(task), location);
    }

    void PostTaskOnWorkerThreadImpl(v8::TaskPriority priority,
                                    std::unique_ptr<v8::Task> task,
                                    const v8::SourceLocation &location) override
    {
        m_Default->PostTaskOnWorkerThread(priority, std::move(task), location);
    }

    void PostDelayedTaskOnWorkerThreadImpl(
        v8::TaskPriority priority,
        std::unique_ptr<v8::Task> task,
        double delay,
        const v8::SourceLocation &location) override
    {
        m_Default->PostDelayedTaskOnWorkerThread(priority, std::move(task),
                                                 delay, location);
    }
    // }}}

private:
    friend class LoopTaskRunner;

    /* What an isolate's runners wake up */
    struct Waker
    {
        void wake();
        void delayed(double time);

        /* Its loop, null before attach() and after forget() */
        std::mutex lock;
        ape_global *ape = nullptr;
        /* The times of the delayed tasks posted since the last turn */
        std::vector<double> posted;

        /* The runner of each priority, made once */
        std::map<int, std::shared_ptr<LoopTaskRunner>> runners;

        /* The thread of the loop only : the times still to come, and the timer armed */
        std::set<double> times;
        uint64_t timer   = 0;
        double timerTime = 0;
    };

    std::shared_ptr<Waker> find(v8::Isolate *isolate);
    static int TimerFired(void *arg);

    std::unique_ptr<v8::Platform> m_Default;

    std::mutex m_Lock;
    std::map<v8::Isolate *, std::shared_ptr<Waker>> m_Wakers;
};

} // namespace Binding
} // namespace Nidium

#endif
