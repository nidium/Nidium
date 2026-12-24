/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_animation_h__
#define graphics_animation_h__

#include <stddef.h>
#include <stdint.h>

#include <memory>
#include <vector>

namespace Nidium {
namespace Graphics {

class Animation;
class CanvasHandler;

// {{{ Easing
/*
    How an animation goes from 0 to 1. The kinds are in the order of the names of src/Embed/additions/animate.js.
    A spring keeps the speed of what it takes over.
*/
class Easing
{
public:
    enum Kind : uint8_t
    {
        kLinear,
        /* In, out, in and out, for each */
        kQuad,
        kCubic,
        kQuart,
        kQuint,
        kSine,
        kExpo,
        kCirc,
        kElastic,
        kBack,
        kBounce,
        /* cubic-bezier(a, b, c, d) of CSS */
        kBezier,
        /* a : how many steps, b : 1 when the first one is at the start */
        kSteps,
        /* a : stiffness, b : damping, for a mass of 1 */
        kSpring,
        /* Values from 0 to 1, at the same distance */
        kTable,
        kKinds
    };

    enum Mode : uint8_t
    {
        kIn,
        kOut,
        kInOut
    };

    Easing() = default;
    Easing(Kind kind, Mode mode, double a = 0, double b = 0, double c = 0, double d = 0);
    explicit Easing(std::vector<float> table);

    bool isSpring() const
    {
        return m_Kind == kSpring;
    }

    /* |time| : from 0 to 1 */
    double at(double time) const;

    /* A spring, whatever its duration. |velocity| : at the start, per second, in the distance to go */
    double spring(double seconds, double velocity) const;

    /* How long a spring moves, in milliseconds; 0 for the others, which last what they are given */
    double duration(double velocity = 0) const;

private:
    Kind m_Kind = kLinear;
    Mode m_Mode = kIn;
    double m_A = 0, m_B = 0, m_C = 0, m_D = 0;
    /* Of a spring without speed, once it's asked */
    mutable double m_Duration = 0;
    std::vector<float> m_Table;
};
// }}}

// {{{ The properties of a canvas
/* The lengths : each has a setProp##name(), a getProp##name() and a p_##name. The second is the least it can be */
#define NIDIUM_ANIMATED_LENGTHS(X)                                                              \
    X(Left, -INFINITY) X(Top, -INFINITY) X(Right, -INFINITY) X(Bottom, -INFINITY)               \
    X(Width, 0) X(Height, 0) X(MinWidth, 0) X(MinHeight, 0) X(MaxWidth, 0) X(MaxHeight, 0)      \
    X(MarginTop, -INFINITY) X(MarginRight, -INFINITY)                                           \
    X(MarginBottom, -INFINITY) X(MarginLeft, -INFINITY)                                         \
    X(PaddingTop, 0) X(PaddingRight, 0) X(PaddingBottom, 0) X(PaddingLeft, 0)

/* The fields of CanvasTransform */
#define NIDIUM_ANIMATED_TRANSFORMS(X)                                                           \
    X(TranslateX, translateX) X(TranslateY, translateY) X(ScaleX, scaleX) X(ScaleY, scaleY)     \
    X(Rotation, rotation) X(OriginX, originX) X(OriginY, originY)

enum class AnimatedProperty : uint8_t
{
#define X(name, least) k##name,
    NIDIUM_ANIMATED_LENGTHS(X)
    NIDIUM_ANIMATED_TRANSFORMS(X)
#undef X
    kOpacity,
    kScrollLeft,
    kScrollTop,
    kGap,
    kRowGap,
    kColumnGap
};

/*
    A property of a canvas that an animation changes. The canvas has the value that shows, which the layout and the
    drawing use as any other; the one it will end with is here, and is what JS reads.
*/
struct AnimatedTrack
{
    Animation *animation;
    /* Null once another animation, or a value that is set, took the property */
    CanvasHandler *canvas;
    /* The next one of the canvas */
    AnimatedTrack *next = nullptr;
    AnimatedProperty property;
    double from = 0, to = 0;
    /* Per second, when it started */
    double velocity = 0;

    double value(double elapsed) const;
    /* What the canvas has once it's over */
    double end() const;
};

/*
    In the setter of a property that can be animated, for as long as it sets : the value is given to the animation whose
    block runs, or taken back from the one that had it. Nothing is done but a test otherwise.
*/
class AnimatedSetter
{
public:
    AnimatedSetter(CanvasHandler *canvas, AnimatedProperty property);
    ~AnimatedSetter();

    AnimatedSetter(const AnimatedSetter &) = delete;
    AnimatedSetter &operator=(const AnimatedSetter &) = delete;

private:
    void begin();
    void end();

    CanvasHandler *m_Canvas;
    AnimatedProperty m_Property;
    bool m_Active;
    /* The property is set twice in the block */
    AnimatedTrack *m_Again = nullptr;
    double m_From = 0;
    bool m_Percent = false;
    double m_Velocity = 0;
};
// }}}

// {{{ Animation
/*
    Values that go from one to another while time passes. The window samples the ones that run at the start of a frame,
    at the time it will be shown, before the callbacks of requestAnimationFrame(). The thread of the window only.
*/
class Animation
{
public:
    static constexpr double kEndless = -1;

    struct Options
    {
        /* Milliseconds. A negative duration is the one of the spring */
        double duration = 250, delay = 0;
        double loops    = 1;
        bool reverse    = false;
        double speed    = 1;
    };

    Animation() = default;
    virtual ~Animation();

    Animation(const Animation &) = delete;
    Animation &operator=(const Animation &) = delete;

    /* {{{ For who has it */
    void setEasing(Easing easing)
    {
        m_Easing = std::move(easing);
    }

    /* What is set until endBlock() is animated. Blocks can be in one another */
    void beginBlock();
    void endBlock();

    void start(const Options &options);
    void pause();
    void resume();
    /* What it animates stays where it is, or goes to its end */
    void stop();
    void finish();

    bool isPlaying() const
    {
        return m_State == kRunning;
    }

    bool isOver() const
    {
        return m_State == kOver;
    }

    /* Milliseconds that were played, the delay included */
    double elapsed() const
    {
        return m_Elapsed;
    }

    double duration() const
    {
        return m_Options.duration;
    }

    bool hasTracks() const
    {
        return m_Alive > 0;
    }

    /* From 0 to 1 (or out of it, as the easing goes). |velocity| : per second, in the distance to go */
    double progress(double elapsed, double velocity = 0) const;
    /* }}} */

    /* {{{ For the window */
    /* |time| : nanoseconds, of Utils::GetTick() */
    static void Frame(uint64_t time);
    /* Does one need a frame */
    static bool NeedsFrame(uint64_t time);
    /* When NeedsFrame() is false : in how many nanoseconds one will (its delay is over), UINT64_MAX when none waits */
    static uint64_t NextFrame(uint64_t time);
    /* }}} */

    /* {{{ For the canvases */
    static AnimatedTrack *Find(const CanvasHandler *canvas, AnimatedProperty property);
    /* The canvas is gone, or something else decides of its properties */
    static void Forget(CanvasHandler *canvas);
    /* Nothing animates this property any more : it stays where it is */
    static void Release(CanvasHandler *canvas, AnimatedProperty property);

    /* What JS reads : |value|, or what it will be */
    static double End(const CanvasHandler *canvas, AnimatedProperty property, double value)
    {
        const AnimatedTrack *track = Find(canvas, property);

        return track ? track->end() : value;
    }
    /* }}} */

protected:
    /* It animates something else than canvases, given at each frame */
    virtual bool hasMore() const
    {
        return false;
    }

    virtual void onFrame()
    {
    }

    /* Can delete the animation */
    virtual void onOver(bool finished)
    {
    }

private:
    friend struct AnimatedTrack;
    friend class AnimatedSetter;

    enum State : uint8_t
    {
        /* Until start() */
        kNew,
        kRunning,
        kPaused,
        kOver
    };

    static void Detach(AnimatedTrack *track);

    double total() const;
    void sample(uint64_t time);
    void apply();
    void over(bool finished);
    void addToRunning();
    void removeFromRunning();

    static Animation *s_Block;
    static std::vector<Animation *> s_Running;

    Easing m_Easing;
    Options m_Options;
    /* The seconds of the spring in one of the animation, when it's given another duration than its own */
    double m_SpringRate = 1;
    State m_State = kNew;
    /* The block this one is in */
    Animation *m_Outer = nullptr;
    std::vector<std::unique_ptr<AnimatedTrack>> m_Tracks;
    size_t m_Alive   = 0;
    double m_Elapsed = 0;
    /* The time of the last sample, 0 before the first and after a pause */
    uint64_t m_Last = 0;
};
// }}}

} // namespace Graphics
} // namespace Nidium

#endif
