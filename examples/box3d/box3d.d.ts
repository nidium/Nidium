/** What the module "box3d" exports (box3d.cpp). Lengths are in meters, angles in radians, masses in kilograms. */
declare module "box3d" {
    /** [x, y, z]: an array, or a typed array */
    export type Vec3 = ArrayLike<number>;
    /** A rotation: the quaternion [x, y, z, w]. It doesn't have to be normalized */
    export type Quat = ArrayLike<number>;

    export interface WorldOptions {
        /** Default: [0, -10, 0] */
        gravity?: Vec3;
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
        /** Default: [0, 0, 0] */
        position?: Vec3;
        /** Default: [0, 0, 0, 1] */
        rotation?: Quat;
        linearVelocity?: Vec3;
        angularVelocity?: Vec3;
        linearDamping?: number;
        angularDamping?: number;
        /** Default: 1 */
        gravityScale?: number;
        /** It never turns. Default: false */
        fixedRotation?: boolean;
        /** Something small and fast, which must not go through the others that move. Default: false */
        bullet?: boolean;
    }

    export interface ShapeOptions {
        /** In kilograms per cubic meter. Default: 1000 */
        density?: number;
        /** Default: 0.6 */
        friction?: number;
        /** How much it bounces, from 0 to 1. Default: 0 */
        restitution?: number;
        rollingResistance?: number;
        /** What this shape hits is given to `onhit`. One of the two shapes is enough. Default: false */
        hitEvents?: boolean;
    }

    export interface JointOptions {
        /** "spherical": they turn around `anchor`; "revolute": around `axis` only; "weld": they hold together;
         *  "distance": `anchorA` and `anchorB` stay as far as they are; "planar": bodyB stays in the plane it's in, and only turns in it. Two
         *  bodies that are joined don't collide: for a 2D world, bodyA is a static body without a shape.
         *  Default: "spherical" */
        type?: "spherical" | "revolute" | "weld" | "distance" | "planar";
        bodyA: Body;
        bodyB: Body;
        /** Where they're joined, in the world. All but "distance" and "planar" */
        anchor?: Vec3;
        /** "distance": the place on each body, in the world */
        anchorA?: Vec3;
        anchorB?: Vec3;
        /** "revolute": the axis, "planar": the normal of the plane, in the world. Default: [0, 0, 1] */
        axis?: Vec3;
        /** The two bodies still collide. Default: false */
        collideConnected?: boolean;
        /** "weld" and "distance": the frequency of a spring. Default: 0, which is rigid */
        hertz?: number;
        dampingRatio?: number;
        /** "revolute": a motor, on when maxMotorTorque is over 0 */
        motorSpeed?: number;
        maxMotorTorque?: number;
        /** "revolute": from -PI to PI. Default: no limit */
        lowerAngle?: number;
        upperAngle?: number;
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
        /** Writes 7 numbers for each body, from `body.index * 7`: x, y, z and the quaternion x, y, z, w. Zeros where
         *  there's no body */
        readTransforms(out: Float32Array): void;
        /** The first thing between `origin` and `origin + translation` */
        castRay(origin: Vec3, translation: Vec3): RayHit | null;
        explode(options: { position?: Vec3; radius?: number; falloff?: number; impulse?: number }): void;
        /** Frees it now, rather than when it's collected. Its bodies can't be used anymore */
        destroy(): void;
    }

    /** Made by World.createBody() */
    export class Body {
        private constructor();
        position: number[];
        rotation: number[];
        linearVelocity: number[];
        angularVelocity: number[];
        awake: boolean;
        readonly mass: number;
        /** Its place in readTransforms(). The one of a destroyed body is given to a next one */
        readonly index: number;
        /** False once it's destroyed, or its world */
        readonly valid: boolean;

        /** A box, by the half of its sides */
        addBox(half: Vec3, options?: ShapeOptions): void;
        addSphere(radius: number, options?: ShapeOptions): void;
        /** `from` and `to` are the centers of the two ends, in the body */
        addCapsule(from: Vec3, to: Vec3, radius: number, options?: ShapeOptions): void;
        /** The convex hull of points: x, y, z, x, y, z... */
        addHull(points: Float32Array, options?: ShapeOptions): void;
        /** At `point`, in the world, or at the center of the body */
        applyImpulse(impulse: Vec3, point?: Vec3): void;
        applyForce(force: Vec3, point?: Vec3): void;
        applyAngularImpulse(impulse: Vec3): void;
        destroy(): void;
    }

    /** Made by World.createJoint(). It stays until it's destroyed, or one of its bodies */
    export class Joint {
        private constructor();
        readonly valid: boolean;
        destroy(): void;
    }
}
