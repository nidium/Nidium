// Draws many boxes and spheres with WebGL 1 and none of its extensions, which works on every platform : the
// buffers have BATCH copies of a mesh, each vertex knows the number of its copy, and the vertex shader reads the
// place of this copy in an array of uniforms.

const BATCH  = 36;                   // 3 vectors each, of the 128 there always are
const LIGHT  = [-0.35, 0.80, 0.55];
const SKY    = [0.725, 0.796, 0.851];

const VERTEX = `
attribute vec3 a_position;
attribute vec3 a_normal;
attribute float a_copy;

uniform mat4 u_camera;
uniform vec4 u_bodies[${BATCH * 3}];  // position and heat, rotation, size
uniform vec3 u_light;
uniform float u_shadow;

varying vec3 v_normal;
varying vec3 v_world;
varying float v_heat;

vec3 turn(vec4 q, vec3 v) {
    return v + 2.0 * cross(q.xyz, cross(q.xyz, v) + q.w * v);
}

void main() {
    int at     = int(a_copy + 0.5) * 3;
    vec4 place = u_bodies[at];
    vec4 q     = u_bodies[at + 1];
    vec3 world = place.xyz + turn(q, a_position * u_bodies[at + 2].xyz);

    // The shadow : the same shape, flat on the ground
    if (u_shadow > 0.5) {
        world = vec3(world.x - u_light.x / u_light.y * world.y, 0.015, world.z - u_light.z / u_light.y * world.y);
    }

    v_normal    = turn(q, a_normal);
    v_world     = world;
    v_heat      = place.w;
    gl_Position = u_camera * vec4(world, 1.0);
}`;

const FRAGMENT = `
precision highp float;

uniform vec3 u_light;
uniform vec3 u_color;
uniform vec3 u_eye;
uniform vec3 u_sky;
uniform float u_shadow;

varying vec3 v_normal;
varying vec3 v_world;
varying float v_heat;

void main() {
    vec3 color = u_color;

    if (u_shadow < 0.5) {
        vec3 normal = normalize(v_normal);
        vec3 light  = normalize(u_light);
        vec3 half_  = normalize(light + normalize(u_eye - v_world));
        float sun   = max(dot(normal, light), 0.0);

        color = u_color * (mix(0.48, 0.66, normal.y * 0.5 + 0.5) + 0.50 * sun)
              + vec3(0.18 * pow(max(dot(normal, half_), 0.0), 40.0) * sun);
        color = mix(color, vec3(1.0, 0.95, 0.75), v_heat * 0.8);
    }

    float fog = smoothstep(28.0, 75.0, distance(u_eye, v_world));

    gl_FragColor = vec4(mix(color, u_sky, fog), 1.0);
}`;

function boxMesh() {
    const vertices = [], indices = [];

    for (let axis = 0; axis < 3; axis++) {
        for (const side of [-1, 1]) {
            const first = vertices.length / 6;

            for (const [a, b] of [[-1, -1], [1, -1], [1, 1], [-1, 1]]) {
                const position = [0, 0, 0], normal = [0, 0, 0];

                position[axis] = normal[axis] = side;
                position[(axis + 1) % 3] = a * side;
                position[(axis + 2) % 3] = b;
                vertices.push(...position, ...normal);
            }
            indices.push(first, first + 1, first + 2, first, first + 2, first + 3);
        }
    }

    return { vertices, indices };
}

function sphereMesh(rows = 14, columns = 22) {
    const vertices = [], indices = [];

    for (let row = 0; row <= rows; row++) {
        for (let column = 0; column <= columns; column++) {
            const a = row / rows * Math.PI, b = column / columns * Math.PI * 2;
            const p = [Math.sin(a) * Math.cos(b), Math.cos(a), Math.sin(a) * Math.sin(b)];

            vertices.push(...p, ...p);
            if (row < rows && column < columns) {
                const at = row * (columns + 1) + column, under = at + columns + 1;
                indices.push(at, at + 1, under, under, at + 1, under + 1);
            }
        }
    }

    return { vertices, indices };
}

export class Renderer {
    constructor(canvas) {
        const gl = this.gl = canvas.getContext("webgl", { alpha: false });

        this.program  = this.compile();
        this.uniforms = {};
        for (const name of ["camera", "bodies", "light", "shadow", "color", "eye", "sky"]) {
            this.uniforms[name] = gl.getUniformLocation(this.program, "u_" + name);
        }
        this.meshes = { box: this.mesh(boxMesh()), sphere: this.mesh(sphereMesh()) };
        this.batch  = new Float32Array(BATCH * 12);

        gl.useProgram(this.program);
        gl.enable(gl.DEPTH_TEST);
        gl.enable(gl.CULL_FACE);
        gl.clearColor(...SKY, 1);
        gl.uniform3fv(this.uniforms.light, LIGHT);
        gl.uniform3fv(this.uniforms.sky, SKY);
    }

    compile() {
        const gl = this.gl, program = gl.createProgram();

        for (const [type, source] of [[gl.VERTEX_SHADER, VERTEX], [gl.FRAGMENT_SHADER, FRAGMENT]]) {
            const shader = gl.createShader(type);

            gl.shaderSource(shader, source);
            gl.compileShader(shader);
            if (!gl.getShaderParameter(shader, gl.COMPILE_STATUS)) throw new Error(gl.getShaderInfoLog(shader));
            gl.attachShader(program, shader);
        }

        ["a_position", "a_normal", "a_copy"].forEach((name, i) => gl.bindAttribLocation(program, i, name));
        gl.linkProgram(program);
        if (!gl.getProgramParameter(program, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(program));

        return program;
    }

    mesh({ vertices, indices }) {
        const gl = this.gl, count = vertices.length / 6;
        const all = new Float32Array(BATCH * count * 7), elements = new Uint16Array(BATCH * indices.length);

        for (let copy = 0; copy < BATCH; copy++) {
            for (let i = 0; i < count; i++) {
                const at = (copy * count + i) * 7;

                all.set(vertices.slice(i * 6, i * 6 + 6), at);
                all[at + 6] = copy;
            }
            elements.set(indices.map(i => i + copy * count), copy * indices.length);
        }

        const buffers = [gl.createBuffer(), gl.createBuffer()];

        gl.bindBuffer(gl.ARRAY_BUFFER, buffers[0]);
        gl.bufferData(gl.ARRAY_BUFFER, all, gl.STATIC_DRAW);
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, buffers[1]);
        gl.bufferData(gl.ELEMENT_ARRAY_BUFFER, elements, gl.STATIC_DRAW);

        return { buffers, length: indices.length };
    }

    // |transforms| is what World.readTransforms() wrote, |looks| how each body is drawn, at the same index
    draw(camera, transforms, looks, heat) {
        const gl = this.gl, { uniforms } = this;
        const width = gl.drawingBufferWidth, height = gl.drawingBufferHeight;

        // By mesh and color : what a call draws has the same
        const groups = new Map();

        looks.forEach((look, index) => {
            const key = look.shape + look.color;

            if (!groups.has(key)) groups.set(key, { ...look, indexes: [] });
            groups.get(key).indexes.push(index);
        });

        gl.viewport(0, 0, width, height);
        gl.clear(gl.COLOR_BUFFER_BIT | gl.DEPTH_BUFFER_BIT);
        gl.uniformMatrix4fv(uniforms.camera, false, camera.matrix(width / height));
        gl.uniform3fv(uniforms.eye, camera.eye());

        for (const shadow of [0, 1]) {
            gl.uniform1f(uniforms.shadow, shadow);

            // Flat on the ground, a shadow has its faces in any order
            if (shadow) gl.disable(gl.CULL_FACE); else gl.enable(gl.CULL_FACE);

            for (const { shape, color, indexes } of groups.values()) {
                gl.uniform3fv(uniforms.color, shadow ? [0.40, 0.47, 0.52] : color);
                this.drawGroup(this.meshes[shape], indexes, transforms, looks, heat, shadow);
            }
        }
    }

    drawGroup(mesh, indexes, transforms, looks, heat, shadow) {
        const gl = this.gl, { batch } = this;
        let count = 0;

        const flush = () => {
            if (count === 0) return;
            gl.uniform4fv(this.uniforms.bodies, batch);
            gl.drawElements(gl.TRIANGLES, mesh.length * count, gl.UNSIGNED_SHORT, 0);
            count = 0;
        };

        gl.bindBuffer(gl.ARRAY_BUFFER, mesh.buffers[0]);
        gl.bindBuffer(gl.ELEMENT_ARRAY_BUFFER, mesh.buffers[1]);
        [[3, 0], [3, 12], [1, 24]].forEach(([size, offset], i) => {
            gl.enableVertexAttribArray(i);
            gl.vertexAttribPointer(i, size, gl.FLOAT, false, 28, offset);
        });

        for (const index of indexes) {
            const from = index * 7, to = count * 12, { size } = looks[index];

            // What is under the ground, or fell from its edge, has no shadow on it
            if (shadow && transforms[from + 1] < 0) continue;

            batch[to]     = transforms[from];
            batch[to + 1] = transforms[from + 1];
            batch[to + 2] = transforms[from + 2];
            batch[to + 3] = heat[index];
            for (let i = 0; i < 4; i++) batch[to + 4 + i] = transforms[from + 3 + i];
            for (let i = 0; i < 3; i++) batch[to + 8 + i] = size[i] ?? size[0];

            if (++count === BATCH) flush();
        }
        flush();
    }
}

// Turns around a point
export class Camera {
    constructor() {
        this.target   = [2, 5, 0];
        this.yaw      = 0.9;
        this.pitch    = 0.28;
        this.distance = 27;
        this.fov      = 0.9;
    }

    turn(yaw, pitch) {
        this.yaw  += yaw;
        this.pitch = Math.max(0.03, Math.min(1.5, this.pitch + pitch));
    }

    closer(by) {
        this.distance = Math.max(8, Math.min(50, this.distance * by));
    }

    // Right, up, and back (from what it looks at to the eye)
    axes() {
        const { yaw, pitch } = this;

        return [
            [Math.cos(yaw), 0, -Math.sin(yaw)],
            [-Math.sin(yaw) * Math.sin(pitch), Math.cos(pitch), -Math.cos(yaw) * Math.sin(pitch)],
            [Math.sin(yaw) * Math.cos(pitch), Math.sin(pitch), Math.cos(yaw) * Math.cos(pitch)]
        ];
    }

    eye() {
        const back = this.axes()[2];

        return this.target.map((n, i) => n + back[i] * this.distance);
    }

    // The projection by the view
    matrix(aspect) {
        const [r, u, b] = this.axes(), eye = this.eye(), near = 0.5, far = 150;
        const f = 1 / Math.tan(this.fov / 2), dot = v => v[0] * eye[0] + v[1] * eye[1] + v[2] * eye[2];
        const z = (far + near) / (near - far), w = 2 * far * near / (near - far);
        const out = [];

        for (let i = 0; i < 3; i++) out.push(r[i] * f / aspect, u[i] * f, b[i] * z, -b[i]);
        out.push(-dot(r) * f / aspect, -dot(u) * f, -dot(b) * z + w, dot(b));

        return new Float32Array(out);
    }

    // From the eye through a place of the canvas, from 0 to 1
    ray(x, y, aspect) {
        const [r, u, b] = this.axes(), t = Math.tan(this.fov / 2);
        const across = (x * 2 - 1) * t * aspect, up = (1 - y * 2) * t;
        const direction = r.map((n, i) => n * across + u[i] * up - b[i]), length = Math.hypot(...direction);

        return { origin: this.eye(), direction: direction.map(n => n / length) };
    }
}
