/*
    The module "box2d" : the 2D physics engine Box2D (https://github.com/erincatto/box2d) for JavaScript.

        import { World } from "box2d";

        const world = new World({ gravity: [0, -10] });
        const ball = world.createBody({ type: "dynamic", position: [0, 5] });

        ball.addCircle(0.5);
        world.step(1 / 60);

    box2d.d.ts says all there is. Three classes, World, Body and Joint : each is a C++ object and its JS one
    (ClassMapper). What such a module has to care about, and where it does here :

    - Who keeps what alive. Box2D gives ids, not pointers, and says whether a body or a joint still exists. A
      world is only destroyed once : what is left of its bodies asks WorldState, that they share.
    - What JavaScript can do while it's called : a getter of an option, or onhit, can destroy the world. So the
      arguments are all read first, then the ids are checked, then Box2D is called.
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

#include <box2d/box2d.h>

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

/* [x, y] */
bool ReadVec2(v8::Isolate *cx, v8::Local<v8::Value> value, const char *what, b2Vec2 *out)
{
    float v[2];

    if (!ReadNumbers(cx, value, what, v, 2)) {
        return false;
    }

    *out = { v[0], v[1] };

    return true;
}

/* An angle can be of many turns : Box2D wants less than one */
b2Rot MakeRotation(float angle)
{
    return b2MakeRot(std::remainder(angle, 2 * B2_PI));
}

v8::Local<v8::Array> NewNumbers(v8::Isolate *cx, std::initializer_list<float> numbers)
{
    std::vector<v8::Local<v8::Value>> values;

    for (float number : numbers) {
        values.push_back(v8::Number::New(cx, number));
    }

    return v8::Array::New(cx, values.data(), values.size());
}

v8::Local<v8::Array> NewVec2(v8::Isolate *cx, b2Vec2 v)
{
    return NewNumbers(cx, { v.x, v.y });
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

    Options &vec2(const char *name, b2Vec2 *out, bool *found = nullptr)
    {
        v8::Local<v8::Value> value;

        if (this->get(name, &value)) {
            m_Ok = ReadVec2(m_Cx, value, name, out);

            if (found) {
                *found = true;
            }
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
static_assert(b2_staticBody == 0 && b2_kinematicBody == 1 && b2_dynamicBody == 2, "The order of kBodyTypes");

/* The worlds are in a table of the process, that nothing protects : a Thread of nidium can make one too */
std::mutex g_Worlds;

/* A world, for as long as something can ask about it */
struct WorldState
{
    b2WorldId id = b2_nullWorldId;

    bool alive() const
    {
        return B2_IS_NON_NULL(id);
    }

    void destroy()
    {
        if (this->alive()) {
            std::lock_guard<std::mutex> lock(g_Worlds);

            b2DestroyWorld(id);
            id = b2_nullWorldId;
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
    JSBody(std::shared_ptr<WorldState> state, b2BodyId id, uint32_t index)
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
        return m_State->alive() && b2Body_IsValid(m_Id);
    }

    /* Before Box2D is called : an id that isn't valid anymore would end the process */
    bool check(v8::Isolate *cx) const
    {
        return this->isValid() || JSUtils::ReportError(cx, "This body was destroyed");
    }

    b2BodyId id() const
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
    NIDIUM_DECL_JSCALL(addCircle);
    NIDIUM_DECL_JSCALL(addCapsule);
    NIDIUM_DECL_JSCALL(addPolygon);
    NIDIUM_DECL_JSCALL(addChain);
    NIDIUM_DECL_JSCALL(applyImpulse);
    NIDIUM_DECL_JSCALL(applyForce);
    NIDIUM_DECL_JSCALL(applyAngularImpulse);
    NIDIUM_DECL_JSCALL(destroy);

    NIDIUM_DECL_JSGETTERSETTER(position);
    NIDIUM_DECL_JSGETTERSETTER(angle);
    NIDIUM_DECL_JSGETTERSETTER(linearVelocity);
    NIDIUM_DECL_JSGETTERSETTER(angularVelocity);
    NIDIUM_DECL_JSGETTERSETTER(awake);
    NIDIUM_DECL_JSGETTER(mass);
    NIDIUM_DECL_JSGETTER(index);
    NIDIUM_DECL_JSGETTER(valid);

private:
    /* What the add*() of a shape have at their end */
    bool added(v8::Isolate *cx, b2ShapeId shape);

    std::shared_ptr<WorldState> m_State;
    b2BodyId m_Id;
    uint32_t m_Index;
};

class JSJoint : public ClassMapper<JSJoint>
{
public:
    JSJoint(std::shared_ptr<WorldState> state, b2JointId id) : m_State(std::move(state)), m_Id(id)
    {
    }

    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    bool isValid() const
    {
        return m_State->alive() && b2Joint_IsValid(m_Id);
    }

protected:
    NIDIUM_DECL_JSCALL(destroy);
    NIDIUM_DECL_JSGETTERSETTER(motorSpeed);
    NIDIUM_DECL_JSGETTER(valid);

private:
    bool check(v8::Isolate *cx) const;

    std::shared_ptr<WorldState> m_State;
    b2JointId m_Id;
};

class JSWorld : public ClassMapper<JSWorld>
{
public:
    explicit JSWorld(b2WorldId id) : m_State(std::make_shared<WorldState>())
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
        m_Slots[index].id = b2_nullBodyId;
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
        b2BodyId id = b2_nullBodyId;
        JSHeap<v8::Object> body;
    };

    /* The JS object of a body, empty when it doesn't exist anymore */
    v8::Local<v8::Object> bodyOf(v8::Isolate *cx, b2BodyId id);
    /* Calls onhit for each hit of the last step. false when it threw */
    bool tellHits(v8::Isolate *cx);

    std::shared_ptr<WorldState> m_State;
    /* A deque : its elements don't move when it grows, which references that are traced had better not */
    std::deque<Slot> m_Slots;
    std::vector<uint32_t> m_Free;
};
/* }}} */

/* {{{ Body */

/* The options that all the shapes have */
Options &ReadShape(Options &options, b2ShapeDef *def)
{
    /* What hits and how hard is only known for the shapes that ask */
    return options.positive("density", &def->density)
        .positive("friction", &def->material.friction)
        .positive("restitution", &def->material.restitution)
        .positive("rollingResistance", &def->material.rollingResistance)
        .boolean("hitEvents", &def->enableHitEvents);
}

/* A length : Box2D has no shape thinner than its tolerance */
bool ReadSize(v8::Isolate *cx, v8::Local<v8::Value> value, const char *what, float *out)
{
    if (!ReadNumber(cx, value, what, out)) {
        return false;
    }

    return *out >= B2_LINEAR_SLOP || JSUtils::ReportError(cx, "%s has to be %g or more", what, B2_LINEAR_SLOP);
}

bool JSBody::added(v8::Isolate *cx, b2ShapeId shape)
{
    return b2Shape_IsValid(shape) || JSUtils::ReportError(cx, "Box2D didn't take this shape");
}

/* addBox([x, y], { center, angle, radius, ... }) : the half of each side. |radius| rounds the corners, inside them */
bool JSBody::JS_addBox(v8::Isolate *cx, JSCallArgs &args)
{
    b2Vec2 half, center = b2Vec2_zero;
    float angle = 0, radius = 0;
    b2ShapeDef def = b2DefaultShapeDef();

    if (!ReadVec2(cx, args.get(0), "The size of a box", &half)) {
        return false;
    }

    Options options(cx, args.get(1));

    if (!ReadShape(options, &def)
             .vec2("center", &center)
             .number("angle", &angle)
             .positive("radius", &radius)
             .ok()) {
        return false;
    }

    /* For Box2D, a round box is a smaller one with a radius around it */
    half.x -= radius;
    half.y -= radius;

    if (half.x < B2_LINEAR_SLOP || half.y < B2_LINEAR_SLOP) {
        return JSUtils::ReportError(cx, "The size of a box, without its radius, has to be %g or more", B2_LINEAR_SLOP);
    }

    if (!this->check(cx)) {
        return false;
    }

    b2Polygon box = b2MakeOffsetRoundedBox(half.x, half.y, center, MakeRotation(angle), radius);

    return this->added(cx, b2CreatePolygonShape(m_Id, &def, &box));
}

/* addCircle(radius, { center, ... }) */
bool JSBody::JS_addCircle(v8::Isolate *cx, JSCallArgs &args)
{
    b2Circle circle = {};
    b2ShapeDef def  = b2DefaultShapeDef();

    if (!ReadSize(cx, args.get(0), "The radius", &circle.radius)) {
        return false;
    }

    Options options(cx, args.get(1));

    if (!ReadShape(options, &def).vec2("center", &circle.center).ok() || !this->check(cx)) {
        return false;
    }

    return this->added(cx, b2CreateCircleShape(m_Id, &def, &circle));
}

/* addCapsule(from, to, radius, options) */
bool JSBody::JS_addCapsule(v8::Isolate *cx, JSCallArgs &args)
{
    b2Capsule capsule = {};
    b2ShapeDef def    = b2DefaultShapeDef();

    if (!ReadVec2(cx, args.get(0), "The first end", &capsule.center1)
        || !ReadVec2(cx, args.get(1), "The second end", &capsule.center2)
        || !ReadSize(cx, args.get(2), "The radius", &capsule.radius)) {
        return false;
    }

    Options options(cx, args.get(3));

    if (!ReadShape(options, &def).ok() || !this->check(cx)) {
        return false;
    }

    return this->added(cx, b2CreateCapsuleShape(m_Id, &def, &capsule));
}

/* The points of a Float32Array : x, y, x, y... */
bool ReadPoints(v8::Isolate *cx, v8::Local<v8::Value> value, std::vector<b2Vec2> *points)
{
    bool ok = true;

    if (!JSUtils::WithTypedArray<float>(cx, value, [&](float *data, size_t length) {
            ok = length / 2 <= 65536;

            for (size_t i = 0; ok && i + 1 < length; i += 2) {
                points->push_back({ data[i], data[i + 1] });
                ok = std::fabs(data[i]) <= 1e9f && std::fabs(data[i + 1]) <= 1e9f;
            }
        })) {
        return false;
    }

    return ok || JSUtils::ReportError(cx, "The points have to be finite numbers, 65536 points at most");
}

/* addPolygon(points, options) : the convex hull of 3 to 8 points */
bool JSBody::JS_addPolygon(v8::Isolate *cx, JSCallArgs &args)
{
    b2ShapeDef def = b2DefaultShapeDef();
    std::vector<b2Vec2> points;
    Options options(cx, args.get(1));

    if (!ReadShape(options, &def).ok() || !ReadPoints(cx, args.get(0), &points) || !this->check(cx)) {
        return false;
    }

    b2Hull hull = b2ComputeHull(points.data(), static_cast<int>(points.size()));

    if (hull.count == 0) {
        return JSUtils::ReportError(cx, "These points have no convex hull (3 to %d, not on a line)",
                                    B2_MAX_POLYGON_VERTICES);
    }

    b2Polygon polygon = b2MakePolygon(&hull, 0);

    return this->added(cx, b2CreatePolygonShape(m_Id, &def, &polygon));
}

/*
    addChain(points, { loop, friction, restitution, rollingResistance }) : a line, for the ground. What rolls on it
    doesn't trip where two segments meet, as it does on boxes side by side. It only stops what comes from the right
    of its direction
*/
bool JSBody::JS_addChain(v8::Isolate *cx, JSCallArgs &args)
{
    b2ChainDef def             = b2DefaultChainDef();
    b2SurfaceMaterial material = b2DefaultSurfaceMaterial();
    std::vector<b2Vec2> points;
    Options options(cx, args.get(1));

    if (!options.boolean("loop", &def.isLoop)
             .positive("friction", &material.friction)
             .positive("restitution", &material.restitution)
             .positive("rollingResistance", &material.rollingResistance)
             .ok()
        || !ReadPoints(cx, args.get(0), &points) || !this->check(cx)) {
        return false;
    }

    size_t count = points.size();

    if (count < (def.isLoop ? 3 : 2)) {
        return JSUtils::ReportError(cx, "A chain has 2 points or more, 3 when it's a loop");
    }

    for (size_t i = def.isLoop ? 0 : 1; i < count; i++) {
        if (b2Distance(points[i], points[(i + count - 1) % count]) < 2 * B2_LINEAR_SLOP) {
            return JSUtils::ReportError(cx, "The points of a chain have to be %g apart or more", 2 * B2_LINEAR_SLOP);
        }
    }

    /* What would be before and after : the same direction */
    def.ghost1        = b2Sub(b2MulSV(2, points[0]), points[1]);
    def.ghost2        = b2Sub(b2MulSV(2, points[count - 1]), points[count - 2]);
    def.points        = points.data();
    def.pointCount    = static_cast<int>(count);
    def.materials     = &material;
    def.materialCount = 1;

    return b2Chain_IsValid(b2CreateChain(m_Id, &def)) || JSUtils::ReportError(cx, "Box2D didn't take this chain");
}

/* applyImpulse(impulse, point) : at the center of the body without |point|, which is in the world */
bool JSBody::JS_applyImpulse(v8::Isolate *cx, JSCallArgs &args)
{
    b2Vec2 impulse, point;
    bool centered = args.get(1)->IsUndefined();

    if (!ReadVec2(cx, args.get(0), "The impulse", &impulse)
        || (!centered && !ReadVec2(cx, args.get(1), "The point", &point)) || !this->check(cx)) {
        return false;
    }

    if (centered) {
        b2Body_ApplyLinearImpulseToCenter(m_Id, impulse, true);
    } else {
        b2Body_ApplyLinearImpulse(m_Id, impulse, point, true);
    }

    return true;
}

/* applyForce(force, point) : for the next step */
bool JSBody::JS_applyForce(v8::Isolate *cx, JSCallArgs &args)
{
    b2Vec2 force, point;
    bool centered = args.get(1)->IsUndefined();

    if (!ReadVec2(cx, args.get(0), "The force", &force)
        || (!centered && !ReadVec2(cx, args.get(1), "The point", &point)) || !this->check(cx)) {
        return false;
    }

    if (centered) {
        b2Body_ApplyForceToCenter(m_Id, force, true);
    } else {
        b2Body_ApplyForce(m_Id, force, point, true);
    }

    return true;
}

bool JSBody::JS_applyAngularImpulse(v8::Isolate *cx, JSCallArgs &args)
{
    float impulse;

    if (!ReadNumber(cx, args.get(0), "The impulse", &impulse) || !this->check(cx)) {
        return false;
    }

    b2Body_ApplyAngularImpulse(m_Id, impulse, true);

    return true;
}

/* destroy() : with its shapes and its joints. Nothing when it's already done */
bool JSBody::JS_destroy(v8::Isolate *cx, JSCallArgs &args)
{
    if (!this->isValid()) {
        return true;
    }

    b2DestroyBody(m_Id);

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

    rval.setObject(NewVec2(cx, b2Body_GetPosition(m_Id)));

    return true;
}

bool JSBody::JSSetter_position(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    b2Vec2 position;

    if (!ReadVec2(cx, value, "position", &position) || !this->check(cx)) {
        return false;
    }

    b2Body_SetTransform(m_Id, position, b2Body_GetRotation(m_Id));

    return true;
}

bool JSBody::JSGetter_angle(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    rval.setNumber(static_cast<double>(b2Rot_GetAngle(b2Body_GetRotation(m_Id))));

    return true;
}

bool JSBody::JSSetter_angle(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    float angle;

    if (!ReadNumber(cx, value, "angle", &angle) || !this->check(cx)) {
        return false;
    }

    b2Body_SetTransform(m_Id, b2Body_GetPosition(m_Id), MakeRotation(angle));

    return true;
}

bool JSBody::JSGetter_linearVelocity(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    rval.setObject(NewVec2(cx, b2Body_GetLinearVelocity(m_Id)));

    return true;
}

bool JSBody::JSSetter_linearVelocity(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    b2Vec2 velocity;

    if (!ReadVec2(cx, value, "linearVelocity", &velocity) || !this->check(cx)) {
        return false;
    }

    b2Body_SetLinearVelocity(m_Id, velocity);

    return true;
}

bool JSBody::JSGetter_angularVelocity(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    rval.setNumber(static_cast<double>(b2Body_GetAngularVelocity(m_Id)));

    return true;
}

bool JSBody::JSSetter_angularVelocity(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    float velocity;

    if (!ReadNumber(cx, value, "angularVelocity", &velocity) || !this->check(cx)) {
        return false;
    }

    b2Body_SetAngularVelocity(m_Id, velocity);

    return true;
}

bool JSBody::JSGetter_awake(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    rval.setBoolean(b2Body_IsAwake(m_Id));

    return true;
}

bool JSBody::JSSetter_awake(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    if (!this->check(cx)) {
        return false;
    }

    b2Body_SetAwake(m_Id, JSUtils::ToBoolean(cx, value));

    return true;
}

bool JSBody::JSGetter_mass(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    rval.setNumber(static_cast<double>(b2Body_GetMass(m_Id)));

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
bool JSJoint::check(v8::Isolate *cx) const
{
    return this->isValid() || JSUtils::ReportError(cx, "This joint was destroyed");
}

/* destroy() : nothing when it's already done, by the end of one of its bodies for example */
bool JSJoint::JS_destroy(v8::Isolate *cx, JSCallArgs &args)
{
    if (this->isValid()) {
        b2DestroyJoint(m_Id);
    }

    return true;
}

/* motorSpeed : of a joint made with a maxMotorTorque or a maxMotorForce. Setting it wakes the bodies up */
bool JSJoint::JSGetter_motorSpeed(v8::Isolate *cx, JSRval rval)
{
    if (!this->check(cx)) {
        return false;
    }

    float speed = 0;

    switch (b2Joint_GetType(m_Id)) {
        case b2_revoluteJoint:
            speed = b2RevoluteJoint_GetTargetMotorSpeed(m_Id);
            break;
        case b2_wheelJoint:
            speed = b2WheelJoint_GetTargetMotorSpeed(m_Id);
            break;
        case b2_prismaticJoint:
            speed = b2PrismaticJoint_GetTargetMotorSpeed(m_Id);
            break;
        default:
            break;
    }

    rval.setNumber(static_cast<double>(speed));

    return true;
}

bool JSJoint::JSSetter_motorSpeed(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    float speed;

    if (!ReadNumber(cx, value, "motorSpeed", &speed) || !this->check(cx)) {
        return false;
    }

    switch (b2Joint_GetType(m_Id)) {
        case b2_revoluteJoint:
            b2RevoluteJoint_SetTargetMotorSpeed(m_Id, speed);
            break;
        case b2_wheelJoint:
            b2WheelJoint_SetTargetMotorSpeed(m_Id, speed);
            break;
        case b2_prismaticJoint:
            b2PrismaticJoint_SetTargetMotorSpeed(m_Id, speed);
            break;
        default:
            return JSUtils::ReportError(cx, "This joint has no motor");
    }

    b2Joint_WakeBodies(m_Id);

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
    b2WorldDef def = b2DefaultWorldDef();
    float workers  = 1;
    Options options(cx, args.get(0));

    if (!options.vec2("gravity", &def.gravity)
             .number("workers", &workers)
             .boolean("sleep", &def.enableSleep)
             .positive("hitSpeed", &def.hitEventThreshold)
             .ok()) {
        return nullptr;
    }

    /* The threads are the ones of Box2D, which never call the module : nothing here is called from another thread */
    def.workerCount = static_cast<int>(std::fmin(std::fmax(workers, 1), B2_MAX_WORKERS));

    auto create = [&def]() {
        std::lock_guard<std::mutex> lock(g_Worlds);
        return b2CreateWorld(&def);
    };
    b2WorldId id = create();

    if (B2_IS_NULL(id)) {
        /* Box2D has a place for B2_MAX_WORLDS of them : the ones nobody uses anymore may be waiting for the GC */
        cx->LowMemoryNotification();
        id = create();
    }

    if (B2_IS_NULL(id)) {
        JSUtils::ReportError(cx, "There can't be more than %d worlds at a time", B2_MAX_WORLDS);
        return nullptr;
    }

    return new JSWorld(id);
}

/* createBody({ type, position, angle, linearVelocity, angularVelocity, ... }) : a body without any shape */
bool JSWorld::JS_createBody(v8::Isolate *cx, JSCallArgs &args)
{
    b2BodyDef def = b2DefaultBodyDef();
    int type      = b2_dynamicBody;
    float angle   = 0;
    Options options(cx, args.get(0));

    if (!options.oneOf("type", kBodyTypes, &type)
             .vec2("position", &def.position)
             .number("angle", &angle)
             .vec2("linearVelocity", &def.linearVelocity)
             .number("angularVelocity", &def.angularVelocity)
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

    def.type     = static_cast<b2BodyType>(type);
    def.rotation = MakeRotation(angle);
    /* What bodyOf() finds it with. Not 0, which is a body without data */
    def.userData = reinterpret_cast<void *>(static_cast<uintptr_t>(index) + 1);

    b2BodyId id = b2CreateBody(m_State->id, &def);

    if (B2_IS_NULL(id)) {
        return JSUtils::ReportError(cx, "Box2D didn't take this body");
    }

    JSBody *body              = new JSBody(m_State, id, index);
    v8::Local<v8::Object> obj = JSBody::CreateObject(cx, body);

    if (obj.IsEmpty()) {
        delete body;
        b2DestroyBody(id);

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

    "revolute"   they turn around |anchor| (motorSpeed, maxMotorTorque, lowerAngle, upperAngle)
    "wheel"      bodyB turns around |anchor|, and moves along |axis| of bodyA : a suspension (hertz, dampingRatio,
                 motorSpeed, maxMotorTorque, lowerTranslation, upperTranslation)
    "prismatic"  bodyB only slides along |axis| of bodyA (hertz, dampingRatio, motorSpeed, maxMotorForce,
                 lowerTranslation, upperTranslation)
    "weld"       they hold together at |anchor| (hertz and dampingRatio make it soft)
    "distance"   |anchorA| and |anchorB| stay as far as they are (hertz and dampingRatio make it a spring)

    The anchors and the axis are in the world, where the bodies are now.
*/
bool JSWorld::JS_createJoint(v8::Isolate *cx, JSCallArgs &args)
{
    enum { kRevolute, kWheel, kPrismatic, kWeld, kDistance };

    int type = kRevolute;
    v8::Local<v8::Value> bodies[2];
    b2Vec2 anchor = b2Vec2_zero, anchorA, anchorB, axis;
    bool hasA = false, hasB = false, hasAnchor = false, hasAxis = false, collide = false;
    float hertz = 0, damping = 0, motorSpeed = 0, motorTorque = 0, motorForce = 0;
    float lower = -B2_PI, upper = B2_PI, from = -INFINITY, to = INFINITY;
    Options options(cx, args.get(0));

    options.oneOf("type", { "revolute", "wheel", "prismatic", "weld", "distance" }, &type)
        .vec2("anchor", &anchor, &hasAnchor)
        .vec2("anchorA", &anchorA, &hasA)
        .vec2("anchorB", &anchorB, &hasB)
        .vec2("axis", &axis, &hasAxis)
        .boolean("collideConnected", &collide)
        .positive("hertz", &hertz)
        .positive("dampingRatio", &damping)
        .number("motorSpeed", &motorSpeed)
        .positive("maxMotorTorque", &motorTorque)
        .positive("maxMotorForce", &motorForce)
        .number("lowerAngle", &lower)
        .number("upperAngle", &upper)
        .number("lowerTranslation", &from)
        .number("upperTranslation", &to);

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

    if (type == kDistance ? !(hasA && hasB) : !hasAnchor) {
        return JSUtils::ReportError(cx, type == kDistance ? "A distance joint needs anchorA and anchorB"
                                                          : "A joint needs its anchor");
    }

    if (type != kDistance) {
        anchorA = anchorB = anchor;
    }

    if (!hasAxis) {
        axis = type == kWheel ? b2Vec2 { 0, 1 } : b2Vec2 { 1, 0 };
    }

    if (b2Length(axis) < 1e-6f || lower > upper || lower < -B2_PI || upper > B2_PI || from > to) {
        return JSUtils::ReportError(cx, "axis can't be 0, lowerAngle and upperAngle are from -PI to PI, and a lower "
                                        "limit is under the upper one");
    }

    /* The translations have two limits, or none : the one that isn't given is far */
    bool limited = std::isfinite(from) || std::isfinite(to);

    from = std::fmax(from, -1e6f);
    to   = std::fmin(to, 1e6f);

    /* The same place in each body. What slides does it along the x of its frames */
    b2Vec2 along  = b2Normalize(axis);
    b2Rot turned  = { along.x, along.y };
    auto place    = [&](b2JointDef &base) {
        b2WorldTransform ta = b2Body_GetTransform(a->id()), tb = b2Body_GetTransform(b->id());

        base.bodyIdA          = a->id();
        base.bodyIdB          = b->id();
        base.localFrameA      = { b2InvTransformWorldPoint(ta, anchorA), b2InvMulRot(ta.q, turned) };
        base.localFrameB      = { b2InvTransformWorldPoint(tb, anchorB), b2InvMulRot(tb.q, turned) };
        base.collideConnected = collide;
    };

    b2JointId id = b2_nullJointId;

    switch (type) {
        case kRevolute: {
            b2RevoluteJointDef def = b2DefaultRevoluteJointDef();

            place(def.base);
            def.enableLimit    = lower > -B2_PI || upper < B2_PI;
            def.lowerAngle     = lower;
            def.upperAngle     = upper;
            def.enableMotor    = motorTorque > 0;
            def.motorSpeed     = motorSpeed;
            def.maxMotorTorque = motorTorque;
            id                 = b2CreateRevoluteJoint(m_State->id, &def);
            break;
        }
        case kWheel: {
            b2WheelJointDef def = b2DefaultWheelJointDef();

            place(def.base);
            def.enableSpring     = hertz > 0;
            def.hertz            = hertz;
            def.dampingRatio     = damping;
            def.enableLimit      = limited;
            def.lowerTranslation = from;
            def.upperTranslation = to;
            def.enableMotor      = motorTorque > 0;
            def.motorSpeed       = motorSpeed;
            def.maxMotorTorque   = motorTorque;
            id                   = b2CreateWheelJoint(m_State->id, &def);
            break;
        }
        case kPrismatic: {
            b2PrismaticJointDef def = b2DefaultPrismaticJointDef();

            place(def.base);
            def.enableSpring     = hertz > 0;
            def.hertz            = hertz;
            def.dampingRatio     = damping;
            def.enableLimit      = limited;
            def.lowerTranslation = from;
            def.upperTranslation = to;
            def.enableMotor      = motorForce > 0;
            def.motorSpeed       = motorSpeed;
            def.maxMotorForce    = motorForce;
            id                   = b2CreatePrismaticJoint(m_State->id, &def);
            break;
        }
        case kWeld: {
            b2WeldJointDef def = b2DefaultWeldJointDef();

            place(def.base);
            def.linearHertz = def.angularHertz = hertz;
            def.linearDampingRatio = def.angularDampingRatio = damping;
            id = b2CreateWeldJoint(m_State->id, &def);
            break;
        }
        case kDistance: {
            b2DistanceJointDef def = b2DefaultDistanceJointDef();

            place(def.base);
            def.length       = std::fmax(b2Distance(anchorB, anchorA), B2_LINEAR_SLOP);
            def.enableSpring = hertz > 0;
            def.hertz        = hertz;
            def.dampingRatio = damping;
            id               = b2CreateDistanceJoint(m_State->id, &def);
            break;
        }
    }

    if (B2_IS_NULL(id)) {
        return JSUtils::ReportError(cx, "Box2D didn't take this joint");
    }

    /* Nothing keeps it : the joint is there until one of its bodies goes, whether a script has its object or not */
    JSJoint *joint            = new JSJoint(m_State, id);
    v8::Local<v8::Object> obj = JSJoint::CreateObject(cx, joint);

    if (obj.IsEmpty()) {
        delete joint;
        b2DestroyJoint(id);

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

    b2World_Step(m_State->id, seconds, static_cast<int>(subSteps));

    return this->tellHits(cx);
}

v8::Local<v8::Object> JSWorld::bodyOf(v8::Isolate *cx, b2BodyId id)
{
    if (!m_State->alive() || !b2Body_IsValid(id)) {
        return {};
    }

    size_t index = reinterpret_cast<uintptr_t>(b2Body_GetUserData(id)) - 1;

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
        b2BodyId a, b;
        b2Vec2 point, normal;
        float speed;
    };

    /* Copied before any call : what Box2D gives only lasts until the world changes, which onhit can do */
    b2ContactEvents events = b2World_GetContactEvents(m_State->id);
    std::vector<Hit> hits;

    for (int i = 0; i < events.hitCount; i++) {
        const b2ContactHitEvent &hit = events.hitEvents[i];

        if (b2Shape_IsValid(hit.shapeIdA) && b2Shape_IsValid(hit.shapeIdB)) {
            hits.push_back({ b2Shape_GetBody(hit.shapeIdA), b2Shape_GetBody(hit.shapeIdB), hit.point, hit.normal,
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
        JSUtils::SetProperty(cx, event, "point", NewVec2(cx, hit.point));
        JSUtils::SetProperty(cx, event, "normal", NewVec2(cx, hit.normal));
        JSUtils::SetProperty(cx, event, "speed", v8::Number::New(cx, hit.speed));

        if (!JSUtils::CallFunctionValue(cx, self, onhit, argv, nullptr)) {
            return false;
        }
    }

    return true;
}

/*
    readTransforms(out) : x, y, and the cosine and the sine of the angle of each body, at body.index * 4 of a
    Float32Array. Zeros where there's no body. What doesn't fit is left out : slotCount says how many there are.
*/
bool JSWorld::JS_readTransforms(v8::Isolate *cx, JSCallArgs &args)
{
    static const size_t kFloats = 4;

    if (!this->check(cx)) {
        return false;
    }

    return JSUtils::WithTypedArray<float>(cx, args.get(0), [&](float *out, size_t length) {
        size_t count = std::min(m_Slots.size(), length / kFloats);

        for (size_t i = 0; i < count; i++, out += kFloats) {
            if (B2_IS_NULL(m_Slots[i].id)) {
                std::fill(out, out + kFloats, 0.f);
                continue;
            }

            b2WorldTransform t = b2Body_GetTransform(m_Slots[i].id);
            const float all[]  = { t.p.x, t.p.y, t.q.c, t.q.s };

            memcpy(out, all, sizeof(all));
        }
    });
}

/* castRay(origin, translation) : the first thing on the way, { body, point, normal, fraction }, or null */
bool JSWorld::JS_castRay(v8::Isolate *cx, JSCallArgs &args)
{
    b2Vec2 origin, translation;

    if (!ReadVec2(cx, args.get(0), "The origin", &origin) || !ReadVec2(cx, args.get(1), "The translation", &translation)
        || !this->check(cx)) {
        return false;
    }

    b2RayResult ray = b2World_CastRayClosest(m_State->id, origin, translation, b2DefaultQueryFilter());
    v8::Local<v8::Object> body;

    if (ray.hit) {
        body = this->bodyOf(cx, b2Shape_GetBody(ray.shapeId));
    }

    if (body.IsEmpty()) {
        args.rval().setNull();
        return true;
    }

    v8::Local<v8::Object> result = JSUtils::NewObject(cx);

    JSUtils::SetProperty(cx, result, "body", body);
    JSUtils::SetProperty(cx, result, "point", NewVec2(cx, ray.point));
    JSUtils::SetProperty(cx, result, "normal", NewVec2(cx, ray.normal));
    JSUtils::SetProperty(cx, result, "fraction", v8::Number::New(cx, ray.fraction));

    args.rval().setObject(result);

    return true;
}

/* explode({ position, radius, falloff, impulse }) : |impulse| by meter of what faces it */
bool JSWorld::JS_explode(v8::Isolate *cx, JSCallArgs &args)
{
    b2ExplosionDef def = b2DefaultExplosionDef();
    Options options(cx, args.get(0));

    if (!options.vec2("position", &def.position)
             .positive("radius", &def.radius)
             .positive("falloff", &def.falloff)
             .number("impulse", &def.impulsePerLength)
             .ok()
        || !this->check(cx)) {
        return false;
    }

    b2World_Explode(m_State->id, &def);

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

    rval.setObject(NewVec2(cx, b2World_GetGravity(m_State->id)));

    return true;
}

bool JSWorld::JSSetter_gravity(v8::Isolate *cx, v8::Local<v8::Value> value)
{
    b2Vec2 gravity;

    if (!ReadVec2(cx, value, "gravity", &gravity) || !this->check(cx)) {
        return false;
    }

    b2World_SetGravity(m_State->id, gravity);

    return true;
}

bool JSWorld::JSGetter_bodyCount(v8::Isolate *cx, JSRval rval)
{
    rval.setNumber(static_cast<uint32_t>(m_Slots.size() - m_Free.size()));

    return true;
}

bool JSWorld::JSGetter_awakeCount(v8::Isolate *cx, JSRval rval)
{
    rval.setNumber(m_State->alive() ? b2World_GetAwakeBodyCount(m_State->id) : 0);

    return true;
}

bool JSWorld::JSGetter_slotCount(v8::Isolate *cx, JSRval rval)
{
    rval.setNumber(static_cast<uint32_t>(m_Slots.size()));

    return true;
}

bool JSWorld::JSGetter_stepTime(v8::Isolate *cx, JSRval rval)
{
    rval.setNumber(m_State->alive() ? static_cast<double>(b2World_GetProfile(m_State->id).step) : 0.0);

    return true;
}
/* }}} */

/* {{{ What JavaScript sees */
JSFunctionSpec *JSBody::ListMethods()
{
    static JSFunctionSpec funcs[] = {
        CLASSMAPPER_FN(JSBody, addBox, 1),       CLASSMAPPER_FN(JSBody, addCircle, 1),
        CLASSMAPPER_FN(JSBody, addCapsule, 3),   CLASSMAPPER_FN(JSBody, addPolygon, 1),
        CLASSMAPPER_FN(JSBody, addChain, 1),     CLASSMAPPER_FN(JSBody, applyImpulse, 1),
        CLASSMAPPER_FN(JSBody, applyForce, 1),   CLASSMAPPER_FN(JSBody, applyAngularImpulse, 1),
        CLASSMAPPER_FN(JSBody, destroy, 0),              JS_FS_END
    };

    return funcs;
}

JSPropertySpec *JSBody::ListProperties()
{
    static JSPropertySpec props[] = {
        CLASSMAPPER_PROP_GS(JSBody, position),       CLASSMAPPER_PROP_GS(JSBody, angle),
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
    static JSPropertySpec props[] = { CLASSMAPPER_PROP_GS(JSJoint, motorSpeed), CLASSMAPPER_PROP_G(JSJoint, valid),
                                      JS_PS_END };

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

NIDIUM_JS_MODULE("box2d", Register)
