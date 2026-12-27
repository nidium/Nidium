/*
    Drawing : what a box paints, from its style alone. A box whose corners, shadow, border and
    gradient follow sliders, boxes that filter what is behind them, a glass made by a shader, then
    a gallery of backgrounds, shadows, borders and images.
*/
(function () {
    const { el, slider, segments } = Showcase;

    function build(root) {
        /* {{{ A box that follows sliders */
        const box = el("div", { style: "width: 190px; height: 130px; box-sizing: border-box" });
        const css = el("p", { style: "margin: 0; padding: 10px 12px; font: 11px ui-monospace; line-height: 16px; "
                                    + "color: rgba(0, 0, 0, 0.55); white-space: pre-wrap; border-top: 1px solid rgba(0, 0, 0, 0.07)" });
        const state = { radius: 24, blur: 30, lift: 14, border: 0, angle: 135, hue: 210 };

        function show() {
            const from = `hsl(${state.hue}, 95%, 66%)`, to = `hsl(${(state.hue + 60) % 360}, 90%, 52%)`;
            const rules = [
                `border-radius: ${state.radius}px`,
                `background: linear-gradient(${state.angle}deg, ${from}, ${to})`,
                `box-shadow: 0 ${state.lift}px ${state.blur}px hsla(${(state.hue + 30) % 360}, 80%, 35%, 0.45)`,
                `border: ${state.border}px solid rgba(255, 255, 255, 0.75)`
            ];

            box.style.cssText = `width: 190px; height: 130px; box-sizing: border-box; ${rules.join("; ")}`;
            css.textContent = `${rules.join(";\n")};`;
        }

        const knob = (name, key, min, max, unit) => {
            const value = el("span.value", { style: "width: 52px; text-align: right" }, [`${state[key]}${unit}`]);

            return el("div.row", null, [el("span.name", null, [name]), value, slider({
                min, max, value: state[key], step: 1, width: 170, change: (next) => {
                    state[key] = next;
                    value.textContent = `${next}${unit}`;
                    show();
                }
            })]);
        };

        /* The box beside its sliders, or above them on a phone (the stylesheet says) */
        const live = el("div.group", null, [
            el("div.live", null, [
                el("div.live-box", null, [box]),
                el("div.live-knobs", null, [
                    knob("Corners", "radius", 0, 65, " px"), knob("Shadow blur", "blur", 0, 60, " px"),
                    knob("Shadow offset", "lift", 0, 40, " px"), knob("Border", "border", 0, 16, " px"),
                    knob("Gradient angle", "angle", 0, 360, "°"), knob("Color", "hue", 0, 360, "°")
                ])
            ]),
            css
        ]);

        show();
        /* }}} */

        /* {{{ What is behind a box, filtered : panes over a picture, and a lens that follows the mouse */
        const filters = ["blur(3px)", "blur(18px) saturate(180%)", "brightness(55%) blur(6px)", "grayscale(100%)",
                         "hue-rotate(150deg)", "invert(100%)"];
        const looks = [
            { name: "Clear", tint: "rgba(255, 255, 255, 0.06)", more: "" },
            { name: "Frosted", tint: "rgba(255, 255, 255, 0.32)", more: " saturate(180%)" },
            { name: "Dark", tint: "rgba(18, 18, 28, 0.4)", more: " brightness(75%)" },
            { name: "Vivid", tint: "rgba(255, 255, 255, 0)", more: " saturate(260%) contrast(115%)" }
        ];
        const LENS = 116;
        const lens = el("div", { id: "lens" });
        const glassCatcher = el("div.cover");
        const glass = el("div", { id: "glass" }, filters.map((filter) => el("div.pane", { style: `backdrop-filter: ${filter}` }, [filter]))
                                                         .concat([lens, glassCatcher]));
        const lensCss = el("p", { style: "margin: 0; padding: 10px 12px; font: 11px ui-monospace; line-height: 16px; "
                                       + "color: rgba(0, 0, 0, 0.55); border-top: 1px solid rgba(0, 0, 0, 0.07)" });
        const lensBlur = el("span.value", { style: "width: 52px; text-align: right" }, [""]);
        const lensState = { blur: 10, look: 1, x: null, y: 0 };

        function showLens() {
            const look = looks[lensState.look];
            const rules = `backdrop-filter: blur(${lensState.blur}px)${look.more}; background: ${look.tint}`;

            lens.style.backdropFilter = `blur(${lensState.blur}px)${look.more}`;
            lens.style.background = look.tint;
            lensBlur.textContent = `${lensState.blur} px`;
            lensCss.textContent = `${rules};`;
        }

        /* The lens stays inside the picture, where the mouse was last */
        function placeLens() {
            const width = glass.clientWidth || 700, height = glass.clientHeight || 230;
            const x = lensState.x === null ? width * 0.62 : lensState.x;
            const y = lensState.x === null ? height * 0.42 : lensState.y;

            lens.style.left = `${Math.round(Math.min(Math.max(x - LENS / 2, 4), width - LENS - 4))}px`;
            lens.style.top = `${Math.round(Math.min(Math.max(y - LENS / 2, 4), height - LENS - 4))}px`;
        }

        glassCatcher.addEventListener("mousemove", (event) => {
            lensState.x = event.offsetX;
            lensState.y = event.offsetY;
            placeLens();
        });

        const behind = el("div.group", { style: "overflow: hidden" }, [
            glass,
            el("div.row", null, [el("span.name", null, ["Lens"]), segments({
                items: looks.map((look) => look.name), value: lensState.look, change: (index) => {
                    lensState.look = index;
                    showLens();
                }
            })]),
            el("div.row", null, [el("span.name", null, ["Blur"]), lensBlur, slider({
                min: 0, max: 40, value: lensState.blur, step: 1, width: 170, change: (next) => {
                    lensState.blur = next;
                    showLens();
                }
            })]),
            lensCss
        ]);

        showLens();
        /* }}} */

        /* {{{ Liquid glass : one of the effects nidium has for backdrop-filter, on an element as any other */
        const shapes = [{ name: "Pill", width: 240, height: 88, corner: 44 }, { name: "Lens", width: 150, height: 150, corner: 75 },
                        { name: "Card", width: 260, height: 156, corner: 36 }];
        const liquid = { shape: 0, depth: 48, bevel: 30, split: 35, frost: 1, x: null, y: 0 };
        const sheet = el("div", { id: "liquid" });
        const liquidCatcher = el("div.cover");
        const chips = [["#ff9f0a", "#ff375f"], ["#30d158", "#0a84ff"], ["#bf5af2", "#5e5ce6"], ["#ffd60a", "#ff9f0a"], ["#64d2ff", "#30d158"]];
        const liquidStage = el("div", { id: "liquid-stage" }, [
            el("div.big", null, ["Liquid glass"]),
            el("div.words", null, ["The window under the glass is an image the effect reads: each point shows what a ray "
                                 + "lands on, once the rim has bent it. Nothing here is a picture of glass."]),
            el("div.chips", null, chips.map(([from, to], index) => el("div", { style: `background: linear-gradient(135deg, ${from}, ${to})` },
                                                                      ["★●▲■◆"[index]]))),
            sheet, liquidCatcher
        ]);
        const liquidCss = el("p", { style: "margin: 0; padding: 10px 12px; font: 11px ui-monospace; line-height: 16px; "
                                         + "color: rgba(0, 0, 0, 0.55); white-space: pre-wrap; border-top: 1px solid rgba(0, 0, 0, 0.07)" });

        function showLiquid() {
            const shape = shapes[liquid.shape];
            const filter = `${liquid.frost > 0 ? `blur(${liquid.frost}px) ` : ""}saturate(150%) `
                         + `liquid-glass(depth ${liquid.depth}px, bevel ${liquid.bevel}px, dispersion ${liquid.split}%)`;

            sheet.style.cssText = `width: ${shape.width}px; height: ${shape.height}px; border-radius: ${shape.corner}px; backdrop-filter: ${filter}`;
            liquidCss.textContent = `border-radius: ${shape.corner}px;\nbackdrop-filter: ${filter};`;
            placeLiquid();
        }

        function placeLiquid() {
            const shape = shapes[liquid.shape];
            const width = liquidStage.clientWidth || 700, height = liquidStage.clientHeight || 270;
            const x = liquid.x === null ? width * 0.36 : liquid.x;
            const y = liquid.x === null ? height * 0.3 : liquid.y;

            sheet.style.left = `${Math.round(Math.min(Math.max(x - shape.width / 2, 6), width - shape.width - 6))}px`;
            sheet.style.top = `${Math.round(Math.min(Math.max(y - shape.height / 2, 6), height - shape.height - 6))}px`;
        }

        liquidCatcher.addEventListener("mousemove", (event) => {
            liquid.x = event.offsetX;
            liquid.y = event.offsetY;
            placeLiquid();
        });

        const dial = (name, key, min, max, unit) => {
            const value = el("span.value", { style: "width: 52px; text-align: right" }, [`${liquid[key]}${unit}`]);

            return el("div.row", null, [el("span.name", null, [name]), value, slider({
                min, max, value: liquid[key], step: 1, width: 170, change: (next) => {
                    liquid[key] = next;
                    value.textContent = `${next}${unit}`;
                    showLiquid();
                }
            })]);
        };

        const glassy = el("div.group", { style: "overflow: hidden" }, [
            liquidStage,
            el("div.row", null, [el("span.name", null, ["Shape"]), segments({
                items: shapes.map((shape) => shape.name), value: liquid.shape, change: (index) => {
                    liquid.shape = index;
                    showLiquid();
                }
            })]),
            dial("Thickness", "depth", 0, 100, " px"), dial("Rim", "bevel", 4, 70, " px"),
            dial("Colors that part", "split", 0, 100, "%"), dial("Frost", "frost", 0, 12, " px"),
            liquidCss
        ]);

        showLiquid();

        this.placed = () => {
            placeLens();
            placeLiquid();
        };
        /* }}} */

        /* {{{ Samples */
        const sample = (label, style) => el("div.sample", null, [el("div.box", { style }), el("div.label", null, [label])]);

        const backgrounds = el("div.tiles", null, [
            sample("linear-gradient", "background: linear-gradient(160deg, #ff9a8b, #ff6a88 55%, #ff99ac)"),
            sample("radial-gradient", "background: radial-gradient(circle at 30% 30%, #fff6b7, #f6416c)"),
            sample("with stops", "background: linear-gradient(90deg, #0a7aff 0 33%, #30d158 33% 66%, #ff9500 66%)"),
            sample("two layers", "background: radial-gradient(circle at 80% 20%, rgba(255, 255, 255, 0.9), rgba(255, 255, 255, 0) 45%), "
                               + "linear-gradient(#5e5ce6, #1c1c6e)"),
            sample("a tile, repeated", "background: #1d1d1f linear-gradient(45deg, #ffd60a 25%, rgba(0, 0, 0, 0) 25%) 0 0 / 16px 16px"),
            sample("an image, cover", "background: url(landscape.png) center / cover")
        ]);

        const shadows = el("div.tiles", null, [
            sample("soft", "background: white; box-shadow: 0 6px 16px rgba(0, 0, 0, 0.16)"),
            sample("two shadows", "background: white; box-shadow: 0 1px 2px rgba(0, 0, 0, 0.3), 0 8px 16px rgba(10, 122, 255, 0.35)"),
            sample("spread", "background: white; box-shadow: 0 0 0 5px rgba(10, 122, 255, 0.35)"),
            sample("inset", "background: #eef0f3; box-shadow: inset 0 3px 8px rgba(0, 0, 0, 0.25)"),
            sample("glow", "background: #1d1d1f; box-shadow: 0 0 16px #bf5af2, inset 0 0 14px rgba(191, 90, 242, 0.6)"),
            sample("pressed", "background: linear-gradient(#fdfdfd, #e9e9eb); "
                            + "box-shadow: 0 1px 0 rgba(255, 255, 255, 0.9) inset, 0 1px 3px rgba(0, 0, 0, 0.3)")
        ]);

        const borders = el("div.tiles", null, [
            sample("one stroke", "background: white; border: 3px solid #0a7aff"),
            sample("four colors", "background: white; border: 8px solid; border-color: #ff3b30 #ff9500 #30d158 #0a7aff"),
            sample("four widths", "background: white; border: solid #5e5ce6; border-width: 2px 6px 12px 18px"),
            sample("one side", "background: #f4f5f7; border-left: 6px solid #ff9500; border-radius: 4px"),
            sample("a circle", "width: 76px; margin: 0 auto; border-radius: 50%; background: white; border: 6px solid; "
                             + "border-color: #bf5af2 #bf5af2 rgba(0, 0, 0, 0.08) rgba(0, 0, 0, 0.08)"),
            sample("an outline", "background: white; border: 1px solid rgba(0, 0, 0, 0.2); outline: 3px solid rgba(0, 122, 255, 0.45); "
                               + "border-radius: 6px")
        ]);

        const picture = (label, fit) => el("div.sample", null, [
            el("img", { src: "landscape.png", style: `object-fit: ${fit}` }), el("div.label", null, [label])
        ]);

        const images = el("div.tiles", null, [
            picture("object-fit: cover", "cover"), picture("contain", "contain"), picture("fill", "fill"), picture("none", "none"),
            el("div.sample", null, [
                el("img", { src: "landscape.png", style: "object-fit: cover; border-radius: 38px; width: 76px; margin: 0 auto" }),
                el("div.label", null, ["round"])
            ]),
            el("div.sample", null, [
                el("img", { src: "landscape.png", style: "object-fit: cover; opacity: 0.35" }), el("div.label", null, ["opacity"])
            ])
        ]);
        /* }}} */

        /* The box and the backgrounds, then the other samples : side by side in a wide window */
        root.appendChild(el("div.scroll", null, [el("div.columns", null, [
            el("div", null, [
                el("div.caption", null, ["A box ", el("span.hint", null, ["  its style is all that changes"])]), live,
                el("div.caption", null, ["Behind a box ", el("span.hint", null, ["  backdrop-filter: move the mouse over the picture"])]),
                behind,
                el("div.caption", null, ["Liquid glass ", el("span.hint", null, ["  backdrop-filter: liquid-glass(): move the mouse over the picture"])]),
                glassy
            ]),
            el("div", null, [
                el("div.caption", null, ["Backgrounds"]), el("div.group", null, [backgrounds]),
                el("div.caption", null, ["Shadows"]), el("div.group", null, [shadows]),
                el("div.caption", null, ["Borders"]), el("div.group", null, [borders]),
                el("div.caption", null, ["Images"]), el("div.group", null, [images])
            ])
        ])]));
    }

    Showcase.page({
        id: "drawing", title: "Drawing", subtitle: "What a box paints", glyph: "◐",
        color: "linear-gradient(#ff6482, #ff2d55)", build,
        shown() {
            requestAnimationFrame(() => this.placed());
        }
    });
})();
