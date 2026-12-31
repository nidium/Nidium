/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/* node --test tools/vite-plugin-nidium/test */
import assert from "node:assert/strict";
import { test } from "node:test";

import { htmlToNML } from "../html.js";

const layout = (nml) => /<layout[^>]*>\n([\s\S]*?)\n    <\/layout>/.exec(nml)?.[1].trim() ?? "";
const assets = (nml) => /<assets>\n([\s\S]*?)\n    <\/assets>/.exec(nml)?.[1].trim() ?? "";

test("the page Vite builds", () => {
    const nml = htmlToNML(`<!doctype html>
<html lang="en">
  <head>
    <meta charset="UTF-8" />
    <link rel="icon" type="image/svg+xml" href="/favicon.svg" />
    <title>My app</title>
    <script type="module" crossorigin src="./assets/index-BZaL8Lq5.js"></script>
    <link rel="stylesheet" crossorigin href="./assets/index-CsUDhMuy.css">
  </head>
  <body>
    <div id="app"></div>
  </body>
</html>`, { width: 800, height: 600 });

    assert.match(nml, /<title>My app<\/title>/);
    assert.match(nml, /<viewport>800x600<\/viewport>/);
    assert.match(nml, /<resizable>true<\/resizable>/);
    /* No smallest size unless one is asked for */
    assert.doesNotMatch(nml, /minsize/);
    assert.match(htmlToNML("<html><body></body></html>", { minWidth: 900, minHeight: 600 }), /<minsize>900x600<\/minsize>/);
    assert.match(htmlToNML("<html><body></body></html>", { minWidth: 900 }), /<minsize>900x240<\/minsize>/);
    assert.doesNotMatch(htmlToNML("<html><body></body></html>", { minWidth: 900, resizable: false }), /minsize/);
    assert.doesNotMatch(nml, /orientation/);
    assert.match(htmlToNML("<html><body></body></html>", { orientation: "landscape" }), /<orientation>landscape<\/orientation>/);
    assert.doesNotMatch(htmlToNML("<html><body></body></html>", { orientation: "sideways" }), /orientation/);
    assert.doesNotMatch(nml, /<icon>/);
    assert.match(htmlToNML("<html><body></body></html>", { icon: "a&b.png" }), /<icon>a&amp;b.png<\/icon>/);
    /* The files it opens: one element each, with only the attributes it has */
    assert.doesNotMatch(nml, /<document/);
    assert.match(htmlToNML("<html><body></body></html>", {
        documents: [{ extension: "notes", name: 'A "note" & more' }, { type: "public.png", extension: "png", icon: "png.png" }]
    }), /<document extension="notes" name="A &quot;note&quot; &amp; more"\/>\s*<document extension="png" icon="png.png" type="public.png"\/>/);
    /* No title bar, and where the buttons of the window are */
    assert.doesNotMatch(nml, /titlebar|windowbuttons/);
    assert.match(htmlToNML("<html><body></body></html>", { titleBar: "hidden", windowButtons: [20, 24] }),
                 /<titlebar>hidden<\/titlebar>\s*<windowbuttons>20,24<\/windowbuttons>/);
    assert.doesNotMatch(htmlToNML("<html><body></body></html>", { windowButtons: [20, 24] }), /windowbuttons/);
    assert.doesNotMatch(nml, /corners/);
    assert.match(htmlToNML("<html><body></body></html>", { corners: "square" }), /<corners>square<\/corners>/);
    assert.equal(assets(nml), '<script type="module" src="./assets/index-BZaL8Lq5.js"></script>');
    assert.equal(layout(nml), '<link rel="stylesheet" href="./assets/index-CsUDhMuy.css"/>\n        <div id="app"></div>');
});

test("HTML that isn't XML", () => {
    const nml = htmlToNML(`<body class=dark data-x>
<p>a<br>b &nbsp;&copy; &amp; & &lt;x&gt; &#8594; &unknown;</p>
<input type=checkbox disabled><img src='a.png' alt="say &quot;hi&quot;">
<!-- a comment -->
</body>`);

    assert.match(nml, /<layout class="dark" data-x="">/);
    assert.equal(layout(nml), '<p>a<br/>b &#160;&#169; &amp; &amp; &lt;x&gt; &#8594; &amp;unknown;</p>\n'
        + '<input type="checkbox" disabled=""/><img src="a.png" alt="say &quot;hi&quot;"/>');
});

test("scripts and styles", () => {
    const nml = htmlToNML(`<html><head>
<script>var a = 1 < 2 && "]]>";</script>
<script nomodule src="legacy.js"></script>
<style>a > b { color: red } a::after { content: "<&>" }</style>
</head><body><main>x<script type="module" src="./late.js"></script></main></body></html>`, { resizable: false });

    assert.equal(assets(nml), '<script><![CDATA[var a = 1 < 2 && "]]]]><![CDATA[>";]]></script>\n'
        + '        <script type="module" src="./late.js"></script>');
    assert.equal(layout(nml), '<style>a > b { color: red } a::after { content: "&lt;&amp;>" }</style>\n'
        + '        <main>x</main>');
    assert.doesNotMatch(nml, /resizable/);
});

test("a page without <html>, <head> nor <body>", () => {
    const nml = htmlToNML(`<title>t</title><section><h1>Hi</h1></section>`, { title: "Other" });

    assert.match(nml, /<title>Other<\/title>/);
    assert.equal(layout(nml), "<section><h1>Hi</h1></section>");
});
