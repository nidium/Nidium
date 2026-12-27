/*
    3D : three.js as it is published on npm (node_modules, see package.json), drawing with its WebGPU
    renderer in a <canvas>. Lights with shadows, instances that move, and a texture that is a 2D canvas
    drawn again while it runs.
*/
(function () {
    const { el, loop, meter, segments, toggle } = Showcase;
    const ratio = window.devicePixelRatio || 1;
    const WIDTH = 758, HEIGHT = 440, COUNT = 64;

    /* {{{ The scene */
    async function create(canvas) {
        const THREE = await import("three/webgpu");
        const renderer = new THREE.WebGPURenderer({ canvas, antialias: true });

        await renderer.init();

        if (renderer.backend.isWebGPUBackend !== true) {
            /* What three.js does without saying so when something of WebGPU is missing */
            throw new Error("three.js didn't get WebGPU");
        }

        renderer.setPixelRatio(ratio);
        renderer.setSize(WIDTH, HEIGHT, false);
        renderer.toneMapping = THREE.ACESFilmicToneMapping;
        renderer.shadowMap.enabled = true;

        const scene = new THREE.Scene();

        scene.background = new THREE.Color(0x11131a);
        scene.fog = new THREE.Fog(0x11131a, 14, 30);

        const camera = new THREE.PerspectiveCamera(42, WIDTH / HEIGHT, 0.1, 100);

        /* Lights : the sky, a sun that casts shadows, and two colors that turn */
        const sun = new THREE.DirectionalLight(0xffffff, 2.6);

        sun.position.set(5, 9, 4);
        sun.castShadow = true;
        sun.shadow.mapSize.set(1024, 1024);
        sun.shadow.camera.left = sun.shadow.camera.bottom = -8;
        sun.shadow.camera.right = sun.shadow.camera.top = 8;
        sun.shadow.camera.near = 1;
        sun.shadow.camera.far = 30;
        sun.shadow.bias = -0.0005;

        const pink = new THREE.PointLight(0xff375f, 40, 14);
        const green = new THREE.PointLight(0x30d158, 40, 14);

        scene.add(new THREE.HemisphereLight(0xbfd4ff, 0x1c1e26, 0.7), sun, pink, green);

        /* The ground */
        const ground = new THREE.Mesh(new THREE.CircleGeometry(14, 64),
                                      new THREE.MeshStandardMaterial({ color: 0x2a2e3a, roughness: 0.85, metalness: 0.1 }));

        ground.rotation.x = -Math.PI / 2;
        ground.position.y = -1.9;
        ground.receiveShadow = true;
        scene.add(ground);

        /* A knot, in three materials */
        const materials = [
            new THREE.MeshPhysicalMaterial({ color: 0x0a84ff, roughness: 0.22, metalness: 0.1, clearcoat: 1, clearcoatRoughness: 0.15 }),
            new THREE.MeshStandardMaterial({ color: 0xd9dde6, roughness: 0.28, metalness: 1 }),
            new THREE.MeshBasicMaterial({ color: 0x64d2ff, wireframe: true })
        ];
        const knot = new THREE.Mesh(new THREE.TorusKnotGeometry(1.15, 0.38, 220, 32), materials[0]);

        knot.castShadow = true;
        knot.receiveShadow = true;
        scene.add(knot);

        /* Boxes around it : one mesh, COUNT instances, each with its color and its place at each frame */
        const boxes = new THREE.InstancedMesh(new THREE.BoxGeometry(0.34, 0.34, 0.34),
                                              new THREE.MeshStandardMaterial({ roughness: 0.4, metalness: 0.2 }), COUNT);
        const color = new THREE.Color(), dummy = new THREE.Object3D();

        for (let i = 0; i < COUNT; i++) {
            boxes.setColorAt(i, color.setHSL(i / COUNT, 0.75, 0.58));
        }

        boxes.castShadow = true;
        boxes.receiveShadow = true;
        scene.add(boxes);

        /* A panel whose texture is a <canvas> of the DOM, drawn again with the numbers of the page */
        const drawing = el("canvas", { width: 512, height: 256 });
        const ctx = drawing.getContext("2d");
        const texture = new THREE.CanvasTexture(drawing);

        texture.colorSpace = THREE.SRGBColorSpace;
        texture.anisotropy = 8;

        const panel = new THREE.Mesh(new THREE.PlaneGeometry(3.2, 1.6),
                                     new THREE.MeshBasicMaterial({ map: texture, side: THREE.DoubleSide, toneMapped: false }));

        panel.position.set(0, 2.55, 0);
        scene.add(panel);

        const history = [];

        function drawPanel(fps, calls, triangles) {
            history.push(fps);

            if (history.length > 60) {
                history.shift();
            }

            const gradient = ctx.createLinearGradient(0, 0, 0, 256);

            gradient.addColorStop(0, "#23263a");
            gradient.addColorStop(1, "#14151f");
            ctx.fillStyle = gradient;
            ctx.fillRect(0, 0, 512, 256);

            ctx.textBaseline = "alphabetic";
            ctx.textAlign = "left";
            ctx.fillStyle = "white";
            ctx.font = "700 54px system-ui";
            ctx.fillText("nidium", 28, 76);
            ctx.fillStyle = "#64d2ff";
            ctx.font = "600 24px system-ui";
            ctx.fillText("three.js on WebGPU", 30, 112);

            ctx.textAlign = "right";
            ctx.fillStyle = "white";
            ctx.font = "700 54px system-ui";
            ctx.fillText(String(fps), 484, 76);
            ctx.fillStyle = "rgba(255, 255, 255, 0.6)";
            ctx.font = "600 20px system-ui";
            ctx.fillText(`frames per second`, 484, 110);
            ctx.textAlign = "left";
            ctx.fillText(`${calls} draws, ${triangles.toLocaleString("en-US")} triangles`, 30, 232);

            /* The last numbers, as bars */
            const top = Math.max(60, ...history);

            for (let i = 0; i < history.length; i++) {
                const height = Math.max(2, 64 * history[i] / top);

                ctx.fillStyle = history[i] >= 55 ? "#30d158" : history[i] >= 30 ? "#ffd60a" : "#ff453a";
                ctx.fillRect(30 + i * 7.6, 196 - height, 5, height);
            }

            texture.needsUpdate = true;
        }

        drawPanel(0, 0, 0);

        /* The camera turns around the knot : by itself, until it's dragged */
        const view = { angle: 0.6, height: 0.32, distance: 9.5, free: true };

        function step(now, dt) {
            const t = now / 1000;

            if (view.free) {
                view.angle += dt * 0.00012;
            }

            camera.position.set(Math.sin(view.angle) * Math.cos(view.height) * view.distance,
                                Math.sin(view.height) * view.distance + 0.4,
                                Math.cos(view.angle) * Math.cos(view.height) * view.distance);
            camera.lookAt(0, 0.35, 0);

            knot.rotation.set(t * 0.31, t * 0.47, 0);
            panel.rotation.y = Math.sin(t * 0.5) * 0.35 + view.angle;

            pink.position.set(Math.sin(t * 0.9) * 3.4, 0.6 + Math.sin(t * 1.7) * 0.8, Math.cos(t * 0.9) * 3.4);
            green.position.set(Math.sin(t * 0.7 + 3) * 3.8, 0.2 + Math.cos(t * 1.3) * 0.9, Math.cos(t * 0.7 + 3) * 3.8);

            for (let i = 0; i < COUNT; i++) {
                const a = i / COUNT * Math.PI * 2 + t * 0.25;
                const wave = Math.sin(a * 4 + t * 2.2);

                dummy.position.set(Math.sin(a) * 3.6, -0.9 + wave * 0.55, Math.cos(a) * 3.6);
                dummy.rotation.set(t + i, t * 0.7 + i * 0.3, 0);
                dummy.scale.setScalar(0.8 + 0.35 * wave);
                dummy.updateMatrix();
                boxes.setMatrixAt(i, dummy.matrix);
            }

            boxes.instanceMatrix.needsUpdate = true;
            renderer.render(scene, camera);
        }

        return {
            step, view, drawPanel,
            info: () => renderer.info.render,
            /* Its box got another size, in points */
            resize(width, height) {
                renderer.setSize(width, height, false);
                camera.aspect = width / height;
                camera.updateProjectionMatrix();
            },
            material(index) {
                knot.material = materials[index];
            },
            shadows(on) {
                sun.castShadow = on;
            }
        };
    }
    /* }}} */

    function build(root, tools) {
        const page = this;
        /* What the window has left in height, as wide as the page */
        const canvas = el("canvas", { width: Math.round(WIDTH * ratio), height: Math.round(HEIGHT * ratio),
                                      style: "position: absolute; left: 0; top: 0; width: 100%; height: 100%; border-radius: 7px 7px 0 0; "
                                             + "background: #11131a; cursor: grab" });
        /* The box the scene fills : its size never depends on the one of the bitmap */
        const stage = el("div", { style: "position: relative; flex: 1; min-height: 0" }, [canvas]);
        const status = el("div", { style: "padding: 10px 14px; font: 11px ui-monospace; color: rgba(0, 0, 0, 0.55)" }, ["loading three.js…"]);
        const note = el("span.note", null, [""]);
        const frames = meter();
        let world = null, shown = -1, painted = 0;

        root.appendChild(el("div.scroll.fill", null, [
            el("div.caption", null, ["A scene ", el("span.hint", null, ["  three.js from npm, with its WebGPU renderer : drag to turn, scroll to zoom"])]),
            el("div.group.grow", { style: "min-height: 280px" }, [stage, status])
        ]));

        tools.appendChild(note);
        tools.appendChild(segments({ items: ["Glossy", "Metal", "Wires"], value: 0, change: (index) => world && world.material(index) }));
        tools.appendChild(toggle({ on: true, change: (on) => world && world.shadows(on) }));

        /* Dragged : the camera follows the mouse, wherever it goes while the button is down */
        let drag = null;

        canvas.addEventListener("pointerdown", (event) => {
            if (world) {
                drag = { x: event.clientX, y: event.clientY, angle: world.view.angle, height: world.view.height };
                world.view.free = false;
                canvas.style.cursor = "grabbing";
                event.preventDefault();
            }
        });

        document.addEventListener("pointermove", (event) => {
            if (drag) {
                world.view.angle = drag.angle - (event.clientX - drag.x) * 0.008;
                world.view.height = Math.min(1.35, Math.max(-0.08, drag.height + (event.clientY - drag.y) * 0.006));
            }
        });

        document.addEventListener("pointerup", () => {
            if (drag) {
                drag = null;
                canvas.style.cursor = "grab";
            }
        });

        canvas.addEventListener("wheel", (event) => {
            if (world) {
                world.view.distance = Math.min(18, Math.max(4.5, world.view.distance + event.deltaY * 0.01));
                event.preventDefault();
            }
        });

        /* The size the scene was drawn at : its box follows the window */
        let sized = "";

        const fit = () => {
            const width = Math.max(Math.round(stage.clientWidth || WIDTH), 1), height = Math.max(Math.round(stage.clientHeight || HEIGHT), 1);

            if (`${width}x${height}` !== sized) {
                sized = `${width}x${height}`;
                world.resize(width, height);
                status.textContent = "GPUCanvasContext · " + navigator.gpu.getPreferredCanvasFormat()
                                     + ` · ${canvas.width} x ${canvas.height} pixels · shadows, ${COUNT} instances, a <canvas> as a texture`;
            }
        };

        create(canvas).then((made) => {
            world = made;

            loop(page, (now, dt) => {
                const fps = frames(now);

                fit();

                world.step(now, dt);

                /* The panel and the note : twice per second */
                if (fps !== shown || now - painted > 500) {
                    const info = world.info();

                    shown = fps;
                    painted = now;
                    note.textContent = fps ? `${fps} fps` : "";
                    world.drawPanel(fps, info.drawCalls, info.triangles);
                }
            });

            if (Showcase.current === page) {
                page.start();
            }
        }, (error) => {
            status.textContent = navigator.gpu ? `three.js can't draw (npm install brings it) : ${error && error.message || error}`
                                               : "This build of nidium has no WebGPU (NIDIUM_WEBGPU)";
            console.log(error && error.stack || error);
        });
    }

    Showcase.page({
        id: "three", title: "3D", subtitle: "three.js on WebGPU", glyph: "▲",
        color: "linear-gradient(#bf5af2, #5e5ce6)", build,
        shown() {
            if (this.start) {
                this.start();
            }
        }
    });
})();
