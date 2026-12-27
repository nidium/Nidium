/*
    Canvas : what an application draws itself. A chart on a 2D context, the same drawing on
    bitmaps of several resolutions, a WebGL scene, and a shader over a 2D canvas.
*/
(function () {
    const { el, loop } = Showcase;
    const ratio = window.devicePixelRatio || 1;
    const label = (text) => el("div", { style: "margin-top: 8px; font: 11px system-ui; color: rgba(0, 0, 0, 0.55); text-align: center" }, [text]);

    /* A <canvas> of |width| by |height| points with a bitmap as sharp as the display : a unit is a point */
    function sharp(width, height, style = "") {
        const canvas = el("canvas", { width: Math.round(width * ratio), height: Math.round(height * ratio),
                                      style: `display: block; width: ${width}px; height: ${height}px; ${style}` });
        const ctx = canvas.getContext("2d");

        ctx.scale(ratio, ratio);

        return { canvas, ctx };
    }

    /* {{{ A chart */
    function chart() {
        const height = 230;
        /* As wide as its group : the bitmap follows its box (a unit is a point), and it's drawn again */
        const canvas = el("canvas", { autosize: "", style: `display: block; width: 100%; min-width: 0; height: ${height}px; cursor: crosshair` });
        const ctx = canvas.getContext("2d");
        const left = 44, top = 18, bottom = height - 30;
        let width = 712, right = width - 16;
        const months = ["Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"];
        const series = [
            { name: "Frames drawn", color: "#0a7aff", values: [22, 31, 28, 44, 52, 49, 63, 71, 66, 80, 88, 94] },
            { name: "Frames skipped", color: "#ff9500", values: [60, 54, 57, 43, 40, 44, 31, 26, 30, 19, 14, 9] }
        ];
        const x = (i) => left + (right - left) * i / (months.length - 1);
        const y = (value) => bottom - (bottom - top) * value / 100;
        let over = -1;

        function draw() {
            width = canvas.clientWidth || width;
            right = width - 16;
            ctx.clearRect(0, 0, width, height);

            /* The grid : dashes, and the numbers of the axis */
            ctx.font = "11px system-ui";
            ctx.textBaseline = "middle";
            ctx.lineWidth = 1;

            for (let value = 0; value <= 100; value += 25) {
                ctx.beginPath();
                ctx.setLineDash(value === 0 ? [] : [3, 4]);
                ctx.strokeStyle = value === 0 ? "rgba(0, 0, 0, 0.3)" : "rgba(0, 0, 0, 0.12)";
                ctx.moveTo(left, y(value) + 0.5);
                ctx.lineTo(right, y(value) + 0.5);
                ctx.stroke();
                ctx.textAlign = "right";
                ctx.fillStyle = "rgba(0, 0, 0, 0.45)";
                ctx.fillText(String(value), left - 8, y(value));
            }

            ctx.setLineDash([]);
            ctx.textAlign = "center";

            for (let i = 0; i < months.length; i++) {
                ctx.fillStyle = i === over ? "rgba(0, 0, 0, 0.85)" : "rgba(0, 0, 0, 0.45)";
                ctx.fillText(months[i], x(i), bottom + 16);
            }

            for (const line of series) {
                /* What is under the line, then the line */
                const fill = ctx.createLinearGradient(0, top, 0, bottom);

                fill.addColorStop(0, `${line.color}40`);
                fill.addColorStop(1, `${line.color}00`);
                ctx.beginPath();
                ctx.moveTo(x(0), bottom);
                line.values.forEach((value, i) => ctx.lineTo(x(i), y(value)));
                ctx.lineTo(x(months.length - 1), bottom);
                ctx.fillStyle = fill;
                ctx.fill();

                ctx.beginPath();
                line.values.forEach((value, i) => (i === 0 ? ctx.moveTo(x(i), y(value)) : ctx.lineTo(x(i), y(value))));
                ctx.strokeStyle = line.color;
                ctx.lineWidth = 2;
                ctx.lineJoin = "round";
                ctx.stroke();
            }

            if (over >= 0) {
                /* The month under the mouse */
                ctx.beginPath();
                ctx.setLineDash([2, 3]);
                ctx.strokeStyle = "rgba(0, 0, 0, 0.35)";
                ctx.lineWidth = 1;
                ctx.moveTo(x(over) + 0.5, top);
                ctx.lineTo(x(over) + 0.5, bottom);
                ctx.stroke();
                ctx.setLineDash([]);

                series.forEach((line, i) => {
                    const value = line.values[over];
                    const text = `${line.name}  ${value}%`;
                    const side = over > 8 ? -1 : 1;

                    ctx.beginPath();
                    ctx.arc(x(over), y(value), 4.5, 0, Math.PI * 2);
                    ctx.fillStyle = "white";
                    ctx.fill();
                    ctx.strokeStyle = line.color;
                    ctx.lineWidth = 2;
                    ctx.stroke();

                    ctx.font = "600 11px system-ui";

                    const box = ctx.measureText(text).width + 16;
                    const at = side > 0 ? x(over) + 12 : x(over) - 12 - box;

                    ctx.fillStyle = line.color;
                    ctx.beginPath();
                    ctx.roundRect(at, top + 2 + i * 24, box, 20, 10);
                    ctx.fill();
                    ctx.fillStyle = "white";
                    ctx.textAlign = "left";
                    ctx.fillText(text, at + 8, top + 12 + i * 24);
                });
            }
        }

        canvas.addEventListener("mousemove", (event) => {
            const next = Math.max(0, Math.min(months.length - 1, Math.round((event.offsetX - left) / (right - left) * (months.length - 1))));

            if (next !== over) {
                over = next;
                draw();
            }
        });

        canvas.addEventListener("mouseleave", () => {
            over = -1;
            draw();
        });

        canvas.addEventListener("resize", draw);
        draw();

        return el("div", { style: "padding: 12px 12px 6px 12px" }, [canvas]);
    }
    /* }}} */

    /* {{{ The same drawing, on bitmaps of several sizes */
    function sketch(ctx, width, height) {
        const unit = height / 100;

        ctx.fillStyle = "#f4f5f7";
        ctx.fillRect(0, 0, width, height);

        ctx.beginPath();
        ctx.arc(width * 0.34, height * 0.48, 30 * unit, 0, Math.PI * 2);
        ctx.fillStyle = "#ff375f";
        ctx.fill();

        ctx.beginPath();
        ctx.ellipse(width * 0.68, height * 0.36, 26 * unit, 12 * unit, -0.5, 0, Math.PI * 2);
        ctx.strokeStyle = "#0a7aff";
        ctx.lineWidth = 3 * unit;
        ctx.stroke();

        ctx.beginPath();
        ctx.moveTo(width * 0.1, height * 0.9);
        ctx.lineTo(width * 0.9, height * 0.62);
        ctx.strokeStyle = "#1d1d1f";
        ctx.lineWidth = 1.5 * unit;
        ctx.stroke();

        ctx.font = `600 ${Math.round(22 * unit)}px system-ui`;
        ctx.fillStyle = "#1d1d1f";
        ctx.textBaseline = "alphabetic";
        ctx.fillText("Aa", width * 0.58, height * 0.86);
    }

    function resolutions() {
        const width = 156, height = 110;
        const frame = `display: block; width: ${width}px; height: ${height}px; border-radius: 6px`;
        const sample = (canvas, text) => el("div", null, [canvas, label(text)]);

        const bitmap = (pixelsWide, pixelsHigh) => {
            const canvas = el("canvas", { width: pixelsWide, height: pixelsHigh, style: frame });

            sketch(canvas.getContext("2d"), pixelsWide, pixelsHigh);

            return canvas;
        };

        /* The bitmap is the box : the pixels of the display, a unit is a point */
        const fitted = el("canvas", { autosize: "", width, height, style: `display: block; width: 100%; min-width: 0; height: ${height}px; border-radius: 6px` });
        const fittedCtx = fitted.getContext("2d");

        sketch(fittedCtx, width, height);
        fitted.addEventListener("resize", () => sketch(fittedCtx, fitted.clientWidth, fitted.clientHeight));

        return el("div", { style: "display: flex; flex-wrap: wrap; gap: 18px; padding: 16px 16px 12px 16px" }, [
            sample(bitmap(26, 18), "26 × 18 pixels"),
            sample(bitmap(width, height), `${width} × ${height} : a pixel per point`),
            sample(bitmap(Math.round(width * ratio), Math.round(height * ratio)), `× ${ratio} : the pixels of the display`),
            el("div", { style: `flex: 1 1 ${width}px; min-width: ${width}px` }, [fitted, label("autosize : follows its box")])
        ]);
    }
    /* }}} */

    /* {{{ WebGL */
    /*
        Half of the row, in the proportions of 340 by 200. The canvas fills a box whose size never
        depends on the one of its bitmap, which follows it
    */
    const half = "position: absolute; left: 0; top: 0; width: 100%; height: 100%; border-radius: 6px";
    const cell = (canvas, text) => el("div", { style: "flex: 1 1 280px; min-width: 0" }, [
        el("div", { style: "position: relative; aspect-ratio: 1.7" }, [canvas]), text
    ]);

    function scene() {
        const width = 340, height = 200;
        const canvas = el("canvas", { width: Math.round(width * ratio), height: Math.round(height * ratio), style: half });
        const gl = canvas.getContext("webgl");
        const compile = (type, source) => {
            const shader = gl.createShader(type);

            gl.shaderSource(shader, source);
            gl.compileShader(shader);

            if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) {
                console.log("canvas page :", gl.getShaderInfoLog(shader));
            }

            return shader;
        };
        const program = gl.createProgram();

        gl.attachShader(program, compile(gl.VERTEX_SHADER, `
            attribute vec3 position;
            attribute vec3 color;
            uniform float angle;
            uniform float aspect;
            varying vec3 tint;
            varying float depth;

            void main() {
                float c = cos(angle), s = sin(angle);
                float t = 0.5;
                vec3 p = vec3(position.x * c + position.z * s, position.y, position.z * c - position.x * s);

                p = vec3(p.x, p.y * cos(t) - p.z * sin(t), p.y * sin(t) + p.z * cos(t));
                depth = p.z;
                tint = color;
                gl_Position = vec4(p.x / aspect * 0.62, p.y * 0.62, p.z * 0.3, 1.0 + p.z * 0.28);
            }
        `));
        gl.attachShader(program, compile(gl.FRAGMENT_SHADER, `
            precision mediump float;
            varying vec3 tint;
            varying float depth;

            void main() {
                gl_FragColor = vec4(tint * (0.72 - depth * 0.28), 1.0);
            }
        `));
        gl.linkProgram(program);
        gl.useProgram(program);

        /* A cube : six faces of two triangles, each with its color */
        const faces = [
            [[-1, -1, 1], [1, -1, 1], [1, 1, 1], [-1, 1, 1], [0.04, 0.48, 1]],
            [[1, -1, -1], [-1, -1, -1], [-1, 1, -1], [1, 1, -1], [1, 0.58, 0]],
            [[1, -1, 1], [1, -1, -1], [1, 1, -1], [1, 1, 1], [0.19, 0.82, 0.35]],
            [[-1, -1, -1], [-1, -1, 1], [-1, 1, 1], [-1, 1, -1], [1, 0.22, 0.37]],
            [[-1, 1, 1], [1, 1, 1], [1, 1, -1], [-1, 1, -1], [0.75, 0.35, 0.95]],
            [[-1, -1, -1], [1, -1, -1], [1, -1, 1], [-1, -1, 1], [1, 0.84, 0.04]]
        ];
        const data = [];

        for (const [a, b, c, d, color] of faces) {
            for (const corner of [a, b, c, a, c, d]) {
                data.push(...corner, ...color);
            }
        }

        gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
        gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(data), gl.STATIC_DRAW);

        const position = gl.getAttribLocation(program, "position"), color = gl.getAttribLocation(program, "color");

        gl.enableVertexAttribArray(position);
        gl.vertexAttribPointer(position, 3, gl.FLOAT, false, 24, 0);
        gl.enableVertexAttribArray(color);
        gl.vertexAttribPointer(color, 3, gl.FLOAT, false, 24, 12);
        gl.uniform1f(gl.getUniformLocation(program, "aspect"), width / height);
        gl.enable(gl.DEPTH_TEST);
        gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight);
        gl.clearColor(0.11, 0.11, 0.12, 1);

        const angle = gl.getUniformLocation(program, "angle");
        const aspect = gl.getUniformLocation(program, "aspect");
        const size = label("");

        return {
            node: cell(canvas, size),
            draw(now) {
                /* The pixels of its box, which follows the width of the window */
                const wide = Math.round((canvas.clientWidth || width) * ratio), high = Math.round((canvas.clientHeight || height) * ratio);

                if (wide !== canvas.width || high !== canvas.height || size.textContent === "") {
                    canvas.width = wide;
                    canvas.height = high;
                    gl.viewport(0, 0, gl.drawingBufferWidth, gl.drawingBufferHeight);
                    gl.uniform1f(aspect, wide / high);
                    size.textContent = `WebGL : ${gl.drawingBufferWidth} × ${gl.drawingBufferHeight} pixels`;
                }

                gl.uniform1f(angle, now / 1400);
                gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
                gl.drawArrays(gl.TRIANGLES, 0, 36);
            }
        };
    }
    /* }}} */

    /* {{{ A shader over what a 2D context drew */
    function shaded() {
        const width = 340, height = 200;
        const canvas = el("canvas", { width: Math.round(width * ratio), height: Math.round(height * ratio), style: half });
        const ctx = canvas.getContext("2d");

        /* The drawing of 340 by 200 points, scaled to the pixels of its box */
        const paint = () => {
            const wide = Math.round((canvas.clientWidth || width) * ratio);

            if (wide !== canvas.width) {
                canvas.width = wide;
                canvas.height = Math.round(wide * height / width);
            }

            ctx.setTransform(wide / width, 0, 0, wide / width, 0, 0);
            const sky = ctx.createLinearGradient(0, 0, 0, height);

            sky.addColorStop(0, "#1c1c6e");
            sky.addColorStop(1, "#5e5ce6");
            ctx.fillStyle = sky;
            ctx.fillRect(0, 0, width, height);

            for (let i = 0; i < 9; i++) {
                ctx.beginPath();
                ctx.arc(30 + i * 36, 62 + (i % 3) * 14, 13, 0, Math.PI * 2);
                ctx.fillStyle = ["#ff375f", "#ffd60a", "#30d158"][i % 3];
                ctx.fill();
            }

            ctx.font = "700 44px system-ui";
            ctx.textAlign = "center";
            ctx.fillStyle = "white";
            ctx.fillText("nidium", width / 2, 150);
        };

        paint();

        /* Each pixel reads what was drawn somewhere else : waves, and a little of the colors apart */
        const uniforms = ctx.setShader(`
            uniform float wave_time;

            void main(void) {
                vec2 uv = n_TexCoord.xy;
                float shift = sin(uv.y * 18.0 + wave_time * 2.4) * 0.012 + sin(uv.y * 5.0 - wave_time) * 0.01;
                float x = clamp(uv.x + shift, 0.004, 0.996);
                vec4 r = texture2D(n_texture, vec2(x + 0.004, uv.y));
                vec4 g = texture2D(n_texture, vec2(x, uv.y));
                vec4 b = texture2D(n_texture, vec2(x - 0.004, uv.y));

                gl_FragColor = vec4(r.r, g.g, b.b, g.a);
            }
        `);

        return {
            node: cell(canvas, label("a fragment shader over a 2D canvas")),
            draw(now) {
                if (Math.round((canvas.clientWidth || width) * ratio) !== canvas.width) {
                    paint();
                }

                uniforms.wave_time = now / 1000;
            }
        };
    }
    /* }}} */

    function build(root) {
        const page = this;
        const cube = scene(), waves = shaded();

        root.appendChild(el("div.scroll", null, [el("div", null, [
            el("div.caption", null, ["A chart ", el("span.hint", null, ["  a <canvas> and its 2D context : move the mouse over it"])]),
            el("div.group", null, [chart()]),
            el("div.caption", null, ["Resolution ", el("span.hint", null, ["  width and height are the pixels of the bitmap, stretched to the box"])]),
            el("div.group", null, [resolutions()]),
            el("div.caption", null, ["On the GPU ", el("span.hint", null, ["  a WebGL context, and a shader over what a 2D context drew"])]),
            el("div.group", null, [el("div", { style: "display: flex; flex-wrap: wrap; gap: 18px; padding: 16px 16px 12px 16px" }, [cube.node, waves.node])])
        ])]));

        loop(page, (now) => {
            cube.draw(now);
            waves.draw(now);
        });
    }

    Showcase.page({
        id: "canvas", title: "Canvas", subtitle: "2D, WebGL and shaders", glyph: "◆",
        color: "linear-gradient(#64d2ff, #0a84ff)", build,
        shown() {
            if (this.start) {
                this.start();
            }
        }
    });
})();
