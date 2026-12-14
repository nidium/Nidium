//! The steps of tests/dom/apps/rows of nidium (rows made, replaced, selected, swapped, removed),
//! on the tree of nidium_stylo, with the default stylesheet of the DOM of nidium : what Stylo
//! takes to style them, alone.
//!
//!     bench <src/Embed/dom/cascade.js> [author.css]

use std::time::Instant;

use nidium_stylo::Doc;

const NONE: u32 = u32::MAX;

struct Bench {
    doc: Box<Doc>,
    container: u32,
    rows: Vec<u32>,
    next: u32,
}

impl Bench {
    fn row(&mut self) -> u32 {
        let doc = &mut self.doc;
        let row = doc.create("div", "", "row");

        doc.set_attribute(row, "data-id", Some(&self.next.to_string()));
        self.next += 1;

        for class in ["id", "label", "remove"] {
            let span = doc.create("span", "", class);

            doc.set_has_text(span, true);
            doc.insert(row, span, NONE);
        }

        row
    }

    fn append(&mut self, count: usize) {
        for _ in 0..count {
            let row = self.row();

            self.doc.insert(self.container, row, NONE);
            self.rows.push(row);
        }
    }

    fn drop_row(&mut self, row: u32) {
        let doc = &mut self.doc;

        doc.remove(row);
        /* What the collector of JS does later : nothing refers to the row nor to what it has */
        let mut child = doc.first_child(row);

        while child != NONE {
            let next = doc.next_sibling(child);

            doc.release(child);
            child = next;
        }

        doc.release(row);
    }

    fn clear(&mut self) {
        while let Some(row) = self.rows.pop() {
            self.drop_row(row);
        }
    }
}

fn median(mut values: Vec<f64>) -> f64 {
    values.sort_by(|a, b| a.partial_cmp(b).unwrap());
    values[values.len() / 2]
}

fn main() {
    let args: Vec<String> = std::env::args().collect();
    let cascade = std::fs::read_to_string(&args[1]).expect("cascade.js");
    let start = cascade.find("const defaultSheetText = `").expect("the default stylesheet") + 26;
    let end = start + cascade[start..].find("`;").unwrap();
    let ua = &cascade[start..end];

    let begin = Instant::now();
    let mut doc = Doc::new(800.0, 600.0, 2.0);

    doc.add_sheet(ua, true);

    if let Some(path) = args.get(2) {
        doc.add_sheet(&std::fs::read_to_string(path).expect("the author stylesheet"), false);
    }

    let html = doc.create("html", "", "");
    let head = doc.create("head", "", "");
    let body = doc.create("body", "", "");
    let container = doc.create("div", "rows", "");

    doc.insert(0, html, NONE);
    doc.insert(html, head, NONE);
    doc.insert(html, body, NONE);
    doc.insert(body, container, NONE);

    let first = doc.flush();

    println!(
        "the default stylesheet ({} bytes) parsed, and the first {} elements styled: {:.2} ms",
        ua.len(),
        first,
        begin.elapsed().as_secs_f64() * 1000.0
    );
    println!("  body: display {}, margin-top {}, font-size {}", doc.computed(body, "display"),
             doc.computed(body, "margin-top"), doc.computed(body, "font-size"));
    println!("  head: display {}", doc.computed(head, "display"));

    let mut bench = Bench { doc, container, rows: Vec::new(), next: 1 };

    type Step = fn(&mut Bench);
    let fill: Step = |b| { b.clear(); b.append(1000); };
    let steps: Vec<(&str, Step, Step)> = vec![
        ("create 1000 rows", |b| b.clear(), |b| b.append(1000)),
        ("replace 1000 rows", fill, fill),
        ("update every 10th row", fill, |_b| {}),
        ("select a row", fill, |b| { let row = b.rows[500]; b.doc.set_classes(row, "row selected"); }),
        ("swap two rows", fill, |b| {
            let (a, c) = (b.rows[1], b.rows[998]);
            let after = b.doc.next_sibling(a);

            b.doc.insert(b.container, a, c);
            b.doc.insert(b.container, c, after);
            b.rows.swap(1, 998);
        }),
        ("remove a row", fill, |b| { let row = b.rows.remove(500); b.drop_row(row); }),
        ("append 1000 rows to 1000", fill, |b| b.append(1000)),
        ("clear 1000 rows", fill, |b| b.clear()),
        ("create 10000 rows", |b| b.clear(), |b| b.append(10000)),
    ];
    let (mut all_script, mut all_style, mut all_prepare) = (0.0, 0.0, 0.0);

    println!("{:28} {:>10} {:>10} {:>9}   (ms, median; then what preparing the step cost)", "", "the tree", "styles", "styled");

    for (name, prepare, run) in steps {
        let runs = if name.contains("10000") { 3 } else { 5 };
        let (mut script, mut style, mut before) = (Vec::new(), Vec::new(), Vec::new());
        let mut styled = 0;

        for _ in 0..runs {
            let start = Instant::now();

            prepare(&mut bench);
            bench.doc.flush();
            before.push(start.elapsed().as_secs_f64() * 1000.0);

            let start = Instant::now();

            run(&mut bench);

            let ran = Instant::now();

            styled = bench.doc.flush();
            script.push((ran - start).as_secs_f64() * 1000.0);
            style.push(ran.elapsed().as_secs_f64() * 1000.0);
        }

        /* Every run counts, as in the profile of nidium, which adds up the whole run */
        all_script += script.iter().sum::<f64>();
        all_style += style.iter().sum::<f64>();
        all_prepare += before.iter().sum::<f64>();

        println!("{:28} {:10.3} {:10.3} {:9}   {:.3}", name, median(script), median(style), styled, median(before));
    }

    let mut keys = std::collections::HashSet::new();
    let mut elements = 0;

    for &row in &bench.rows {
        keys.insert(bench.doc.style_key(row));
        elements += 1;

        let mut child = bench.doc.first_child(row);

        while child != NONE {
            keys.insert(bench.doc.style_key(child));
            elements += 1;
            child = bench.doc.next_sibling(child);
        }
    }

    println!("  {} elements in the rows have {} different computed styles (objects)", elements, keys.len());

    let row = bench.rows[0];
    let label = bench.doc.first_child(row);

    println!("  a row: display {}; its first span: display {}, color {}", bench.doc.computed(row, "display"),
             bench.doc.computed(label, "display"), bench.doc.computed(label, "color"));
    println!(
        "the whole run, every step and what prepares it: the tree {:.1} ms, styles {:.1} ms; {} nodes at the end",
        all_script + all_prepare * 0.0,
        all_style,
        bench.doc.count()
    );
    println!("  (the steps alone: tree {:.1} ms, styles {:.1} ms; preparing them, tree and styles: {:.1} ms)", all_script, all_style, all_prepare);
}
