/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Binding/NativeProfile.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace Nidium {
namespace Binding {

const bool NativeProfile::s_Enabled = getenv("NIDIUM_NATIVE_PROFILE") != nullptr;

namespace {

/* The entries, as a list that is only added to (an entry is a static of the function it times) */
std::atomic<NativeProfile::Entry *> g_Entries{ nullptr };
std::mutex g_DumpLock;
uint64_t g_LastDump = 0;
/* The scope that is open in this thread */
thread_local void *t_Current = nullptr;
/* The ones that were opened by Begin(), the last one last */
thread_local std::vector<NativeProfile::Scope *> t_Named;

uint64_t Now()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

/* Seconds between two tables: what the variable says, 5 otherwise */
uint64_t Period()
{
    static const uint64_t period = [] {
        const char *value = getenv("NIDIUM_NATIVE_PROFILE");
        double seconds    = value ? atof(value) : 0;

        return static_cast<uint64_t>((seconds >= 0.5 ? seconds : 5) * 1e9);
    }();

    return period;
}

/*
    "JSGPUQueue::writeBuffer" out of what the compiler says of the function of ClassMapper
    that calls it : "... [T = Nidium::Binding::JSGPUQueue, U = &Nidium::Binding::JSGPUQueue::JS_writeBuffer, minarg = 3]"
*/
std::string Short(const char *name)
{
    std::string text(name);
    size_t at = text.find("U = ");

    if (at == std::string::npos) {
        return text;
    }

    text = text.substr(at + 4);
    text = text.substr(0, text.find_first_of(",];"));

    if (!text.empty() && text[0] == '&') {
        text.erase(0, 1);
    }

    for (const char *prefix : { "Nidium::Binding::", "Nidium::Graphics::", "JSStatic_", "JS_" }) {
        for (size_t found; (found = text.find(prefix)) != std::string::npos;) {
            text.erase(found, strlen(prefix));
        }
    }

    for (const auto &[from, to] : { std::pair{ "JSGetter_", "get " }, std::pair{ "JSSetter_", "set " } }) {
        if (size_t found = text.find(from); found != std::string::npos) {
            text.replace(found, strlen(from), to);
        }
    }

    return text;
}

} // namespace

NativeProfile::Entry::Entry(const char *name) : m_Name(name)
{
    m_Next = g_Entries.load(std::memory_order_relaxed);

    while (!g_Entries.compare_exchange_weak(m_Next, this)) {
    }
}

NativeProfile::Scope::Scope(Entry &entry)
    : m_Entry(entry), m_Parent(static_cast<Scope *>(t_Current)), m_Start(Now())
{
    t_Current = this;
}

NativeProfile::Scope::~Scope()
{
    uint64_t now = Now(), took = now - m_Start;

    m_Entry.m_Calls.fetch_add(1, std::memory_order_relaxed);
    m_Entry.m_Total.fetch_add(took, std::memory_order_relaxed);
    m_Entry.m_Self.fetch_add(took > m_Inside ? took - m_Inside : 0, std::memory_order_relaxed);
    t_Current = m_Parent;

    if (m_Parent) {
        m_Parent->m_Inside += took;
    } else if (now - g_LastDump > Period()) {
        Dump(now);
    }
}

void NativeProfile::Begin(const char *name)
{
    if (!s_Enabled) {
        return;
    }

    /* An entry for each name, which lasts as long as the process (the list of entries refers to it) */
    static std::mutex lock;
    static std::unordered_map<std::string, std::unique_ptr<Entry>> *named
        = new std::unordered_map<std::string, std::unique_ptr<Entry>>();
    Entry *entry;

    {
        std::lock_guard<std::mutex> guard(lock);
        auto found = named->find(name);

        if (found == named->end()) {
            found = named->emplace(name, nullptr).first;
            found->second.reset(new Entry(found->first.c_str()));
        }

        entry = found->second.get();
    }

    t_Named.push_back(new Scope(*entry));
}

void NativeProfile::End()
{
    if (!s_Enabled || t_Named.empty()) {
        return;
    }

    delete t_Named.back();
    t_Named.pop_back();
}

void NativeProfile::Dump(uint64_t now)
{
    std::unique_lock<std::mutex> lock(g_DumpLock, std::try_to_lock);

    if (!lock.owns_lock()) {
        return;
    }

    struct Row
    {
        std::string name;
        uint64_t calls, self, total;
    };

    std::vector<Row> rows;
    uint64_t self = 0;
    double seconds = g_LastDump ? (now - g_LastDump) / 1e9 : 0;
    bool first     = g_LastDump == 0;

    g_LastDump = now;

    for (Entry *entry = g_Entries.load(); entry; entry = entry->m_Next) {
        Row row{ Short(entry->m_Name), entry->m_Calls.exchange(0), entry->m_Self.exchange(0),
                 entry->m_Total.exchange(0) };

        if (row.calls) {
            self += row.self;
            rows.push_back(std::move(row));
        }
    }

    /* What was counted before the first table started isn't a period */
    if (first) {
        return;
    }

    std::sort(rows.begin(), rows.end(), [](const Row &a, const Row &b) { return a.self > b.self; });

    fprintf(stderr, "[profile] %.1f s, %.1f ms in what is timed (%.1f %% of the time)\n", seconds,
            self / 1e6, self / 1e7 / seconds);
    fprintf(stderr, "[profile] %9s %10s %10s %9s  %s\n", "calls", "self ms", "total ms", "us/call", "");

    for (size_t i = 0; i < rows.size() && i < 60; i++) {
        const Row &row = rows[i];

        fprintf(stderr, "[profile] %9llu %10.2f %10.2f %9.2f  %s\n",
                static_cast<unsigned long long>(row.calls), row.self / 1e6, row.total / 1e6,
                row.self / 1e3 / row.calls, row.name.c_str());
    }
}

} // namespace Binding
} // namespace Nidium
