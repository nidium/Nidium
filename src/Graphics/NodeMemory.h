/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_nodememory_h__
#define graphics_nodememory_h__

#include <stddef.h>
#include <stdint.h>

#include <memory>

#include "Binding/JSApi.h"

namespace Nidium {
namespace Graphics {

/*
    What the nodes, their boxes and their texts weigh in native memory, for V8 : it only sees the small JS object
    of each, and would keep thousands of the ones an application dropped. The weights are what the heap of the
    system has more of for one (10,000 of each, 2026-12-23).

    What is made is counted, and told at report() only : telling V8 can start a collection, which can delete
    nodes. The thread of the window only.
*/
class NodeMemory
{
public:
    static constexpr int64_t kNode = 880, kCanvas = 2600, kText = 7000;

    static void Add(int64_t bytes)
    {
        s_Bytes += bytes;
    }

    /* Only where nothing native holds a node that JS can have dropped */
    static void Report(v8::Isolate *cx)
    {
        if (s_Bytes != s_Reported) {
            const int64_t delta = s_Bytes - s_Reported;

            s_Reported = s_Bytes;
            Accounter()->Update(cx, delta);
        }
    }

    /* While JS makes many nodes, between two frames */
    static void ReportMany(v8::Isolate *cx)
    {
        if (s_Bytes - s_Reported >= kMany) {
            Report(cx);
        }
    }

    /*
        The isolate ends (the application is loaded again, another one has its own) : it's given back what it was told.
        The nodes that go with it are only counted.
    */
    static void Forget(v8::Isolate *cx)
    {
        if (s_Reported != 0) {
            s_Accounter->Decrease(cx, static_cast<size_t>(s_Reported));
            s_Reported = 0;
        }

        s_Accounter.reset();
    }

private:
    static constexpr int64_t kMany = 1024 * 1024;

    static v8::ExternalMemoryAccounter *Accounter()
    {
        /* It belongs to an isolate */
        if (!s_Accounter) {
            s_Accounter = std::make_unique<v8::ExternalMemoryAccounter>();
        }

        return s_Accounter.get();
    }

    static inline std::unique_ptr<v8::ExternalMemoryAccounter> s_Accounter;
    static inline int64_t s_Bytes    = 0;
    static inline int64_t s_Reported = 0;
};

} // namespace Graphics
} // namespace Nidium

#endif
