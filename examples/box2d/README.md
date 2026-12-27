# Box2D in a native module

The module `box2d`: [Box2D](https://github.com/erincatto/box2d), the 2D physics engine of Erin Catto (C, MIT), as
classes for JavaScript. It's an example of a [native module](../../docs/guide/native/native-modules.md) that wraps a
whole library; to start with something smaller, see [`examples/native-module`](../native-module/README.md). In three
dimensions, see [`examples/box3d`](../box3d/README.md): the two work the same way.

```js
import { World } from "box2d";

const world = new World({ gravity: [0, -10] });

world.createBody({ type: "static", position: [0, -1] }).addBox([50, 1]);

const ball = world.createBody({ position: [0, 5] });
ball.addCircle(0.5, { restitution: 0.4, hitEvents: true });

world.onhit = ({ bodyA, bodyB, point, speed }) => console.log("hit at", speed, "m/s");
world.step(1 / 60);
ball.position;                                            // [0, 4.99...]
ball.angle;                                               // 0

const transforms = new Float32Array(world.slotCount * 4); // for many bodies: one call for all of them
world.readTransforms(transforms);                         // x, y, cosine and sine, at body.index * 4
```

Lengths are in meters, and y goes up: a canvas or the DOM needs a scale, and y turned over. Box2D works best with
things of 0.1 to 10 meters, so don't give it pixels.

## Build and run

From the root of the repository (CMake downloads Box2D, at a fixed commit):

```sh
cmake --preset release -DNIDIUM_MODULES=$PWD/examples/box2d
cmake --build --preset release

./bin/nidium.app/Contents/MacOS/nidium examples/box2d/index.nml   # the demo (bin/nidium on Linux)
./bin/nidium.app/Contents/MacOS/nidium examples/box2d/page.nml    # a page whose elements fall
./bin/nidium.app/Contents/MacOS/nidium examples/box2d/test.nml    # the tests
```

The module stays in the builds that follow, until `-DNIDIUM_MODULES=` empties the list. To have Box3D too:
`"-DNIDIUM_MODULES=$PWD/examples/box2d;$PWD/examples/box3d"`.

## The files

| | |
|---|---|
| `CMakeLists.txt` | gets Box2D, builds it, and gives it to `nidium_module()` |
| `box2d.cpp` | the module: `World`, `Body` and `Joint` |
| `box2d.d.ts` | all it has, with what it does, for TypeScript and editors |
| `test.nml`, `test.js` | the tests |
| `index.nml`, `demo.js` | the demo: a car to drive over hills, a bridge, a seesaw and crates, on a 2D canvas |
| `page.nml`, `page.js` | another demo: the elements of a page fall, and still work where they land |

## What isn't there

What Box2D has and the module doesn't: sensors, filters, the character mover, the other joints, recordings and
snapshots. `box2d.cpp` shows the way: read the options, check that the body or the world still exists, call Box2D.

## What it costs

5000 boxes that touch each other and never sleep, on a Mac with an M5 Max: a step takes 0.7 ms with one worker and
0.2 ms with 4, and `readTransforms()` 0.01 ms.
