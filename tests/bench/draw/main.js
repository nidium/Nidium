/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/

/*
    One canvas of the size of the window, painted again at each frame with N things of a kind, that move or change :

        --mode=circles   (--n=2000)
               text      lines of text (--n=60)            sizes      a text whose size changes (--n=20)
               shapes    round rectangles (--n=2000)       gradients  the same with a gradient (--n=500)
               shadows   round rectangles with a blurred shadow, whose size changes (--n=60)
               paths     small stars and curves (--n=500)  bigpaths   curves as large as the window (--n=20)
               images    a picture, turned (--n=500)       clips      a picture in a round clip (--n=200)
               layers    translucent groups of two shapes (--n=100)
        --surface=1      on a surface, instead of a record

    How it's measured : ../probe/run.py
*/
const arg = (name, value) => {
    const found = process.argv.find((v) => v.startsWith(`--${name}=`));

    return found ? found.split("=")[1] : value;
};
const mode = arg("mode", "shapes"), W = 960, H = 600;
const counts = { text: 60, sizes: 20, shapes: 2000, circles: 2000, gradients: 500, shadows: 60, paths: 500, bigpaths: 20, images: 500, clips: 200, layers: 100 };
const N = parseInt(arg("n", counts[mode]));

const at = (i, t) => [((i * 97) % W + Math.sin(t / 40 + i) * 20), ((i * 61) % H + Math.cos(t / 50 + i) * 20)];

window.addEventListener("ready", () => {
    const canvas = new Canvas(W, H);

    document.canvas.add(canvas);

    const ctx = canvas.getContext("2d", { record: arg("surface", "0") == "0" });
    /* A picture that isn't one color */
    const picture = new Canvas(128, 128), p = picture.getContext("2d");

    for (let i = 0; i < 64; i++) {
        p.fillStyle = `hsl(${i * 23}, 70%, 55%)`;
        p.fillRect((i % 8) * 16, Math.floor(i / 8) * 16, 16, 16);
    }

    const draw = {
        text(i, t) {
            ctx.fillStyle = "#223";
            ctx.font = "13px sans-serif";
            ctx.fillText(`${i} The quick brown fox jumps over the lazy dog, and frame ${t} is drawn again with ${i * t} letters`, 10 + (t % 30), 12 + (i * 10) % H);
        },
        sizes(i, t) {
            ctx.fillStyle = "#223";
            ctx.font = `${12 + ((t + i * 7) % 120) / 4}px sans-serif`;
            ctx.fillText("Text that grows and shrinks", 10 + (i % 3) * 320, 30 + Math.floor(i / 3) * 80);
        },
        shapes(i, t) {
            const [x, y] = at(i, t);

            ctx.fillStyle = `hsl(${(i * 7) % 360}, 70%, 55%)`;
            ctx.beginPath();
            ctx.roundRect(x, y, 40, 24, 6);
            ctx.fill();
        },
        circles(i, t) {
            const [x, y] = at(i, t);

            ctx.fillStyle = `hsl(${(i * 7) % 360}, 70%, 55%)`;
            ctx.beginPath();
            ctx.arc(x, y, 8 + (i % 12), 0, Math.PI * 2);
            ctx.fill();
        },
        gradients(i, t) {
            const [x, y] = at(i, t), g = ctx.createLinearGradient(x, y, x + 60, y + 40);

            g.addColorStop(0, `hsl(${(i * 7) % 360}, 70%, 65%)`);
            g.addColorStop(1, `hsl(${(i * 7 + 60) % 360}, 70%, 40%)`);
            ctx.fillStyle = g;
            ctx.beginPath();
            ctx.roundRect(x, y, 60, 40, 8);
            ctx.fill();
        },
        shadows(i, t) {
            const [x, y] = at(i, t), w = 60 + ((t + i * 5) % 80);

            ctx.save();
            ctx.shadowColor = "rgba(0,0,0,0.4)";
            ctx.shadowBlur = 16;
            ctx.shadowOffsetY = 4;
            ctx.fillStyle = "#fff";
            ctx.beginPath();
            ctx.roundRect(x, y, w, 40, 12);
            ctx.fill();
            ctx.restore();
        },
        paths(i, t) {
            const [x, y] = at(i, t);

            ctx.fillStyle = `hsl(${(i * 7) % 360}, 70%, 55%)`;
            ctx.beginPath();
            for (let k = 0; k < 10; k++) {
                const r = k & 1 ? 7 : 16, a = (k * Math.PI) / 5 + t / 60;

                ctx[k ? "lineTo" : "moveTo"](x + Math.cos(a) * r, y + Math.sin(a) * r);
            }
            ctx.closePath();
            ctx.fill();
        },
        bigpaths(i, t) {
            ctx.strokeStyle = `hsl(${(i * 37) % 360}, 70%, 45%)`;
            ctx.lineWidth = 3;
            ctx.beginPath();
            for (let x = 0; x <= W; x += 16) {
                ctx[x ? "lineTo" : "moveTo"](x, H / 2 + Math.sin(x / 90 + t / 30 + i) * (20 + i * 12));
            }
            ctx.stroke();
        },
        images(i, t) {
            const [x, y] = at(i, t);

            ctx.save();
            ctx.translate(x, y);
            ctx.rotate(t / 60 + i);
            ctx.drawImage(picture, -20, -20, 40, 40);
            ctx.restore();
        },
        clips(i, t) {
            const [x, y] = at(i, t);

            ctx.save();
            ctx.beginPath();
            ctx.roundRect(x, y, 48, 48, 12);
            ctx.clip();
            ctx.drawImage(picture, x - 8, y - 8, 64, 64);
            ctx.restore();
        },
    };

    if (mode === "layers") {
        /* A canvas each : a group is translucent as a whole */
        const groups = Array.from({ length: N }, (_, i) => {
            const c = new Canvas({ layout: { position: "absolute", left: (i * 97) % W, top: (i * 61) % H, width: 80, height: 60 } });
            const g = c.getContext("2d", { record: true });

            c.opacity = 0.6;
            document.canvas.add(c);
            return [c, g, i];
        });

        draw.frame = (t) => groups.forEach(([c, g, i]) => {
            c.clear();
            g.fillStyle = `hsl(${(i * 7 + t) % 360}, 70%, 55%)`;
            g.fillRect(0, 0, 50, 40);
            g.fillStyle = "#246";
            g.fillRect(25, 20, 50, 35);
        });
    }

    let t = 0;
    const frame = () => {
        t++;
        if (draw.frame) {
            draw.frame(t);
        } else {
            canvas.clear();
            for (let i = 0; i < N; i++) {
                draw[mode](i, t);
            }
        }
        requestAnimationFrame(frame);
    };

    requestAnimationFrame(frame);
});
