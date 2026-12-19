/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/LoopPlatform.h"

#include <math.h>

#include <ape_events_loop.h>
#include <ape_timers_next.h>

namespace Nidium {
namespace Binding {

/* The task runner of an isolate V8 is given : the default one, then the loop woken up */
class LoopTaskRunner : public v8::TaskRunner
{
public:
    LoopTaskRunner(std::shared_ptr<v8::TaskRunner> runner,
                   std::shared_ptr<LoopPlatform::Waker> waker,
                   v8::Platform *platform)
        : m_Runner(std::move(runner)), m_Waker(std::move(waker)),
          m_Platform(platform)
    {
    }

    const std::shared_ptr<v8::TaskRunner> &runner() const
    {
        return m_Runner;
    }

    bool IdleTasksEnabled() override
    {
        return m_Runner->IdleTasksEnabled();
    }

    bool NonNestableTasksEnabled() const override
    {
        return m_Runner->NonNestableTasksEnabled();
    }

    bool NonNestableDelayedTasksEnabled() const override
    {
        return m_Runner->NonNestableDelayedTasksEnabled();
    }

protected:
    void PostTaskImpl(std::unique_ptr<v8::Task> task,
                      const v8::SourceLocation &location) override
    {
        m_Runner->PostTask(std::move(task), location);
        m_Waker->wake();
    }

    void PostNonNestableTaskImpl(std::unique_ptr<v8::Task> task,
                                 const v8::SourceLocation &location) override
    {
        m_Runner->PostNonNestableTask(std::move(task), location);
        m_Waker->wake();
    }

    /*
        The time is read once the task was posted : it's due for the default
        runner when it is for the loop
    */
    void PostDelayedTaskImpl(std::unique_ptr<v8::Task> task,
                             double delay,
                             const v8::SourceLocation &location) override
    {
        m_Runner->PostDelayedTask(std::move(task), delay, location);
        m_Waker->delayed(m_Platform->MonotonicallyIncreasingTime() + delay);
    }

    void PostNonNestableDelayedTaskImpl(
        std::unique_ptr<v8::Task> task,
        double delay,
        const v8::SourceLocation &location) override
    {
        m_Runner->PostNonNestableDelayedTask(std::move(task), delay, location);
        m_Waker->delayed(m_Platform->MonotonicallyIncreasingTime() + delay);
    }

    void PostIdleTaskImpl(std::unique_ptr<v8::IdleTask> task,
                          const v8::SourceLocation &location) override
    {
        m_Runner->PostIdleTask(std::move(task), location);
    }

private:
    std::shared_ptr<v8::TaskRunner> m_Runner;
    std::shared_ptr<LoopPlatform::Waker> m_Waker;
    v8::Platform *m_Platform;
};

// {{{ Waker
void LoopPlatform::Waker::wake()
{
    std::lock_guard<std::mutex> guard(lock);

    if (ape) {
        APE_loop_wakeup(ape);
    }
}

void LoopPlatform::Waker::delayed(double time)
{
    std::lock_guard<std::mutex> guard(lock);

    if (ape) {
        posted.push_back(time);
        /* Its timer is armed by the loop */
        APE_loop_wakeup(ape);
    }
}
// }}}

LoopPlatform::LoopPlatform(std::unique_ptr<v8::Platform> platform)
    : m_Default(std::move(platform))
{
}

std::shared_ptr<LoopPlatform::Waker> LoopPlatform::find(v8::Isolate *isolate)
{
    std::lock_guard<std::mutex> guard(m_Lock);
    auto found = m_Wakers.find(isolate);

    return found == m_Wakers.end() ? nullptr : found->second;
}

/*
    V8 asks for the runners of an isolate when it makes it (and keeps them) :
    before attach() tells its loop. Each isolate gets its own, which wake up
    nothing until then.
*/
std::shared_ptr<v8::TaskRunner> LoopPlatform::GetForegroundTaskRunner(
    v8::Isolate *isolate,
    v8::TaskPriority priority)
{
    std::shared_ptr<v8::TaskRunner> runner
        = m_Default->GetForegroundTaskRunner(isolate, priority);

    if (!runner || !isolate) {
        return runner;
    }

    std::lock_guard<std::mutex> guard(m_Lock);
    std::shared_ptr<Waker> &waker = m_Wakers[isolate];

    if (!waker) {
        waker = std::make_shared<Waker>();
    }

    std::shared_ptr<LoopTaskRunner> &loopRunner
        = waker->runners[static_cast<int>(priority)];

    if (!loopRunner || loopRunner->runner() != runner) {
        loopRunner
            = std::make_shared<LoopTaskRunner>(runner, waker, m_Default.get());
    }

    return loopRunner;
}

void LoopPlatform::attach(v8::Isolate *isolate, ape_global *ape)
{
    /* As V8 would, so that it exists */
    this->GetForegroundTaskRunner(isolate, v8::TaskPriority::kUserBlocking);

    std::shared_ptr<Waker> waker = this->find(isolate);
    std::lock_guard<std::mutex> guard(waker->lock);

    waker->ape = ape;
}

void LoopPlatform::forget(v8::Isolate *isolate)
{
    std::shared_ptr<Waker> waker;

    {
        std::lock_guard<std::mutex> guard(m_Lock);
        auto found = m_Wakers.find(isolate);

        if (found == m_Wakers.end()) {
            return;
        }

        waker = found->second;
        m_Wakers.erase(found);
    }

    std::lock_guard<std::mutex> guard(waker->lock);

    if (waker->ape && waker->timer) {
        APE_timer_clearbyid(waker->ape, waker->timer, 1);
    }

    /* The runners V8 still has wake up nothing anymore */
    waker->ape   = nullptr;
    waker->timer = 0;
    waker->posted.clear();
    /* They refer to it */
    waker->runners.clear();
}

int LoopPlatform::TimerFired(void *arg)
{
    Waker *waker = static_cast<Waker *>(arg);

    /* The end of this turn runs the task, and arms the timer of the next one */
    waker->timer = 0;

    return 0;
}

void LoopPlatform::armDelayed(v8::Isolate *isolate)
{
    std::shared_ptr<Waker> waker = this->find(isolate);
    ape_global *ape;

    if (!waker) {
        return;
    }

    {
        std::lock_guard<std::mutex> guard(waker->lock);

        ape = waker->ape;
        waker->times.insert(waker->posted.begin(), waker->posted.end());
        waker->posted.clear();
    }

    if (!ape) {
        return;
    }

    /* Its tasks ran before : the ones that were due are done */
    double now = m_Default->MonotonicallyIncreasingTime();

    waker->times.erase(waker->times.begin(), waker->times.upper_bound(now));

    if (waker->times.empty()) {
        return;
    }

    double next = *waker->times.begin();

    if (waker->timer && waker->timerTime <= next) {
        return;
    }

    if (waker->timer) {
        APE_timer_clearbyid(ape, waker->timer, 1);
    }

    /* A millisecond more : the timer may not fire before the task is due */
    double ms = ceil((next - now) * 1000) + 1;
    ape_timer_t *timer
        = APE_timer_create(ape, static_cast<int>(fmin(ms, 3600000)),
                           LoopPlatform::TimerFired, waker.get());

    waker->timer     = APE_timer_getid(timer);
    waker->timerTime = next;

    /*
        The end of a turn comes after the loop computed how long it waits (its
        timers then) : once more, for it to count this one
    */
    APE_loop_wakeup(ape);
}

} // namespace Binding
} // namespace Nidium
