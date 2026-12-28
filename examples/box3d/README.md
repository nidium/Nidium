# Box3D in a native module

The module `box3d`: [Box3D](https://github.com/erincatto/box3d), the 3D physics engine of Erin Catto (C, MIT), as
classes for JavaScript. It's an example of a [native module](../../docs/guide/native/native-modules.md) that wraps a
whole library; to start with something smaller, see [`examples/native-module`](../native-module/README.md). In two
dimensions, see [`examples/box2d`](../box2d/README.md).

```js
import { World } from "box3d";

const world = new World({ gravity: [0, -10, 0], workers: 4 });

world.createBody({ type: "static", position: [0, -1, 0] }).addBox([50, 1, 50]);

const ball = world.createBody({ position: [0, 5, 0] });
ball.addSphere(0.5, { density: 500, restitution: 0.4, hitEvents: true });

world.onhit = ({ bodyA, bodyB, point, speed }) => console.log("hit at", speed, "m/s");
world.step(1 / 60);
ball.position;                                            // [0, 4.99..., 0]

const transforms = new Float32Array(world.slotCount * 7); // for many bodies: one call for all of them
world.readTransforms(transforms);                         // x, y, z, and the quaternion, at body.index * 7
```

## Build and run

From the root of the repository (CMake downloads Box3D, at a fixed commit):

```sh
cmake --preset release -DNIDIUM_MODULES=$PWD/examples/box3d
cmake --build --preset release

./bin/nidium.app/Contents/MacOS/nidium examples/box3d/index.nml   # the demo (bin/nidium on Linux)
./bin/nidium.app/Contents/MacOS/nidium examples/box3d/canvases.nml   # canvases that fall
./bin/nidium.app/Contents/MacOS/nidium examples/box3d/test.nml    # the tests
```

The module stays in the builds that follow, until `-DNIDIUM_MODULES=` empties the list.

## As a shared library

To ship the module apart from nidium (macOS and Linux), once configured as above:

```sh
cmake --build --preset release --target nidium-module-box3d-shared    # examples/box3d/libbox3d.dylib (.so on Linux)
```

```js
import { World } from "./libbox3d.dylib";
```

It has to be built against the versions of nidium and V8 that run it.

## The files

| | |
|---|---|
| `CMakeLists.txt` | gets Box3D, builds it, and gives it to `nidium_module()` |
| `box3d.cpp` | the module: `World`, `Body` and `Joint` |
| `box3d.d.ts` | all it has, with what it does, for TypeScript and editors |
| `test.nml`, `test.js` | the tests |
| `index.nml`, `demo.js` | the demo: a tower, a pyramid, a wrecking ball |
| `canvases.nml`, `canvases.js` | another demo: 2D canvases that fall on each other |
| `renderer.js` | how the first demo is drawn: WebGL 1 without extensions, so the same on every platform |

## What isn't there

What Box3D has and the module doesn't: meshes and height fields, sensors, filters, the character mover, the other
joints, recordings. `box3d.cpp` shows the way: read the options, check that the body or the world still exists, call
Box3D.

## What it costs

5000 boxes that touch each other and never sleep, on a Mac with an M5 Max: a step takes 1.7 ms with one worker and
0.5 ms with 4, and `readTransforms()` 0.02 ms.

Tried on 2026-12-27 on macOS, Linux and iOS. Not on Windows.
