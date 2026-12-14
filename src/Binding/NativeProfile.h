/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_nativeprofile_h__
#define binding_nativeprofile_h__

#include <atomic>
#include <cstdint>
#include <optional>

/*
    What the natives cost: how many times each one is called by JS, and how long it takes.

    NIDIUM_NATIVE_PROFILE=5 in the environment times every native of the classes made with
    ClassMapper (methods, getters, setters: each one goes through a function of ClassMapper.h),
    and what NIDIUM_PROFILE_SCOPE("a name") is written in, and prints a table on stderr every
    5 seconds: calls, the time spent in the native itself ("self": without the natives it called,
    directly or through JS), the time with them ("total"), and what a call costs. Without the
    variable it's a test of a boolean in each native.

    A scope that isn't a native is how the time of JS is told: "frame callbacks" is everything
    the requestAnimationFrame() callbacks did, and its self time is what was JS (the natives
    they called are counted apart).

    JS can open scopes too : `__nidium__.profile.begin("a name")` and `__nidium__.profile.end()`
    (the frontend; `__nidium__.profile.enabled` tells if anything is timed, so that what wraps
    functions for it only does when it is). They are rows of the same table : the DOM does it
    for what it does at each frame (src/Embed/dom/profile.js).
*/
namespace Nidium {
namespace Binding {

class NativeProfile
{
public:
    struct Entry
    {
        /* What the compiler calls the function (__PRETTY_FUNCTION__), or the name of a scope */
        const char *m_Name;
        std::atomic<uint64_t> m_Calls{ 0 };
        /* Nanoseconds */
        std::atomic<uint64_t> m_Self{ 0 };
        std::atomic<uint64_t> m_Total{ 0 };
        Entry *m_Next = nullptr;

        explicit Entry(const char *name);
    };

    class Scope
    {
    public:
        explicit Scope(Entry &entry);
        ~Scope();

    private:
        Entry &m_Entry;
        Scope *m_Parent;
        uint64_t m_Start;
        /* What the scopes opened inside this one took */
        uint64_t m_Inside = 0;
    };

    /* Set before main() from the environment, never changed */
    static const bool s_Enabled;

    /*
        A scope that isn't the body of a function : opened and closed by two calls, in pairs
        (what JS times with `__nidium__.profile.begin(name)` and `end()`). Nothing when the
        profile isn't enabled.
    */
    static void Begin(const char *name);
    static void End();

private:
    static void Dump(uint64_t now);
};

/* At the top of a function that is a native: one entry for each function this is compiled in */
#define NIDIUM_PROFILE_SCOPE(name)                                             \
    std::optional<Nidium::Binding::NativeProfile::Scope> _nidium_profile;      \
    if (__builtin_expect(Nidium::Binding::NativeProfile::s_Enabled, 0)) {      \
        static Nidium::Binding::NativeProfile::Entry _nidium_entry(name);      \
        _nidium_profile.emplace(_nidium_entry);                                \
    }

#define NIDIUM_PROFILE_NATIVE() NIDIUM_PROFILE_SCOPE(__PRETTY_FUNCTION__)

} // namespace Binding
} // namespace Nidium

#endif
