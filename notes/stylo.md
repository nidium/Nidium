# Stylo, the style engine

**Stylo**, the style engine of Servo and Firefox, is the only style engine (since 2026-12-18: the cascade in
JS, `cascade.js`, and the selector engine in C++, `src/Style` with `StyleNode` and `StyleRules`, were
removed, with the switches that chose between them). It styles the display tree ([graphics.md](graphics.md)), so every document,
and what is native never knows the DOM (`ROADMAP.md`).

`tools/stylo-host` (Rust, a C interface: `capi.rs`) hosts it, and `Binding/StyloLibrary.{h,cpp}` is what
calls the host (`NIDIUM_STYLO_FUNCTIONS` is the list of its functions: one added to `capi.rs` is added there).
`lib.rs` has the tree and the document, `animations.rs` what moves, `tests.rs` the tests.

What the host does that Stylo doesn't for such a tree: each child of the root is a root (`roots()`, each a
`:root`); names keep their case and have no namespace unless they are given one (the DOM gives the one of
HTML); `known()` renames the properties nidium has under another name, in declarations only; the colors
given to what paints are sRGB (`displayed_colors()`: `oklch()`, `color()`... converted, `getComputedStyle()`
keeps the computed value); `style_changes()` tells which structs of a style differ from the one before
(`struct_bit()`: a property that isn't in its list is read again at each restyle, one in the wrong struct would change without being
displayed, which a test looks for with the list of `ComputedDisplayStyle.cpp`), the color of the text
included, which `currentcolor` follows; a value that doesn't fit the buffer of the caller gives its length,
and C++ asks again (`Styler::read()`). It reads no file: a sheet is given as its text, with its
URL and its media queries, and gets a number (`add_sheet()`, which puts it after the others or before
the one `before` names; `remove_sheet()`): one that comes or goes only invalidates what its rules can be
about. What a sheet imports is asked, while it's parsed, to who gives it (`Importer`, a
`StylesheetLoader` of Stylo over a callback: the `importer` of `tree.addSheet()`), 8 levels deep at most;
what can't be read is an empty sheet. It tells the `@font-face` rules that apply
(`font_faces()`, see [skia.md](skia.md)). It also tells what CSS says without a tree: whether media queries
match the window (`media_matches()`), a condition of `@supports` (`supports()`), what declarations give
a property (`declared()`: a longhand of a shorthand, a shorthand of its longhands), the longhands
(`longhands()`). These are `tree.matchMedia()`, `DisplayTree.supports()`, `declared()` and `longhands()`
for JS, and `node.computed(property, pseudo, true)` gives colors as they are painted. It also answers the selectors (`matches()`, `closest()`, `query()`:
`style::dom_apis`, a cache of parsed selectors), which `DisplayNode` has for JS.

Stylo has no stable interface: `Cargo.toml` pins the commit the host was written against. Many features of CSS are
behind preferences that are off by default, without a word (`:has()` never matched until 2026-12-17): `prefs()` in
`lib.rs` turns on the ones nidium has; look at `stylo_static_prefs/preferences.toml` first when something is ignored.
What a `:has()` depends on isn't followed by Stylo in such a host: `has_changed()` and `restyle_anchors()` do it.

A panic of the host ends the application.

## Tests and build

Stylo is the commit `tools/stylo-host/Cargo.toml` names, built from `build/deps/stylo` (a dependency of its own,
the archive of that commit) with `patch/stylo_safe_area.patch`: the device of Servo answered 0 for
`env(safe-area-inset-*)`, it answers what the embedder gives now (`MediaData::safe_area_insets`,
`Doc::set_safe_area()`, `nstylo_set_safe_area()`; `UIInterface::setSafeArea()` on the side of nidium, which iOS
calls). And `patch/stylo_color_scheme.patch`: the system colors (`Canvas`, `Field`, what the fields are drawn
with) followed the preference of the system on an element with `color-scheme: normal`, so a page that never said it
could be dark got dark fields; they stay light now, as in browsers (`Device::is_dark_color_scheme()`).

The device has what the system says (2026-12-18): `prefers-color-scheme` from `UIInterface::isDark()`
(`SDL_GetSystemTheme()` and `SDL_EVENT_SYSTEM_THEME_CHANGED`; on iOS the trait `userInterfaceStyle` of the view,
`registerForTraitChanges`), given by `DisplayTree::syncViewport()` to `Doc::set_color_scheme()` and kept when the
viewport changes; scripts get `window.colorScheme` and `colorschemechange`, the lists of `matchMedia()` fire `change`
(a list that was listened to is kept alive: a script often keeps only the listener). `pointer` and `hover` are
Stylo's default for the target (`PointerCapabilities::default()`): `coarse` and `none` on iOS, `fine` and `hover`
elsewhere.

`patch/stylo_effects.patch` (2026-12-27) lets the embedder add functions to `backdrop-filter`: `Filter::Effect`, in
`values/embedder_effects.rs`, which knows no effect: `nstylo_set_effects()` gives the names, the parameters and their defaults
(`Graphics/EffectLibrary.h`), once for the process and before anything is parsed. Specified values keep what was written, computed
ones have every parameter (the ones at their default aren't written), which is what is animated; `none` is all of them at 0. In
`filter` they aren't valid.

Cargo takes its eleven crates from there instead of git: `[patch]` given on its command line by cmake (the
directory of the dependencies can be another one), and in `tools/stylo-host/.cargo/config.toml` for `build/deps`.
`Cargo.lock` has them without source. Another commit of Stylo: its URL and SHA-256 in `cmake/Dependencies.cmake`,
the patch made again, and the lock updated (`cargo fetch` without `--locked`, with the same `[patch]`).

**Another window size** (`set_viewport()`, 2026-12-28) only styles again what depends on it: the elements whose style has a length of the
viewport (`invalidation::viewport_units`, cascaded only), and everything when the result of a media query changed or the ratio did.
`Stylist::force_stylesheet_origins_dirty()` has the selectors of the whole document matched again even when it's given no origin: it's only
called with one. Asked at each step of a resize: 43,800 elements with 429 `@scope`, 18 ms (the layout and the walk), 135 to 2,700 before.

Another window size, color scheme or safe area is another `Device` for Stylo, which forgets the font of the root element
and only tells it again when it changes: `Doc::set_device()` copies it (without it, `rem` counts from 16 px).

**A style attribute that changes** (`Changing` in the host): what a script animates is the value of the same declarations each time. When two
texts only differ by the values of at most 6 declarations, whose longhands nothing else in the text sets, only these values are parsed, and
put at the same places in a copy of the block. Which ones they are is kept on the node: the next text is only compared around them.
Anything that needs a real parser (a string, a comment, `!important`, an unknown property) goes through the whole parse, and so does a
value that isn't valid. `a_style_is_patched_as_it_would_be_parsed` compares both on 200,000 random texts. What only moves or fades a box
(`kDrawPart`, `kLayoutPart`) copies the `DisplayStyle` before. Measured 2026-12-23, millions of instructions a frame for 1,000 elements:
`transform` 102 to 66, `opacity` 87 to 63, `left` 101 to 78, `background` 105 to 99, a class 62 to 53; a text with other names 178 as before.
What is left is mostly the cascade of Stylo, then `style_changes()` and the copies of the styles.

**CSS transitions** are the ones of Stylo in its Servo mode (`style::animation`): it starts them when a computed value changes, turns them
back, cancels them, and gives their values as a rule above the others (`transition_rule()`). The host has the clock. `Doc::set_time()`, before
each flush, starts and ends the ones whose time came, and asks for a traversal of the elements that move only (`AnimationOnly`, whose rules
aren't matched again), run before the usual one. The clock is the one of the frames while a transition runs, and the time of now when
none does (the last frame can be old). `DisplayTree::needsFrame()` asks for a frame while one runs, or once its delay is over: nothing is
drawn during a delay. The events are kept by the tree and dispatched at the start of the next frame, before the layout
(`tellTransitions()` in `dom/display.js`): a listener can change the document. An element that leaves the document loses its style if it has
transitions (`forget_styles()`), otherwise it would go on from its old values when it's put back. Not there: the transitions of
`::before` and `::after`, which aren't displayed, `@starting-style`.
**CSS animations** (`@keyframes`, 2026-12-24) go the same way: `animation_rule()` is the level under the transitions, and their events
are told with the ones of the transitions (`TransitionStep`). `patch/stylo_animations.patch` corrects what Servo does otherwise: a second
animation added to an element never started; one that is over was forgotten, and played again when the list or a stylesheet changed (it's
kept as long as the style names it); one that is canceled left its value until the next style; keyframes without a `from` or a `to`
took the value another animation gave at that time; only one iteration went by at each frame; the order of the list wasn't kept;
`0s` with `forwards` did nothing (what reduced motion uses), and one that is played stops when its duration becomes `0s`. A change of the sheets sets `ForCSSRuleChanges`, for the
`@keyframes` that are other ones. What isn't displayed, or is in what isn't, is canceled by `follow_transitions()`; what is removed, when it is (`forget_styles()`, which only looks at the nodes that go: every animated one was, for each node removed, until 2026-12-26). An `!important` value is
above an animation: the element is then styled at each frame (`drawn_as_told()`). Not there: the values a running animation took
from the element (no `to`, `em`) don't follow it when they change; CSS animations and transitions in `getAnimations()`.
**`Element.animate()`** (2026-12-24). `dom/animations.js` has the timing model of Web Animations (start, hold, rate, pending, finished,
replaced) and nothing that runs at each frame; the values are the host's. The keyframes are written as the text of an `@keyframes`, parsed
once per text (`Doc::keyframes()`), and wait in `ElementAnimationSet::asked` for the next style of the element, which computes them; `Timing`
(the host's: the patch only has what needs the private parts of Stylo) then moves the same `Animation` (pause, seek, rate, fill) without computing them again. They have a number (`Animation::script`), are above
the ones of the style and above the transitions, in the order they were made, and are never canceled by the style. Playing backwards is the
other direction from the other end (`#played()`). The end is found in JS, in `flush()` or by one timer: `finished` has to resolve
when nothing is displayed, and an element that isn't runs no frame. An element that leaves the document keeps its node and its animations; only one that was never in it
isn't known yet, and its animations are given when it comes (`unknown`). An animation without an end is only kept by its element.
Two corrections in Servo's code on the way: played in reverse, a timing function was not (`ease-in` has to end
slowly), and a transition started from the value an animation gave (`style_without_animations()`). `composite: "add"` is computed with the
keyframes, so it adds to the styles of the element only. Checked with Motion 15 (`motion/mini` and the whole of it).
**`el.style` in a block of `Animate()`** (2026-12-24, `dom/blocks.js`). `style.js` calls `hooks.write` before a property of an element's
style is set; it's null, one test, unless a block runs or something it started moves. The first write of a block styles what
changed before it (`settle()`), then what each longhand shows is read without styling (`shown()`), which is where it starts from. The
style is set at once, and one animation of `Element.animate()` per element has a keyframe `from` only: the end is the new style. With
`reverse` the style is put back, and the end is written. It's `smooth` (`fill` with 4): `keep_smooth()` in the patch gives
what has nothing in between (`auto`) the value of the element all along, where a keyframe would flip halfway. The easings that CSS doesn't have are
`linear()` with the points it takes to be within 0.0005 (`cssOf()` in `animate.js`), parsed once (`Doc::easing()`). A spring that takes over goes on
at the speed there was: the speeds of the numbers of the value, projected on the way to go (`towards()`), rounded to 0.1 so that elements
that move together have the same curve (one each took 5 ms an element). A property that isn't between the two is dropped. Not animated: what a class or
`setAttribute("style")` changes. With 1,000 elements: 6 ms for the block and 17 to style it, 12 and 15 when they are taken over while
they move (M5 Max; `element.animate()` 1 and 19, the style alone 1 and 6).
**Out of view** (2026-12-24). `DisplayTree::needsFrame()` is asked last, when nothing else needs a frame: only then `anyShows()` looks for
one animated box that can be seen, the last one found first. When there is none, the next frame is the one of the next start, iteration or end
(`Doc::next_step()`), so that the events come on time. Any other frame (a scroll) styles everything at its time, and it's looked at again
after it. What can wait: colors, the background, the opacity (`painted_in_place()`), and transforms when the whole way of the box is out of
the clip, with all it draws: `Doc::way()` samples 33 places of it, widened by the longest step between two (`CanvasHandler::mayShow()`),
through the clips and the transforms of what it's in (`mayShowThrough()`: a board that is moved and scaled).
Seen when it isn't known: a perspective, a fixed box, more than 64 canvases to look at, two animations that move the
same box, or one that moves what it's in. The way is kept (`Doc::ways`) while its style and its animation are the same: it's asked each time the application goes quiet.
Not done: when other things run frames, the ones that aren't seen are still computed.
`Element.animate()` beside Chrome 159, each in its window at 120 Hz (2026-12-24), ms of processor time a frame, nidium / Chrome. 1,000
elements, all at 120 fps: transform 4.3 / 6.0, opacity 3.3 / 4.3, `left` 4.5 / 4.7, background 4.6 / 8.5. 5,000: transform 5.4 / 76 (120 fps / 30),
opacity 5.1 / 46 (120 / 41), `left` 16 / 36 (66 / 34), background 17 / 68 (59 / 21). From the call to the first frame, 5,000 transforms:
10 ms / 142. 1,000 out of view: 2% of a core / 70% (transform), 2% / 50% (opacity).
**Moved without a style.** While the transitions and the animations that run on an element only change `opacity`, `transform`, `translate`, `rotate` or `scale`
(`by_itself()`), the element isn't styled again: `Doc::moves()` works out the matrix and the opacity, and `DisplayTree::move()` gives them to
the canvas (`DisplayNode::m_Moving`, in place of the matrix of its style). It's styled at the end, or when something else changes.
`getComputedStyle()` asks the host, which gives the value of now (`moving_value()`). The whole way is kept when a child inherits one of these
values (`opacity: inherit`), and for what isn't drawn by its own canvas alone: an inline text, a box a script draws (`move_by_style()`).
The others (`left`, a color) are styled again at each frame. Stylo styled them twice (`patch/stylo_animations.patch` too), the second time
without the transition to see whether another one starts, when only the time had changed; finished transitions are dropped by
`follow_transitions()` since then.
Measured 2026-12-23 against Chrome 159, windows shown, 1000x800 at 2x, every process of Chrome counted, in milliseconds of processor time
(millions of instructions) a frame, 120 frames a second unless told:

| | nidium | Chrome |
|---|---|---|
| 1,000 boxes, `translate` | 2.9 (16) | 4.6 (34) |
| `rotate` | 3.1 (17) | 3.1 (33) |
| `opacity` | 2.8 (15) | 3.7 (26) |
| `left` | 4.6 (63) | 6.2 (59) |
| `background-color` | 4.5 (58) | 5.6 (82) |
| 5,000 boxes, `translate` | 5.0 (76) | 33 (600), 33 frames a second |
| `opacity` | 4.8 (73) | 15 (253), 63 frames a second |
| `left` | 18 (305), 58 frames a second | 19 (246), 77 frames a second |
| `background-color` | 19 (345), 56 frames a second | 59 (1073), 18 frames a second |

Its tests: `cargo test --release --locked --lib` in `tools/stylo-host` (give another `CARGO_TARGET_DIR`; it needs
`build/deps/stylo`, which cmake fetches), which need no nidium: a rule that isn't applied is reproduced there first. Then `tests/dom/run.sh styles`.

The host is a dependency of the frontend, always:
cargo builds `tools/stylo-host` as a static library when cmake configures (the crates of its `Cargo.lock`
are downloaded then), again when its sources change, and the frontend links it. It's built as one unit (fat
LTO): the executable exports its symbols, and its linker would otherwise keep the whole library.

On Linux everything but its C interface is then made local (`ld -r`, `objcopy`): another Rust library (a native
module made with `nidium_cargo_library()`) has the standard library of Rust too, and the linker refuses what is
defined twice.

## `@scope` (2026-12-26)

Stylo has it, behind `layout.css.at-scope.enabled` (`prefs()`). It's how styles are kept in a part of a document, and out of another
(`docs/guide/dom/css.md`, "Scoped styles"): there is no shadow tree. If a guarantee is needed for sheets nobody can wrap,
Stylo takes the rules of an element from its `containing_shadow()` when there is one, instead of the document: a node with its
own sheets could be that, without the DOM of shadow trees.

- A selector in it is relative to the root (`p` is `:scope p`): it never selects the root itself, nor starts above it.
- `@scope` without a root is about the root of the document: `implicit_scope_root()` of a sheet is always `None` in Stylo out of
  Gecko, so the parent of the `<style>` isn't known.
- `@font-face` in it is dropped.
- 15,000 elements, 800 rules: the first styles take 15.5 ms with all of them in `@scope (:root)`, 16.3 with a limit, 8.1 without. A
  class that changes costs the same (10 us).

**Many scopes** (`patch/stylo_scope.patch`, 2026-12-28: an application with a `<style>` and a `@scope` for each of its 429 documents, all
with the same classes, so that each element has hundreds of candidate rules). Stylo went up to the document for each one. What made each
test cheaper (hashes of the root and of the values of attributes in the filter of the ancestors) was removed the day after: with the index below
it gained nothing (the same times for a real document, the same styles for random ones), but for a root that is a list of attributes with
a value, which isn't in the index: 1,010 ms instead of 712 for 498 of them. What is left of it:

- To share a style, all the scopes were worked out for both elements, each time, when the root is an id or an attribute.
  `have_same_scope_roots()` first goes up from both to what they are both in: when nothing on the way can be a root, they are in
  the same ones. With a limit (`to (...)`) in any scope of the document, it's as before.

43,800 elements, 429 scopes, the first styles: 230 ms whatever the root is; before, 316 with a class, 1,414 with an id, 2,862 with an attribute.

**The scopes of the others** (2026-12-29, same patch; a document of 498 designs, 49,915 elements, each with its `<style>` in a `@scope`, with
rules for `*`, `div` and `svg`). Each test was cheap, but an element was still tried against the rules of the 498:

- `ScopedRules` keeps the rules of a scope by what its root has: an id, or an attribute with its value (`=`), or a class. An element
  only looks at the ones found from itself up to the document. The others stay in `normal_rules`: a root nothing tells (`div`, `:is()`,
  `[a^=b]`, a list), no root, a shadow host, quirks mode. In nested scopes, any of the roots does.
- An element that has no rule of a scope still says it considered some (`CONSIDERED_NONTRIVIAL_SCOPED_STYLE`): it's what keeps it from
  giving its style to one that is in a scope.
- To share a style, `have_other_scopes_around()` answers from the same index before every scope is worked out for both.
- A sheet with a `@scope` styled the whole document again, whatever was in it. `collect_invalidations_for_scope()`: only the elements
  that can be its root, with what is in them. The root has to be told as above, but a list is fine. And its `@keyframes` (or the ones of any sheet) only
  the elements that name them: Stylo assumed all of them did, out of Gecko.
- A bug of Stylo: the root of a scope that is in another root of the same scope could share its style with an element that isn't
  a root, `:scope` rules included. `revalidate_scopes()` also compares whether the element is itself the root.
- Another one: declarations that are directly in a scope weren't applied to what became its root later (`SheetRebuildKind::CascadeOnly`: no
  invalidation data, as if a style rule around them had made it).

What it costs: 50,300 elements with one `@scope`, the first styles take 17 ms instead of 12 (each element looks for the roots around it). Without
`@scope`, nothing.

Firefox has most of these costs too (the code is shared; looked at on 2026-12-29): a cache of the roots and the names of attributes came with its version 164
(bugs 2101792 and 2102101), a sheet with `@scope` still styles everything again, and only the part about `@keyframes` is Servo's. None of it
was in servo/stylo yet, and what goes by the name of an attribute wouldn't tell our scopes apart. When Stylo is updated: `ScopeSubjectMap.attributes` may go,
and `invalidation/stylesheets.rs` and `stylist.rs` will conflict.

`Doc::flush()`: 1,250 ms before, 110 after. In nidium, up to the first places: 1,130 ms, then 260 (with what follows). With the designs added
10 at a time: 16.3 s in all and 900 ms for the longest, then 0.5 s and 22 ms.

**A new element starts from a style that was read** (2026-12-29): writing its computed values as text was as long as the rest. `Styler::alike()`
gives the last style read for the same rules (`rulesKey`: the rules without the style attribute), or the last one, and only what differs is asked,
as when a style changes. Compared with everything read again: no difference in the 45,000 styles of that document nor in the pages of `tests/dom`.
With another `zoom`, `style_changes()` says that everything differs: the lengths of the structs have the zoom, their text doesn't.

Not done: the threads of Stylo. A try gave 206 ms instead of 1,110 with 6 threads, before all this; there is much less to share now, and
`Node::flags` and `Has::siblings` are written while the elements are styled.

In web-platform-tests, `scope-implicit-constructed-document.html` has 2 checks less than without `@scope`: they expect that a rule
without a root matches nothing, which was true of a rule that was dropped.

Tests: `scope_is_from_its_root_to_its_limit()`, `scope_roots_are_found_wherever_they_are()`, `scopes_are_not_shared()`, `scopes_are_found_by_what_their_root_has()`
(random documents, with the roots in `:is()` or not: only one of the two uses the index), `sheets_of_scopes_come_and_go()` (random changes, against
a document made at once), `keyframes_of_another_sheet()`, `what_becomes_the_root_of_a_scope()`, `a_sheet_of_a_scope_has_more_than_it()` and `an_island_has_none_of_the_styles_around()` in the host, and a third of the rules of
`tests/dom/styles` are in one, with or without a limit.
