/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_stylolibrary_h__
#define binding_stylolibrary_h__

#include <cstddef>
#include <cstdint>

/*
    Stylo, the style engine of Servo and Firefox, behind the C interface of its host
    (tools/stylo-host, see its capi.rs), which is linked in the frontend.

    The functions of the host : X(name in Binding::Stylo, symbol, result, parameters).

    computedPseudo   as computed, for a pseudo-element of the element : its name without colons
                     ("before"), then the property
    restyled         the elements the last flush styled, each with the key of its style : index, key,
                     index, key...
    retainStyle      keeps the style an element has, and gives its key : the same for the elements that
                     have the same computed values
    setProperties    the properties computedList() gives the values of, one name per line : the bit of
                     the style struct of each is written (0 for a name the engine doesn't have). Returns
                     how many they are.
    computedList     their computed values for an element, the ones whose struct is in the mask (every
                     one with all its bits), each followed by 0x1F : their length, and nothing is written when
                     it's more than the room given (as for computed) : ask again with as much
    matches          does an element match a selector : 1, 0, or -1 for what isn't a selector
    closest          the closest element that does, from an element up : 1 and the element, 0, or -1
    query            the elements under a node (0 : the tree) that do, in the order of the tree, only the
                     first unless asked for all : null for what isn't a selector. Valid until the next call.
    styleChanges     the style structs that differ between a retained style (its key) and the one an
                     element has : every bit when it can't tell
    rulesKey         the same number for the elements that match the same rules, whatever their style attribute : a hint
    setEffects       the functions backdrop-filter has besides the ones of CSS (LibraryEffect::Describe()), once,
                     before anything is parsed
    fontFaces        the @font-face rules when they may have changed since the last call (null otherwise), as
                     Doc::font_faces() writes them. Valid until the next call.
    setViewport      the size of the window and the pixels of a unit, when they change : media queries,
                     vw and vh
    setSafeArea      what the system covers at the edges of the window (top, right, bottom, left, in
                     points), when it changes : env(safe-area-inset-*)
    setTitleBarArea  what the buttons of a window without title bar leave at its top (x, y, width, height, in
                     points, no height : it has one), when it changes : env(titlebar-area-*)
*/
#define NIDIUM_STYLO_FUNCTIONS(X)                                                                          \
    X(setEffects, nstylo_set_effects, void, (const char *, size_t))                                        \
    X(create, nstylo_new, void *, (float, float, float))                                                   \
    X(free, nstylo_free, void, (void *))                                                                   \
    X(addSheet, nstylo_add_sheet, uint32_t,                                                                \
      (void *, const char *, size_t, int, const char *, size_t, const char *, size_t, uint32_t))           \
    X(removeSheet, nstylo_remove_sheet, void, (void *, uint32_t))                                          \
    X(setImporter, nstylo_set_importer, void,                                                              \
      (void *, const char *(*)(void *, const char *, size_t, size_t *), void *))                           \
    X(fontFaces, nstylo_font_faces, const char *, (void *, size_t *))                                      \
    X(mediaMatches, nstylo_media_matches, int32_t, (void *, const char *, size_t))                         \
    X(supports, nstylo_supports, int32_t, (const char *, size_t))                                          \
    X(declared, nstylo_declared, size_t, (const char *, size_t, const char *, size_t, char *, size_t))     \
    X(longhands, nstylo_longhands, size_t, (const char *, size_t, char *, size_t))                         \
    X(createNode, nstylo_create, uint32_t, (void *, const char *, size_t))                                 \
    X(setHolder, nstylo_set_holder, void, (void *, uint32_t, bool))                                        \
    X(insert, nstylo_insert, void, (void *, uint32_t, uint32_t, uint32_t))                                 \
    X(remove, nstylo_remove, void, (void *, uint32_t))                                                     \
    X(release, nstylo_release, void, (void *, uint32_t))                                                   \
    X(setClasses, nstylo_set_classes, void, (void *, uint32_t, const char *, size_t))                      \
    X(setId, nstylo_set_id, void, (void *, uint32_t, const char *, size_t))                                \
    X(setAttribute, nstylo_set_attribute, void,                                                            \
      (void *, uint32_t, const char *, size_t, const char *, size_t, int))                                 \
    X(stateBit, nstylo_state_bit, uint64_t, (const char *, size_t))                                        \
    X(setState, nstylo_set_state, void, (void *, uint32_t, uint64_t))                                      \
    X(setNamespace, nstylo_set_namespace, void, (void *, uint32_t, const char *, size_t))                  \
    X(setHasText, nstylo_set_has_text, void, (void *, uint32_t, int))                                      \
    X(flush, nstylo_flush, uint32_t, (void *))                                                             \
    X(computed, nstylo_computed, size_t, (void *, uint32_t, const char *, size_t, int, char *, size_t))    \
    X(computedPseudo, nstylo_computed_pseudo, size_t,                                                      \
      (void *, uint32_t, const char *, size_t, const char *, size_t, int, char *, size_t))                 \
    X(restyled, nstylo_restyled, const uint64_t *, (void *, size_t *))                                     \
    X(clearAuthorSheets, nstylo_clear_author_sheets, void, (void *))                                       \
    X(retainStyle, nstylo_retain_style, uint64_t, (void *, uint32_t))                                      \
    X(releaseStyle, nstylo_release_style, void, (void *, uint64_t))                                        \
    X(setProperties, nstylo_set_properties, size_t, (void *, const char *, size_t, uint32_t *, size_t))    \
    X(computedList, nstylo_computed_list, size_t, (void *, uint32_t, uint32_t, uint64_t, char *, size_t))  \
    X(setTime, nstylo_set_time, void, (void *, double))                                                    \
    X(nextTransition, nstylo_next_transition, double, (void *))                                            \
    X(takeTransition, nstylo_take_transition, size_t,                                                      \
      (void *, uint32_t *, uint32_t *, double *, char *, size_t))                                          \
    X(animate, nstylo_animate, int32_t,                                                                    \
      (void *, uint32_t, uint32_t, const char *, size_t, const char *, size_t, const NstyloTiming *)) \
    X(timeAnimation, nstylo_time_animation, int32_t, (void *, uint32_t, uint32_t, const NstyloTiming *))   \
    X(animated, nstylo_animated, uint32_t, (void *, uint32_t))                                             \
    X(running, nstylo_running, const uint32_t *, (void *, size_t *))                                       \
    X(way, nstylo_way, const NstyloMoved *, (void *, uint32_t, size_t *))                                  \
    X(nextStep, nstylo_next_step, double, (void *))                                                        \
    X(moves, nstylo_moves, const NstyloMoved *, (void *, size_t *))                                        \
    X(moveByStyle, nstylo_move_by_style, void, (void *, uint32_t))                                         \
    X(drawn, nstylo_drawn, int32_t, (void *, uint32_t, float *))                                           \
    X(styleChanges, nstylo_style_changes, uint32_t, (void *, uint64_t, uint32_t))                          \
    X(rulesKey, nstylo_rules_key, uint64_t, (void *, uint32_t))                                            \
    X(setViewport, nstylo_set_viewport, void, (void *, float, float, float))                              \
    X(setSafeArea, nstylo_set_safe_area, void, (void *, float, float, float, float))                      \
    X(setTitleBarArea, nstylo_set_titlebar_area, void, (void *, float, float, float, float))              \
    X(setColorScheme, nstylo_set_color_scheme, void, (void *, int))                                         \
    X(matches, nstylo_matches, int32_t, (void *, uint32_t, const char *, size_t))                          \
    X(closest, nstylo_closest, int32_t, (void *, uint32_t, const char *, size_t, uint32_t *))              \
    X(query, nstylo_query, const uint32_t *, (void *, uint32_t, const char *, size_t, bool, size_t *))

extern "C" {
/* A box that moves without another style : Moved in the host */
struct NstyloMoved
{
    uint32_t node;
    float values[16];
};

/* When an animation of a script is played : Timing in the host */
struct NstyloTiming
{
    /* Seconds : the end of its delay, and one iteration */
    double startedAt, duration;
    double iterations;
    /* The iterations it's paused at, NaN when it isn't */
    double paused;
    /* 0 : normal, 1 : reverse, 2 : alternate, 3 : alternate-reverse */
    uint32_t direction;
    /* 0 : none, 1 : forwards, 2 : backwards, 3 : both. And 4 : what has nothing in between isn't animated */
    uint32_t fill;
};

#define NIDIUM_STYLO_DECLARE(name, symbol, result, parameters) result symbol parameters;
NIDIUM_STYLO_FUNCTIONS(NIDIUM_STYLO_DECLARE)
#undef NIDIUM_STYLO_DECLARE
}

namespace Nidium {
namespace Binding {
namespace Stylo {

#define NIDIUM_STYLO_NAME(name, symbol, result, parameters) inline constexpr auto name = symbol;
NIDIUM_STYLO_FUNCTIONS(NIDIUM_STYLO_NAME)
#undef NIDIUM_STYLO_NAME

} // namespace Stylo
} // namespace Binding
} // namespace Nidium

#endif
