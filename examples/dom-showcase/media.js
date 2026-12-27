/*
    Media : <video> and <audio>, the elements of HTML. Their controls are made of elements (a
    button, the slider of the showcase) over what the elements say : paused, currentTime,
    duration, volume, and their events. A <video> is also what a canvas draws.
*/
(function () {
    const { el, loop, slider, toggle } = Showcase;
    const ratio = window.devicePixelRatio || 1;
    const label = (text) => el("div", { style: "margin-top: 8px; font: 11px system-ui; color: rgba(0, 0, 0, 0.55); text-align: center" }, [text]);

    function clock(seconds) {
        if (!Number.isFinite(seconds)) {
            return "-:--";
        }

        seconds = Math.max(Math.floor(seconds), 0);

        return `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, "0")}`;
    }

    /*
        What plays a media element : a button, where it is (a slider that seeks), its time, and
        its sound. Everything follows the events of the element, whoever changed it.
    */
    function player(media, options = {}) {
        const play = el("button.btn", { style: "flex-shrink: 0; width: 64px" }, ["Play"]);
        const time = el("span.value", { style: "flex-shrink: 0; white-space: nowrap" }, ["-:-- / -:--"]);
        const hint = (text) => el("span.hint", { style: "flex-shrink: 0; white-space: nowrap" }, [text]);
        let dragging = false;

        const seek = slider({
            min: 0, max: 1000, value: 0, width: options.width || 200,
            change(value) {
                if (Number.isFinite(media.duration)) {
                    dragging = true;
                    media.currentTime = value / 1000 * media.duration;
                }
            }
        });

        const volume = slider({
            min: 0, max: 100, value: 100, width: 70,
            change(value) {
                media.volume = value / 100;
            }
        });

        const mute = toggle({
            on: media.muted,
            change(on) {
                media.muted = on;
            }
        });

        const again = toggle({
            on: media.loop,
            change(on) {
                media.loop = on;
            }
        });

        const show = () => {
            play.textContent = media.paused ? "Play" : "Pause";
            time.textContent = `${clock(media.currentTime)} / ${clock(media.duration)}`;

            if (!dragging && Number.isFinite(media.duration) && media.duration > 0) {
                seek.set(media.currentTime / media.duration * 1000);
            }
        };

        play.addEventListener("click", () => {
            if (media.paused) {
                media.play().catch(() => {});
            } else {
                media.pause();
            }
        });

        for (const name of ["play", "pause", "ended", "timeupdate", "durationchange", "loadedmetadata", "emptied"]) {
            media.addEventListener(name, show);
        }

        media.addEventListener("seeked", () => {
            dragging = false;
            show();
        });

        media.addEventListener("error", () => {
            time.textContent = "can't be played";
        });

        /* The sound goes under the rest when the row is too narrow */
        return el("div.row", { style: "flex-wrap: wrap; gap: 8px 10px; padding-top: 8px; padding-bottom: 8px" }, [
            play, seek, time,
            el("div", { style: "display: flex; align-items: center; gap: 10px; margin-left: auto" }, [
                hint("Volume"), volume, hint("Mute"), mute, hint("Loop"), again
            ])
        ]);
    }

    /* {{{ A <video> */
    function film() {
        /* 20 seconds of Big Buck Bunny (Blender Foundation, CC BY 3.0) */
        const video = el("video", { src: "media/big-buck-bunny.mp4", preload: "auto",
                                    style: "display: block; width: 100%; aspect-ratio: 1.778; background: black; border-radius: 7px 7px 0 0" });
        const state = el("span.value", { style: "white-space: nowrap; overflow: hidden; text-overflow: ellipsis; min-width: 0" }, [""]);
        const names = ["HAVE_NOTHING", "HAVE_METADATA", "HAVE_CURRENT_DATA", "HAVE_FUTURE_DATA", "HAVE_ENOUGH_DATA"];
        const last = [];

        const tell = (event) => {
            if (event && event.type !== "timeupdate") {
                last.push(event.type);

                while (last.length > 3) {
                    last.shift();
                }
            }

            state.textContent = `${video.videoWidth} x ${video.videoHeight}   ${names[video.readyState]}   ${last.join(" › ")}`;
        };

        for (const name of ["loadstart", "loadedmetadata", "loadeddata", "canplay", "canplaythrough", "play", "playing", "pause",
                            "seeking", "seeked", "ended", "volumechange", "error", "timeupdate"]) {
            video.addEventListener(name, tell);
        }

        /* How its picture fills its box */
        const fits = ["contain", "cover", "fill"];
        const fit = Showcase.segments({
            items: fits, value: 0,
            change(index) {
                video.style.objectFit = fits[index];
            }
        });

        return {
            video,
            node: el("div", null, [
                video,
                player(video),
                el("div.row", null, [el("span.hint", { style: "flex-shrink: 0; white-space: nowrap" }, ["object-fit"]), fit,
                                    el("span", { style: "flex: 1" }), state])
            ])
        };
    }
    /* }}} */

    /* {{{ A <video> drawn by a canvas */
    /* The pictures of the video, small, as they come : each one a <canvas>, the last ones in a row */
    function strip(video) {
        const count = 5, width = 58, height = 34;
        const row = el("div", { style: "display: flex; gap: 8px; align-items: flex-end; width: 340px; height: 120px; padding: 0 9px 14px 9px; "
                                       + "box-sizing: border-box; border-radius: 6px; background: #1c1c1e" });
        let taken = -1;

        const tile = () => {
            const canvas = el("canvas", { width: Math.round(width * ratio), height: Math.round(height * ratio),
                                          style: `display: block; width: ${width}px; height: ${height}px; border-radius: 3px; background: rgba(255, 255, 255, 0.08)` });
            const time = el("div", { style: "margin-top: 6px; font: 10px ui-monospace; color: rgba(255, 255, 255, 0.7); text-align: center" }, [" "]);
            const node = el("div", null, [canvas, time]);

            node.canvas = canvas;
            node.time = time;

            return node;
        };

        for (let i = 0; i < count; i++) {
            row.appendChild(tile());
        }

        return {
            node: el("div", null, [row, label("drawImage(video) : a picture every half second")]),
            draw() {
                if (video.readyState < 2 || video.seeking) {
                    return;
                }

                const at = Math.floor(video.currentTime * 2);

                if (at !== taken) {
                    /* The oldest one becomes the newest : it's drawn again, and goes last */
                    const next = row.firstChild;

                    taken = at;
                    next.canvas.getContext("2d").drawImage(video, 0, 0, next.canvas.width, next.canvas.height);
                    next.time.textContent = (at / 2).toFixed(1);
                    row.appendChild(next);
                }
            }
        };
    }

    /* The video under a shader : drawn on a 2D canvas at each frame, each pixel reads it */
    function tinted(video) {
        const width = 340, height = 190;
        const canvas = el("canvas", { width: Math.round(width * ratio), height: Math.round(height * ratio),
                                      style: `display: block; width: ${width}px; height: ${height}px; border-radius: 6px; background: black` });
        const ctx = canvas.getContext("2d");

        ctx.scale(ratio, ratio);

        const uniforms = ctx.setShader(`
            uniform float film_time;

            void main(void) {
                vec2 uv = n_TexCoord.xy;
                vec4 color = texture2D(n_texture, uv);
                float gray = dot(color.rgb, vec3(0.299, 0.587, 0.114));
                float lines = 0.88 + 0.12 * sin(uv.y * 380.0 + film_time * 6.0);
                float edge = smoothstep(0.85, 0.25, distance(uv, vec2(0.5)));

                gl_FragColor = vec4(vec3(gray * 1.05, gray * 0.92, gray * 0.74) * lines * edge, color.a);
            }
        `);

        return {
            node: el("div", null, [canvas, label("the video on a 2D canvas, under a fragment shader")]),
            draw(now) {
                uniforms.film_time = now / 1000;

                if (video.readyState >= 2) {
                    ctx.drawImage(video, 0, 0, width, height);
                }
            }
        };
    }
    /* }}} */

    /* {{{ An <audio> */
    function song() {
        const audio = new Audio("media/song.mp3");

        return { audio, node: el("div", null, [player(audio, { width: 240 })]) };
    }
    /* }}} */

    function build(root) {
        const page = this;
        const movie = film();
        const shots = strip(movie.video), old = tinted(movie.video);
        const music = song();

        /* Nothing plays once another page is shown */
        page.hidden = () => {
            movie.video.pause();
            music.audio.pause();
        };

        /* The video, then what canvases make of it and the sound : side by side in a wide window */
        root.appendChild(el("div.scroll", null, [el("div.columns", null, [
            el("div", null, [
                el("div.caption", null, ["A video ", el("span.hint", null, ["  a <video> element : its controls are elements that follow its events"])]),
                el("div.group", null, [movie.node])
            ]),
            el("div", null, [
                el("div.caption", null, ["What a canvas draws ", el("span.hint", null, ["  the <video> is given to drawImage(), as an image is"])]),
                el("div.group", null, [el("div", { style: "display: flex; flex-wrap: wrap; justify-content: center; gap: 18px; "
                                                          + "padding: 16px 16px 12px 16px; align-items: flex-end" }, [old.node, shots.node])]),
                el("div.caption", null, ["Sound ", el("span.hint", null, ["  new Audio(url) : an <audio> element, which isn't displayed"])]),
                el("div.group", null, [music.node])
            ])
        ])]));

        loop(page, (now) => {
            shots.draw(now);
            old.draw(now);
        });
    }

    Showcase.page({
        id: "media", title: "Media", subtitle: "Video and sound", glyph: "▶",
        color: "linear-gradient(#ff6482, #ff2d55)", build,
        shown() {
            if (this.start) {
                this.start();
            }
        }
    });
})();
