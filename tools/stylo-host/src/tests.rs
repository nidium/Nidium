//! What nidium relies on, asked to a document

use super::*;

/// A document from a small markup : "main#a.b[lang=fr] > p.c" is a path, each call adds one and gives its last element
fn doc(css: &str) -> Box<Doc> {
    let mut doc = Doc::new(800.0, 600.0, 1.0);

    doc.add_sheet("html, body, div, p { display: block }", true, "", "", 0);
    doc.add_sheet(css, false, "", "", 0);

    doc
}

/// An element without a namespace
fn named(doc: &mut Doc, name: &str, classes: &str) -> u32 {
    let index = doc.create(name);

    doc.set_classes(index, classes);

    index
}

/// An element of HTML
fn add(doc: &mut Doc, parent: u32, name: &str, classes: &str) -> u32 {
    let index = named(doc, name, classes);

    doc.set_namespace(index, "http://www.w3.org/1999/xhtml");

    if parent != NONE {
        doc.insert(parent, index, NONE);
    }

    index
}

const RED: &str = "rgb(255, 0, 0)";
const BLACK: &str = "rgb(0, 0, 0)";

fn color(doc: &mut Doc, index: u32) -> String {
    doc.flush();
    doc.computed(index, "color")
}

#[test]
fn the_color_scheme_is_the_system_s() {
    let mut doc = Doc::new(800.0, 600.0, 2.0);

    assert!(!doc.media_matches("(prefers-color-scheme: dark)"));
    doc.set_color_scheme(true);
    assert!(doc.media_matches("(prefers-color-scheme: dark)"));
    doc.set_viewport(400.0, 300.0, 2.0);
    assert!(doc.media_matches("(prefers-color-scheme: dark)"), "kept when the window changes");
    doc.set_color_scheme(false);
    assert!(doc.media_matches("(prefers-color-scheme: light)"));
}

#[test]
fn the_font_faces_are_told_when_they_change() {
    let mut doc = Doc::new(800.0, 600.0, 1.0);
    let faces = |doc: &mut Doc| {
        doc.flush();
        doc.font_faces().map(|text| text.replace('\x1F', "|").replace('\x1E', "\n"))
    };

    add(&mut doc, 0, "html", "");
    doc.add_sheet(
        "@font-face { font-family: 'Inter Variable'; font-weight: 100 900; src: url(a.eot) format('embedded-opentype'), \
         url(./files/a.woff2) format('woff2-variations'); unicode-range: U+20, U+4?? }
         @font-face { font-family: B; font-style: oblique 0deg 10deg; font-stretch: 75%; src: local('B C'), url(/b.ttf) }
         @font-face { font-family: C; src: url(c.svg) format(svg) }
         @font-face { font-family: D }
         @media (max-width: 500px) { @font-face { font-family: E; font-style: italic; font-weight: bold; src: url(e.ttf) } }",
        false, "http://host/css/main.css", "", 0,
    );

    let all = "Inter Variable|100|900|normal|0|0|||32-32 1024-1279|url http://host/css/files/a.woff2|\n\
               B|||oblique|0|10|75|75||local B C|url http://host/b.ttf|\n";

    assert_eq!(faces(&mut doc).as_deref(), Some(all));
    assert_eq!(faces(&mut doc), None, "nothing changed");
    doc.set_viewport(400.0, 600.0, 1.0);
    assert_eq!(faces(&mut doc), Some(format!("{all}E|700|700|italic|0|0||||url http://host/css/e.ttf|\n")));
    doc.clear_author_sheets();
    assert_eq!(faces(&mut doc).as_deref(), Some(""));
}

#[test]
fn rem_is_the_font_of_the_root_on_any_device() {
    let mut doc = doc("html { font-size: 10px; line-height: 20px } .rem { width: 10rem; height: 2rlh } .big { font-size: 30px }");
    let root = add(&mut doc, 0, "html", "");
    let old = add(&mut doc, root, "div", "rem");

    doc.flush();
    assert_eq!(doc.computed(old, "width"), "100px");

    for step in 0..3 {
        match step {
            0 => doc.set_viewport(400.0, 300.0, 2.0),
            1 => doc.set_color_scheme(true),
            _ => doc.set_safe_area(10.0, 0.0, 0.0, 0.0),
        }

        let new = add(&mut doc, root, "div", "rem");

        doc.flush();

        for index in [old, new] {
            assert_eq!(doc.computed(index, "width"), "100px", "step {step}");
            assert_eq!(doc.computed(index, "height"), "40px", "step {step}");
        }
    }

    /* A window resized before the root has another font : what is in rem still follows it */
    doc.set_viewport(500.0, 300.0, 2.0);
    doc.set_classes(root, "big");
    doc.flush();
    assert_eq!(doc.computed(old, "width"), "300px");
}

#[test]
    fn safe_area_is_what_the_embedder_says() {
    let mut doc = doc("div { padding-top: env(safe-area-inset-top, 7px); padding-left: env(safe-area-inset-left) }");
    let root = add(&mut doc, 0, "div", "");

    doc.flush();
    assert_eq!(doc.computed(root, "padding-top"), "0px");

    doc.set_safe_area(59.0, 0.0, 34.0, 12.0);
    doc.flush();
    assert_eq!(doc.computed(root, "padding-top"), "59px");
    assert_eq!(doc.computed(root, "padding-left"), "12px");

    /* A resize keeps it */
    doc.set_viewport(400.0, 800.0, 3.0);
    doc.flush();
    assert_eq!(doc.computed(root, "padding-top"), "59px");

    doc.set_safe_area(0.0, 0.0, 0.0, 0.0);
    doc.flush();
    assert_eq!(doc.computed(root, "padding-top"), "0px");
}

#[test]
fn titlebar_area_is_what_the_embedder_says() {
    let mut doc = doc("div { padding-left: env(titlebar-area-x, 7px); width: calc(env(titlebar-area-width, 100px) - 10px) }");
    let root = add(&mut doc, 0, "div", "");

    doc.flush();
    assert_eq!(doc.computed(root, "padding-left"), "7px");
    assert_eq!(doc.computed(root, "width"), "90px");

    for width in [462.0, 300.0] {
        doc.set_titlebar_area(Some([0.0, 0.0, width, 32.0]));
        doc.flush();
        assert_eq!(doc.computed(root, "padding-left"), "0px");
        assert_eq!(doc.computed(root, "width"), format!("{}px", width - 10.0));
    }

    doc.set_titlebar_area(None);
    doc.flush();
    assert_eq!(doc.computed(root, "width"), "90px");
}

#[test]
fn has_with_where() {
    let mut doc = doc("div.foo:has(div:where(.bar)) div:where(.baz) { color: red }");
    let root = add(&mut doc, 0, "div", "");
    let foo = add(&mut doc, root, "div", "foo");
    let one = add(&mut doc, foo, "div", "");
    add(&mut doc, one, "div", "bar");
    let two = add(&mut doc, foo, "div", "");
    let baz = add(&mut doc, two, "div", "baz");

    assert_eq!(color(&mut doc, baz), RED);
}

#[test]
fn has_with_where_in_a_sheet_that_comes_later() {
    let mut doc = doc("");
    let root = add(&mut doc, 0, "div", "");
    let foo = add(&mut doc, root, "div", "foo");
    let one = add(&mut doc, foo, "div", "");
    add(&mut doc, one, "div", "bar");
    let two = add(&mut doc, foo, "div", "");
    let baz = add(&mut doc, two, "div", "baz");

    assert_eq!(color(&mut doc, baz), BLACK);
    doc.add_sheet("div.foo:has(div:where(.bar)) div:where(.baz) { color: red }", false, "", "", 0);
    assert_eq!(color(&mut doc, baz), RED);
}

#[test]
fn has_follows_what_is_inside() {
    let mut doc = doc(":has(.a) { color: red } .b:has(.c) .d { color: red } .e:has(+ .f) { color: red }");
    let root = add(&mut doc, 0, "div", "");
    let holder = add(&mut doc, root, "div", "");
    let child = add(&mut doc, holder, "div", "");

    assert_eq!(color(&mut doc, root), BLACK);
    doc.set_classes(child, "a");
    assert_eq!(color(&mut doc, root), RED);
    doc.set_classes(child, "");
    assert_eq!(color(&mut doc, root), BLACK);

    let b = add(&mut doc, root, "div", "b");
    let c = add(&mut doc, b, "div", "");
    let d = add(&mut doc, b, "div", "d");

    assert_eq!(color(&mut doc, d), BLACK);
    doc.set_classes(c, "c");
    assert_eq!(color(&mut doc, d), RED);
    doc.remove(c);
    assert_eq!(color(&mut doc, d), BLACK);
    doc.insert(b, c, d);
    assert_eq!(color(&mut doc, d), RED);

    let e = add(&mut doc, root, "div", "e");
    let f = add(&mut doc, root, "div", "");

    assert_eq!(color(&mut doc, e), BLACK);
    doc.set_classes(f, "f");
    assert_eq!(color(&mut doc, e), RED);
    doc.remove(f);
    assert_eq!(color(&mut doc, e), BLACK);
}

#[test]
fn empty_in_has_follows_the_texts() {
    let mut doc = doc(".a:has(:not(:empty)) { color: red }");
    let root = add(&mut doc, 0, "div", "");
    let a = add(&mut doc, root, "div", "a");
    let child = add(&mut doc, a, "div", "");

    assert_eq!(color(&mut doc, a), BLACK);
    doc.set_has_text(child, true);
    assert_eq!(color(&mut doc, a), RED);
    doc.set_has_text(child, false);
    assert_eq!(color(&mut doc, a), BLACK);
    add(&mut doc, child, "div", "");
    assert_eq!(color(&mut doc, a), RED);
}

#[test]
fn the_style_attribute_is_one() {
    let mut doc = doc("[style*=top] { color: red } [style] + div { color: red }");
    let root = add(&mut doc, 0, "div", "");
    let a = add(&mut doc, root, "div", "");
    let b = add(&mut doc, root, "div", "");

    assert_eq!(color(&mut doc, a), BLACK);
    doc.set_attribute(a, "style", Some("left: 1px"));
    assert_eq!(color(&mut doc, a), BLACK);
    assert_eq!(color(&mut doc, b), RED);
    doc.set_attribute(a, "style", Some("top: 1px"));
    assert_eq!(color(&mut doc, a), RED);
    assert_eq!(doc.matches(a, "[style='top: 1px']"), Some(true));
    doc.set_attribute(a, "style", None);
    assert_eq!(color(&mut doc, a), BLACK);
    assert_eq!(color(&mut doc, b), BLACK);
}

#[test]
fn a_holder_is_no_element() {
    let mut doc = doc("");
    let fragment = add(&mut doc, 0, "#fragment", "");
    doc.remove(fragment);
    doc.set_holder(fragment, false);
    let child = add(&mut doc, fragment, "div", "a");
    let inside = add(&mut doc, child, "p", "");

    assert_eq!(doc.matches(child, ":root"), Some(false));
    assert_eq!(doc.matches(child, "* > div"), Some(false));
    assert_eq!(doc.closest(inside, "#fragment, .a"), Some(child));
    assert!(doc.query(fragment, "div, p", true));
    assert_eq!(doc.found, vec![child, inside]);
    doc.set_holder(fragment, true);
    assert_eq!(doc.matches(child, ":root"), Some(true));
    assert_eq!(doc.matches(inside, ":root"), Some(false));
}

#[test]
fn lang_is_inherited() {
    let mut doc = doc(":lang(fr) { color: red } :not(:lang(fr)) { color: black }");
    let root = add(&mut doc, 0, "div", "");
    let child = add(&mut doc, root, "div", "");

    assert_eq!(color(&mut doc, child), BLACK);
    doc.set_attribute(root, "lang", Some("fr-CA"));
    assert_eq!(color(&mut doc, child), RED);
    doc.set_attribute(child, "lang", Some("en"));
    assert_eq!(color(&mut doc, child), BLACK);
    doc.set_attribute(child, "lang", None);
    assert_eq!(color(&mut doc, child), RED);
    doc.set_attribute(root, "lang", Some("frr"));
    assert_eq!(color(&mut doc, child), BLACK);
}

#[test]
fn states_are_matched() {
    for name in ["hover", "required", "optional", "read-write", "placeholder-shown", "indeterminate", "default",
                 "valid", "checked", "disabled"] {
        let mut doc = doc(&format!("div:{name} {{ color: red }} div:has(:{name}) {{ color: red }}"));
        let root = add(&mut doc, 0, "div", "");
        let child = add(&mut doc, root, "div", "");
        let bit = unsafe { capi::nstylo_state_bit(name.as_ptr(), name.len()) };

        assert_ne!(bit, 0, ":{name} isn't a state");
        assert_eq!(color(&mut doc, child), BLACK, ":{name}");
        doc.set_state(child, bit);
        assert_eq!(color(&mut doc, child), RED, ":{name}");
        assert_eq!(color(&mut doc, root), RED, ":has(:{name})");
        doc.set_state(child, 0);
        assert_eq!(color(&mut doc, root), BLACK, ":has(:{name})");
    }
}

#[test]
fn what_cant_be_written_in_is_read_only() {
    let mut doc = doc("p:read-only { color: red } p:defined { opacity: 0.5 }");
    let root = add(&mut doc, 0, "div", "");
    let p = add(&mut doc, root, "p", "");

    assert_eq!(color(&mut doc, p), RED);
    assert_eq!(doc.computed(p, "opacity"), "0.5");
    doc.set_state(p, ElementState::READWRITE.bits());
    assert_eq!(color(&mut doc, p), BLACK);
    doc.set_state(p, 0);
    assert_eq!(color(&mut doc, p), RED);
}

#[test]
fn has_and_what_follows() {
    let mut doc = doc(".a:has(.b) + .c { color: red } .d:has(~ .e .f) { color: red }");
    let root = add(&mut doc, 0, "div", "");
    let a = add(&mut doc, root, "div", "a");
    let b = add(&mut doc, a, "div", "");
    let c = add(&mut doc, root, "div", "c");
    let d = add(&mut doc, root, "div", "d");
    add(&mut doc, root, "div", "");
    let e = add(&mut doc, root, "div", "e");

    assert_eq!(color(&mut doc, c), BLACK);
    doc.set_classes(b, "b");
    assert_eq!(color(&mut doc, c), RED);
    doc.set_classes(b, "x");
    assert_eq!(color(&mut doc, c), BLACK);

    assert_eq!(color(&mut doc, d), BLACK);
    let f = add(&mut doc, e, "div", "f");
    assert_eq!(color(&mut doc, d), RED);
    doc.remove(f);
    assert_eq!(color(&mut doc, d), BLACK);
}

#[test]
fn has_of_an_attribute_and_an_id() {
    let mut doc = doc(".a:has([open]) { color: red } .b:has(#here) { color: red } .c:has([class~=x]) { color: red }");
    let root = add(&mut doc, 0, "div", "");
    let (a, b, c) = (add(&mut doc, root, "div", "a"), add(&mut doc, root, "div", "b"), add(&mut doc, root, "div", "c"));
    let (in_a, in_b, in_c) = (add(&mut doc, a, "div", ""), add(&mut doc, b, "div", ""), add(&mut doc, c, "div", ""));

    doc.flush();
    doc.set_attribute(in_a, "open", Some(""));
    doc.set_id(in_b, "here");
    doc.set_classes(in_c, "x");
    assert_eq!([color(&mut doc, a), color(&mut doc, b), color(&mut doc, c)], [RED, RED, RED]);
    doc.set_attribute(in_a, "open", None);
    doc.set_id(in_b, "");
    doc.set_classes(in_c, "y");
    assert_eq!([color(&mut doc, a), color(&mut doc, b), color(&mut doc, c)], [BLACK, BLACK, BLACK]);
}

/// A change no ":has()" is about styles nothing more than the element
#[test]
fn has_ignores_what_it_isnt_about() {
    let mut doc = doc(".a:has(.b) p { color: red } p:hover { opacity: 0.5 }");
    let root = add(&mut doc, 0, "div", "a");
    let mut last = 0;

    for _ in 0..100 {
        last = add(&mut doc, root, "p", "");
    }

    doc.flush();
    doc.set_state(last, ElementState::HOVER.bits());
    assert!(doc.flush() <= 2);
    doc.set_classes(last, "c");
    assert!(doc.flush() <= 2);
    doc.set_classes(last, "b");
    assert!(doc.flush() >= 100);
}

#[test]
fn nth_child_of() {
    let mut doc = doc("p:nth-child(2 of .a) { color: red }");
    let root = add(&mut doc, 0, "div", "");
    add(&mut doc, root, "p", "a");
    add(&mut doc, root, "p", "");
    let third = add(&mut doc, root, "p", "a");

    assert_eq!(color(&mut doc, third), RED);
}

/// Another element of the list, or one less, before or after : by a class, an id, an attribute, a state
#[test]
fn nth_child_of_follows_the_siblings() {
    let checked = unsafe { capi::nstylo_state_bit("checked".as_ptr(), 7) };
    let changes: [(&str, fn(&mut Doc, u32, bool, u64)); 4] = [
        (".a", |doc, node, on, _| doc.set_classes(node, if on { "b a" } else { "b" })),
        ("#a", |doc, node, on, _| doc.set_id(node, if on { "a" } else { "" })),
        ("[title]", |doc, node, on, _| doc.set_attribute(node, "title", on.then_some("x"))),
        (":checked", |doc, node, on, bit| doc.set_state(node, if on { bit } else { 0 })),
    ];

    for (what, change) in changes {
        for from in ["nth-child", "nth-last-child"] {
            let mut doc = doc(&format!("p:{from}(2 of {what}) {{ color: red }}"));
            let root = add(&mut doc, 0, "div", "");
            let nodes = [0; 4].map(|_| add(&mut doc, root, "p", ""));
            /* The one that is looked at, then one before it in the order of the rule */
            let (last, first) = if from == "nth-child" { (nodes[3], nodes[0]) } else { (nodes[0], nodes[3]) };

            change(&mut doc, last, true, checked);
            assert_eq!(color(&mut doc, last), BLACK, "{from} of {what}");
            change(&mut doc, first, true, checked);
            assert_eq!(color(&mut doc, last), RED, "{from} of {what}, one more");
            change(&mut doc, first, false, checked);
            assert_eq!(color(&mut doc, last), BLACK, "{from} of {what}, one less");
        }
    }
}

#[test]
fn scope_is_from_its_root_to_its_limit() {
    let mut doc = doc("@scope (.card) to (.hole) { p { color: red } } \
                       @scope (.far) { b { color: blue } } @scope (.near) { b { color: red } } @scope (.far) { b { color: blue } }");
    let outside = add(&mut doc, 0, "p", "");
    let card = add(&mut doc, 0, "div", "card");
    let inside = add(&mut doc, card, "p", "");
    let hole = add(&mut doc, card, "div", "hole");
    let deep = add(&mut doc, hole, "p", "");
    let far = add(&mut doc, 0, "div", "far");
    let near = add(&mut doc, far, "div", "near");
    let bold = add(&mut doc, near, "b", "");

    assert_eq!([color(&mut doc, outside), color(&mut doc, inside), color(&mut doc, deep)], [BLACK, RED, BLACK]);
    assert_eq!(color(&mut doc, bold), RED, "the closest root, before the order of the rules");
    doc.set_classes(hole, "");
    assert_eq!(color(&mut doc, deep), RED);
    doc.set_classes(hole, "hole");
    assert_eq!(color(&mut doc, deep), BLACK);
    doc.set_classes(card, "");
    assert_eq!(color(&mut doc, inside), BLACK);
    doc.set_classes(card, "card");
    assert_eq!(color(&mut doc, inside), RED);
}

/// What is in the filter of the ancestors, and what isn't : the root is the element itself, around it, in a list, or has no name
#[test]
fn scope_roots_are_found_wherever_they_are() {
    let starts = [".card", "#card", "section", "[data-a]", "[data-a=\"x\"]", ".around > .card", ".around .card", ".before + .card",
                  ":is(.card)", ":where(.around .card)", ".other, .card", ":not(.x):not(p):not(.around):not(.before):not(:root)"];
    /* The selector, whether it selects the root, a "p" of it, a "p" deeper */
    let inside = [(":scope", [true, false, false]), ("p", [false, true, true]), (":scope > p", [false, true, false]),
                  ("& p", [false, true, true]), (":scope.card", [true, false, false]), (".card", [false, false, false]),
                  (":is(:scope, p)", [true, true, true]), (".around p", [false, false, false]), (".around :scope", [true, false, false]),
                  ("p:not(:scope)", [false, true, true]), (".around p:not(:scope)", [false, true, true]),
                  (":scope p:not(:scope > p)", [false, false, true]), (":where(:scope) p", [false, true, true])];

    for start in starts {
        for (selector, expected) in inside {
            let css = format!("* {{ color: black }} @scope ({start}) {{ {selector} {{ color: red }} }}");
            let mut doc = doc(&css);
            let html = add(&mut doc, 0, "html", "");
            let around = add(&mut doc, html, "div", "around");
            let outside = add(&mut doc, around, "p", "x");

            add(&mut doc, around, "div", "before");

            let card = add(&mut doc, around, "section", "card");

            doc.set_id(card, "card");
            doc.set_attribute(card, "data-a", Some("x"));

            let near = add(&mut doc, card, "p", "x");
            let deeper = add(&mut doc, card, "div", "x");
            let deep = add(&mut doc, deeper, "p", "x");
            let found = [card, near, deep].map(|one| color(&mut doc, one) == RED);

            assert_eq!(found, expected, "{css}");
            assert_eq!(color(&mut doc, outside), BLACK, "{css}");

            /* The same when they are styled again, alone */
            doc.set_classes(deep, "x y");
            doc.set_classes(card, "card y");
            assert_eq!([card, near, deep].map(|one| color(&mut doc, one) == RED), expected, "{css}, again");
        }
    }
}

/// A scope in another : the root of the one outside can be the element itself
#[test]
fn scopes_in_scopes() {
    let mut doc = doc("@scope (.a) { @scope (.b) { p { color: red } :scope { color: red } } @scope (:scope) { b { color: red } } }");
    let a = add(&mut doc, 0, "div", "a");
    let b = add(&mut doc, a, "div", "b");
    let (p, bold) = (add(&mut doc, b, "p", ""), add(&mut doc, a, "b", ""));
    let both = add(&mut doc, 0, "div", "a b");
    let (in_both, alone) = (add(&mut doc, both, "p", ""), add(&mut doc, 0, "div", "b"));
    let in_alone = add(&mut doc, alone, "p", "");

    assert_eq!([b, p, bold, in_both].map(|one| color(&mut doc, one)), [RED, RED, RED, BLACK]);
    assert_eq!([a, both, alone, in_alone].map(|one| color(&mut doc, one)), [BLACK; 4]);
}

/// Elements that look the same don't share the style of one that is in another scope
#[test]
fn scopes_are_not_shared() {
    for (start, end) in [("[data-s=\"N\"]", ""), ("#rN", ""), (".sN", ""), ("[data-s=\"N\"]", " to (.hole)"), (".a > [data-s=\"N\"]", ""),
                         ("[data-s^=\"N\"]", ""), (":is([data-s=\"N\"], #none)", "")] {
        let rule = |n: usize| format!("@scope ({start}){end} {{ p {{ width: {n}px }} :scope {{ height: {n}px }} }}").replace('N', &n.to_string());
        let mut doc = doc(&(1..8).map(rule).collect::<String>());
        let a = add(&mut doc, 0, "div", "a");
        let mut found = Vec::new();

        for n in 0..12 {
            let root = add(&mut doc, a, "div", if n < 8 { ["", "s1", "s2", "s3", "s4", "s5", "s6", "s7"][n] } else { "" });

            /* (from 8, none is one) */
            if n < 8 {
                doc.set_attribute(root, "data-s", Some(&n.to_string()));
                doc.set_id(root, &format!("r{n}"));
            }

            let around = add(&mut doc, root, "div", "");

            found.push((n, root, add(&mut doc, root, "p", ""), add(&mut doc, around, "p", ""), add(&mut doc, around, "p", "")));
        }

        doc.flush();

        for (n, root, p, deep, last) in found {
            let expected = if (1..8).contains(&n) { format!("{n}px") } else { "auto".to_string() };

            assert_eq!(doc.computed(root, "height"), expected, "{start}{end} {n}");
            assert_eq!([p, deep, last].map(|one| doc.computed(one, "width")), [&*expected; 3], "{start}{end} {n}");
        }
    }
}

/// The rules of a scope are kept by the id, the class or the attribute of its root. In ":is(...)" they aren't, and it's
/// the same selector : random documents give the same styles both ways, also once they have changed.
#[test]
fn scopes_are_found_by_what_their_root_has() {
    let mut seed = 7u32;
    let mut random = move |n: u32| {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        seed % n
    };

    for turn in 0..200 {
        let mut css = [String::new(), String::new()];
        let start = |random: &mut dyn FnMut(u32) -> u32| {
            let n = random(5);

            match random(7) {
                0 => format!("#i{n}"),
                1 => format!(".c{n}"),
                2 => format!("[data-s=\"{n}\"]"),
                3 => format!(".c{n}[data-s=\"{}\"]", random(5)),
                4 => format!(".c{} > .c{n}", random(5)),
                5 => format!("div.c{n}:not(#i1)"),
                _ => format!(".c{n}, #i{}", random(5)),
            }
        };

        for n in 1..14 {
            let end = if random(4) == 0 { format!(" to (.c{})", random(5)) } else { String::new() };
            let rules = format!("{{ {} {{ width: {n}px }} :scope {{ height: {n}px }} .c{} {{ margin-left: {n}px }} p::before {{ content: \"{n}\" }} }}",
                                ["*", "p", "div", ".c1 p"][random(4) as usize], random(5));
            let (outer, inner) = (start(&mut random), if random(3) == 0 { Some(start(&mut random)) } else { None });
            /* (what is around the root of a scope in another one is in that other one, but not in ":is()") */
            let inner = inner.map(|text| text.split(" > ").last().unwrap().to_string());

            for (css, is) in css.iter_mut().zip([false, true]) {
                let root = |text: &str| if is { format!(":is({text})") } else { text.to_string() };

                match &inner {
                    Some(inner) => css.push_str(&format!("@scope ({}) {{ @scope ({}){end} {rules} }}", root(&outer), root(inner))),
                    None => css.push_str(&format!("@scope ({}){end} {rules}", root(&outer))),
                }
            }
        }

        let mut docs = css.map(|css| doc(&css));
        let mut all = vec![0];

        for _ in 0..60 {
            let parent = all[random(all.len() as u32) as usize];
            /* (one root for the document) */
            let parent = if parent == 0 && all.len() > 1 { all[1] } else { parent };
            let (name, class) = (["div", "p"][random(2) as usize], format!("c{} c{}", random(9), random(9)));
            let [one, other] = docs.each_mut().map(|doc| add(doc, parent, name, &class));

            assert_eq!(one, other);
            all.push(one);
        }

        for _ in 0..4 {
            for _ in 0..12 {
                let (one, what, n) = (all[1 + random(60) as usize], random(3), random(8));

                for doc in &mut docs {
                    match what {
                        0 => doc.set_id(one, &format!("i{n}")),
                        1 => doc.set_classes(one, &format!("c{n}")),
                        _ => doc.set_attribute(one, "data-s", Some(&n.to_string())),
                    }
                }
            }

            for doc in &mut docs {
                doc.flush();
            }

            for one in &all[1..] {
                let [a, b] = docs.each_ref().map(|doc| {
                    ["width", "height", "margin-left"].map(|name| doc.computed(*one, name)).join(" ")
                        + &doc.computed_pseudo(*one, "before", "content")
                });

                assert_eq!(a, b, "{turn}, {one}");
            }
        }
    }
}

/// A sheet whose rules are all in a scope only styles the elements of its root again, whatever its rules are, and what comes
/// or goes with it is right
#[test]
fn a_sheet_of_a_scope_only_changes_what_is_in_it() {
    for start in ["[data-s=\"N\"]", "#rN", ".sN", "div.sN, #none", ".around > .sN"] {
        let mut doc = doc("");
        let all = add(&mut doc, 0, "div", "");
        let mut designs = Vec::new();
        let css = |n: usize, width: usize| format!("@scope ({start}) {{ * {{ width: {width}px }} :scope {{ height: {width}px }}
            @media (min-width: 1px) {{ p {{ color: rgb({n}, 0, 0) }} }} @keyframes nobody-{n} {{ from {{ opacity: 0 }} }} }}").replace('N', &n.to_string());

        for n in 0..10 {
            let around = add(&mut doc, all, "div", "around");
            let root = add(&mut doc, around, "div", &format!("s{n}"));

            doc.set_id(root, &format!("r{n}"));
            doc.set_attribute(root, "data-s", Some(&n.to_string()));
            designs.push((root, (0..20).map(|_| add(&mut doc, root, "p", "")).collect::<Vec<_>>()));
        }

        let check = |doc: &Doc, widths: &[usize; 10]| for (n, (root, inside)) in designs.iter().enumerate() {
            let (width, color) = if widths[n] > 0 { (format!("{}px", widths[n]), format!("rgb({n}, 0, 0)")) } else { ("auto".into(), BLACK.into()) };

            assert_eq!(doc.computed(*root, "height"), width, "{start} {n}");

            for one in inside {
                assert_eq!([doc.computed(*one, "width"), doc.computed(*one, "color")], [&*width, &*color], "{start} {n}");
            }
        };

        doc.flush();

        let mut widths = [0; 10];
        let mut sheets = Vec::new();

        for n in 0..10 {
            sheets.push(doc.add_sheet(&css(n, n + 1), false, "", "", 0));
            widths[n] = n + 1;
            { let styled = doc.flush(); assert!((1..=25).contains(&styled), "{start}: {styled}"); }
            check(&doc, &widths);
        }

        /* One that goes, and one that takes the place of another */
        doc.remove_sheet(sheets[3]);
        widths[3] = 0;
        { let styled = doc.flush(); assert!((1..=25).contains(&styled), "{start}: {styled}"); }
        check(&doc, &widths);
        doc.remove_sheet(sheets[4]);
        doc.add_sheet(&css(4, 50), false, "", "", 0);
        widths[4] = 50;
        { let styled = doc.flush(); assert!((1..=25).contains(&styled), "{start}: {styled}"); }
        check(&doc, &widths);

        /* The root isn't it anymore when its sheet goes */
        let (root, _) = designs[5];

        doc.set_attribute(root, "data-s", Some("other"));
        doc.set_id(root, "other");
        doc.set_classes(root, "other");
        doc.remove_sheet(sheets[5]);
        widths[5] = 0;
        doc.flush();
        check(&doc, &widths);
    }

    /* Nothing tells what the root is, or the sheet has another rule : every element */
    for css in ["@scope (div) { p { width: 3px } }", "@scope (.a) { p { width: 3px } } * { height: 2px }"] {
        let mut doc = doc("");
        let a = add(&mut doc, 0, "div", "a");
        let p = add(&mut doc, a, "p", "");

        doc.flush();
        doc.add_sheet(css, false, "", "", 0);
        doc.flush();
        assert_eq!(doc.computed(p, "width"), "3px");
    }
}

/// Sheets of scopes that come and go while the elements change : the styles are the ones of a document made at once
#[test]
fn sheets_of_scopes_come_and_go() {
    let mut seed = 11u32;
    let mut random = move |n: u32| {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        seed % n
    };

    for turn in 0..100 {
        let mut live = doc("");
        /* The parent, the class, the id and the attribute of each element, from 1 */
        let mut elements: Vec<(usize, String, String, String)> = vec![Default::default()];
        let mut sheets: Vec<(u32, String)> = Vec::new();
        let mut number = 0;

        for step in 0..12 {
            for _ in 0..8 {
                let parent = if elements.len() > 1 { 1 + random(elements.len() as u32 - 1) as usize } else { 0 };
                let one = (parent, format!("c{}", random(6)), format!("i{}", random(9)), random(6).to_string());
                let index = add(&mut live, parent as u32, "p", &one.1);

                live.set_id(index, &one.2);
                live.set_attribute(index, "data-s", Some(&one.3));
                assert_eq!(index as usize, elements.len());
                elements.push(one);
            }

            for _ in 0..random(4) {
                let index = 1 + random(elements.len() as u32 - 1) as usize;
                let n = random(6).to_string();

                match random(3) {
                    0 => { live.set_classes(index as u32, &format!("c{n}")); elements[index].1 = format!("c{n}") },
                    1 => { live.set_id(index as u32, &format!("i{n}")); elements[index].2 = format!("i{n}") },
                    _ => { live.set_attribute(index as u32, "data-s", Some(&n)); elements[index].3 = n },
                }
            }

            if sheets.len() > 2 && random(2) == 0 {
                let (gone, _) = sheets.remove(random(sheets.len() as u32) as usize);

                live.remove_sheet(gone);
            }

            for _ in 0..random(3) {
                let n = random(6);
                let start = [format!("#i{n}"), format!(".c{n}"), format!("[data-s=\"{n}\"]"), format!(".c{n}, #i{}", random(6)),
                             format!(".c{} > [data-s=\"{n}\"]", random(6)), format!("[data-s^=\"{n}\"]")][random(6) as usize].clone();
                let limit = if random(4) == 0 { format!(" to (.c{})", random(6)) } else { String::new() };

                number += 1;

                let css = format!("@scope ({start}){limit} {{ * {{ width: {number}px }} :scope {{ height: {number}px }}
                                   @scope (.c{}) {{ p {{ margin-left: {number}px }} }} .c{} {{ color: rgb({number}, 0, 0) }} }}", random(6), random(6));

                sheets.push((live.add_sheet(&css, false, "", "", 0), css));
            }

            if random(3) == 0 {
                continue;
            }

            live.flush();

            let mut fresh = doc("");

            for (_, css) in &sheets {
                fresh.add_sheet(css, false, "", "", 0);
            }

            for (parent, class, id, s) in &elements[1..] {
                let index = add(&mut fresh, *parent as u32, "p", class);

                fresh.set_id(index, id);
                fresh.set_attribute(index, "data-s", Some(s));
            }

            fresh.flush();

            for index in 1..elements.len() as u32 {
                let [a, b] = [&live, &fresh].map(|doc| ["width", "height", "margin-left", "color"].map(|name| doc.computed(index, name)));

                assert_eq!(a, b, "{turn}, {step}, {index}");
            }
        }
    }
}

/// The @keyframes that come, change and go in another sheet are the ones of the elements that name them
#[test]
fn keyframes_of_another_sheet() {
    let mut doc = doc(".a { width: 10px; animation: late 1s linear infinite } .b { animation: none } i::before { content: \"\"; animation: late 1s linear infinite }");
    let root = add(&mut doc, 0, "div", "");
    let (a, b) = (add(&mut doc, root, "p", "a"), add(&mut doc, root, "p", "b"));
    let i = add(&mut doc, root, "i", "");

    for _ in 0..50 {
        add(&mut doc, root, "p", "");
    }

    at(&mut doc, 1.);
    assert_eq!((doc.computed(a, "width"), doc.computed_pseudo(i, "before", "width")), ("10px".into(), "auto".into()));

    doc.add_sheet("@keyframes late { from { width: 0px } to { width: 100px } }", false, "", "", 0);

    /* (and what is around it) */
    assert!((1..=5).contains(&doc.flush()));
    at(&mut doc, 1.5);
    assert_eq!((doc.computed(a, "width"), doc.computed(b, "width")), ("50px".into(), "auto".into()));
    /* (the time of the animation of a pseudo-element doesn't go on in the host: it's at its start) */
    assert_eq!(doc.computed_pseudo(i, "before", "width"), "0px");

    let second = doc.add_sheet("@keyframes late { from { width: 0px } to { width: 200px } }", false, "", "", 0);

    assert!((1..=5).contains(&doc.flush()));
    at(&mut doc, 1.75);
    assert_eq!(doc.computed(a, "width"), "150px");
    doc.remove_sheet(second);
    doc.flush();
    at(&mut doc, 1.8);
    assert_eq!(doc.computed(a, "width"), "80px");
}

/// The declarations that are directly in a scope are for its root, whatever tells it
#[test]
fn declarations_of_a_scope_are_for_its_root() {
    for start in [".a", "#a", "[data-s=\"1\"]", "div", ".a, .none", ":is(.a)"] {
        let mut doc = doc(&format!("@scope ({start}) {{ width: 5px; & {{ height: 6px }} p {{ width: 7px }} :scope {{ top: 8px }} }}"));
        let body = add(&mut doc, 0, "body", "");
        let root = add(&mut doc, body, "div", "a");
        let p = add(&mut doc, root, "p", "");

        doc.set_id(root, "a");
        doc.set_attribute(root, "data-s", Some("1"));
        doc.flush();
        assert_eq!(["width", "height", "top"].map(|name| doc.computed(root, name)), ["5px", "6px", "8px"], "{start}");
        assert_eq!(["width", "height", "top"].map(|name| doc.computed(p, name)), ["7px", "auto", "auto"], "{start}");
    }
}

/// An element that becomes the root of a scope, or isn't anymore
#[test]
fn what_becomes_the_root_of_a_scope() {
    for (start, how) in [("[data-s]", "attribute"), ("[data-s=\"0\"]", "attribute"), (".r", "class"), ("#r", "id")] {
        for inside in ["width: 5px", ":scope { width: 5px }", "& { width: 5px }", "p { width: 5px }"] {
            let mut doc = doc(&format!("@scope ({start}) {{ {inside} }}"));
            let top = add(&mut doc, 0, "div", "");
            let root = add(&mut doc, top, "div", "");
            let p = add(&mut doc, root, "p", "");
            let which = if inside.starts_with('p') { p } else { root };

            for (is_root, width) in [(false, "auto"), (true, "5px"), (false, "auto")] {
                match how {
                    "attribute" => doc.set_attribute(root, "data-s", is_root.then_some("0")),
                    "class" => doc.set_classes(root, if is_root { "r" } else { "" }),
                    _ => doc.set_id(root, if is_root { "r" } else { "" }),
                }

                doc.flush();
                assert_eq!(doc.computed(which, "width"), width, "{start} {{ {inside} }}");
            }
        }
    }
}

/// A root that isn't told by a value that is equal: the one of the selector isn't the one of the element
#[test]
fn a_root_by_a_part_of_a_value() {
    for (start, value) in [("[data-s^=\"de\"]", "design"), ("[data-s=\"design\" i]", "DESIGN"), ("[data-s~=\"b\"]", "a b c"),
                           ("[data-s|=\"en\"]", "en-us"), ("[data-s$=\"gn\"]", "design"), ("[data-s*=\"sig\"]", "design")] {
        for depth in [1, 2, 6] {
            let mut doc = doc(&format!("@scope ({start}) {{ p {{ width: 5px }} }}"));
            let body = add(&mut doc, 0, "body", "");
            let found = [value, "other", value, "other"].map(|value| {
                let mut parent = add(&mut doc, body, "div", "");

                doc.set_attribute(parent, "data-s", Some(value));

                for _ in 1..depth {
                    parent = add(&mut doc, parent, "div", "");
                }

                add(&mut doc, parent, "p", "")
            });

            doc.flush();
            assert_eq!(found.map(|p| doc.computed(p, "width")), ["5px", "auto", "5px", "auto"], "{start} at {depth}");
        }
    }
}

/// Cousins, one of them under the limit of the scope: their parents have the same style, they don't
#[test]
fn a_limit_between_cousins() {
    for limit in ["[data-t]", "[data-t=\"1\"]", ":scope > [data-t]"] {
        let mut doc = doc(&format!("@scope (.a) to ({limit}) {{ p {{ width: 5px }} }}"));
        let a = add(&mut doc, 0, "div", "a");
        let parents = [(); 3].map(|_| add(&mut doc, a, "div", ""));
        let all = parents.map(|one| add(&mut doc, one, "p", ""));

        doc.set_attribute(parents[1], "data-t", Some("1"));
        doc.flush();
        assert_eq!(all.map(|p| doc.computed(p, "width")), ["5px", "auto", "5px"], "{limit}");
    }
}

/// What a sheet has besides the rules of a scope is for the whole document, even written in the scope
#[test]
fn a_sheet_of_a_scope_has_more_than_it() {
    const REGISTERED: &str = "@property --w { syntax: \"<length>\"; inherits: false; initial-value: 9px }";

    for css in [format!("@scope (.s) {{ p {{ top: 1px }} }} {REGISTERED}"), format!("@scope (.s) {{ p {{ top: 1px }} {REGISTERED} }}"),
                "@scope (.s) { p { top: 1px } } .out { width: 9px }".into(),
                "@scope (.s) { p { top: 1px } } @media (min-width: 1px) { .out { width: 9px } }".into(),
                "@scope (.s) { p { top: 1px } } @layer x { .out { width: 9px !important } }".into(),
                "@scope (.s) { p { top: 1px } } @scope (.t) { .out { width: 9px } }".into(),
                "@scope (.s) { p { top: 1px } } @scope (div) { .out { width: 9px } }".into()] {
        let mut doc = doc(".out { width: var(--w) }");
        let body = add(&mut doc, 0, "div", "");
        let (s, t) = (add(&mut doc, body, "div", "s"), add(&mut doc, body, "div", "t"));
        let out = add(&mut doc, t, "p", "out");

        add(&mut doc, s, "p", "");
        doc.flush();

        let sheet = doc.add_sheet(&css, false, "", "", 0);

        doc.flush();
        assert_eq!(doc.computed(out, "width"), "9px", "{css}");
        doc.remove_sheet(sheet);
        doc.flush();
        assert_eq!(doc.computed(out, "width"), "auto", "{css}: gone");
    }

    /* The keyframes too */
    let mut doc = doc(".a { animation: late 1s linear infinite }");
    let (s, t) = (add(&mut doc, 0, "div", "s"), add(&mut doc, 0, "div", ""));
    let all = [s, t].map(|parent| add(&mut doc, parent, "p", "a"));

    at(&mut doc, 1.);
    doc.add_sheet("@scope (.s) { @keyframes late { from { width: 0px } to { width: 100px } } }", false, "", "", 0);
    doc.flush();
    at(&mut doc, 1.5);
    assert_eq!(all.map(|p| doc.computed(p, "width")), ["50px", "50px"]);
}

/// "zoom" is in the lengths of a style, not in their text: the same struct has other values in a style with another one
#[test]
fn styles_of_another_zoom_have_everything_to_read() {
    let mut doc = doc(".z { zoom: 2; width: 10px; font-size: 16px } .f { width: 20px; font-size: 32px } .g { width: 20px; font-size: 32px; opacity: 0.5 }");
    let root = add(&mut doc, 0, "div", "");
    let [z, f, g] = ["z", "f", "g"].map(|classes| add(&mut doc, root, "div", classes));

    doc.flush();
    assert_eq!([z, f].map(|one| doc.computed(one, "width")), ["10px", "20px"]);

    let key = doc.retain_style(f);

    assert_eq!(doc.style_changes(key, z), u32::MAX);
    assert_ne!(doc.style_changes(key, g), u32::MAX, "with the same zoom, only what differs");
    /* And the same element, later */
    doc.set_classes(f, "z");
    doc.flush();
    assert_eq!(doc.style_changes(key, f), u32::MAX);
    doc.release_style(key);
}

/// Another size of the window : only what counts in vw, or what a media query says, is styled again
#[test]
fn a_resize_styles_what_depends_on_it() {
    let mut doc = doc(".vw { width: 10vw } .var { --w: 20vw } .var p { height: var(--w) } .em { font-size: 1vw } .em p { width: 2em }
                       .clamp { width: clamp(10px, 50vh, 1000px) } @media (max-width: 500px) { .media { color: red } }");
    let root = add(&mut doc, 0, "div", "");
    let vw = add(&mut doc, root, "div", "vw");
    let (var, em) = (add(&mut doc, root, "div", "var"), add(&mut doc, root, "div", "em"));
    let (in_var, in_em) = (add(&mut doc, var, "p", ""), add(&mut doc, em, "p", ""));
    let clamp = add(&mut doc, root, "div", "clamp");
    let media = add(&mut doc, root, "div", "media");

    for _ in 0..100 {
        add(&mut doc, root, "p", "");
    }

    let sizes = |doc: &Doc| [doc.computed(vw, "width"), doc.computed(in_var, "height"), doc.computed(in_em, "width"),
                             doc.computed(clamp, "width"), doc.computed(media, "color")].join(" ");

    doc.flush();
    assert_eq!(sizes(&doc), "80px 160px 16px 300px rgb(0, 0, 0)");
    doc.set_viewport(1000.0, 600.0, 1.0);
    assert!((1..10).contains(&doc.flush()));
    assert_eq!(sizes(&doc), "100px 200px 20px 300px rgb(0, 0, 0)");
    /* Twice before the styles, then only the height */
    doc.set_viewport(900.0, 600.0, 1.0);
    doc.set_viewport(600.0, 600.0, 1.0);
    assert!((1..10).contains(&doc.flush()));
    assert_eq!(sizes(&doc), "60px 120px 12px 300px rgb(0, 0, 0)");
    doc.set_viewport(600.0, 400.0, 1.0);
    assert!((1..10).contains(&doc.flush()));
    assert_eq!(sizes(&doc), "60px 120px 12px 200px rgb(0, 0, 0)");
    /* The media query, both ways, and one that comes and goes before the styles */
    doc.set_viewport(400.0, 400.0, 1.0);
    doc.flush();
    assert_eq!(sizes(&doc), "40px 80px 8px 200px rgb(255, 0, 0)");
    doc.set_viewport(700.0, 400.0, 1.0);
    doc.set_viewport(450.0, 400.0, 1.0);
    doc.flush();
    assert_eq!(sizes(&doc), "45px 90px 9px 200px rgb(255, 0, 0)");
    doc.set_viewport(800.0, 600.0, 1.0);
    doc.flush();
    assert_eq!(sizes(&doc), "80px 160px 16px 300px rgb(0, 0, 0)");
    /* Another ratio : everything */
    doc.set_viewport(800.0, 600.0, 2.0);
    assert!(doc.flush() > 100);
}

/// What docs/guide/dom/css.md gives to keep the styles of an application out of a part of it
#[test]
fn an_island_has_none_of_the_styles_around() {
    let mut doc = doc("@scope (:root) to (.island > *) { :scope { color: red } p { color: red } .in p { color: red } } \
                       .island { all: initial; display: block }");
    let html = add(&mut doc, 0, "html", "");
    let outside = add(&mut doc, html, "p", "");
    let island = add(&mut doc, html, "div", "island in");
    let text = add(&mut doc, island, "p", "");
    let deep = add(&mut doc, text, "p", "");

    assert_eq!([color(&mut doc, outside), color(&mut doc, island), color(&mut doc, text), color(&mut doc, deep)],
               [RED, BLACK, BLACK, BLACK]);
    assert_eq!(doc.computed(island, "display"), "block");
    doc.set_classes(island, "in");
    assert_eq!([color(&mut doc, text), color(&mut doc, deep)], [RED, RED]);
}

#[test]
fn attributes_that_are_kept_apart() {
    let mut doc = doc("[class*=icon-] { color: red } [id^=row] { color: red } [class='a b'] { color: red }");
    let root = add(&mut doc, 0, "div", "");
    let (a, b, c) = (add(&mut doc, root, "div", "x icon-home"), add(&mut doc, root, "div", ""), add(&mut doc, root, "div", "a b"));

    assert_eq!([color(&mut doc, a), color(&mut doc, b), color(&mut doc, c)], [RED, BLACK, RED]);
    doc.set_id(b, "row-3");
    doc.set_classes(a, "x");
    doc.set_classes(c, "a");
    assert_eq!([color(&mut doc, a), color(&mut doc, b), color(&mut doc, c)], [BLACK, RED, BLACK]);
}

#[test]
fn attributes_that_are_a_size() {
    let mut doc = doc(".auto { height: auto }");
    let root = add(&mut doc, 0, "div", "");
    let size = |doc: &mut Doc, node: u32| {
        doc.flush();
        format!("{} {}", doc.computed(node, "width"), doc.computed(node, "height"))
    };
    let (img, svg, canvas) = (add(&mut doc, root, "img", ""), add(&mut doc, root, "svg", ""), add(&mut doc, root, "canvas", ""));

    for node in [img, svg, canvas] {
        doc.set_attribute(node, "width", Some("40"));
        doc.set_attribute(node, "height", Some("2em"));
    }

    assert_eq!([size(&mut doc, img), size(&mut doc, svg), size(&mut doc, canvas)], ["40px 2px", "40px 32px", "auto auto"]);

    /* Any rule wins, and a change is seen */
    doc.set_classes(img, "auto");
    doc.set_attribute(img, "width", Some("50%"));
    assert_eq!(size(&mut doc, img), "50% auto");
    doc.set_attribute(img, "width", None);
    doc.set_classes(img, "");
    doc.set_attribute(svg, "width", Some("1px;color:red"));
    assert_eq!([size(&mut doc, img), size(&mut doc, svg)], ["auto 2px", "auto 32px"]);
}

#[test]
fn attributes_that_are_empty() {
    let mut doc = doc("[class] { color: red } p[id] { color: red }");
    let root = add(&mut doc, 0, "div", "");
    let (a, b) = (add(&mut doc, root, "div", ""), add(&mut doc, root, "p", ""));

    assert_eq!([color(&mut doc, a), color(&mut doc, b)], [BLACK, BLACK]);
    doc.set_attribute(a, "class", Some(""));
    doc.set_attribute(b, "id", Some(""));
    assert_eq!([color(&mut doc, a), color(&mut doc, b)], [RED, RED]);
    doc.set_attribute(a, "class", None);
    doc.set_attribute(b, "id", None);
    assert_eq!([color(&mut doc, a), color(&mut doc, b)], [BLACK, BLACK]);
}

/// An element without namespace : its name is the one it was given
fn plain(doc: &mut Doc, parent: u32, name: &str) -> u32 {
    let index = doc.create(name);

    doc.insert(parent, index, NONE);

    index
}

#[test]
fn names_keep_their_case_out_of_html() {
    let mut doc = doc("Card { color: red } panel { color: red }");
    let card = plain(&mut doc, 0, "Card");
    let lower = plain(&mut doc, 0, "card");
    let panel = plain(&mut doc, 0, "Panel");
    let html = add(&mut doc, 0, "card", "");

    assert_eq!(color(&mut doc, card), RED);
    assert_eq!(color(&mut doc, lower), BLACK, "another name");
    assert_eq!(color(&mut doc, panel), BLACK, "another name");
    /* An element of HTML is matched whatever the case of the selector */
    assert_eq!(color(&mut doc, html), RED);
}

#[test]
fn every_top_element_is_styled() {
    let mut doc = doc(".a { color: red } :root.b { color: red }");
    let first = plain(&mut doc, 0, "first");
    let second = plain(&mut doc, 0, "second");
    let inner = plain(&mut doc, second, "inner");

    doc.set_classes(second, "a");
    assert_eq!(color(&mut doc, first), BLACK);
    assert_eq!(color(&mut doc, second), RED);
    assert_eq!(color(&mut doc, inner), RED);

    let third = plain(&mut doc, 0, "third");

    doc.set_classes(third, "b");
    assert_eq!(color(&mut doc, third), RED, "one that comes later, a root too");
    doc.set_classes(second, "");
    assert_eq!(color(&mut doc, inner), BLACK, "a change in one that isn't the first");
}

#[test]
fn colors_are_displayed_as_srgb() {
    let shown = |text: &str| displayed_colors(text.to_string());

    assert_eq!(shown("rgb(1, 2, 3)"), "rgb(1, 2, 3)");
    assert_eq!(shown("color(srgb 0.5 0 0.5)"), "rgb(128, 0, 128)");
    assert_eq!(shown("color(srgb 1 0 0 / 0.5)"), "rgba(255, 0, 0, 0.5)");
    assert_eq!(shown("oklch(0.627955 0.257683 29.2339)"), "rgb(255, 0, 0)");
    assert_eq!(shown("oklab(1 0 0) 0px 2px 4px 0px, lab(0 0 0) 1px 1px"), "rgb(255, 255, 255) 0px 2px 4px 0px, rgb(0, 0, 0) 1px 1px");
    assert_eq!(shown("linear-gradient(oklch(none 0 0), color(display-p3 1 1 1))"), "linear-gradient(rgb(0, 0, 0), rgb(255, 255, 255))");
    /* What isn't a color, or isn't written as one is */
    assert_eq!(shown("url(color(1).png)"), "url(color(1).png)");
    assert_eq!(shown("mycolor(srgb 1 1 1)"), "mycolor(srgb 1 1 1)");
}

#[test]
fn what_only_places_a_box_is_told_from_what_is_drawn_in_it() {
    let mut doc = doc(".moved { left: 3px; width: 9px; margin-top: 2px } .fit { object-fit: cover } .at { object-position: 0 0 }");
    let image = add(&mut doc, 0, "img", "");

    doc.flush();

    let key = doc.retain_style(image);
    let mut changes = |class: &str| {
        doc.set_classes(image, class);
        doc.flush();
        doc.style_changes(key, image)
    };

    assert_eq!(changes("moved"), 1 << 13 | 1 << 16);
    assert_eq!(changes("fit"), 1 << 16 | OBJECT_BIT);
    assert_eq!(changes("at"), 1 << 16 | OBJECT_BIT);
}

/// A property that is said to be in another struct than its own (struct_bit()) changes without being displayed
#[test]
fn the_properties_are_in_the_struct_that_is_told() {
    /* The ones the display reads : what asks for them is the source of truth */
    let source = include_str!("../../../src/Graphics/ComputedDisplayStyle.cpp");
    let names: Vec<&str> = source
        .lines()
        .filter_map(|line| line.trim().strip_prefix("{ \"")?.split_once("\", ComputedValues::k").map(|(name, _)| name))
        .filter(|name| !name.starts_with("--"))
        .collect();
    /* One of them is another value than the first one */
    let tried = ["1px", "7px", "50%", "3", "2", "0.5", "red", "none", "hidden", "scroll", "flex", "absolute", "border-box", "column",
                 "wrap", "center", "end", "solid", "underline", "dotted", "contain", "cover", "bold", "italic", "monospace", "nowrap",
                 "preserve", "anywhere", "break-all", "uppercase", "rtl", "ellipsis", "sub", "middle", "no-repeat", "content-box",
                 "padding-box", "blur(2px)", "1px 1px red", "url(a.png)", "translateX(3px)", "1 / 2", "super", "pre", "\"liga\" 0"];

    assert!(names.len() > 70, "{} properties found", names.len());

    for name in names {
        let mut doc = doc("div { border-style: solid; outline-style: solid; position: relative }");
        let div = add(&mut doc, 0, "div", "");
        let bit = doc.set_properties(name)[0];

        if bit == 0 {
            /* (a shorthand here : it has no value) */
            continue;
        }

        doc.flush();

        let key = doc.retain_style(div);
        let before = doc.computed(div, name);
        let mut other = false;

        for value in tried {
            doc.set_attribute(div, "style", Some(&format!("{name}: {value}")));
            doc.flush();

            if doc.computed(div, name) != before {
                assert_ne!(doc.style_changes(key, div) & bit, 0, "{name}: {value}");
                other = true;
            }
        }

        assert!(other, "no other value for {name}");
    }
}

#[test]
fn what_follows_the_color_of_the_text_changes_with_it() {
    let mut doc = doc("div { color: blue; border: 2px solid; box-shadow: 0 0 2px } .r { color: red }");
    let div = add(&mut doc, 0, "div", "");

    doc.flush();

    let key = doc.retain_style(div);

    doc.set_classes(div, "r");
    doc.flush();

    let changes = doc.style_changes(key, div);
    let mut values = String::new();

    assert_ne!(changes & 1 << 1, 0, "the borders are to be read again");
    doc.set_properties("border-top-color\nbox-shadow\nbackground-color\nwidth");
    doc.computed_list(div, u32::MAX, key, &mut values);
    assert_eq!(values, "rgb(255, 0, 0)\u{1f}rgb(255, 0, 0) 0px 0px 2px 0px\u{1f}rgba(0, 0, 0, 0)\u{1f}\u{1e}\u{1f}");
}

#[test]
fn selectors_are_asked() {
    let mut doc = doc("");
    let list = add(&mut doc, 0, "ul", "list");
    let first = add(&mut doc, list, "li", "item");
    let second = add(&mut doc, list, "li", "item on");
    let link = add(&mut doc, second, "a", "");
    let alone = add(&mut doc, NONE, "li", "item");

    assert_eq!(doc.matches(second, "ul > .item.on:last-child"), Some(true));
    assert_eq!(doc.matches(first, ".on"), Some(false));
    assert_eq!(doc.matches(first, "li:has(+ .on)"), Some(true));
    assert_eq!(doc.matches(first, "li >"), None, "not a selector");
    assert_eq!(doc.closest(link, ".item"), Some(second));
    assert_eq!(doc.closest(link, "ul"), Some(list));
    assert_eq!(doc.closest(link, "table"), Some(NONE));
    assert!(doc.query(0, ".item", true));
    assert_eq!(doc.found, [first, second], "in the order of the tree, and only what is in it");
    assert!(doc.query(list, "li a, .on", true));
    assert_eq!(doc.found, [second, link]);
    assert!(doc.query(list, ":scope > .on", false));
    assert_eq!(doc.found, [second]);
    assert!(doc.query(second, "li", true));
    assert_eq!(doc.found, [], "under the element, not the element");
    assert!(!doc.query(0, "li:nope(", true));
    /* An element that is nowhere is asked too */
    assert_eq!(doc.matches(alone, "li.item:only-child"), Some(true));
    assert_eq!(doc.matches(alone, "ul li"), Some(false));
}

#[test]
fn names_that_arent_properties_are_left() {
    assert_eq!(known(".app-region { app-region: drag }"), ".app-region { --nidium-app-region: drag }");
    assert_eq!(known("#app-region:hover { -webkit-app-region : no-drag }"), "#app-region:hover { --nidium-app-region : no-drag }");
    assert_eq!(known("app-region:hover { color: red }"), "app-region:hover { color: red }");
    assert_eq!(known("ul { content-visibility: visible }"), "ul { --nidium-content-visibility: visible }");
    assert_eq!(known("ul { overflow-anchor: none }"), "ul { --nidium-overflow-anchor: none }");
    assert_eq!(known("a { background: url(-webkit-opacity.png); -webkit-opacity: 0.5 }"),
               "a { background: url(-webkit-opacity.png); opacity: 0.5 }");
    assert_eq!(known("a{transition:-webkit-opacity 1s}"), "a{transition:-webkit-opacity 1s}");
}


unsafe extern "C" fn read_import(_context: *mut std::ffi::c_void, url: *const u8, length: usize, out: *mut usize) -> *const u8 {
    static PART: &str = "@import url(deeper.css); .imported { color: rgb(1, 2, 3) }";
    static DEEPER: &str = ".deeper { color: rgb(4, 5, 6) }";
    let url = unsafe { std::str::from_utf8(std::slice::from_raw_parts(url, length)).unwrap() };
    let text = match url {
        "file:///app/css/part.css" => PART,
        "file:///app/css/deeper.css" => DEEPER,
        _ => return std::ptr::null(),
    };

    unsafe { *out = text.len() };
    text.as_ptr()
}

/// The sheets a sheet imports are read by who was given, relative to where the sheet is, in the layer
/// and under the conditions the rule says
#[test]
fn imports() {
    let mut doc = Doc::new(800.0, 600.0, 1.0);
    let root = doc.create("html");
    let a = named(&mut doc, "div", "imported");
    let b = named(&mut doc, "div", "deeper");
    let c = named(&mut doc, "div", "missing");

    doc.insert(0, root, NONE);
    doc.insert(root, a, NONE);
    doc.insert(root, b, NONE);
    doc.insert(root, c, NONE);
    doc.set_importer(Some(read_import), std::ptr::null_mut());
    doc.add_sheet(
        "@import 'part.css'; @import 'nothing.css'; @import 'part.css' (max-width: 100px); .missing { color: rgb(7, 8, 9) }",
        false,
        "file:///app/css/main.css",
        "",
        0,
    );
    doc.flush();

    assert_eq!(doc.computed(a, "color"), "rgb(1, 2, 3)");
    assert_eq!(doc.computed(b, "color"), "rgb(4, 5, 6)");
    assert_eq!(doc.computed(c, "color"), "rgb(7, 8, 9)");
}

/// A sheet is removed, or put before another, by its number : the others stay
#[test]
fn sheets_by_number() {
    let mut doc = Doc::new(800.0, 600.0, 1.0);
    let root = doc.create("html");
    let a = named(&mut doc, "div", "a");

    doc.insert(0, root, NONE);
    doc.insert(root, a, NONE);

    let first = doc.add_sheet(".a { color: rgb(1, 1, 1); width: 10px }", false, "", "", 0);
    let second = doc.add_sheet(".a { color: rgb(2, 2, 2) }", false, "", "", 0);

    doc.flush();
    assert_eq!(doc.computed(a, "color"), "rgb(2, 2, 2)");

    /* Before the second one : it loses to it */
    let third = doc.add_sheet(".a { color: rgb(3, 3, 3); height: 30px }", false, "", "", second);

    doc.flush();
    assert_eq!(doc.computed(a, "color"), "rgb(2, 2, 2)");
    assert_eq!(doc.computed(a, "height"), "30px");

    doc.remove_sheet(second);
    doc.flush();
    assert_eq!(doc.computed(a, "color"), "rgb(3, 3, 3)");

    doc.remove_sheet(third);
    doc.flush();
    assert_eq!(doc.computed(a, "color"), "rgb(1, 1, 1)");
    assert_eq!(doc.computed(a, "height"), "auto");

    /* A sheet for other media isn't applied */
    doc.add_sheet(".a { color: rgb(9, 9, 9) }", false, "", "(max-width: 100px)", 0);
    doc.flush();
    assert_eq!(doc.computed(a, "color"), "rgb(1, 1, 1)");

    /* Until the window is one of them, and the same for what a sheet imports for some media */
    doc.set_viewport(90.0, 600.0, 1.0);
    doc.flush();
    assert_eq!(doc.computed(a, "color"), "rgb(9, 9, 9)");
    doc.set_viewport(800.0, 600.0, 1.0);
    doc.flush();
    assert_eq!(doc.computed(a, "color"), "rgb(1, 1, 1)");

    doc.remove_sheet(first);
    doc.flush();
    assert_eq!(doc.computed(a, "width"), "auto");
}

#[test]
fn media_supports_and_declarations() {
    let doc = Doc::new(800.0, 600.0, 2.0);

    assert!(doc.media_matches("(min-width: 600px)"));
    assert!(!doc.media_matches("(min-width: 900px)"));
    assert!(doc.media_matches("screen and (min-resolution: 2dppx), print"));
    assert!(!doc.media_matches("print"));
    assert!(doc.media_matches(""));
    assert!(!doc.media_matches("(nothing: 1)"));

    assert!(Doc::supports("(display: flex)"));
    assert!(Doc::supports("display: flex"));
    assert!(!Doc::supports("(display: nothing)"));
    assert!(Doc::supports("(display: nothing) or (color: red)"));
    assert!(Doc::supports("not (display: nothing)"));
    assert!(Doc::supports("selector(a > b)"));
    assert!(!Doc::supports("nothing"));

    assert_eq!(Doc::declared("margin: 1px 2px", "margin-top"), "1px");
    assert_eq!(Doc::declared("margin: 1px 2px", "margin-left"), "2px");
    assert_eq!(Doc::declared("margin-top: 1px; margin-right: 1px; margin-bottom: 1px; margin-left: 1px", "margin"), "1px");
    assert_eq!(Doc::declared("margin-top: 1px", "margin"), "");
    assert_eq!(Doc::declared("font: italic bold 12px/20px Arial, sans-serif", "font-size"), "12px");
    assert_eq!(Doc::declared("font: italic bold 12px/20px Arial, sans-serif", "font-family"), "Arial, sans-serif");
    assert_eq!(Doc::declared("font: nothing", "font-size"), "");
    assert_eq!(Doc::declared("--a: 1; color: red", "--a"), "1");
    assert_eq!(Doc::declared("color: red", "nothing"), "");

    let longhands = Doc::longhands();

    assert!(longhands.lines().any(|name| name == "margin-top"));
    assert!(!longhands.lines().any(|name| name == "margin"));
}

/// The transforms : what the display reads of them, and only them when one changes
#[test]
fn transforms() {
    let mut doc = doc("p { transform: translate(calc(50% - 10px), 1em) rotate(0.5turn); transform-origin: left 10px; font-size: 20px }");
    let root = add(&mut doc, 0, "div", "");
    let p = add(&mut doc, root, "p", "");

    color(&mut doc, p);
    assert_eq!(doc.computed(p, "transform"), "translate(calc(50% - 10px), 20px) rotate(180deg)");
    assert_eq!(doc.computed(p, "transform-origin"), "0% 10px 0px");
    assert_eq!(doc.computed(p, "scale"), "none");

    let drawn = doc.drawn(p).unwrap();

    assert_eq!(&drawn[..7], &[1., -1., 0., 0., -1., -10., 20.]);
    assert_eq!(&drawn[7..], &[0.5, 0., 0., 0., 0., 10., 0., 0., 1.]);

    /* In the middle of an animation, and each time from the style attribute */
    let mut with = |style: &str| {
        doc.set_attribute(p, "style", Some(style));
        color(&mut doc, p);
        doc.drawn(p).unwrap().map(|value| (value * 1000.).round() / 1000.)
    };

    assert_eq!(with("transform: rotate(90deg)")[..7], [1., 0., 1., -1., 0., 0., 0.]);
    assert_eq!(with("transform: rotate(90deg) translate(10px, 20%)")[..11], [1., 0., 1., -1., 0., 0., 10., 0., 0., -0.2, 0.]);
    assert_eq!(with("transform: perspective(100px) translateZ(50px) rotateY(60deg)")[..7], [1., 0.5, 0., 0., 1., 0., 0.]);
    assert_eq!(with("transform: none; translate: 1px 2px; rotate: 90deg; scale: 2 3; opacity: 0.5")[..7], [1., 0., 2., -3., 0., 1., 2.]);
    assert_eq!(with("transform: none; opacity: 0.25")[0], 0.);
    assert_eq!(with("transform: none; opacity: 0.25")[15], 0.25);
}

/// The transitions, from the change of a value to their events
#[test]
fn transitions() {
    let mut doc = doc("p { opacity: 1; color: rgb(0, 0, 0); transition: opacity 1s linear, color 1s linear 1s } p.a { opacity: 0 } p.b { color: rgb(100, 0, 0) }");
    let root = add(&mut doc, 0, "div", "");
    let p = add(&mut doc, root, "p", "");
    let span = add(&mut doc, p, "span", "");
    let steps = |doc: &mut Doc| -> Vec<String> {
        doc.transition_events.drain(..).map(|one| format!("{:?} {} {:.2}", one.step, one.property, one.elapsed)).collect()
    };
    let at = |doc: &mut Doc, time: f64| {
        let more = doc.set_time(time);

        doc.flush();
        more
    };

    /* The first style isn't a change */
    at(&mut doc, 10.);
    assert_eq!(doc.computed(p, "opacity"), "1");
    assert!(steps(&mut doc).is_empty() && !doc.has_transitions());

    doc.set_attribute(p, "class", Some("a"));
    doc.flush();
    assert_eq!(doc.computed(p, "opacity"), "1");
    assert_eq!(steps(&mut doc), ["Run opacity 0.00"]);
    assert!(at(&mut doc, 10.25));
    assert_eq!(doc.computed(p, "opacity"), "0.75");
    assert_eq!(steps(&mut doc), ["Start opacity 0.00"]);

    /* Something else changes while it runs */
    doc.set_attribute(p, "style", Some("left: 3px"));
    doc.flush();
    assert_eq!(doc.computed(p, "opacity"), "0.75");
    assert!(steps(&mut doc).is_empty());

    /* Back from where it is, in the time it took */
    doc.set_attribute(p, "class", None);
    doc.flush();
    assert_eq!(doc.computed(p, "opacity"), "0.75");
    assert_eq!(steps(&mut doc), ["Cancel opacity 0.25", "Run opacity 0.00"]);
    at(&mut doc, 10.375);
    assert_eq!(doc.computed(p, "opacity"), "0.875");
    assert!(!at(&mut doc, 10.51));
    assert_eq!(doc.computed(p, "opacity"), "1");
    assert_eq!(steps(&mut doc), ["Start opacity 0.00", "End opacity 0.25"]);

    /* Once over, the same again */
    doc.set_attribute(p, "class", Some("a"));
    doc.flush();
    at(&mut doc, 10.75);
    assert_eq!(doc.computed(p, "opacity"), "0.76");
    at(&mut doc, 11.6);
    assert_eq!(doc.computed(p, "opacity"), "0");
    doc.set_attribute(p, "class", None);
    doc.flush();
    at(&mut doc, 12.7);
    assert_eq!(doc.computed(p, "opacity"), "1");
    steps(&mut doc);
    doc.now = 10.51;

    /* A delay, and what inherits */
    doc.set_attribute(p, "class", Some("b"));
    doc.flush();
    assert!(at(&mut doc, 11.4));
    assert_eq!(doc.computed(span, "color"), "rgb(0, 0, 0)");
    assert!(at(&mut doc, 12.01));
    assert_eq!(doc.computed(p, "color"), "rgb(50, 0, 0)");
    assert_eq!(doc.computed(span, "color"), "rgb(50, 0, 0)");
    assert!(!at(&mut doc, 13.));
    assert_eq!(doc.computed(span, "color"), "rgb(100, 0, 0)");
    assert_eq!(steps(&mut doc), ["Run color 0.00", "Start color 0.00", "End color 1.00"]);

    /* Not displayed, then taken out, while it runs */
    doc.set_attribute(p, "class", Some("a b"));
    doc.flush();
    at(&mut doc, 13.5);
    doc.set_attribute(p, "style", Some("display: none"));
    doc.flush();
    assert!(!doc.has_transitions());
    assert_eq!(steps(&mut doc), ["Run opacity 0.00", "Start opacity 0.00", "Cancel opacity 0.50"]);
    doc.set_attribute(p, "style", None);
    doc.flush();
    assert!(!doc.has_transitions());
    doc.set_attribute(p, "class", Some("b"));
    doc.flush();
    assert!(doc.has_transitions());
    doc.remove(p);
    assert!(!doc.has_transitions());
    assert_eq!(steps(&mut doc), ["Run opacity 0.00", "Cancel opacity 0.00"]);

    /* Put back, with another class */
    doc.set_attribute(p, "class", Some("a"));
    doc.insert(root, p, NONE);
    doc.flush();
    assert_eq!(doc.computed(p, "opacity"), "0");
    assert!(!doc.has_transitions() && steps(&mut doc).is_empty());
}

fn steps(doc: &mut Doc) -> Vec<String> {
    doc.transition_events.drain(..).map(|one| format!("{:?} {} {:.2}", one.step, one.property, one.elapsed)).collect()
}

fn at(doc: &mut Doc, time: f64) -> bool {
    let more = doc.set_time(time);

    doc.flush();
    more
}

/// The @keyframes, from the class that names them to their events
#[test]
fn animations() {
    let mut doc = doc(
        "@keyframes wide { from { width: 0px } 50% { width: 80px } to { width: 100px } }
         @keyframes tall { to { height: 100px } }
         p { width: 10px; height: 0px }
         .a { animation: wide 1s linear }
         .twice { animation: wide 1s linear 0.5s 2 alternate both }
         .both { animation: wide 1s linear, tall 1s linear }
         .kept { animation: tall 1s linear forwards }
         .now { animation: tall 0s forwards }
         .paused { animation: wide 1s linear paused }
         .hidden { display: none }",
    );
    let root = add(&mut doc, 0, "div", "");
    let p = add(&mut doc, root, "p", "a");

    /* From its first style */
    at(&mut doc, 10.);
    assert_eq!(doc.computed(p, "width"), "0px");
    assert_eq!(doc.next_transition(), 10.);
    assert!(at(&mut doc, 10.25));
    assert_eq!(doc.computed(p, "width"), "40px");
    assert_eq!(steps(&mut doc), ["AnimationStart wide 0.00"]);

    /* Something else changes : it goes on */
    doc.set_attribute(p, "style", Some("left: 3px"));
    doc.flush();
    assert!(at(&mut doc, 10.75));
    assert_eq!(doc.computed(p, "width"), "90px");
    assert!(steps(&mut doc).is_empty());
    assert!(!at(&mut doc, 11.1));
    assert_eq!(doc.computed(p, "width"), "10px");
    assert_eq!(steps(&mut doc), ["AnimationEnd wide 1.00"]);
    assert_eq!(doc.next_transition(), f64::INFINITY);

    /* A second one : the first isn't played again, nor by a new sheet */
    doc.set_attribute(p, "class", Some("both"));
    doc.flush();
    at(&mut doc, 11.6);
    assert_eq!((doc.computed(p, "width"), doc.computed(p, "height")), ("10px".into(), "50px".into()));
    assert_eq!(steps(&mut doc), ["AnimationStart tall 0.00"]);

    /* Canceled : its values go at once */
    doc.set_attribute(p, "class", None);
    doc.flush();
    assert_eq!(doc.computed(p, "height"), "0px");
    assert_eq!(steps(&mut doc), ["AnimationCancel tall 0.50"]);
    assert!(!doc.has_transitions());

    /* Its delay, its iterations (one is missed), its direction, what it leaves */
    doc.set_attribute(p, "class", Some("twice"));
    doc.now = 20.;
    doc.flush();
    assert_eq!((doc.computed(p, "width"), doc.next_transition()), ("0px".into(), 20.5));
    at(&mut doc, 21.);
    assert_eq!(doc.computed(p, "width"), "80px");
    at(&mut doc, 21.75);
    assert_eq!(doc.computed(p, "width"), "90px");
    assert_eq!(steps(&mut doc), ["AnimationStart wide 0.00", "AnimationIteration wide 1.00"]);
    assert!(!at(&mut doc, 23.));
    assert_eq!(doc.computed(p, "width"), "0px");
    assert_eq!(steps(&mut doc), ["AnimationEnd wide 2.00"]);

    /* The end stays, whatever is styled after */
    doc.set_attribute(p, "class", Some("kept"));
    doc.flush();
    at(&mut doc, 23.5);
    assert_eq!(doc.computed(p, "height"), "50px");
    at(&mut doc, 24.);
    doc.set_attribute(p, "style", Some("left: 4px"));
    doc.flush();
    assert_eq!((doc.computed(p, "height"), doc.has_transitions()), ("100px".into(), false));
    steps(&mut doc);

    /* Without a duration, the end is there at once */
    doc.set_attribute(p, "class", None);
    doc.flush();
    doc.set_attribute(p, "class", Some("now"));
    doc.flush();
    assert_eq!(doc.computed(p, "height"), "100px");
    at(&mut doc, 24.1);
    assert_eq!((doc.computed(p, "height"), doc.has_transitions()), ("100px".into(), false));
    assert_eq!(steps(&mut doc), ["AnimationStart tall 0.00", "AnimationEnd tall 0.00"]);

    /* Paused, then not */
    doc.set_attribute(p, "class", Some("a"));
    doc.flush();
    at(&mut doc, 24.35);
    doc.set_attribute(p, "class", Some("paused"));
    doc.flush();
    assert!(!at(&mut doc, 30.));
    assert_eq!(doc.computed(p, "width"), "40px");
    doc.set_attribute(p, "class", Some("a"));
    doc.flush();
    at(&mut doc, 30.25);
    assert_eq!(doc.computed(p, "width"), "80px");
    assert_eq!(steps(&mut doc), ["AnimationStart wide 0.00"]);

    /* Not displayed, then again : from the start. The same when it's taken out and put back. */
    doc.set_attribute(root, "class", Some("hidden"));
    doc.flush();
    assert!(!doc.has_transitions());
    assert_eq!(steps(&mut doc), ["AnimationCancel wide 0.50"]);
    doc.set_attribute(root, "class", None);
    doc.flush();
    at(&mut doc, 30.5);
    assert_eq!((doc.computed(p, "width"), steps(&mut doc)), ("40px".into(), vec!["AnimationStart wide 0.00".to_string()]));
    doc.remove(p);
    assert!(!doc.has_transitions());
    assert_eq!(steps(&mut doc), ["AnimationCancel wide 0.25"]);
    doc.insert(root, p, NONE);
    doc.flush();
    assert_eq!(doc.computed(p, "width"), "0px");
}

/// The ones that only move or fade a box, and what is above them
#[test]
fn animations_without_styles() {
    let mut doc = doc(
        "@keyframes go { from { transform: translateX(0px); opacity: 1 } to { transform: translateX(100px); opacity: 0 } }
         @keyframes in { from { opacity: 0 } }
         .go { animation: go 1s linear infinite }
         .important { opacity: 0.8 !important }
         .in { animation: in 1s linear }
         .half { opacity: 0.5 }",
    );
    let root = add(&mut doc, 0, "div", "");
    let p = add(&mut doc, root, "p", "go");
    let at = |doc: &mut Doc, time: f64| {
        doc.set_time(time);
        let styled = doc.flush();
        doc.moves();
        (styled, doc.moved.iter().map(|one| (one.node == p, one.values[5].round(), (one.values[15] * 100.).round())).collect::<Vec<_>>())
    };

    at(&mut doc, 10.);
    assert_eq!(at(&mut doc, 10.25), (0, vec![(true, 25., 75.)]));
    assert_eq!((doc.computed(p, "opacity"), doc.computed(p, "transform")), ("0.75".into(), "translateX(25px)".into()));
    /* A minute later, in the same place */
    assert_eq!(at(&mut doc, 70.5), (0, vec![(true, 50., 50.)]));
    assert_eq!(steps(&mut doc), ["AnimationStart go 0.00", "AnimationIteration go 60.00"]);

    /* An !important value is above */
    doc.set_attribute(p, "class", Some("go important"));
    at(&mut doc, 70.6);
    let (styled, moved) = at(&mut doc, 70.7);
    assert!(styled > 0 && moved.is_empty());
    assert_eq!((doc.computed(p, "opacity"), doc.computed(p, "transform")), ("0.8".into(), "translateX(70px)".into()));

    /* To the value it has */
    doc.set_attribute(p, "class", Some("in half"));
    at(&mut doc, 80.);
    assert_eq!(at(&mut doc, 80.5), (0, vec![(true, 0., 25.)]));
    let (styled, moved) = at(&mut doc, 81.);
    assert!(styled > 0 && moved.is_empty());
    assert_eq!(doc.computed(p, "opacity"), "0.5");
}

/// Which ones can be left alone when they aren't seen, and until when
#[test]
fn animations_out_of_view() {
    let mut doc = doc(
        "@keyframes spin { to { transform: rotate(360deg) } }
         @keyframes slide { from { transform: translateX(-300px) } }
         @keyframes grow { to { width: 100px } }
         @keyframes glow { to { background-color: red; opacity: 0.5 } }
         .spin { animation: spin 1s linear infinite } .slide { animation: slide 2s linear }
         .grow { animation: grow 1s infinite } .glow { animation: glow 1s 1.5 } .both { animation: spin 1s infinite, slide 3s }
         .later { animation: glow 1s 5s } .fade { opacity: 0.2; transition: opacity 1s }",
    );
    let root = add(&mut doc, 0, "div", "");
    let all: Vec<u32> = ["spin", "slide", "grow", "glow", "both", "later", ""].iter().map(|class| add(&mut doc, root, "p", class)).collect();

    at(&mut doc, 10.);
    doc.set_attribute(all[6], "class", Some("fade"));
    at(&mut doc, 10.1);
    at(&mut doc, 10.2);
    assert_eq!(all.iter().map(|one| doc.animated(*one)).collect::<Vec<_>>(), [3, 3, 1, 2, 1, 0, 2]);
    doc.running();
    assert_eq!(doc.found.len(), 6);
    assert_eq!(doc.next_step(), 11.);

    doc.way(all[1]);
    assert_eq!((doc.moved.len(), doc.moved[0].values[5], doc.moved[16].values[5]), (33, -300., -150.));
    assert!(doc.moved[32].values[5].abs() < 0.01);
    doc.way(all[0]);
    assert!((doc.moved[8].values[2] - 1.).abs() < 0.001);

    /* It's kept, until its animation or its style is another one */
    assert_eq!(doc.ways.len(), 2);
    doc.way(all[0]);
    assert!(doc.moved.len() == 33 && (doc.moved[8].values[2] - 1.).abs() < 0.001);
    doc.set_attribute(all[0], "class", Some("slide"));
    at(&mut doc, 10.3);
    doc.way(all[0]);
    assert_eq!(doc.moved[0].values[5], -300.);
    doc.remove(all[1]);
    doc.add_sheet("@keyframes slide { from { transform: translateX(-90px) } }", false, "about:blank", "", 0);
    at(&mut doc, 10.4);
    doc.way(all[0]);
    assert_eq!(doc.moved[0].values[5], -90.);
}

/// The timing functions of what is played backwards are too
#[test]
fn animations_in_reverse() {
    let mut doc = doc(
        "@keyframes go { from { width: 0px } to { width: 100px } } p { animation: go 1s cubic-bezier(0.42, 0, 1, 1) both }
         .back { animation-direction: reverse }",
    );
    let root = add(&mut doc, 0, "div", "");
    let (p, back) = (add(&mut doc, root, "p", ""), add(&mut doc, root, "p", "back"));
    let width = |doc: &Doc, node: u32| doc.computed(node, "width").trim_end_matches("px").parse::<f64>().unwrap();

    at(&mut doc, 10.);
    assert_eq!((width(&doc, p), width(&doc, back)), (0., 100.));
    at(&mut doc, 10.25);
    let early = width(&doc, p);
    at(&mut doc, 10.75);
    assert!(early < 20. && (width(&doc, back) - early).abs() < 0.5);
    at(&mut doc, 11.);
    assert_eq!((width(&doc, p), width(&doc, back)), (100., 0.));
}

/// Its duration goes while it's played, and two keyframes at one place with an easing that goes past them
#[test]
fn animations_without_length() {
    let mut doc = doc("@keyframes go { from { width: 0px } to { width: 100px } } p { width: 7px } .a { animation: go 1s linear }");
    let p = add(&mut doc, 0, "p", "a");

    at(&mut doc, 10.);
    at(&mut doc, 10.5);
    assert_eq!(doc.computed(p, "width"), "50px");
    doc.set_attribute(p, "style", Some("animation-duration: 0s"));
    doc.flush();
    assert_eq!((doc.computed(p, "width"), doc.has_transitions()), ("7px".into(), false));
    assert_eq!(steps(&mut doc), ["AnimationStart go 0.00", "AnimationCancel go 0.50"]);

    let timing = Timing { started_at: 0., duration: 1., iterations: 1., paused: 0.1, direction: 0, fill: 3 };
    let css = "from { width: 20px } 0.0% { width: 30px } to { width: 40px }";

    assert!(doc.animate(p, 1, css, "cubic-bezier(0.5, -2, 0.5, 1)", &timing));
    doc.flush();

    let width = doc.computed(p, "width");

    assert!(width.trim_end_matches("px").parse::<f64>().is_ok_and(|width| width.is_finite()), "{width}");
}

/// What Element.animate() asks for
#[test]
fn animations_of_blocks() {
    let mut doc = doc("p { width: auto; height: 10px; top: 5px }");
    let p = add(&mut doc, 0, "p", "");
    let timing = |fill: u32| Timing { started_at: 0., duration: 1., iterations: 1., paused: 0.25, direction: 0, fill };
    let css = "from { width: 100px; height: 50px; top: 25% }";

    at(&mut doc, 10.);
    assert!(doc.animate(p, 1, css, "linear", &timing(3)));
    doc.flush();
    assert_eq!((doc.computed(p, "width"), doc.computed(p, "height")), ("100px".into(), "40px".into()));
    doc.time_animation(p, 1, None);

    /* As a transition does : nothing is between a width and "auto" */
    assert!(doc.animate(p, 2, css, "linear", &timing(3 | 4)));
    doc.flush();
    assert_eq!((doc.computed(p, "width"), doc.computed(p, "height")), ("auto".into(), "40px".into()));
    assert!(doc.computed(p, "top").starts_with("calc("));

    let mut names: Vec<_> = Doc::longhands_set_by("margin").lines().map(String::from).collect();

    names.sort();
    assert_eq!(names, ["margin-bottom", "margin-left", "margin-right", "margin-top"]);
    assert_eq!((Doc::longhands_set_by("left"), Doc::longhands_set_by("--a")), ("left".into(), "".into()));
}

#[test]
fn animations_of_scripts() {
    let mut doc = doc(
        "p { width: 40px; transition: width 1s linear } .css { animation: other 1s linear infinite } @keyframes other { to { width: 1000px } }
         .hidden { display: none }",
    );
    let root = add(&mut doc, 0, "div", "");
    let p = add(&mut doc, root, "p", "css");
    let timing = |started_at: f64, paused: f64, fill: u32| Timing { started_at, duration: 1., iterations: 1., paused, direction: 0, fill };
    const RUNS: f64 = f64::NAN;

    at(&mut doc, 10.);
    assert!(!doc.animate(p, 1, "to { nothing: 3 }", "linear", &timing(10., RUNS, 0)));
    /* Above the one of the style, from the value of the element, with an easing for the whole of it */
    assert!(doc.animate(p, 1, "50% { width: 100px } to { width: 240px }", "steps(4, end)", &timing(10., RUNS, 3)));
    doc.flush();
    assert_eq!(doc.computed(p, "width"), "40px");
    at(&mut doc, 10.3);
    assert_eq!(doc.computed(p, "width"), "70px");
    at(&mut doc, 10.8);
    assert_eq!(doc.computed(p, "width"), "170px");
    at(&mut doc, 11.5);
    assert_eq!(doc.computed(p, "width"), "240px");

    /* Another one above it, paused, then moved, then both are taken away : no transition comes of it */
    doc.set_attribute(p, "class", None);
    assert!(doc.animate(p, 2, "from { width: 0px } to { width: 10px }", "linear", &timing(0., 0.5, 0)));
    doc.flush();
    assert_eq!(doc.computed(p, "width"), "5px");
    doc.time_animation(p, 2, Some(&timing(0., 0.9, 0)));
    assert!(!at(&mut doc, 12.));
    assert_eq!(doc.computed(p, "width"), "9px");
    doc.time_animation(p, 2, None);
    doc.flush();
    assert_eq!(doc.computed(p, "width"), "240px");
    doc.time_animation(p, 1, None);
    doc.flush();
    assert_eq!((doc.computed(p, "width"), doc.has_transitions()), ("40px".into(), false));

    /* It goes on while its element isn't displayed, or is out of the document, and runs nothing */
    assert!(doc.animate(p, 3, "from { width: 0px } to { width: 100px }", "linear", &timing(12., RUNS, 1)));
    at(&mut doc, 12.1);
    doc.set_attribute(root, "class", Some("hidden"));
    at(&mut doc, 12.2);
    assert_eq!((doc.next_transition(), doc.next_step()), (f64::INFINITY, f64::INFINITY));
    doc.set_attribute(root, "class", None);
    at(&mut doc, 12.4);
    assert_eq!(doc.computed(p, "width"), "40px");
    doc.remove(p);
    assert_eq!(doc.next_transition(), f64::INFINITY);
    at(&mut doc, 12.5);
    doc.insert(root, p, NONE);
    at(&mut doc, 12.6);
    assert_eq!(doc.computed(p, "width"), "60px");
    at(&mut doc, 13.5);
    assert_eq!(doc.computed(p, "width"), "100px");
    doc.transition_events.clear();

    /* An animation of the style isn't a change either, a change of the element during it is one */
    assert!(doc.time_animation(p, 3, None) && !doc.time_animation(p, 7, None));
    doc.flush();

    /* The order is the one they were made in, and they are above a transition */
    assert!(doc.animate(p, 9, "from { width: 9px } to { width: 9px }", "linear", &timing(13.5, RUNS, 0)));
    doc.flush();
    assert!(doc.animate(p, 8, "from { width: 8px } to { width: 8px }", "linear", &timing(13.5, RUNS, 0)));
    doc.flush();
    assert_eq!(doc.computed(p, "width"), "9px");
    doc.set_attribute(p, "style", Some("width: 90px"));
    at(&mut doc, 13.52);
    assert_eq!((doc.computed(p, "width"), doc.has_transitions()), ("9px".into(), true));
    doc.time_animation(p, 8, None);
    doc.time_animation(p, 9, None);
    doc.set_attribute(p, "style", Some("transition: none"));
    doc.flush();
    doc.set_attribute(p, "style", None);
    doc.flush();
    doc.transition_events.clear();
    doc.set_attribute(p, "class", Some("css"));
    doc.flush();
    at(&mut doc, 13.6);
    assert!(doc.transition_events.iter().all(|one| one.property == "other"));
    doc.set_attribute(p, "style", Some("width: 80px"));
    doc.flush();
    assert!(doc.transition_events.iter().any(|one| one.property == "width"));
    assert!(timing_function("ease-out").is_some() && timing_function("nope").is_none());
}

/// The ones that only move or fade a box, without another style
#[test]
fn transitions_without_styles() {
    let mut doc = doc("p { opacity: 1; left: 0; transition: opacity 1s linear, transform 1s linear, left 1s linear 1s } p.a { opacity: 0; transform: translateX(100px) } p.b { left: 100px } .i { opacity: inherit }");
    let root = add(&mut doc, 0, "div", "");
    let p = add(&mut doc, root, "p", "");
    let span = add(&mut doc, p, "span", "");
    /* (how many were styled, how the box is drawn) */
    let at = |doc: &mut Doc, time: f64| {
        doc.set_time(time);
        let styled = doc.flush();
        doc.moves();
        (styled, doc.moved.iter().map(|one| (one.node == p, one.values[5].round(), (one.values[15] * 100.).round())).collect::<Vec<_>>())
    };

    at(&mut doc, 10.);
    doc.set_attribute(p, "class", Some("a"));
    doc.flush();
    assert_eq!(at(&mut doc, 10.25), (0, vec![(true, 25., 75.)]));
    assert_eq!(at(&mut doc, 10.5), (0, vec![(true, 50., 50.)]));
    assert_eq!((doc.computed(p, "opacity"), doc.computed(p, "transform")), ("0.5".into(), "translateX(50px)".into()));
    assert_eq!(doc.computed(span, "opacity"), "1");

    /* Another style meanwhile, then another property that needs one, then alone again */
    doc.set_attribute(p, "style", Some("top: 1px"));
    assert_eq!(at(&mut doc, 10.6).1, vec![(true, 60., 40.)]);
    assert_eq!(at(&mut doc, 10.7), (0, vec![(true, 70., 30.)]));

    /* A child that inherits it */
    doc.set_attribute(span, "class", Some("i"));
    at(&mut doc, 10.75);
    let (styled, moved) = at(&mut doc, 10.8);
    assert!(styled > 0 && moved.is_empty());
    assert_eq!((doc.computed(p, "opacity"), doc.computed(span, "opacity")), ("0.2".into(), "0.2".into()));
    doc.set_attribute(span, "class", None);
    at(&mut doc, 10.85);
    assert_eq!(at(&mut doc, 10.9), (0, vec![(true, 90., 10.)]));

    /* The end is in its style */
    let (styled, moved) = at(&mut doc, 11.);
    assert!(styled > 0 && moved.is_empty());
    assert_eq!((doc.computed(p, "opacity"), doc.drawn(p).unwrap()[5]), ("0".into(), 100.));
    assert_eq!(at(&mut doc, 11.1), (0, vec![]));

    /* With one that is laid out */
    doc.set_attribute(p, "class", Some("b"));
    doc.flush();
    assert_eq!(at(&mut doc, 11.6).1.len(), 1);
    assert_eq!(at(&mut doc, 12.2).1.len(), 0);
    assert_eq!(doc.computed(p, "left"), "10px");

    doc.move_by_style(p);
    doc.set_attribute(p, "class", Some("a b"));
    doc.flush();
    let (styled, moved) = at(&mut doc, 12.5);
    assert!(styled > 0 && moved.is_empty());
}

/// A style attribute made of the one before is the one that is parsed, whatever changed
#[test]
fn a_style_is_patched_as_it_would_be_parsed() {
    const DECLARATIONS: [&str; 56] = [
        "left: 1px", "left: 2px", "left: 3em", "left: calc(1px + 2%)", "left: nothing", "LEFT: 4px", "left: var(--a)",
        "left: 5px !important", "left:6px", "left: inherit", "left: ", "inset: 0", "inset: 1px 2px", "inset-inline-start: 9px",
        "margin: 1px", "margin-left: 1px", "margin-left: 2px", "margin-inline-start: 3px", "margin-inline-start: 4px",
        "transform: translateX(1px)", "transform: translateX(2px) rotate(3deg)", "transform: none", "-webkit-transform: scale(2)",
        "transform: rotate(", "opacity: 0.5", "opacity: 1", "-webkit-opacity: 0.2", "-webkit-line-clamp: 2", "line-clamp: 3",
        "background: red", "background: url(a;b.png) blue", "background-color: green", "background-color: rgb(1, 2, 3)",
        "background: url(\"a;b\")", "font: bold 12px/2 a, b", "font: 13px a", "font-size: 14px", "background: var(--b)", "margin: 2px 3px",
        "border: 1px solid", "border: none", "border-left: 2px solid red", "border-width: 3px", "border-left-color: blue", "flex: 1", "flex: 2 1 0", "color: red", "color: currentcolor", "all: unset", "--a: 1px", "--a: 2px", "app-region: drag",
        "left: 1px /* a; b */", "nothing", "content: 'left: 1px;'", "color: r\\65 d",
    ];
    let url = blank();
    let write = |block: &PropertyDeclarationBlock| {
        block.declaration_importance_iter().map(|(own, importance)| format!("{own:?} {}", importance.important())).collect::<Vec<_>>()
    };
    let mut seed = 1u64;
    let mut random = |most: usize| {
        seed = seed.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407);
        (seed >> 33) as usize % most
    };
    let (mut count, mut again) = (0, 0);

    for _ in 0..200_000 {
        let mut list: Vec<&str> = (0..1 + random(5)).map(|_| DECLARATIONS[random(DECLARATIONS.len())]).collect();
        let separator = ["; ", ";", " ;\n"][random(3)];
        let end = ["", ";"][random(2)];
        let old = list.join(separator) + end;
        let changed: Vec<usize> = (0..1 + random(3)).map(|_| random(list.len())).collect();

        for &at in &changed {
            /* (most often the same property) */
            let name = list[at].split(':').next().unwrap();
            let same: Vec<&str> = DECLARATIONS.iter().copied().filter(|one| one.split(':').next() == Some(name)).collect();

            list[at] = if random(4) == 0 { DECLARATIONS[random(DECLARATIONS.len())] } else { same[random(same.len())] };
        }

        let new = list.join(separator) + end;
        let before = parse_declarations(&known(&old), &url);

        if let Some(one) = Changing::new(&old, &new) && let Some(block) = one.patched(&old, &new, &before, &url) {
            assert_eq!(write(&block), write(&parse_declarations(&known(&new), &url)), "{old} -> {new}");
            count += 1;

            /* And the next one, as it's remembered */
            let list: Vec<String> = list.iter().enumerate().map(|(i, own)| {
                if changed.contains(&i) {
                    let value = ["3px", "none", "bad", "0.3 !important", "1px; color: red", "blue", "", "0.7", "scale(3)"][random(9)];

                    format!("{}: {value}", own.split(':').next().unwrap())
                } else {
                    own.to_string()
                }
            }).collect();
            let last = list.join(separator) + end;

            if let Some(next) = one.patched(&new, &last, &block, &url) {
                assert_eq!(write(&next), write(&parse_declarations(&known(&last), &url)), "{new} -> {last}");
                again += 1;
            }
        }
    }

    /* (it's used) */
    assert!(count > 3_000 && again > 500, "{count} {again}");

    let used = |old: &str, new: &str| Changing::new(old, new).is_some_and(|one| one.patched(old, new, &parse_declarations(&known(old), &url), &url).is_some());

    assert!(used("position: absolute; background: red; transform: scale(1);", "position: absolute; background: red; transform: scale(2);"));
    assert!(used("background: red; left: 1px", "background: url(a.png) 1px 2px blue; left: 1px"));
    assert!(used("margin: 1px; font: 12px a", "margin: 1px 2px; font: bold 13px b"));
    assert!(!used("background: red; background-color: blue", "background: green; background-color: blue"));
    assert!(!used("left: 1px; inset: 0", "left: 2px; inset: 0"));
    assert!(used("left: 1px; top: 1px", "left: 22px; top: 2px"));
    assert!(!used("left: 1px; top: 1px", "left: 1px; bottom: 1px"));
    assert!(!used("left: 1px", "left: 1px; top: 1px"));
}

/// The effects of nidium in backdrop-filter
#[test]
fn library_effects() {
    set_effects("glass depth:px:48 shine::1\nother size:px:2\n");

    let mut doc = doc(
        "div { font-size: 20px } p { backdrop-filter: blur(1px) glass(shine 50%, depth 2em); transition: backdrop-filter 1s linear }
         p.b { backdrop-filter: blur(3px) glass(depth 60px) } p.c { backdrop-filter: other() } p.none { backdrop-filter: none }",
    );
    let root = add(&mut doc, 0, "div", "");
    let p = add(&mut doc, root, "p", "");
    let filter = |doc: &mut Doc, class: &str| {
        doc.set_attribute(p, "class", Some(class));
        doc.flush();
    };
    let at = |doc: &mut Doc, time: f64| {
        doc.set_time(time);
        doc.flush();
        doc.computed(p, "backdrop-filter")
    };

    assert_eq!(at(&mut doc, 10.), "blur(1px) glass(depth 40px, shine 0.5)");

    /* Its parameters are animated, the ones that aren't given too */
    filter(&mut doc, "b");
    assert_eq!(at(&mut doc, 10.5), "blur(2px) glass(depth 50px, shine 0.75)");
    assert_eq!(at(&mut doc, 12.), "blur(3px) glass(depth 60px)");

    /* Until nothing of it is left */
    filter(&mut doc, "none");
    assert_eq!(at(&mut doc, 12.5), "blur(1.5px) glass(depth 30px, shine 0.5)");
    assert_eq!(at(&mut doc, 14.), "none");

    /* Another effect : nothing in between */
    filter(&mut doc, "b");
    at(&mut doc, 16.);
    filter(&mut doc, "c");
    assert_eq!(at(&mut doc, 16.1), "other()");

    for (value, written) in [
        ("glass()", "glass()"),
        ("GLASS(Depth 3px)", "glass(depth 3px)"),
        ("glass(shine 20%, depth calc(1px + 2em)) blur(2px)", "glass(shine 20%, depth calc(2em + 1px)) blur(2px)"),
        ("glass(depth 0)", "glass(depth 0px)"),
    ] {
        assert_eq!(Doc::declared(&format!("backdrop-filter: {value}"), "backdrop-filter"), written, "{value}");
        assert!(Doc::supports(&format!("backdrop-filter: {value}")), "{value}");
    }

    for value in [
        "glass", "glass(3px)", "glass(depth)", "glass(depth 3)", "glass(depth -1px)", "glass(shine 1px)", "glass(width 1px)",
        "glass(depth 1px depth 2px)", "glass(depth 1px, depth 2px)", "glass(depth 1px,)", "liquid()", "none glass()",
    ] {
        assert!(!Doc::supports(&format!("backdrop-filter: {value}")), "{value}");
    }

    assert!(!Doc::supports("filter: glass()"));
}
