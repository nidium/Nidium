// The tests of the module : nidium examples/box3d/test.nml. It ends with 1 when one fails
import { World, Body, Joint } from "box3d";

const tests = [];
const test  = (name, fn) => tests.push([name, fn]);

function ok(value, what) {
    if (!value) throw new Error(what);
}

function near(a, b, tolerance, what) {
    ok(Math.abs(a - b) <= tolerance, `${what} : ${a}, not ${b}`);
}

function throws(fn, text) {
    try {
        fn();
    } catch (e) {
        ok(String(e).includes(text), `"${e}" doesn't say "${text}"`);
        return;
    }
    throw new Error(`Nothing thrown, "${text}" expected`);
}

function ground(world, options) {
    const body = world.createBody({ type: "static", position: [0, -1, 0] });
    body.addBox([50, 1, 50], options);
    return body;
}

function run(world, seconds) {
    for (let i = 0; i < Math.round(seconds * 60); i++) world.step(1 / 60);
}

test("a body falls as it should", () => {
    const world = new World({ gravity: [0, -10, 0] });
    const body  = world.createBody({ position: [1, 100, 2] });
    body.addSphere(0.5);
    run(world, 1);
    near(body.position[1], 95, 0.2, "y after 1 s");
    near(body.linearVelocity[1], -10, 0.01, "its speed");
    near(body.position[0], 1, 1e-6, "x");
});

test("it rests on the ground, and sleeps", () => {
    const world = new World();
    ground(world);
    const box = world.createBody({ position: [0, 3, 0] });
    box.addBox([0.5, 0.25, 0.5]);
    run(world, 4);
    near(box.position[1], 0.25, 0.02, "y at rest");
    ok(!box.awake && world.awakeCount === 0, "asleep");
    box.applyImpulse([0, box.mass * 5, 0]);
    ok(box.awake, "awake once pushed");
    near(box.linearVelocity[1], 5, 0.001, "the speed of an impulse of 5 times the mass");
});

test("mass, from the density of the shapes", () => {
    const world = new World();
    const body  = world.createBody();
    body.addBox([0.5, 0.5, 0.5], { density: 100 });
    near(body.mass, 100, 0.01, "a cube of 1 m");
    body.addSphere(1, { density: 10 });
    near(body.mass, 100 + 10 * 4 / 3 * Math.PI, 0.01, "with a sphere");
});

test("capsules and hulls", () => {
    const world = new World();
    ground(world);
    const capsule = world.createBody({ position: [5, 3, 0], fixedRotation: true });
    capsule.addCapsule([0, -0.5, 0], [0, 0.5, 0], 0.25);
    const hull = world.createBody({ position: [0, 3, 0] });
    hull.addHull(new Float32Array([-1, 0, -1, 1, 0, -1, 1, 0, 1, -1, 0, 1, 0, 1, 0]));
    run(world, 4);
    near(capsule.position[1], 0.75, 0.02, "the capsule stands");
    near(hull.position[1], 0, 0.02, "the pyramid is on its base");
    throws(() => hull.addHull(new Float32Array([0, 0, 0, 1, 0, 0, 0, 1, 0, 1, 1, 0])), "no convex hull");
    throws(() => hull.addHull(new Float32Array(0)), "no convex hull");
    throws(() => hull.addHull(new Float32Array([NaN, 0, 0])), "finite");
    ok((() => { try { hull.addHull([1, 2, 3]); } catch (e) { return true; } })(), "an array isn't a Float32Array");
});

test("readTransforms() says the same as the bodies, slots are used again", () => {
    const world  = new World();
    const bodies = Array.from({ length: 10 }, (_, i) =>
        world.createBody({ position: [i, 2 * i, -i], rotation: [0, i, 0, 1] }));
    const out = new Float32Array(world.slotCount * 7);

    world.readTransforms(out);
    for (const body of bodies) {
        const at = body.index * 7;
        ok([...body.position, ...body.rotation].every((n, i) => n === out[at + i]), "body " + body.index);
    }

    const { index } = bodies[3];
    bodies[3].destroy();
    bodies[3].destroy();
    ok(!bodies[3].valid && world.bodyCount === 9, "destroyed once");
    world.readTransforms(out);
    ok(out.slice(index * 7, index * 7 + 7).every(n => n === 0), "zeros");
    ok(world.createBody().index === index && world.slotCount === 10, "the slot is used again");

    const small = new Float32Array(10);
    world.readTransforms(small);
    ok(small[7] === 0 && small[8] === 0, "what doesn't fit is left out");
    ok((() => { try { world.readTransforms([]); } catch (e) { return true; } })(), "a Float32Array only");
});

test("onhit", () => {
    const world = new World();
    const floor = ground(world);
    const ball  = world.createBody({ position: [0, 5, 0] });
    const hits  = [];
    ball.addSphere(0.5, { hitEvents: true });
    world.onhit = hit => hits.push(hit);
    run(world, 2);
    ok(hits.length >= 1, "a hit");
    const { bodyA, bodyB, speed, point, normal } = hits[0];
    ok((bodyA === floor && bodyB === ball) || (bodyA === ball && bodyB === floor), "the same objects");
    near(speed, 9.5, 0.4, "the speed");
    near(point[1], 0, 0.1, "the point");
    near(Math.abs(normal[1]), 1, 0.01, "the normal");
});

test("onhit can destroy bodies, the world, and throw", () => {
    const make = () => {
        const world = new World();
        ground(world);
        for (let i = 0; i < 20; i++) {
            world.createBody({ position: [i * 2, 1, 0], linearVelocity: [0, -10, 0] }).addSphere(0.5, { hitEvents: true });
        }
        return world;
    };
    let count = 0, world = make();
    world.onhit = ({ bodyA, bodyB }) => { count++; bodyA.destroy(); bodyB.destroy(); };
    run(world, 1);
    ok(count === 1, "the ground went with the first hit : " + count);

    world       = make();
    count       = 0;
    world.onhit = () => { count++; world.destroy(); };
    throws(() => run(world, 1), "world was destroyed");
    ok(count === 1, "no hit after destroy()");

    world       = make();
    world.onhit = () => { throw new Error("from onhit"); };
    throws(() => run(world, 1), "from onhit");
});

test("castRay()", () => {
    const world = new World();
    const box   = world.createBody({ type: "static", position: [0, 0, -10] });
    box.addBox([1, 1, 1]);
    const hit = world.castRay([0, 0, 0], [0, 0, -18]);
    ok(hit.body === box, "the body");
    near(hit.point[2], -9, 1e-4, "the point");
    near(hit.normal[2], 1, 1e-4, "the normal");
    near(hit.fraction, 0.5, 1e-4, "the fraction");
    ok(world.castRay([0, 5, 0], [0, 0, -18]) === null, "nothing there");
});

test("joints", () => {
    const world = new World();
    const top   = world.createBody({ type: "static", position: [0, 10, 0] });
    const make  = position => {
        const body = world.createBody({ position });
        body.addSphere(0.2);
        return body;
    };
    const distance = (a, b) => Math.hypot(...a.position.map((n, i) => n - b.position[i]));

    const ball  = make([3, 10, 0]);
    const joint = world.createJoint({ bodyA: top, bodyB: ball, anchor: [0, 10, 0] });
    const rod   = make([0, 10, 4]);
    world.createJoint({ type: "distance", bodyA: top, bodyB: rod, anchorA: [0, 10, 0], anchorB: [0, 10, 4] });
    const welded = make([0, 11, 0]);
    world.createJoint({ type: "weld", bodyA: top, bodyB: welded, anchor: [0, 11, 0] });
    const wheel = make([20, 10, 0]);
    world.createJoint({ type: "revolute", bodyA: top, bodyB: wheel, anchor: [20, 10, 0], axis: [1, 0, 0],
        motorSpeed: 3, maxMotorTorque: 1e4 });

    ok(joint instanceof Joint && joint.valid, "a Joint");
    run(world, 0.6);
    near(distance(top, ball), 3, 0.05, "the pendulum");
    ok(ball.position[1] < 9, "it swings");
    near(distance(top, rod), 4, 0.05, "the rod");
    near(welded.position[1], 11, 0.05, "the weld");
    near(wheel.angularVelocity[0], 3, 0.1, "the motor turns around its axis");
    near(wheel.position[1], 10, 0.05, "the hinge holds");

    joint.destroy();
    joint.destroy();
    ok(!joint.valid, "destroyed");
    run(world, 1);
    ok(distance(top, ball) > 4, "it's free");

    const other = new World().createBody();
    throws(() => world.createJoint({ bodyA: top, bodyB: other, anchor: [0, 0, 0] }), "two bodies of this world");
    throws(() => world.createJoint({ bodyA: top, bodyB: top, anchor: [0, 0, 0] }), "two bodies of this world");
    throws(() => world.createJoint({ bodyA: top, bodyB: {}, anchor: [0, 0, 0] }), "two bodies of this world");
    throws(() => world.createJoint({ bodyA: top, bodyB: ball }), "needs its anchor");
});

test("a planar joint keeps a body in its plane", () => {
    const world = new World(), plane = world.createBody({ type: "static" });
    ground(world);
    const boxes = Array.from({ length: 12 }, (_, i) => {
        const body = world.createBody({ position: [(i % 3) * 0.4, 1 + i, 2], angularVelocity: [3, 2, 1] });
        body.addBox([0.5, 0.3, 0.2]);
        world.createJoint({ type: "planar", bodyA: plane, bodyB: body });
        body.applyImpulse([0, 0, body.mass * 5]);
        return body;
    });
    run(world, 3);
    for (const { position, rotation } of boxes) {
        near(position[2], 2, 0.05, "z");
        near(Math.hypot(rotation[0], rotation[1]), 0, 0.05, "turns around z only");
        ok(position[1] > 0.2, "above the ground");
    }
});

test("explode()", () => {
    const world = new World({ gravity: [0, 0, 0] });
    const body  = world.createBody({ position: [2, 0, 0] });
    body.addSphere(0.5);
    world.explode({ position: [0, 0, 0], radius: 5, impulse: 1000 });
    ok(body.linearVelocity[0] > 0.1, "pushed away");
});

test("wrong arguments throw", () => {
    const world = new World();
    const body  = world.createBody();
    throws(() => new World({ gravity: 10 }), "array of 3");
    throws(() => new World(3), "object");
    throws(() => world.createBody({ type: "ghost" }), "static, kinematic, dynamic");
    throws(() => world.createBody({ position: [0, NaN, 0] }), "finite");
    throws(() => world.createBody({ position: [0, 0] }), "finite");
    throws(() => world.createBody({ linearDamping: -1 }), "negative");
    throws(() => body.addBox([1, 0, 1]), "or more");
    throws(() => body.addSphere(0), "or more");
    throws(() => body.addSphere(1, { friction: Infinity }), "finite");
    throws(() => { body.position = "here"; }, "array of 3");
    throws(() => world.step(0), "over 0");
    throws(() => world.step(1 / 60, 0), "sub-steps");
    throws(() => new Body(), "Illegal constructor");
    throws(() => new Joint(), "Illegal constructor");
    throws(() => World(), "constructor");
    run(world, 0.1);
});

test("a getter that destroys what it's an option of", () => {
    const world = new World();
    const body  = world.createBody();
    throws(() => body.addSphere(1, { get density() { body.destroy(); return 1; } }), "body was destroyed");
    throws(() => world.createBody({ get position() { world.destroy(); return [0, 0, 0]; } }), "world was destroyed");
    throws(() => world.step(1 / 60), "world was destroyed");
    throws(() => body.position, "body was destroyed");
    ok(world.bodyCount === 0 && world.awakeCount === 0, "nothing left");
    world.destroy();
});

test("the threads give the same as one", () => {
    const make = workers => {
        const world = new World({ workers });
        ground(world);
        for (let i = 0; i < 400; i++) {
            world.createBody({ position: [i % 5, 1 + i * 0.3, (i * 7) % 5] }).addBox([0.4, 0.4, 0.4]);
        }
        run(world, 2);
        const out = new Float32Array(world.slotCount * 7);
        world.readTransforms(out);
        world.destroy();
        return out;
    };
    const one = make(1), four = make(4);
    ok(one.every((n, i) => n === four[i]), "the same to the bit");
});

test("worlds nobody keeps are collected, a body keeps its own", async () => {
    // 128 at a time at most : it throws when they stay
    let kept;
    for (let i = 0; i < 600; i++) {
        const world = new World();
        const body  = world.createBody({ position: [i, 0, 0] });
        body.addSphere(1);
        if (i === 0) kept = body;
        if (i % 100 === 99) await new Promise(resolve => setTimeout(resolve, 1));
    }
    ok(kept.valid && kept.position[0] === 0, "the first one is still there");

    const all = [];
    throws(() => { for (;;) all.push(new World()); }, "more than 128 worlds");
    all.forEach(world => world.destroy());
    ok(new World().bodyCount === 0, "there's room again");
});

let failed = 0;

for (const [name, fn] of tests) {
    try {
        await fn();
        console.log("ok      " + name);
    } catch (e) {
        failed++;
        console.log("FAILED  " + name + " : " + (e.stack || e));
    }
}

console.log(`${tests.length - failed} of ${tests.length}`);
process.exit(failed ? 1 : 0);
