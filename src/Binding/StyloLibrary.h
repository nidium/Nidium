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
    (tools/stylo-host, see its capi.rs). The host is linked in the frontend (not in the server, which has
    no library), and another build of it can be loaded instead from the path NIDIUM_STYLO_LIB gives.
*/

namespace Nidium {
namespace Binding {

/*
    The functions of the host : X(member of StyloLibrary, symbol, result, parameters).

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
    setViewport      the size of the window and the pixels of a unit, when they change : media queries,
                     vw and vh
    setSafeArea      what the system covers at the edges of the window (top, right, bottom, left, in
                     points), when it changes : env(safe-area-inset-*)
*/
#define NIDIUM_STYLO_FUNCTIONS(X)                                                                          \
    X(create, nstylo_new, void *, (float, float, float))                                                   \
    X(free, nstylo_free, void, (void *))                                                                   \
    X(addSheet, nstylo_add_sheet, uint32_t,                                                                \
      (void *, const char *, size_t, int, const char *, size_t, const char *, size_t, uint32_t))           \
    X(removeSheet, nstylo_remove_sheet, void, (void *, uint32_t))                                          \
    X(setImporter, nstylo_set_importer, void,                                                              \
      (void *, const char *(*)(void *, const char *, size_t, size_t *), void *))                           \
    X(mediaMatches, nstylo_media_matches, int32_t, (void *, const char *, size_t))                         \
    X(supports, nstylo_supports, int32_t, (const char *, size_t))                                          \
    X(declared, nstylo_declared, size_t, (const char *, size_t, const char *, size_t, char *, size_t))     \
    X(longhands, nstylo_longhands, size_t, (char *, size_t))                                               \
    X(createNode, nstylo_create, uint32_t,                                                                 \
      (void *, const char *, size_t, const char *, size_t, const char *, size_t))                          \
    X(insert, nstylo_insert, void, (void *, uint32_t, uint32_t, uint32_t))                                 \
    X(remove, nstylo_remove, void, (void *, uint32_t))                                                     \
    X(release, nstylo_release, void, (void *, uint32_t))                                                   \
    X(parent, nstylo_parent, uint32_t, (void *, uint32_t))                                                 \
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
    X(styleChanges, nstylo_style_changes, uint32_t, (void *, uint64_t, uint32_t))                          \
    X(setViewport, nstylo_set_viewport, void, (void *, float, float, float))                              \
    X(setSafeArea, nstylo_set_safe_area, void, (void *, float, float, float, float))                      \
    X(setColorScheme, nstylo_set_color_scheme, void, (void *, int))                                         \
    X(matches, nstylo_matches, int32_t, (void *, uint32_t, const char *, size_t))                          \
    X(closest, nstylo_closest, int32_t, (void *, uint32_t, const char *, size_t, uint32_t *))              \
    X(query, nstylo_query, const uint32_t *, (void *, uint32_t, const char *, size_t, bool, size_t *))

struct StyloLibrary
{
#define NIDIUM_STYLO_MEMBER(member, symbol, result, parameters) result(*member) parameters;
    NIDIUM_STYLO_FUNCTIONS(NIDIUM_STYLO_MEMBER)
#undef NIDIUM_STYLO_MEMBER
};

/* Made once : null when there is no library, or when the one NIDIUM_STYLO_LIB names isn't the one this was written for */
const StyloLibrary *LoadStyloLibrary();

} // namespace Binding
} // namespace Nidium

#endif
