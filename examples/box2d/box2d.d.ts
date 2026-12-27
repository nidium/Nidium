/** What the module "box2d" exports (box2d.cpp). Lengths are in meters, angles in radians, masses in kilograms; y goes
 *  up, and angles are counterclockwise. */
declare module "box2d" {
    /** [x, y]: an array, or a typed array */
    export type Vec2 = ArrayLike<number>;

    export interface WorldOptions {
        /** Default: [0, -10] */
        gravity?: Vec2;
        /** Threads that compute a step, from 1 to 32. Default: 1 */
        workers?: number;
        /** Bodies at rest aren't computed anymore, until something touches them. Default: true */
        sleep?: boolean;
        /** The speed from which `onhit` is called, in meters per second. Default: 1 */
        hitSpeed?: number;
    }

    export interface BodyOptions {
        /** "static" never moves, "kinematic" only moves with the velocity you give it. Default: "dynamic" */
        type?: "static" | "kinematic" | "dynamic";
        /** Default: [0, 0] */
        position?: Vec2;
        /** Default: 0 */
        angle?: number;
        linearVelocity?: Vec2;
        angularVelocity?: number;
        linearDamping?: number;
        angularDamping?: number;
        /** Default: 1 */
        gravityScale?: number;
        /** It never turns. Default: false */
        fixedRotation?: boolean;
        /** Something small and fast, which must not go through the others that move. Default: false */
        bullet?: boolean;
    }

    /** What the line of a shape is made of */
    export interface SurfaceOptions {
        /** Default: 0.6 */
        friction?: number;
        /** How much it bounces, from 0 to 1. Default: 0 */
        restitution?: number;
        rollingResistance?: number;
    }

    export interface ShapeOptions extends SurfaceOptions {
        /** In kilograms per square meter. Default: 1 */
        density?: number;
        /** What this shape hits is given to `onhit`. One of the two shapes is enough. Default: false */
        hitEvents?: boolean;
    }

    export interface JointOptions {
        /** "revolute": they turn around `anchor`; "wheel": bodyB turns around `anchor`, and moves along `axis` as a
         *  suspension does; "prismatic": bodyB only slides along `axis`; "weld": they hold together; "distance":
         *  `anchorA` and `anchorB` stay as far as they are. Default: "revolute" */
        type?: "revolute" | "wheel" | "prismatic" | "weld" | "distance";
        bodyA: Body;
        bodyB: Body;
        /** Where they're joined, in the world. All but "distance" */
        anchor?: Vec2;
        /** "distance": the place on each body, in the world */
        anchorA?: Vec2;
        anchorB?: Vec2;
        /** "wheel" and "prismatic": the direction, in the world. It turns with bodyA. Default: [0, 1] for a wheel, [1, 0]
         *  for a prismatic joint */
        axis?: Vec2;
        /** The two bodies still collide. Default: false */
        collideConnected?: boolean;
        /** All but "revolute": the frequency of a spring. Default: 0, which is rigid ("weld", "distance") or free
         *  ("wheel", "prismatic") */
        hertz?: number;
        dampingRatio?: number;
        /** "revolute", "wheel" and "prismatic": a motor, on when maxMotorTorque ("prismatic": maxMotorForce) is over 0.
         *  In radians per second, or in meters per second */
        motorSpeed?: number;
        maxMotorTorque?: number;
        maxMotorForce?: number;
        /** "revolute": from -PI to PI. Default: no limit */
        lowerAngle?: number;
        upperAngle?: number;
        /** "wheel" and "prismatic": how far it goes along the axis, from where it is now. Default: no limit.
         *  A motor hundreds of times stronger than what it moves goes a little over it */
        lowerTranslation?: number;
        upperTranslation?: number;
    }

    export interface Hit {
        bodyA: Body;
        bodyB: Body;
        point: number[];
        /** From bodyA to bodyB */
        normal: number[];
        /** In meters per second */
        speed: number;
    }

    export interface RayHit {
        body: Body;
        point: number[];
        normal: number[];
        /** How far on the translation, from 0 to 1 */
        fraction: number;
    }

    export class World {
        constructor(options?: WorldOptions);
        gravity: number[];
        /** Called after a step, for each hit of a shape with `hitEvents`. It can change the world */
        onhit: ((hit: Hit) => void) | null | undefined;
        readonly bodyCount: number;
        /** Bodies that aren't at rest */
        readonly awakeCount: number;
        /** Places in what readTransforms() writes: the most bodies there were at a time */
        readonly slotCount: number;
        /** How long the last step took, in milliseconds */
        readonly stepTime: number;

        createBody(options?: BodyOptions): Body;
        createJoint(options: JointOptions): Joint;
        /** Always give it the same time: 1/60 */
        step(seconds: number, subSteps?: number): void;
        /** Writes 4 numbers for each body, from `body.index * 4`: x, y, and the cosine and the sine of its angle, which is
         *  what a canvas or a CSS matrix() takes. Zeros where there's no body */
        readTransforms(out: Float32Array): void;
        /** The first thing between `origin` and `origin + translation` */
        castRay(origin: Vec2, translation: Vec2): RayHit | null;
        explode(options: { position?: Vec2; radius?: number; falloff?: number; impulse?: number }): void;
        /** Frees it now, rather than when it's collected. Its bodies can't be used anymore */
        destroy(): void;
    }

    /** Made by World.createBody() */
    export class Body {
        private constructor();
        position: number[];
        /** From -PI to PI */
        angle: number;
        linearVelocity: number[];
        angularVelocity: number;
        awake: boolean;
        readonly mass: number;
        /** Its place in readTransforms(). The one of a destroyed body is given to a next one */
        readonly index: number;
        /** False once it's destroyed, or its world */
        readonly valid: boolean;

        /** A box, by the half of its sides. `radius` rounds its corners, as border-radius does: it's smaller than the
         *  half of the sides. (The mass is the one with square corners) */
        addBox(half: Vec2, options?: ShapeOptions & { center?: Vec2; angle?: number; radius?: number }): void;
        addCircle(radius: number, options?: ShapeOptions & { center?: Vec2 }): void;
        /** `from` and `to` are the centers of the two ends, in the body */
        addCapsule(from: Vec2, to: Vec2, radius: number, options?: ShapeOptions): void;
        /** The convex hull of 3 to 8 points: x, y, x, y... */
        addPolygon(points: Float32Array, options?: ShapeOptions): void;
        /** A line for the ground, of a static body: x, y, x, y... It only stops what comes from its right, when one goes
         *  from the first point to the last: a ground is given from right to left, and a loop that things stay out of
         *  counterclockwise */
        addChain(points: Float32Array, options?: SurfaceOptions & { loop?: boolean }): void;
        /** At `point`, in the world, or at the center of the body */
        applyImpulse(impulse: Vec2, point?: Vec2): void;
        applyForce(force: Vec2, point?: Vec2): void;
        applyAngularImpulse(impulse: number): void;
        destroy(): void;
    }

    /** Made by World.createJoint(). It stays until it's destroyed, or one of its bodies */
    export class Joint {
        private constructor();
        /** "revolute", "wheel" and "prismatic", 0 for the others. Setting it wakes the bodies up */
        motorSpeed: number;
        readonly valid: boolean;
        destroy(): void;
    }
}
