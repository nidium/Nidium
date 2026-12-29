//! The same thing for C : what nidium calls (src/Binding/StyloLibrary.h).

use std::ffi::c_void;

use style_dom::ElementState;

use crate::Doc;

unsafe fn text<'a>(pointer: *const u8, length: usize) -> &'a str {
    if pointer.is_null() || length == 0 {
        return "";
    }

    unsafe { std::str::from_utf8(std::slice::from_raw_parts(pointer, length)).unwrap_or("") }
}

unsafe fn doc<'a>(pointer: *mut c_void) -> &'a mut Doc {
    unsafe { &mut *(pointer as *mut Doc) }
}

/// The effects backdrop-filter has besides the functions of CSS, see crate::set_effects()
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_effects(effects: *const u8, length: usize) {
    crate::set_effects(unsafe { text(effects, length) });
}

#[unsafe(no_mangle)]
pub extern "C" fn nstylo_new(width: f32, height: f32, ratio: f32) -> *mut c_void {
    Box::into_raw(Doc::new(width, height, ratio)) as *mut c_void
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_free(pointer: *mut c_void) {
    drop(unsafe { Box::from_raw(pointer as *mut Doc) });
}

/// A stylesheet : its number, see Doc::add_sheet()
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_add_sheet(
    pointer: *mut c_void,
    css: *const u8,
    length: usize,
    user_agent: i32,
    url: *const u8,
    url_length: usize,
    media: *const u8,
    media_length: usize,
    before: u32,
) -> u32 {
    unsafe {
        doc(pointer).add_sheet(text(css, length), user_agent != 0, text(url, url_length), text(media, media_length), before)
    }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_remove_sheet(pointer: *mut c_void, sheet: u32) {
    unsafe { doc(pointer).remove_sheet(sheet) };
}

/// Who reads the sheets the next ones import, see ImportFn (null : nobody, they are ignored)
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_importer(pointer: *mut c_void, read: Option<crate::ImportFn>, context: *mut c_void) {
    unsafe { doc(pointer).set_importer(read, context) };
}

/// The @font-face rules, when they may have changed since the last call, see Doc::font_faces() : null otherwise.
/// Valid until the next call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_font_faces(pointer: *mut c_void, length: *mut usize) -> *const u8 {
    let doc = unsafe { doc(pointer) };

    match doc.font_faces() {
        Some(faces) => {
            doc.given_faces = faces;
            unsafe { *length = doc.given_faces.len() };
            doc.given_faces.as_ptr()
        },
        None => std::ptr::null(),
    }
}

/// Whether media queries are true of the window now
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_media_matches(pointer: *mut c_void, query: *const u8, length: usize) -> i32 {
    unsafe { doc(pointer).media_matches(text(query, length)) as i32 }
}

/// Whether a condition of @supports is true
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_supports(condition: *const u8, length: usize) -> i32 {
    unsafe { Doc::supports(text(condition, length)) as i32 }
}

unsafe fn give(value: &str, out: *mut u8, capacity: usize) -> usize {
    if value.len() <= capacity {
        unsafe { std::ptr::copy_nonoverlapping(value.as_ptr(), out, value.len()) };
    }

    value.len()
}

/// The value of a property in declarations, see Doc::declared() : its length, and nothing is written when
/// |out| is too small
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_declared(
    declarations: *const u8,
    length: usize,
    property: *const u8,
    property_length: usize,
    out: *mut u8,
    capacity: usize,
) -> usize {
    unsafe { give(&Doc::declared(text(declarations, length), text(property, property_length)), out, capacity) }
}

/// The names of the longhands, one per line, or of the ones |property| sets when it has a name : the same way
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_longhands(property: *const u8, length: usize, out: *mut u8, capacity: usize) -> usize {
    let names = if length == 0 { Doc::longhands() } else { Doc::longhands_set_by(unsafe { text(property, length) }) };

    unsafe { give(&names, out, capacity) }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_create(pointer: *mut c_void, name: *const u8, name_length: usize) -> u32 {
    unsafe { doc(pointer).create(text(name, name_length)) }
}

/// Makes a node hold elements without being one, see Doc::set_holder()
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_holder(pointer: *mut c_void, node: u32, document: bool) {
    unsafe { doc(pointer).set_holder(node, document) };
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_insert(pointer: *mut c_void, parent: u32, child: u32, before: u32) {
    unsafe { doc(pointer).insert(parent, child, before) };
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_remove(pointer: *mut c_void, node: u32) {
    unsafe { doc(pointer).remove(node) };
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_release(pointer: *mut c_void, node: u32) {
    unsafe { doc(pointer).release(node) };
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_classes(pointer: *mut c_void, node: u32, value: *const u8, length: usize) {
    unsafe { doc(pointer).set_classes(node, text(value, length)) };
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_id(pointer: *mut c_void, node: u32, value: *const u8, length: usize) {
    unsafe { doc(pointer).set_id(node, text(value, length)) };
}

/// |has| 0 : the attribute isn't there anymore
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_attribute(
    pointer: *mut c_void,
    node: u32,
    name: *const u8,
    name_length: usize,
    value: *const u8,
    value_length: usize,
    has: i32,
) {
    unsafe {
        doc(pointer).set_attribute(node, text(name, name_length), if has != 0 { Some(text(value, value_length)) } else { None })
    };
}

/// The bit of a state by the name of its pseudo-class, 0 for the ones that aren't states here
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_state_bit(name: *const u8, length: usize) -> u64 {
    let state = match unsafe { text(name, length) } {
        "hover" => ElementState::HOVER,
        "active" => ElementState::ACTIVE,
        "focus" => ElementState::FOCUS,
        "focus-visible" => ElementState::FOCUSRING,
        "focus-within" => ElementState::FOCUS_WITHIN,
        "checked" => ElementState::CHECKED,
        "disabled" => ElementState::DISABLED,
        "enabled" => ElementState::ENABLED,
        "link" => ElementState::UNVISITED,
        "required" => ElementState::REQUIRED,
        "optional" => ElementState::OPTIONAL_,
        /* ("read-only" is the rest) */
        "read-write" => ElementState::READWRITE,
        "placeholder-shown" => ElementState::PLACEHOLDER_SHOWN,
        "indeterminate" => ElementState::INDETERMINATE,
        "default" => ElementState::DEFAULT,
        "valid" => ElementState::VALID,
        _ => ElementState::empty(),
    };

    state.bits()
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_state(pointer: *mut c_void, node: u32, bits: u64) {
    unsafe { doc(pointer).set_state(node, bits) };
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_namespace(pointer: *mut c_void, node: u32, value: *const u8, length: usize) {
    unsafe { doc(pointer).set_namespace(node, text(value, length)) };
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_has_text(pointer: *mut c_void, node: u32, has: i32) {
    unsafe { doc(pointer).set_has_text(node, has != 0) };
}

/// Styles what has to be, and returns how many elements were
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_flush(pointer: *mut c_void) -> u32 {
    unsafe { doc(pointer).flush() }
}

/// The elements the last flush styled, each with the key of its style : index, key, index, key... (|count| numbers).
/// Two elements that have the same key have the same computed values, as long as the style of one of them is
/// retained (nstylo_retain_style()). Valid until the next flush.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_restyled(pointer: *mut c_void, count: *mut usize) -> *const u64 {
    let doc = unsafe { doc(pointer) };

    unsafe { *count = doc.restyled.len() };

    doc.restyled.as_ptr()
}

/// Does an element match a selector ? 1, 0, or -1 for what isn't a selector.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_matches(pointer: *mut c_void, node: u32, selector: *const u8, length: usize) -> i32 {
    match unsafe { doc(pointer).matches(node, text(selector, length)) } {
        Some(true) => 1,
        Some(false) => 0,
        None => -1,
    }
}

/// The closest element that matches a selector, from an element up, in |found| : 1, 0 when there is none, or -1 for
/// what isn't a selector.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_closest(
    pointer: *mut c_void,
    node: u32,
    selector: *const u8,
    length: usize,
    found: *mut u32,
) -> i32 {
    match unsafe { doc(pointer).closest(node, text(selector, length)) } {
        Some(u32::MAX) => 0,
        Some(index) => {
            unsafe { *found = index };
            1
        },
        None => -1,
    }
}

/// The elements under a node (0 : the whole tree) that match a selector, in the order of the tree : only the
/// first one unless |all|. Null for what isn't a selector. Valid until the next call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_query(
    pointer: *mut c_void,
    node: u32,
    selector: *const u8,
    length: usize,
    all: bool,
    count: *mut usize,
) -> *const u32 {
    let doc = unsafe { doc(pointer) };

    if !doc.query(node, unsafe { text(selector, length) }, all) {
        return std::ptr::null();
    }

    unsafe { *count = doc.found.len() };

    doc.found.as_ptr()
}

/// The size of the window, when it changes
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_viewport(pointer: *mut c_void, width: f32, height: f32, ratio: f32) {
    unsafe { doc(pointer).set_viewport(width, height, ratio) };
}

/// Whether the system is dark, for prefers-color-scheme, when it changes
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_color_scheme(pointer: *mut c_void, dark: i32) {
    unsafe { doc(pointer).set_color_scheme(dark != 0) };
}

/// What the system covers at the edges of the window, for env(safe-area-inset-*), when it changes
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_safe_area(pointer: *mut c_void, top: f32, right: f32, bottom: f32, left: f32) {
    unsafe { doc(pointer).set_safe_area(top, right, bottom, left) };
}

/// What the buttons of a window without title bar leave at its top, for env(titlebar-area-*), when it changes. No
/// height : it has a title bar
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_titlebar_area(pointer: *mut c_void, x: f32, y: f32, width: f32, height: f32) {
    unsafe { doc(pointer).set_titlebar_area((height > 0.).then_some([x, y, width, height])) };
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_clear_author_sheets(pointer: *mut c_void) {
    unsafe { doc(pointer).clear_author_sheets() };
}

/// Keeps the style of an element and gives its key, see Doc::retain_style()
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_retain_style(pointer: *mut c_void, node: u32) -> u64 {
    unsafe { doc(pointer).retain_style(node) as u64 }
}

#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_release_style(pointer: *mut c_void, key: u64) {
    unsafe { doc(pointer).release_style(key as usize) };
}

/// The properties nstylo_computed_list() gives, their names one per line. The bit of the style struct of each
/// is written in |structs| (|capacity| numbers) : see Doc::set_properties().
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_properties(
    pointer: *mut c_void,
    names: *const u8,
    length: usize,
    structs: *mut u32,
    capacity: usize,
) -> usize {
    let bits = unsafe { doc(pointer).set_properties(text(names, length)) };

    for (index, bit) in bits.iter().enumerate().take(capacity) {
        unsafe { *structs.add(index) = *bit };
    }

    bits.len()
}

/// The computed values of these properties for an element, the ones whose struct is in |structs| (every one
/// with all its bits), each followed by 0x1F : their length, and nothing is written when |out| (|capacity| bytes)
/// is too small for it : who asks then asks again with as much room. A value that is the one of the retained
/// style |key| (0 for none) is only 0x1E.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_computed_list(
    pointer: *mut c_void,
    node: u32,
    structs: u32,
    key: u64,
    out: *mut u8,
    capacity: usize,
) -> usize {
    let mut values = String::new();

    unsafe { doc(pointer).computed_list(node, structs, key as usize, &mut values) };

    if values.len() <= capacity {
        unsafe { std::ptr::copy_nonoverlapping(values.as_ptr(), out, values.len()) };
    }

    values.len()
}

/// The time of the transitions at the next flush, in seconds
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_set_time(pointer: *mut c_void, now: f64) {
    unsafe { doc(pointer) }.set_time(now);
}

/// When a transition moves next, see Doc::next_transition()
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_next_transition(pointer: *mut c_void) -> f64 {
    unsafe { doc(pointer) }.next_transition()
}

/// Takes the oldest thing that happened to a transition or to an animation : its element, what it is (see TransitionStep),
/// the seconds it ran, and the name of its property or its own, of which |size| bytes at most are written. Returns
/// the length of the name, 0 when nothing happened.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_take_transition(
    pointer: *mut c_void,
    node: *mut u32,
    step: *mut u32,
    elapsed: *mut f64,
    name: *mut u8,
    size: usize,
) -> usize {
    let events = &mut unsafe { doc(pointer) }.transition_events;

    if events.is_empty() {
        return 0;
    }

    let one = events.remove(0);
    let length = one.property.len().min(size);

    unsafe {
        *node = one.node;
        *step = one.step as u32;
        *elapsed = one.elapsed;
        std::ptr::copy_nonoverlapping(one.property.as_ptr(), name, length);
    }

    length
}

/// Plays an animation of a script, see Doc::animate(). 0 when nothing of it can be animated.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_animate(
    pointer: *mut c_void,
    node: u32,
    id: u32,
    css: *const u8,
    length: usize,
    easing: *const u8,
    easing_length: usize,
    timing: *const crate::Timing,
) -> i32 {
    unsafe { doc(pointer).animate(node, id, text(css, length), text(easing, easing_length), &*timing) as i32 }
}

/// The time of one of them changes, or it's stopped (|timing| is null). 0 when the node doesn't have it.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_time_animation(pointer: *mut c_void, node: u32, id: u32, timing: *const crate::Timing) -> i32 {
    unsafe { doc(pointer).time_animation(node, id, timing.as_ref()) as i32 }
}

/// See Doc::animated()
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_animated(pointer: *mut c_void, node: u32) -> u32 {
    unsafe { doc(pointer) }.animated(node)
}

/// The elements something animates now. Valid until the next call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_running(pointer: *mut c_void, count: *mut usize) -> *const u32 {
    let doc = unsafe { doc(pointer) };

    doc.running();
    unsafe { *count = doc.found.len() };

    doc.found.as_ptr()
}

/// Where the box of an element that is moved goes : as nstylo_moves(), from the start to the end
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_way(pointer: *mut c_void, node: u32, count: *mut usize) -> *const crate::Moved {
    let doc = unsafe { doc(pointer) };

    doc.way(node);
    unsafe { *count = doc.moved.len() };

    doc.moved.as_ptr()
}

/// See Doc::next_step()
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_next_step(pointer: *mut c_void) -> f64 {
    unsafe { doc(pointer) }.next_step()
}

/// The boxes that move without another style (|count| of them), each as nstylo_drawn() gives it. Valid until the next call.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_moves(pointer: *mut c_void, count: *mut usize) -> *const crate::Moved {
    let doc = unsafe { doc(pointer) };

    doc.moves();
    unsafe { *count = doc.moved.len() };
    doc.moved.as_ptr()
}

/// This one needs its style, see Doc::move_by_style()
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_move_by_style(pointer: *mut c_void, node: u32) {
    unsafe { doc(pointer) }.move_by_style(node);
}

/// How the box of an element is drawn : 16 numbers, see Doc::drawn(). 0 when it isn't styled.
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_drawn(pointer: *mut c_void, node: u32, out: *mut f32) -> i32 {
    match unsafe { doc(pointer).drawn(node) } {
        Some(values) => {
            unsafe { std::ptr::copy_nonoverlapping(values.as_ptr(), out, values.len()) };
            1
        },
        None => 0,
    }
}

/// The style structs that differ between a retained style and the one of an element, see Doc::style_changes()
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_style_changes(pointer: *mut c_void, key: u64, node: u32) -> u32 {
    unsafe { doc(pointer).style_changes(key as usize, node) }
}

/// See Doc::rules_key()
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_rules_key(pointer: *mut c_void, node: u32) -> u64 {
    unsafe { doc(pointer).rules_key(node) as u64 }
}

/// The same for a pseudo-element of the element, by its name without colons ("before")
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_computed_pseudo(
    pointer: *mut c_void,
    node: u32,
    pseudo: *const u8,
    pseudo_length: usize,
    property: *const u8,
    property_length: usize,
    displayed: i32,
    out: *mut u8,
    capacity: usize,
) -> usize {
    let value = unsafe { doc(pointer).computed_pseudo(node, text(pseudo, pseudo_length), text(property, property_length)) };
    let value = if displayed != 0 { crate::displayed_colors(value) } else { value };
    if value.len() <= capacity {
        unsafe { std::ptr::copy_nonoverlapping(value.as_ptr(), out, value.len()) };
    }

    value.len()
}

/// The computed value of a property as text in |out| (|capacity| bytes) : its length, and nothing is written
/// when it's longer (who asks then asks again with as much room)
#[unsafe(no_mangle)]
pub unsafe extern "C" fn nstylo_computed(
    pointer: *mut c_void,
    node: u32,
    property: *const u8,
    property_length: usize,
    displayed: i32,
    out: *mut u8,
    capacity: usize,
) -> usize {
    let value = unsafe { doc(pointer).computed_as(node, text(property, property_length), displayed != 0) };
    if value.len() <= capacity {
        unsafe { std::ptr::copy_nonoverlapping(value.as_ptr(), out, value.len()) };
    }

    value.len()
}
