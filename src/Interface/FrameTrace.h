/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_frametrace_h__
#define interface_frametrace_h__

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

/*
    What happens of the frames, when a window doesn't show what it should : NIDIUM_TRACE_FRAMES=1
    prints a line on stderr each second, from the thread of the display (so also while the main
    one waits for something), with how many times each stage ran : the refreshes of the display,
    the loop that was woken for them, the ticks, the frames that were needed, run and drawn, the
    images given to the window and the ones that were sent to the window server, the resizes.
    The stage after which the numbers are zero is where it stops.
*/
namespace Nidium {
namespace Interface {

struct FrameTrace
{
    static inline const bool Enabled = getenv("NIDIUM_TRACE_FRAMES") != nullptr;

    static inline std::atomic<uint32_t> DisplayTicks{ 0 }, Woken{ 0 }, Ticks{ 0 }, TimerTicks{ 0 },
        Needed{ 0 }, Run{ 0 }, Drawn{ 0 }, Presents{ 0 }, Flushes{ 0 }, InLiveResize{ 0 },
        Resizes{ 0 }, LiveUpdates{ 0 },
        /* The canvases of WebGPU : textures asked, images that came of them, canvases given another size, and what was shown (what was just drawn, what was drawn at the size before, nothing) */
        GPUTextures{ 0 }, GPUImages{ 0 }, GPUResized{ 0 }, GPUShown{ 0 }, GPUShownOld{ 0 }, GPUShownNothing{ 0 };
    /* The size of the layer of the window and of the image that was given to it, in pixels */
    static inline std::atomic<int> LayerWidth{ 0 }, LayerHeight{ 0 }, ImageWidth{ 0 }, ImageHeight{ 0 };
    static inline std::atomic<uint64_t> LastLine{ 0 };

    static void Count(std::atomic<uint32_t> &what)
    {
        if (Enabled) {
            what.fetch_add(1, std::memory_order_relaxed);
        }
    }

    /* |now| in nanoseconds. From any thread, as often as wanted : a line a second */
    static void Line(uint64_t now)
    {
        uint64_t last = LastLine.load(std::memory_order_relaxed);

        if (!Enabled || now - last < 1000000000ULL || !LastLine.compare_exchange_strong(last, now)) {
            return;
        }

        auto take = [](std::atomic<uint32_t> &what) { return what.exchange(0, std::memory_order_relaxed); };

        fprintf(stderr,
                "[frames] display %u, loop woken %u, ticks %u (by the timer %u) | frames needed %u, run %u, "
                "drawn %u | given to the window %u, sent %u, in a live resize %u | resizes %u, updates "
                "of a live resize %u | window %dx%d, image %dx%d | WebGPU canvases: textures asked %u, "
                "images %u, resized %u, shown %u, the one before %u, nothing %u\n",
                take(DisplayTicks), take(Woken), take(Ticks), take(TimerTicks), take(Needed), take(Run),
                take(Drawn), take(Presents), take(Flushes), take(InLiveResize), take(Resizes),
                take(LiveUpdates), LayerWidth.load(), LayerHeight.load(), ImageWidth.load(),
                ImageHeight.load(), take(GPUTextures), take(GPUImages), take(GPUResized), take(GPUShown),
                take(GPUShownOld), take(GPUShownNothing));
    }
};

} // namespace Interface
} // namespace Nidium

#endif
