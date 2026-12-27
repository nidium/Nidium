/*
    The module "box3d" : the 3D physics engine Box3D (https://github.com/erincatto/box3d) for JavaScript.

        import { World } from "box3d";

        const world = new World({ gravity: [0, -10, 0] });
        const ball = world.createBody({ type: "dynamic", position: [0, 5, 0] });

        ball.addSphere(0.5);
        world.step(1 / 60);

    box3d.d.ts says all there is. Three classes, World, Body and Joint : each is a C++ object and its JS one
    (ClassMapper). What such a module has to care about, and where it does here :

    - Who keeps what alive. Box3D gives ids, not pointers, and says whether a body or a joint still exists. A
      world is only destroyed once : what is left of its bodies asks WorldState, that they share.
    - What JavaScript can do while it's called : a getter of an option, or onhit, can destroy the world. So the
      arguments are all read first, then the ids are checked, then Box3D is called.
    - What it costs. An object per number would be too much for thousands of bodies at each frame :
      readTransforms() writes them all in a Float32Array.
    - Its names. The modules of an application are linked into the same executable, where two classes named
      JSWorld would be one : all is in a namespace without a name.
*/
#include "Binding/NativeModule.h"
#include "Binding/JSUtils.h"

#include <cmath>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include <box3d/box3d.h>

using namespace Nidium::Binding;

namespace {

/* {{{ What is read from JavaScript, and given to it. The ones that return false threw */

bool ReadNumber(v8::Isolate *cx, v8::Local<v8::Value> value, const char *what, float *out)
{
    double number;

    if (!JSUtils::ToNumber(cx, value, &number)) {
        return false;
    }

    /* A NaN would spread to all that touches this body */
    if (!std::isfinite(number) || std::fabs(number) > 1e9) {
        return JSUtils::ReportError(cx, "%s isn't a finite number", what);
    }

    *out = static_cast<float>(number);

    return true;
}

/* |count| numbers of an array, or of a typed array */
bool ReadNumbers(v8::Isolate *cx, v8::Local<v8::Value> value, const char *what, float *out, uint32_t count)
{
    if (value.IsEmpty() || !value->IsObject()) {
        return JSUtils::ReportError(cx, "%s has to be an array of %u numbers", what, count);
    }

    for (uint32_t i = 0; i < count; i++) {
        v8::Local<v8::Value> item;

        if (!JSUtils::GetElement(cx, value.As<v8::Object>(), i, &item) || !ReadNumber(cx, item, what, &out[i])) {
            return false;
        }
    }

    return true;
}

/* [x, y, z] */
bool ReadVec3(v8::Isolate *cx, v8::Local<v8::Value> value, const char *what, b3Vec3 *out)
{
    float v[3];

    if (!ReadNumbers(cx, value, what, v, 3)) {
        return false;
    }

    *out = { v[0], v[1], v[2] };

    return true;
}

/* [x, y, z, w], which doesn't have to be normalized */
bool ReadQuat(v8::Isolate *cx, v8::Local<v8::Value> value, const char *what, b3Quat *out)
{
    float q[4];

    if (!ReadNumbers(cx, value, what, q, 4)) {
        return false;
    }

    *out = b3NormalizeQuat({ { q[0], q[1], q[2] }, q[3] });

    return true;
}

v8::Local<v8::Array> NewNumbers(v8::Isolate *cx, std::initializer_list<float> numbers)
{
    std::vector<v8::Local<v8::Value>> values;

    for (float number : numbers) {
        values.push_back(v8::Number::New(cx, number));
    }

    return v8::Array::New(cx, values.data(), values.size());
}

v8::Local<v8::Array> NewVec3(v8::Isolate *cx, b3Vec3 v)
{
    return NewNumbers(cx, { v.x, v.y, v.z });
}

/*
    An object of options : { friction: 0.5 }. Each function leaves |out| as it is when the option isn't there,
    and nothing more is read once one of them threw : ok() tells.
*/
class Options
{
public:
    Options(v8::Isolate *cx, v8::Local<v8::Value> value) : m_Cx(cx)
    {
        if (value.IsEmpty() || value->IsNullOrUndefined()) {
            return;
        }

        if (!value->IsObject()) {
            m_Ok = JSUtils::ReportError(cx, "The options have to be an object");
            return;
        }

        m_Obj = value.As<v8::Object>();
    }

    bool ok() const
    {
        return m_Ok;
    }

    bool get(const char *name, v8::Local<v8::Value> *out)
    {
        if (!m_Ok || m_Obj.IsEmpty()) {
            return false;
        }

        m_Ok = JSUtils::GetProperty(m_Cx, m_Obj, name, out);

        return m_Ok && !(*out)->IsUndefined();
    }

    Options &number(const char *name, float *out)
    {
        v8::Local<v8::Value> value;

        if (this->get(name, &value)) {
            m_Ok = ReadNumber(m_Cx, value, name, out);
        }

        return *this;
    }

    /* A number that makes no sense under 0 */
    Options &positive(const char *name, float *out)
    {
        this->number(name, out);

        if (m_Ok && *out < 0) {
            m_Ok = JSUtils::ReportError(m_Cx, "%s can't be negative", name);
        }

        return *this;
    }

    Options &boolean(const char *name, bool *out)
    {
        v8::Local<v8::Value> value;

        if (this->get(name, &value)) {
            *out = JSUtils::ToBoolean(m_Cx, value);
        }

        return *this;
    }

    Options &vec3(const char *name, b3Vec3 *out, bool *found = nullptr)
    {
        v8::Local<v8::Value> value;

        if (this->get(name, &value)) {
            m_Ok = ReadVec3(m_Cx, value, name, out);

            if (found) {
                *found = true;
            }
        }

        return *this;
    }

    Options &quat(const char *name, b3Quat *out)
    {
        v8::Local<v8::Value> value;

        if (this->get(name, &value)) {
            m_Ok = ReadQuat(m_Cx, value, name, out);
        }

        return *this;
    }

    /* One of |names|, whose index is given */
    Options &oneOf(const char *name, std::initializer_list<const char *> names, int *out)
    {
        v8::Local<v8::Value> value;

        if (!this->get(name, &value)) {
            return *this;
        }

        v8::Local<v8::String> str = JSUtils::ToString(m_Cx, value);

        if (str.IsEmpty()) {
            m_Ok = false;
            return *this;
        }

        JSAutoByteString text(m_Cx, str);
        std::string all;
        int index = 0;

        for (const char *one : names) {
            if (text.ptr() && strcmp(text.ptr(), one) == 0) {
                *out = index;
                return *this;
            }

            all += std::string(all.empty() ? "" : ", ") + one;
            index++;
        }

        m_Ok = JSUtils::ReportError(m_Cx, "%s is one of : %s", name, all.c_str());

        return *this;
    }

private:
    v8::Isolate *m_Cx;
    v8::Local<v8::Object> m_Obj;
    bool m_Ok = true;
};

const std::initializer_list<const char *> kBodyTypes = { "static", "kinematic", "dynamic" };
static_assert(b3_staticBody == 0 && b3_kinematicBody == 1 && b3_dynamicBody == 2, "The order of kBodyTypes");

/* The worlds are in a table of the process, that nothing protects : a Thread of nidium can make one too */
std::mutex g_Worlds;

/* A world, for as long as something can ask about it */
struct WorldState
{
    b3WorldId id = b3_nullWorldId;

    bool alive() const
    {
        return B3_IS_NON_NULL(id);
    }

    void destroy()
    {
        if (this->alive()) {
            std::lock_guard<std::mutex> lock(g_Worlds);

            b3DestroyWorld(id);
            id = b3_nullWorldId;
        }
    }

    ~WorldState()
    {
        this->destroy();
    }
};
/* }}} */

/* {{{ Classes */
class JSWorld;

class JSBody : public ClassMapper<JSBody>
{
public:
    JSBody(std::shared_ptr<WorldState> state, b3BodyId id, uint32_t index)
        : m_State(std::move(state)), m_Id(id), m_Index(index)
    {
    }

    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    /* The world, for a script that only kept a body of it */
    void jsTrace(JSTracer *trc) override
    {
        m_World.trace(trc);
    }

    bool isValid() const
    {
        return m_State->alive() && b3Body_IsValid(m_Id);
    }

    /* Before Box3D is called : an id that isn't valid anymore would end the process */
    bool check(v8::Isolate *cx) const
    {
        return this->isValid() || JSUtils::ReportError(cx, "This body was destroyed");
    }

    b3BodyId id() const
    {
        return m_Id;
    }

    const WorldState *state() const
    {
        return m_State.get();
    }

    JSHeap<v8::Object> m_World;

protected:
    NIDIUM_DECL_JSCALL(addBox);
    NIDIUM_DECL_JSCALL(addSphere);
    NIDIUM_DECL_JSCALL(addCapsule);
    NIDIUM_DECL_JSCALL(addHull);
    NIDIUM_DECL_JSCALL(applyImpulse);
    NIDIUM_DECL_JSCALL(applyForce);
    NIDIUM_DECL_JSCALL(applyAngularImpulse);
    NIDIUM_DECL_JSCALL(destroy);

    NIDIUM_DECL_JSGETTERSETTER(position);
    NIDIUM_DECL_JSGETTERSETTER(rotation);
    NIDIUM_DECL_JSGETTERSETTER(linearVelocity);
    NIDIUM_DECL_JSGETTERSETTER(angularVelocity);
    NIDIUM_DECL_JSGETTERSETTER(awake);
    NIDIUM_DECL_JSGETTER(mass);
    NIDIUM_DECL_JSGETTER(index);
    NIDIUM_DECL_JSGETTER(valid);

private:
    /* What the four add*() have at their end */
    bool added(v8::Isolate *cx, b3ShapeId shape);

    std::shared_ptr<WorldState> m_State;
    b3BodyId m_Id;
    uint32_t m_Index;
};

class JSJoint : public ClassMapper<JSJoint>
{
public:
    JSJoint(std::shared_ptr<WorldState> state, b3JointId id) : m_State(std::move(state)), m_Id(id)
    {
    }

    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    bool isValid() const
    {
        return m_State->alive() && b3Joint_IsValid(m_Id);
    }

protected:
    NIDIUM_DECL_JSCALL(destroy);
    NIDIUM_DECL_JSGETTER(valid);

private:
    std::shared_ptr<WorldState> m_State;
    b3JointId m_Id;
};

class JSWorld : public ClassMapper<JSWorld>
{
public:
    explicit JSWorld(b3WorldId id) : m_State(std::make_shared<WorldState>())
    {
        m_State->id = id;
    }

    /*
        The world goes with its JS object, whatever is left of the bodies : destroying it is plain C, which a
        destructor can call (no JS, and no other native object, which may be deleted already)
    */
    ~JSWorld()
    {
        m_State->destroy();
    }

    static JSWorld *Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);
    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    /* The bodies : a script that kept none of them still finds them, in onhit or castRay() */
    void jsTrace(JSTracer *trc) override
    {
        for (Slot &slot : m_Slots) {
            slot.body.trace(trc);
        }
    }

    bool check(v8::Isolate *cx) const
    {
        return m_State->alive() || JSUtils::ReportError(cx, "This world was destroyed");
    }

    /* The body at |index| was destroyed : its place is for the next one */
    void release(uint32_t index)
    {
        m_Slots[index].id = b3_nullBodyId;
        m_Slots[index].body.reset();
        m_Free.push_back(index);
    }

protected:
    NIDIUM_DECL_JSCALL(createBody);
    NIDIUM_DECL_JSCALL(createJoint);
    NIDIUM_DECL_JSCALL(step);
    NIDIUM_DECL_JSCALL(readTransforms);
    NIDIUM_DECL_JSCALL(castRay);
    NIDIUM_DECL_JSCALL(explode);
    NIDIUM_DECL_JSCALL(destroy);

    NIDIUM_DECL_JSGETTERSETTER(gravity);
    NIDIUM_DECL_JSGETTER(bodyCount);
    NIDIUM_DECL_JSGETTER(awakeCount);
    NIDIUM_DECL_JSGETTER(slotCount);
    NIDIUM_DECL_JSGETTER(stepTime);

private:
    struct Slot
    {
        b3BodyId id = b3_nullBodyId;
        JSHeap<v8::Object> body;
    };

    /* The JS object of a body, empty when it doesn't exist anymore */
    v8::Local<v8::Object> bodyOf(v8::Isolate *cx, b3BodyId id);
    /* Calls onhit for each hit of the last step. false when it threw */
    bool tellHits(v8::Isolate *cx);

    std::shared_ptr<WorldState> m_State;
    /* A deque : its elements don't move when it grows, which references that are traced had better not */
    std::deque<Slot> m_Slots;
    std::vector<uint32_t> m_Free;
};
/* }}} */

/* {{{ Body */

/* The options of a shape */
bool ReadShape(v8::Isolate *cx, v8::Local<v8::Value> value, b3ShapeDef *def)
{
    Options options(cx, value);

    /* What hits and how hard is only known for the shapes that ask */
    return options.positive("density", &def->density)
        .positive("friction", &def->baseMaterial.friction)
        .positive("restitution", &def->baseMaterial.restitution)
        .positive("rollingResistance", &def->baseMaterial.rollingResistance)
        .boolean("hitEvents", &def->enableHitEvents)
        .ok();
}

/* A length : Box3D has no shape thinner than its tolerance */
bool ReadSize(v8::Isolate *cx, v8::Local<v8::Value> value, const char *what, float *out)
{
    if (!ReadNumber(cx, value, what, out)) {
        return false;
    }

    return *out >= B3_LINEAR_SLOP || JSUtils::ReportError(cx, "%s has to be %g or more", what, B3_LINEAR_SLOP);
}

bool JSBody::added(v8::Isolate *cx, b3ShapeId shape)
{
    return b3Shape_IsValid(shape) || JSUtils::ReportError(cx, "Box3D didn't take this shape");
}

/* addBox([x, y, z], options) : the half of each side */
bool JSBody::JS_addBox(v8::Isolate *cx, JSCallArgs &args)
{
    b3Vec3 half;
    b3ShapeDef def = b3DefaultShapeDef();

    if (!ReadVec3(cx, args.get(0), "The size of a box", &half) || !ReadShape(cx, args.get(1), &def)) {
        return false;
    }

    if (half.x < B3_LINEAR_SLOP || half.y < B3_LINEAR_SLOP || half.z < B3_LINEAR_SLOP) {
        return JSUtils::ReportError(cx, "The size of a box has to be %g or more", B3_LINEAR_SLOP);
    }

    if (!this->check(cx)) {
        return false;
    }

    b3BoxHull box = b3MakeBoxHull(half.x, half.y, half.z);

    return this->added(cx, b3CreateHullShape(m_Id, &def, &box.base));
}

/* addSphere(radius, options) */
bool JSBody::JS_addSphere(v8::Isolate *cx, JSCallArgs &args)
{
    b3Sphere sphere = {};
    b3ShapeDef def  = b3DefaultShapeDef();

    if (!ReadSize(cx, args.get(0), "The radius", &sphere.radius) || !ReadShape(cx, args.get(1), &def)
        || !this->check(cx)) {
        return false;
    }

    return this->added(cx, b3CreateSphereShape(m_Id, &def, &sphere));
}

/* addCapsule(from, to, radius, options) */
bool JSBody::JS_addCapsule(v8::Isolate *cx, JSCallArgs &args)
{
    b3Capsule capsule = {};
    b3ShapeDef def    = b3DefaultShapeDef();

    if (!ReadVec3(cx, args.get(0), "The first end", &capsule.center1)
        || !ReadVec3(cx, args.get(1), "The second end", &capsule.center2)
        || !ReadSize(cx, args.get(2), "The radius", &capsule.radius) || !ReadShape(cx, args.get(3), &def)
        || !this->check(cx)) {
        return false;
    }

    return this->added(cx, b3CreateCapsuleShape(m_Id, &def, &capsule));
}

/* addHull(points, options) : the convex hull of the points of a Float32Array, x, y, z, x, y, z... */
bool JSBody::JS_addHull(v8::Isolate *cx, JSCallArgs &args)
{
    b3ShapeDef def = b3DefaultShapeDef();
    std::vector<b3Vec3> points;
    bool finite = true;

    if (!ReadShape(cx, args.get(1), &def)) {
        return false;
    }

    if (!JSUtils::WithTypedArray<float>(cx, args.get(0), [&](float *data, size_t length) {
            for (size_t i = 0; i + 2 < length; i += 3) {
                points.push_back({ data[i], data[i + 1], data[i + 2] });
                finite = finite && b3IsValidVec3(points.back());
            }
        })
        || !this->check(cx)) {
        return false;
    }

    if (!finite || points.size() > 65536) {
        return JSUtils::ReportError(cx, "The points have to be finite numbers, 65536 points at most");
    }

    b3HullData *hull = b3CreateHull(points.data(), static_cast<int>(points.size()), B3_MAX_HULL_VERTICES);

    if (!hull) {
        return JSUtils::ReportError(cx, "These points have no convex hull (4 at least, not in a plane)");
    }

    /* The world has a copy */
    b3ShapeId shape = b3CreateHullShape(m_Id, &def, hull);

    b3DestroyHull(hull);

    return this->added(cx, shape);
}

/* applyImpulse(impulse, point) : at the center of the body without |point|, which is in the world */
bool JSBody::JS_applyImpulse(v8::Isolate *cx, JSCallArgs &args)
{
    b3Vec3 impulse, point;
    bool centered = args.get(1)->IsUndefined();

    if (!ReadVec3(cx, args.get(0), "The impulse", &impulse)
        || (!centered && !ReadVec3(cx, args.get(1), "The point", &point)) || !this->check(cx)) {
        return false;
    }

    if (centered) {
        b3Body_ApplyLinearImpulseToCenter(m_Id, impulse, true);
    } else {
        b3Body_ApplyLinearImpulse(m_Id, impulse, point, true);
    }

    return true;
}

/* applyForce(force, point) : for the next step */
bool JSBody::JS_applyForce(v8::Isolate *cx, JSCallArgs &args)
{
    b3Vec3 force, point;
    bool centered = args.get(1)->IsUndefined();

    if (!ReadVec3(cx, args.get(0), "The force", &force)
        || (!centered && !ReadVec3(cx, args.get(1), "The point", &point)) || !this->check(cx)) {
        return false;
    }

    if (centered) {
        b3Body_ApplyForceToCenter(m_Id, force, true);
    } else {
        b3Body_ApplyForce(m_Id, force, point, true);
    }

    return true;
}

bool JSBody::JS_applyAngularImpulse(v8::Isolate *cx, JSCallArgs &args)
{
    b3Vec3 impulse;

    if (!ReadVec3(cx, args.get(0), "The impulse", &impulse) || !this->check(cx)) {
        return false;
    }

    b3Body_ApplyAngularImpulse(m_Id, impulse, true);

    return true;
}

/* destroy() : with its shapes and its joints. Nothing when it's already done */
bool JSBody::JS_destroy(v8::Isolate *cx, JSCallArgs &args)
{
    if (!this->isValid()) {
        return true;
    }

    b3DestroyBody(m_Id);

    if (JSWorld *world = JSWorld::GetInstance(m_World, cx)) {
        world->release(m_Index);
    }

    return true;
}

bool JSBody::JSGetter_position(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    rval.setObject(NewVec3(cx, b3Body_GetPosition(m_Id)));

    return true;
}

bool JSBody::JSSetter_position(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    b3Vec3 position;

    if (!ReadVec3(cx, value, "position", &position) || !this->check(cx)) {
        return false;
    }

    b3Body_SetTransform(m_Id, position, b3Body_GetRotation(m_Id));

    return true;
}

bool JSBody::JSGetter_rotation(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    b3Quat q = b3Body_GetRotation(m_Id);

    rval.setObject(NewNumbers(cx, { q.v.x, q.v.y, q.v.z, q.s }));

    return true;
}

bool JSBody::JSSetter_rotation(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    b3Quat rotation;

    if (!ReadQuat(cx, value, "rotation", &rotation) || !this->check(cx)) {
        return false;
    }

    b3Body_SetTransform(m_Id, b3Body_GetPosition(m_Id), rotation);

    return true;
}

bool JSBody::JSGetter_linearVelocity(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    rval.setObject(NewVec3(cx, b3Body_GetLinearVelocity(m_Id)));

    return true;
}

bool JSBody::JSSetter_linearVelocity(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    b3Vec3 velocity;

    if (!ReadVec3(cx, value, "linearVelocity", &velocity) || !this->check(cx)) {
        return false;
    }

    b3Body_SetLinearVelocity(m_Id, velocity);

    return true;
}

bool JSBody::JSGetter_angularVelocity(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    rval.setObject(NewVec3(cx, b3Body_GetAngularVelocity(m_Id)));

    return true;
}

bool JSBody::JSSetter_angularVelocity(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    b3Vec3 velocity;

    if (!ReadVec3(cx, value, "angularVelocity", &velocity) || !this->check(cx)) {
        return false;
    }

    b3Body_SetAngularVelocity(m_Id, velocity);

    return true;
}

bool JSBody::JSGetter_awake(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    rval.setBoolean(b3Body_IsAwake(m_Id));

    return true;
}

bool JSBody::JSSetter_awake(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    if (!this->check(cx)) {
        return false;
    }

    b3Body_SetAwake(m_Id, JSUtils::ToBoolean(cx, value));

    return true;
}

bool JSBody::JSGetter_mass(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    rval.setNumber(static_cast<double>(b3Body_GetMass(m_Id)));

    return true;
}

bool JSBody::JSGetter_index(v8::Isolate *cx, JSRval rval)
{
    rval.setNumber(m_Index);

    return true;
}

bool JSBody::JSGetter_valid(v8::Isolate *cx, JSRval rval)
{
    rval.setBoolean(this->isValid());

    return true;
}
/* }}} */

/* {{{ Joint */

/* destroy() : nothing when it's already done, by the end of one of its bodies for example */
bool JSJoint::JS_destroy(v8::Isolate *cx, JSCallArgs &args)
{
    if (this->isValid()) {
        b3DestroyJoint(m_Id, true);
    }

    return true;
}

bool JSJoint::JSGetter_valid(v8::Isolate *cx, JSRval rval)
{
    rval.setBoolean(this->isValid());

    return true;
}
/* }}} */

/* {{{ World */

/* new World({ gravity, workers, sleep, hitSpeed }) */
JSWorld *JSWorld::Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj)
{
    b3WorldDef def = b3DefaultWorldDef();
    float workers  = 1;
    Options options(cx, args.get(0));

    if (!options.vec3("gravity", &def.gravity)
             .number("workers", &workers)
             .boolean("sleep", &def.enableSleep)
             .positive("hitSpeed", &def.hitEventThreshold)
             .ok()) {
        return nullptr;
    }

    /* The threads are the ones of Box3D, which never call the module : nothing here is called from another thread */
    def.workerCount = static_cast<uint32_t>(std::fmin(std::fmax(workers, 1), B3_MAX_WORKERS));

    auto create = [&def]() {
        std::lock_guard<std::mutex> lock(g_Worlds);
        return b3CreateWorld(&def);
    };
    b3WorldId id = create();

    if (B3_IS_NULL(id)) {
        /* Box3D has a place for B3_MAX_WORLDS of them : the ones nobody uses anymore may be waiting for the GC */
        cx->LowMemoryNotification();
        id = create();
    }

    if (B3_IS_NULL(id)) {
        JSUtils::ReportError(cx, "There can't be more than %d worlds at a time", B3_MAX_WORLDS);
        return nullptr;
    }

    return new JSWorld(id);
}

/* createBody({ type, position, rotation, linearVelocity, angularVelocity, ... }) : a body without any shape */
bool JSWorld::JS_createBody(v8::Isolate *cx, JSCallArgs &args)
{
    b3BodyDef def = b3DefaultBodyDef();
    int type      = b3_dynamicBody;
    Options options(cx, args.get(0));

    if (!options.oneOf("type", kBodyTypes, &type)
             .vec3("position", &def.position)
             .quat("rotation", &def.rotation)
             .vec3("linearVelocity", &def.linearVelocity)
             .vec3("angularVelocity", &def.angularVelocity)
             .positive("linearDamping", &def.linearDamping)
             .positive("angularDamping", &def.angularDamping)
             .number("gravityScale", &def.gravityScale)
             .boolean("fixedRotation", &def.fixedRotation)
             .boolean("bullet", &def.isBullet)
             .ok()
        || !this->check(cx)) {
        return false;
    }

    uint32_t index = m_Free.empty() ? static_cast<uint32_t>(m_Slots.size()) : m_Free.back();

    def.type = static_cast<b3BodyType>(type);
    /* What bodyOf() finds it with. Not 0, which is a body without data */
    def.userData = reinterpret_cast<void *>(static_cast<uintptr_t>(index) + 1);

    b3BodyId id = b3CreateBody(m_State->id, &def);

    if (B3_IS_NULL(id)) {
        return JSUtils::ReportError(cx, "Box3D didn't take this body");
    }

    JSBody *body              = new JSBody(m_State, id, index);
    v8::Local<v8::Object> obj = JSBody::CreateObject(cx, body);

    if (obj.IsEmpty()) {
        delete body;
        b3DestroyBody(id);

        return false;
    }

    body->m_World = static_cast<v8::Local<v8::Object>>(m_Instance);

    if (m_Free.empty()) {
        m_Slots.emplace_back();
    } else {
        m_Free.pop_back();
    }

    m_Slots[index].id   = id;
    m_Slots[index].body = obj;

    args.rval().setObject(obj);

    return true;
}

/*
    createJoint({ type, bodyA, bodyB, ... })

    "spherical"  they turn around |anchor|
    "revolute"   the same, around |axis| only : a hinge, a wheel (motorSpeed, maxMotorTorque, lowerAngle, upperAngle)
    "weld"       they hold together at |anchor| (hertz and dampingRatio make it soft)
    "distance"   |anchorA| and |anchorB| stay as far as they are (hertz and dampingRatio make it a spring)
    "planar"     bodyB stays in the plane it's in, whose normal is |axis|, and only turns in it : a 2D world

    The anchors are in the world, where the bodies are now.
*/
bool JSWorld::JS_createJoint(v8::Isolate *cx, JSCallArgs &args)
{
    enum { kSpherical, kRevolute, kWeld, kDistance, kPlanar };

    int type = kSpherical;
    v8::Local<v8::Value> bodies[2];
    b3Vec3 anchor = b3Vec3_zero, anchorA, anchorB, axis = { 0, 0, 1 };
    bool hasA = false, hasB = false, hasAnchor = false, collide = false;
    float hertz = 0, damping = 0, motorSpeed = 0, motorTorque = 0;
    float lower = -B3_PI, upper = B3_PI;
    Options options(cx, args.get(0));

    options.oneOf("type", { "spherical", "revolute", "weld", "distance", "planar" }, &type)
        .vec3("anchor", &anchor, &hasAnchor)
        .vec3("anchorA", &anchorA, &hasA)
        .vec3("anchorB", &anchorB, &hasB)
        .vec3("axis", &axis)
        .boolean("collideConnected", &collide)
        .positive("hertz", &hertz)
        .positive("dampingRatio", &damping)
        .number("motorSpeed", &motorSpeed)
        .positive("maxMotorTorque", &motorTorque)
        .number("lowerAngle", &lower)
        .number("upperAngle", &upper);

    options.get("bodyA", &bodies[0]);
    options.get("bodyB", &bodies[1]);

    if (!options.ok() || !this->check(cx)) {
        return false;
    }

    JSBody *a = JSBody::GetInstance(bodies[0], cx), *b = JSBody::GetInstance(bodies[1], cx);

    if (!a || !b || a == b || a->state() != m_State.get() || b->state() != m_State.get()) {
        return JSUtils::ReportError(cx, "bodyA and bodyB have to be two bodies of this world");
    }

    if (!a->check(cx) || !b->check(cx)) {
        return false;
    }

    if (type == kPlanar) {
        anchor    = b3Body_GetPosition(b->id());
        hasAnchor = true;
    }

    if (type == kDistance ? !(hasA && hasB) : !hasAnchor) {
        return JSUtils::ReportError(cx, type == kDistance ? "A distance joint needs anchorA and anchorB"
                                                          : "A joint needs its anchor");
    }

    if (type != kDistance) {
        anchorA = anchorB = anchor;
    }

    if (b3Length(axis) < 1e-6f || lower > upper || lower < -B3_PI || upper > B3_PI) {
        return JSUtils::ReportError(cx, "axis can't be 0, and lowerAngle and upperAngle are from -PI to PI");
    }

    /* The same place in each body. A hinge turns around the z of its frames */
    b3Quat turned = b3ComputeQuatBetweenUnitVectors({ 0, 0, 1 }, b3Normalize(axis));
    auto place    = [&](b3JointDef &base) {
        b3WorldTransform ta = b3Body_GetTransform(a->id()), tb = b3Body_GetTransform(b->id());

        base.bodyIdA          = a->id();
        base.bodyIdB          = b->id();
        base.localFrameA      = { b3InvTransformWorldPoint(ta, anchorA), b3InvMulQuat(ta.q, turned) };
        base.localFrameB      = { b3InvTransformWorldPoint(tb, anchorB), b3InvMulQuat(tb.q, turned) };
        base.collideConnected = collide;
    };

    b3JointId id = b3_nullJointId;

    switch (type) {
        case kSpherical: {
            b3SphericalJointDef def = b3DefaultSphericalJointDef();

            place(def.base);
            id = b3CreateSphericalJoint(m_State->id, &def);
            break;
        }
        case kRevolute: {
            b3RevoluteJointDef def = b3DefaultRevoluteJointDef();

            place(def.base);
            def.enableLimit    = lower > -B3_PI || upper < B3_PI;
            def.lowerAngle     = lower;
            def.upperAngle     = upper;
            def.enableMotor    = motorTorque > 0;
            def.motorSpeed     = motorSpeed;
            def.maxMotorTorque = motorTorque;
            id                 = b3CreateRevoluteJoint(m_State->id, &def);
            break;
        }
        case kWeld: {
            b3WeldJointDef def = b3DefaultWeldJointDef();

            place(def.base);
            def.linearHertz = def.angularHertz = hertz;
            def.linearDampingRatio = def.angularDampingRatio = damping;
            id = b3CreateWeldJoint(m_State->id, &def);
            break;
        }
        case kDistance: {
            b3DistanceJointDef def = b3DefaultDistanceJointDef();

            place(def.base);
            def.length       = std::fmax(b3Length(b3Sub(anchorB, anchorA)), B3_LINEAR_SLOP);
            def.enableSpring = hertz > 0;
            def.hertz        = hertz;
            def.dampingRatio = damping;
            id               = b3CreateDistanceJoint(m_State->id, &def);
            break;
        }
        case kPlanar: {
            b3MotionLockJointDef def = b3DefaultMotionLockJointDef();

            place(def.base);
            def.lockLinearZ   = true;
            def.lockAngularXY = true;
            id                = b3CreateMotionLockJoint(m_State->id, &def);
            break;
        }
    }

    if (B3_IS_NULL(id)) {
        return JSUtils::ReportError(cx, "Box3D didn't take this joint");
    }

    /* Nothing keeps it : the joint is there until one of its bodies goes, whether a script has its object or not */
    JSJoint *joint            = new JSJoint(m_State, id);
    v8::Local<v8::Object> obj = JSJoint::CreateObject(cx, joint);

    if (obj.IsEmpty()) {
        delete joint;
        b3DestroyJoint(id, true);

        return false;
    }

    args.rval().setObject(obj);

    return true;
}

/* step(seconds, subSteps = 4) */
bool JSWorld::JS_step(v8::Isolate *cx, JSCallArgs &args)
{
    float seconds, subSteps = 4;

    if (!ReadNumber(cx, args.get(0), "The time of a step", &seconds)
        || (!args.get(1)->IsUndefined() && !ReadNumber(cx, args.get(1), "The number of sub-steps", &subSteps))
        || !this->check(cx)) {
        return false;
    }

    if (seconds <= 0 || subSteps < 1 || subSteps > 100) {
        return JSUtils::ReportError(cx, "A step has a time over 0, and from 1 to 100 sub-steps");
    }

    b3World_Step(m_State->id, seconds, static_cast<int>(subSteps));

    return this->tellHits(cx);
}

v8::Local<v8::Object> JSWorld::bodyOf(v8::Isolate *cx, b3BodyId id)
{
    if (!m_State->alive() || !b3Body_IsValid(id)) {
        return {};
    }

    size_t index = reinterpret_cast<uintptr_t>(b3Body_GetUserData(id)) - 1;

    return index < m_Slots.size() ? m_Slots[index].body.get(cx) : v8::Local<v8::Object>();
}

bool JSWorld::tellHits(v8::Isolate *cx)
{
    v8::Local<v8::Object> self = m_Instance;
    v8::Local<v8::Value> onhit;

    if (!JSUtils::GetProperty(cx, self, "onhit", &onhit)) {
        return false;
    }

    /* The getter could have destroyed it */
    if (!JSUtils::IsCallable(onhit) || !m_State->alive()) {
        return true;
    }

    struct Hit
    {
        b3BodyId a, b;
        b3Vec3 point, normal;
        float speed;
    };

    /* Copied before any call : what Box3D gives only lasts until the world changes, which onhit can do */
    b3ContactEvents events = b3World_GetContactEvents(m_State->id);
    std::vector<Hit> hits;

    for (int i = 0; i < events.hitCount; i++) {
        const b3ContactHitEvent &hit = events.hitEvents[i];

        if (b3Shape_IsValid(hit.shapeIdA) && b3Shape_IsValid(hit.shapeIdB)) {
            hits.push_back({ b3Shape_GetBody(hit.shapeIdA), b3Shape_GetBody(hit.shapeIdB), hit.point, hit.normal,
                             hit.approachSpeed });
        }
    }

    for (const Hit &hit : hits) {
        /* A scope for each : there can be thousands */
        v8::HandleScope scope(cx);
        v8::Local<v8::Object> a = this->bodyOf(cx, hit.a), b = this->bodyOf(cx, hit.b);

        /* Destroyed by the onhit of another */
        if (a.IsEmpty() || b.IsEmpty()) {
            continue;
        }

        v8::Local<v8::Object> event = JSUtils::NewObject(cx);
        v8::Local<v8::Value> argv[] = { event };

        JSUtils::SetProperty(cx, event, "bodyA", a);
        JSUtils::SetProperty(cx, event, "bodyB", b);
        JSUtils::SetProperty(cx, event, "point", NewVec3(cx, hit.point));
        JSUtils::SetProperty(cx, event, "normal", NewVec3(cx, hit.normal));
        JSUtils::SetProperty(cx, event, "speed", v8::Number::New(cx, hit.speed));

        if (!JSUtils::CallFunctionValue(cx, self, onhit, argv, nullptr)) {
            return false;
        }
    }

    return true;
}

/*
    readTransforms(out) : x, y, z and the quaternion x, y, z, w of each body, at body.index * 7 of a
    Float32Array. Zeros where there's no body. What doesn't fit is left out : slotCount says how many there are.
*/
bool JSWorld::JS_readTransforms(v8::Isolate *cx, JSCallArgs &args)
{
    static const size_t kFloats = 7;

    if (!this->check(cx)) {
        return false;
    }

    return JSUtils::WithTypedArray<float>(cx, args.get(0), [&](float *out, size_t length) {
        size_t count = std::min(m_Slots.size(), length / kFloats);

        for (size_t i = 0; i < count; i++, out += kFloats) {
            if (B3_IS_NULL(m_Slots[i].id)) {
                std::fill(out, out + kFloats, 0.f);
                continue;
            }

            b3WorldTransform t = b3Body_GetTransform(m_Slots[i].id);
            const float all[]  = { t.p.x, t.p.y, t.p.z, t.q.v.x, t.q.v.y, t.q.v.z, t.q.s };

            memcpy(out, all, sizeof(all));
        }
    });
}

/* castRay(origin, translation) : the first thing on the way, { body, point, normal, fraction }, or null */
bool JSWorld::JS_castRay(v8::Isolate *cx, JSCallArgs &args)
{
    b3Vec3 origin, translation;

    if (!ReadVec3(cx, args.get(0), "The origin", &origin) || !ReadVec3(cx, args.get(1), "The translation", &translation)
        || !this->check(cx)) {
        return false;
    }

    b3RayResult ray = b3World_CastRayClosest(m_State->id, origin, translation, b3DefaultQueryFilter());
    v8::Local<v8::Object> body;

    if (ray.hit) {
        body = this->bodyOf(cx, b3Shape_GetBody(ray.shapeId));
    }

    if (body.IsEmpty()) {
        args.rval().setNull();
        return true;
    }

    v8::Local<v8::Object> result = JSUtils::NewObject(cx);

    JSUtils::SetProperty(cx, result, "body", body);
    JSUtils::SetProperty(cx, result, "point", NewVec3(cx, ray.point));
    JSUtils::SetProperty(cx, result, "normal", NewVec3(cx, ray.normal));
    JSUtils::SetProperty(cx, result, "fraction", v8::Number::New(cx, ray.fraction));

    args.rval().setObject(result);

    return true;
}

/* explode({ position, radius, falloff, impulse }) : |impulse| by unit of area */
bool JSWorld::JS_explode(v8::Isolate *cx, JSCallArgs &args)
{
    b3ExplosionDef def = b3DefaultExplosionDef();
    Options options(cx, args.get(0));

    if (!options.vec3("position", &def.position)
             .positive("radius", &def.radius)
             .positive("falloff", &def.falloff)
             .number("impulse", &def.impulsePerArea)
             .ok()
        || !this->check(cx)) {
        return false;
    }

    b3World_Explode(m_State->id, &def);

    return true;
}

/* destroy() : now, with all it has, rather than when it's collected */
bool JSWorld::JS_destroy(v8::Isolate *cx, JSCallArgs &args)
{
    m_State->destroy();
    m_Slots.clear();
    m_Free.clear();

    return true;
}

bool JSWorld::JSGetter_gravity(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    rval.setObject(NewVec3(cx, b3World_GetGravity(m_State->id)));

    return true;
}

bool JSWorld::JSSetter_gravity(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    b3Vec3 gravity;

    if (!ReadVec3(cx, value, "gravity", &gravity) || !this->check(cx)) {
        return false;
    }

    b3World_SetGravity(m_State->id, gravity);

    return true;
}

bool JSWorld::JSGetter_bodyCount(v8::Isolate *cx, JSRval rval)
{
    rval.setNumber(static_cast<uint32_t>(m_Slots.size() - m_Free.size()));

    return true;
}

bool JSWorld::JSGetter_awakeCount(v8::Isolate *cx, JSRval rval)
{
    rval.setNumber(m_State->alive() ? b3World_GetAwakeBodyCount(m_State->id) : 0);

    return true;
}

bool JSWorld::JSGetter_slotCount(v8::Isolate *cx, JSRval rval)
{
    rval.setNumber(static_cast<uint32_t>(m_Slots.size()));

    return true;
}

bool JSWorld::JSGetter_stepTime(v8::Isolate *cx, JSRval rval)
{
    rval.setNumber(m_State->alive() ? static_cast<double>(b3World_GetProfile(m_State->id).step) : 0.0);

    return true;
}
/* }}} */

/* {{{ What JavaScript sees */
JSFunctionSpec *JSBody::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSBody, addBox, 1),       CLASSMAPPER_FN(JSBody, addSphere, 1),
        CLASSMAPPER_FN(JSBody, addCapsule, 3),   CLASSMAPPER_FN(JSBody, addHull, 1),
        CLASSMAPPER_FN(JSBody, applyImpulse, 1), CLASSMAPPER_FN(JSBody, applyForce, 1),
        CLASSMAPPER_FN(JSBody, applyAngularImpulse, 1), CLASSMAPPER_FN(JSBody, destroy, 0),
        JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSBody::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_GS(JSBody, position),       CLASSMAPPER_PROP_GS(JSBody, rotation),
        CLASSMAPPER_PROP_GS(JSBody, linearVelocity), CLASSMAPPER_PROP_GS(JSBody, angularVelocity),
        CLASSMAPPER_PROP_GS(JSBody, awake),          CLASSMAPPER_PROP_G(JSBody, mass),
        CLASSMAPPER_PROP_G(JSBody, index),           CLASSMAPPER_PROP_G(JSBody, valid),
        JS_PS_END
    };

    return props;
}

JSFunctionSpec *JSJoint::ListMethods()
{
    static JSFunctionSpec funcs[] = { CLASSMAPPER_FN(JSJoint, destroy, 0), JS_FS_END };

    return funcs;
}

JSPropertySpec *JSJoint::ListProperties()
{
    static JSPropertySpec props[] = { CLASSMAPPER_PROP_G(JSJoint, valid), JS_PS_END };

    return props;
}

JSFunctionSpec *JSWorld::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSWorld, createBody, 0),     CLASSMAPPER_FN(JSWorld, createJoint, 1),
        CLASSMAPPER_FN(JSWorld, step, 1),           CLASSMAPPER_FN(JSWorld, readTransforms, 1),
        CLASSMAPPER_FN(JSWorld, castRay, 2),        CLASSMAPPER_FN(JSWorld, explode, 1),
        CLASSMAPPER_FN(JSWorld, destroy, 0),        JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSWorld::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_GS(JSWorld, gravity),   CLASSMAPPER_PROP_G(JSWorld, bodyCount),
        CLASSMAPPER_PROP_G(JSWorld, awakeCount), CLASSMAPPER_PROP_G(JSWorld, slotCount),
        CLASSMAPPER_PROP_G(JSWorld, stepTime),   JS_PS_END
    };

    return props;
}

/* Called once in each context that imports the module, with what it exports */
bool Register(v8::Isolate *cx, v8::Local<v8::Object> exports)
{
    /* Body and Joint are only made by a world : their constructors throw, instanceof works */
    return !JSWorld::ExposeClass<0>(cx, "World", 0, JSWorld::kEmpty_ExposeFlag, exports).IsEmpty()
           && !JSBody::ExposeClass<0>(cx, "Body", 0, JSBody::kEmpty_ExposeFlag, exports).IsEmpty()
           && !JSJoint::ExposeClass<0>(cx, "Joint", 0, JSJoint::kEmpty_ExposeFlag, exports).IsEmpty();
}

/* }}} */

} // namespace

NIDIUM_JS_MODULE("box3d", Register)
