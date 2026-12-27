// The tests of the module : nidium examples/box2d/test.nml. It ends with 1 when one fails
import { World, Body, Joint } from "box2d";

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
    const body = world.createBody({ type: "static", position: [0, -1] });
    body.addBox([50, 1], options);
    return body;
}

function run(world, seconds) {
    for (let i = 0; i < Math.round(seconds * 60); i++) world.step(1 / 60);
}

test("a body falls as it should", () => {
    const world = new World({ gravity: [0, -10] });
    const body  = world.createBody({ position: [1, 100] });
    body.addCircle(0.5);
    run(world, 1);
    near(body.position[1], 95, 0.2, "y after 1 s");
    near(body.linearVelocity[1], -10, 0.01, "its speed");
    near(body.position[0], 1, 1e-6, "x");
});

test("it rests on the ground, and sleeps", () => {
    const world = new World();
    ground(world);
    const box = world.createBody({ position: [0, 3] });
    box.addBox([0.5, 0.25]);
    run(world, 4);
    near(box.position[1], 0.25, 0.02, "y at rest");
    ok(!box.awake && world.awakeCount === 0, "asleep");
    box.applyImpulse([0, box.mass * 5]);
    ok(box.awake, "awake once pushed");
    near(box.linearVelocity[1], 5, 0.001, "the speed of an impulse of 5 times the mass");
});

test("mass, from the density of the shapes", () => {
    const world = new World();
    const body  = world.createBody();
    body.addBox([0.5, 0.5], { density: 100 });
    near(body.mass, 100, 0.01, "a square of 1 m");
    body.addCircle(1, { density: 10 });
    near(body.mass, 100 + 10 * Math.PI, 0.01, "with a circle");
});

test("the radius of a box rounds its corners, inside it", () => {
    const world = new World(), box = world.createBody({ type: "static" });
    box.addBox([1, 1], { radius: 0.5 });
    near(world.castRay([0, 5], [0, -10]).point[1], 1, 0.001, "the size is the same");
    near(world.castRay([0.95, 5], [0, -10]).point[1], 0.5 + Math.sqrt(0.25 - 0.45 ** 2), 0.02, "lower near a corner");
});

test("angles are counterclockwise, of any number of turns", () => {
    const world = new World();
    const body  = world.createBody({ angle: 1 });
    near(body.angle, 1, 0.001, "in the options");
    for (const angle of [-3, 0, 0.5, 3]) {
        body.angle = angle + 40 * Math.PI;
        near(body.angle, angle, 0.002, "20 turns more");
    }
    body.angle = 1e9;
    ok(Math.abs(body.angle) <= Math.PI + 0.001, "a very large one");
    body.angularVelocity = 2;
    body.angle = 0;
    body.addCircle(1);
    run(world, 0.5);
    near(body.angle, 1, 0.01, "after half a second at 2 rad/s");
});

test("capsules, polygons, and shapes out of the center", () => {
    const world = new World();
    ground(world);
    const capsule = world.createBody({ position: [5, 3], fixedRotation: true });
    capsule.addCapsule([0, -0.5], [0, 0.5], 0.25);
    const roof = world.createBody({ position: [0, 3] });
    roof.addPolygon(new Float32Array([-1, 0, 1, 0, 0, 1, 0, 0.2]));
    const table = world.createBody({ position: [-5, 3] });
    table.addBox([1, 0.1], { center: [0, 1] });
    table.addBox([0.5, 0.1], { center: [-0.8, 0.5], angle: Math.PI / 2 });
    table.addCircle(0.2, { center: [0.8, 0.2] });
    run(world, 4);
    near(capsule.position[1], 0.75, 0.02, "the capsule stands");
    near(roof.position[1], 0, 0.02, "the triangle is on its base");
    near(table.position[1], 0, 0.02, "the table is on its feet");
    near(table.angle, 0, 0.02, "and level");
    throws(() => roof.addPolygon(new Float32Array([0, 0, 1, 0, 2, 0])), "no convex hull");
    throws(() => roof.addPolygon(new Float32Array(0)), "no convex hull");
    throws(() => roof.addPolygon(new Float32Array(18)), "no convex hull");
    throws(() => roof.addPolygon(new Float32Array([NaN, 0, 0, 1, 1, 1])), "finite");
    ok((() => { try { roof.addPolygon([0, 0, 1, 0, 0, 1]); } catch (e) { return true; } })(), "an array isn't a Float32Array");
});

test("a chain is a ground from right to left, and only from above", () => {
    const world  = new World(), line = world.createBody({ type: "static" });
    const points = [];
    for (let x = 20; x >= -20; x--) points.push(x, 0);
    line.addChain(new Float32Array(points), { friction: 0.5 });

    const above = world.createBody({ position: [0, 2] }), under = world.createBody({ position: [5, -1], linearVelocity: [0, 12] });
    above.addBox([0.5, 0.5]);
    under.addBox([0.5, 0.5]);
    run(world, 0.5);
    ok(under.position[1] > 1, "it goes through from under");
    run(world, 4);
    near(above.position[1], 0.5, 0.02, "on it");
    near(under.position[1], 0.5, 0.02, "on it too, then");

    // Without friction, nothing slows a box down where the segments meet
    const slide = world.createBody({ position: [-15, 0.5], linearVelocity: [5, 0], fixedRotation: true });
    slide.addBox([0.5, 0.5], { friction: 0 });
    run(world, 2);
    near(slide.linearVelocity[0], 5, 0.01, "its speed");

    const loop = world.createBody({ type: "static", position: [40, 0] });
    loop.addChain(new Float32Array([-2, -1, 2, -1, 2, 1, -2, 1]), { loop: true });
    const top = world.createBody({ position: [40, 3] });
    top.addCircle(0.5);
    run(world, 3);
    near(top.position[1], 1.5, 0.02, "on a loop");

    throws(() => line.addChain(new Float32Array([0, 0])), "2 points or more");
    throws(() => line.addChain(new Float32Array([0, 0, 1, 0]), { loop: true }), "3 when it's a loop");
    throws(() => line.addChain(new Float32Array([0, 0, 0, 0, 1, 0])), "apart");
    throws(() => line.addChain(new Float32Array([0, 0, 1, 0, 0, 0]), { loop: true }), "apart");
    throws(() => line.addChain(new Float32Array([0, 0, Infinity, 0])), "finite");
});

test("readTransforms() says the same as the bodies, slots are used again", () => {
    const world  = new World();
    const bodies = Array.from({ length: 10 }, (_, i) =>
        world.createBody({ position: [i, 2 * i], angle: i / 4 }));
    const out = new Float32Array(world.slotCount * 4);

    world.readTransforms(out);
    for (const body of bodies) {
        const at = body.index * 4;
        ok(body.position.every((n, i) => n === out[at + i]), "body " + body.index);
        near(Math.atan2(out[at + 3], out[at + 2]), body.angle, 0.001, "its angle");
        near(Math.hypot(out[at + 3], out[at + 2]), 1, 1e-4, "a cosine and a sine");
    }

    const { index } = bodies[3];
    bodies[3].destroy();
    bodies[3].destroy();
    ok(!bodies[3].valid && world.bodyCount === 9, "destroyed once");
    world.readTransforms(out);
    ok(out.slice(index * 4, index * 4 + 4).every(n => n === 0), "zeros");
    ok(world.createBody().index === index && world.slotCount === 10, "the slot is used again");

    const small = new Float32Array(6);
    world.readTransforms(small);
    ok(small[4] === 0 && small[5] === 0, "what doesn't fit is left out");
    ok((() => { try { world.readTransforms([]); } catch (e) { return true; } })(), "a Float32Array only");
});

test("onhit", () => {
    const world = new World();
    const floor = ground(world);
    const ball  = world.createBody({ position: [0, 5] });
    const hits  = [];
    ball.addCircle(0.5, { hitEvents: true });
    world.onhit = hit => hits.push(hit);
    run(world, 2);
    ok(hits.length >= 1, "a hit");
    const { bodyA, bodyB, speed, point, normal } = hits[0];
    ok((bodyA === floor && bodyB === ball) || (bodyA === ball && bodyB === floor), "the same objects");
    near(speed, 9.5, 0.4, "the speed");
    near(point[1], 0, 0.1, "the point");
    near(normal[1], bodyA === floor ? 1 : -1, 0.01, "the normal");
});

test("onhit can destroy bodies, the world, and throw", () => {
    const make = () => {
        const world = new World();
        ground(world);
        for (let i = 0; i < 20; i++) {
            world.createBody({ position: [i * 2, 1], linearVelocity: [0, -10] }).addCircle(0.5, { hitEvents: true });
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
    const box   = world.createBody({ type: "static", position: [10, 0] });
    box.addBox([1, 1]);
    const hit = world.castRay([0, 0], [18, 0]);
    ok(hit.body === box, "the body");
    near(hit.point[0], 9, 1e-4, "the point");
    near(hit.normal[0], -1, 1e-4, "the normal");
    near(hit.fraction, 0.5, 1e-4, "the fraction");
    ok(world.castRay([0, 5], [18, 0]) === null, "nothing there");
});

test("joints", () => {
    const world = new World();
    const top   = world.createBody({ type: "static", position: [0, 10] });
    const make  = (position, options) => {
        const body = world.createBody({ position });
        body.addCircle(0.2, options);
        return body;
    };
    const distance = (a, b) => Math.hypot(...a.position.map((n, i) => n - b.position[i]));

    const ball  = make([3, 10]);
    const joint = world.createJoint({ bodyA: top, bodyB: ball, anchor: [0, 10] });
    const rod   = make([-4, 10]);
    world.createJoint({ type: "distance", bodyA: top, bodyB: rod, anchorA: [0, 10], anchorB: [-4, 10] });
    const welded = make([1, 15]);
    world.createJoint({ type: "weld", bodyA: top, bodyB: welded, anchor: [1, 15] });
    const door = make([31, 10]);
    world.createJoint({ bodyA: top, bodyB: door, anchor: [30, 10], lowerAngle: -0.5, upperAngle: 0.5 });

    ok(joint instanceof Joint && joint.valid, "a Joint");
    run(world, 0.6);
    near(distance(top, ball), 3, 0.05, "the pendulum");
    ok(ball.position[1] < 9, "it swings");
    near(distance(top, rod), 4, 0.05, "the rod");
    near(welded.position[1], 15, 0.05, "the weld");
    run(world, 2);
    near(door.angle, -0.5, 0.03, "the limit of an angle");

    throws(() => { world.createJoint({ type: "weld", bodyA: top, bodyB: make([9, 9]), anchor: [9, 9] }).motorSpeed = 1; },
        "no motor");
    joint.destroy();
    joint.destroy();
    ok(!joint.valid, "destroyed");
    throws(() => joint.motorSpeed, "joint was destroyed");
    run(world, 1);
    ok(distance(top, ball) > 4, "it's free");

    const other = new World().createBody();
    throws(() => world.createJoint({ bodyA: top, bodyB: other, anchor: [0, 0] }), "two bodies of this world");
    throws(() => world.createJoint({ bodyA: top, bodyB: top, anchor: [0, 0] }), "two bodies of this world");
    throws(() => world.createJoint({ bodyA: top, bodyB: {}, anchor: [0, 0] }), "two bodies of this world");
    throws(() => world.createJoint({ bodyA: top, bodyB: ball }), "needs its anchor");
    throws(() => world.createJoint({ type: "prismatic", bodyA: top, bodyB: ball, anchor: [0, 0], axis: [0, 0] }), "axis");
    throws(() => world.createJoint({ type: "prismatic", bodyA: top, bodyB: ball, anchor: [0, 0],
        lowerTranslation: 2, upperTranslation: 1 }), "lower limit");
});

test("motors, of which the speed changes", () => {
    const world = new World();
    const fixed = world.createBody({ type: "static", position: [0, 10] });
    const make  = position => {
        const body = world.createBody({ position });
        body.addBox([0.3, 0.3]);
        return body;
    };
    const wheel = make([0, 10]);
    const motor = world.createJoint({ bodyA: fixed, bodyB: wheel, anchor: [0, 10], motorSpeed: 3, maxMotorTorque: 1e4 });
    run(world, 0.5);
    near(wheel.angularVelocity, 3, 0.05, "it turns");
    near(wheel.position[1], 10, 0.02, "in its place");
    motor.motorSpeed = -5;
    near(motor.motorSpeed, -5, 1e-6, "read again");
    run(world, 0.5);
    near(wheel.angularVelocity, -5, 0.05, "the other way");

    // A lift, up to its limit, then down. It sleeps at the top : the new speed wakes it up
    const cabin = make([5, 10]);
    const lift  = world.createJoint({ type: "prismatic", bodyA: fixed, bodyB: cabin, anchor: [5, 10], axis: [0, 1],
        motorSpeed: 2, maxMotorForce: 50, lowerTranslation: 0, upperTranslation: 3 });
    run(world, 1);
    near(cabin.position[1], 12, 0.1, "2 m in 1 s");
    run(world, 5);
    near(cabin.position[1], 13, 0.05, "the limit");
    near(cabin.position[0], 5, 0.02, "on its axis");
    near(cabin.angle, 0, 0.01, "without turning");
    ok(!cabin.awake, "asleep");
    lift.motorSpeed = -2;
    run(world, 0.5);
    near(cabin.position[1], 12, 0.1, "down");

    // A limit on one side only
    const free = make([9, 10]);
    world.createJoint({ type: "prismatic", bodyA: fixed, bodyB: free, anchor: [9, 10], axis: [0, 1], lowerTranslation: -2 });
    run(world, 3);
    near(free.position[1], 8, 0.05, "the only limit");
});

test("a car : wheel joints, on a ground that is a chain", () => {
    const world = new World();
    world.createBody({ type: "static" }).addChain(new Float32Array([200, 0, 100, 0, 0, 0, -20, 0]));
    const body = world.createBody({ position: [0, 1] });
    body.addBox([1.2, 0.3], { radius: 0.1 });
    const joints = [-0.8, 0.8].map(x => {
        const wheel = world.createBody({ position: [x, 0.6] });
        wheel.addCircle(0.4, { friction: 1.5 });
        return world.createJoint({ type: "wheel", bodyA: body, bodyB: wheel, anchor: [x, 0.6], hertz: 5, dampingRatio: 0.7,
            motorSpeed: 0, maxMotorTorque: 10, lowerTranslation: -0.25, upperTranslation: 0.25 });
    });
    run(world, 2);
    near(body.position[0], 0, 0.05, "it stands");
    joints.forEach(joint => { joint.motorSpeed = -20; });
    run(world, 4);
    ok(body.position[0] > 15, "to the right when the wheels turn clockwise : " + body.position[0]);
    near(body.linearVelocity[0], 8, 0.5, "the speed of the wheels : 20 rad/s, 0.4 m");
    near(body.angle, 0, 0.1, "on its wheels");
});

test("explode()", () => {
    const world = new World({ gravity: [0, 0] });
    const body  = world.createBody({ position: [2, 0] });
    body.addCircle(0.5);
    world.explode({ position: [0, 0], radius: 5, impulse: 10 });
    ok(body.linearVelocity[0] > 0.1, "pushed away");
});

test("wrong arguments throw", () => {
    const world = new World();
    const body  = world.createBody();
    throws(() => new World({ gravity: 10 }), "array of 2");
    throws(() => new World(3), "object");
    throws(() => world.createBody({ type: "ghost" }), "static, kinematic, dynamic");
    throws(() => world.createBody({ position: [0, NaN] }), "finite");
    throws(() => world.createBody({ position: [0] }), "finite");
    throws(() => world.createBody({ angle: Infinity }), "finite");
    throws(() => world.createBody({ linearDamping: -1 }), "negative");
    throws(() => body.addBox([1, 0]), "or more");
    throws(() => body.addBox([1, 0.5], { radius: 0.5 }), "or more");
    throws(() => body.addCircle(0), "or more");
    throws(() => body.addCircle(1, { friction: Infinity }), "finite");
    throws(() => body.addCapsule([0, 0], [0, 0], 1), "didn't take");
    throws(() => { body.position = "here"; }, "array of 2");
    throws(() => { body.angularVelocity = [1]; body.angularVelocity = "fast"; }, "finite");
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
    throws(() => body.addCircle(1, { get density() { body.destroy(); return 1; } }), "body was destroyed");
    throws(() => world.createBody({ get position() { world.destroy(); return [0, 0]; } }), "world was destroyed");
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
            world.createBody({ position: [(i * 7) % 20 - 10, 1 + i * 0.1] }).addBox([0.4, 0.4]);
        }
        run(world, 2);
        const out = new Float32Array(world.slotCount * 4);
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
        const body  = world.createBody({ position: [i, 0] });
        body.addCircle(1);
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
