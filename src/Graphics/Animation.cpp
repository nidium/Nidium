/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/Animation.h"

#include <algorithm>
#include <cmath>

#include <yoga/node/Node.h>

#include "Graphics/CanvasHandler.h"

namespace Nidium {
namespace Graphics {

// {{{ Easing
/* A spring is over when it's this near of its end, in the distance it had to go, and stays there */
static constexpr double kSpringRest = 0.0005;
/* One that is never at rest (no damping) is stopped */
static constexpr double kSpringLongest = 20;

Easing::Easing(Kind kind, Mode mode, double a, double b, double c, double d)
    : m_Kind(kind), m_Mode(mode), m_A(a), m_B(b), m_C(c), m_D(d)
{
}

Easing::Easing(std::vector<float> table) : m_Kind(kTable), m_Table(std::move(table))
{
}

static double Bounce(double t)
{
    const double n = 7.5625, d = 2.75;

    if (t < 1 / d) {
        return n * t * t;
    }

    if (t < 2 / d) {
        t -= 1.5 / d;
        return n * t * t + 0.75;
    }

    if (t < 2.5 / d) {
        t -= 2.25 / d;
        return n * t * t + 0.9375;
    }

    t -= 2.625 / d;

    return n * t * t + 0.984375;
}

/* The start of each curve : the end and the middle are made of it */
static double EaseIn(Easing::Kind kind, double t)
{
    switch (kind) {
        case Easing::kQuad:
            return t * t;
        case Easing::kCubic:
            return t * t * t;
        case Easing::kQuart:
            return t * t * t * t;
        case Easing::kQuint:
            return t * t * t * t * t;
        case Easing::kSine:
            return 1 - cos(t * M_PI / 2);
        case Easing::kExpo:
            return t <= 0 ? 0 : pow(2, 10 * t - 10);
        case Easing::kCirc:
            return 1 - sqrt(std::max(0., 1 - t * t));
        case Easing::kElastic:
            return t <= 0 ? 0 : t >= 1 ? 1 : -pow(2, 10 * t - 10) * sin((t * 10 - 10.75) * (2 * M_PI / 3));
        case Easing::kBack:
            return 2.70158 * t * t * t - 1.70158 * t * t;
        case Easing::kBounce:
            return 1 - Bounce(1 - t);
        default:
            return t;
    }
}

/* One coordinate of a curve that goes from 0 to 1 with these two control points */
static double Bezier(double p1, double p2, double u)
{
    return ((1 - 3 * p2 + 3 * p1) * u + (3 * p2 - 6 * p1)) * u * u + 3 * p1 * u;
}

double Easing::at(double t) const
{
    switch (m_Kind) {
        case kLinear:
            return t;
        case kBezier: {
            /* x always grows : where it's |t| is between the two */
            double low = 0, high = 1;

            if (t <= 0 || t >= 1) {
                return t <= 0 ? 0 : 1;
            }

            for (int i = 0; i < 30; i++) {
                const double middle = (low + high) / 2;

                (Bezier(m_A, m_C, middle) < t ? low : high) = middle;
            }

            return Bezier(m_B, m_D, (low + high) / 2);
        }
        case kSteps: {
            const double step = floor(t * m_A) + (m_B ? 1 : 0);

            return t >= 1 ? 1 : std::min(step / m_A, 1.);
        }
        case kSpring:
            return t >= 1 ? 1 : this->spring(t * this->duration() / 1000, 0);
        case kTable: {
            const double at    = std::clamp(t, 0., 1.) * (m_Table.size() - 1);
            const size_t index = std::min(static_cast<size_t>(at), m_Table.size() - 2);

            return m_Table[index] + (m_Table[index + 1] - m_Table[index]) * (at - index);
        }
        default:
            break;
    }

    switch (m_Mode) {
        case kOut:
            return 1 - EaseIn(m_Kind, 1 - t);
        case kInOut:
            return t < 0.5 ? EaseIn(m_Kind, t * 2) / 2 : 1 - EaseIn(m_Kind, 2 - t * 2) / 2;
        default:
            return EaseIn(m_Kind, t);
    }
}

double Easing::spring(double seconds, double velocity) const
{
    const double w = sqrt(m_A), z = m_B / (2 * w);
    /* It starts one unit before its end */
    const double x = -1;

    if (z < 1) {
        const double wd = w * sqrt(1 - z * z);

        return 1 + exp(-z * w * seconds) * (x * cos(wd * seconds) + (velocity + z * w * x) / wd * sin(wd * seconds));
    }

    if (z == 1) {
        return 1 + (x + (velocity + w * x) * seconds) * exp(-w * seconds);
    }

    const double r1 = -w * (z - sqrt(z * z - 1)), r2 = -w * (z + sqrt(z * z - 1));
    const double c = (velocity - r2 * x) / (r1 - r2);

    return 1 + c * exp(r1 * seconds) + (x - c) * exp(r2 * seconds);
}

double Easing::duration(double velocity) const
{
    if (m_Kind != kSpring) {
        return 0;
    }

    if (velocity == 0 && m_Duration > 0) {
        return m_Duration;
    }

    /*
        The last time it's away from its end, from the end : it's never further from it than |most|, which goes down
        by |slows| (see spring() for the three)
    */
    static constexpr double kStep = 240;
    const double w = sqrt(m_A), z = m_B / (2 * w);
    double most = 0, slows = 0, after = kSpringLongest;

    if (z < 1) {
        const double wd = w * sqrt(1 - z * z);

        most  = hypot(1, (velocity - z * w) / wd);
        slows = z * w;
    } else if (z > 1) {
        const double r1 = -w * (z - sqrt(z * z - 1)), r2 = -w * (z + sqrt(z * z - 1));
        const double c = (velocity + r2) / (r1 - r2);

        most  = fabs(c) + fabs(-1 - c);
        slows = -r1;
    }

    if (slows > 0) {
        after = std::min(after, std::max(log(most / kSpringRest) / slows, 0.));
    }

    int step = static_cast<int>(ceil(after * kStep));

    while (step > 0 && !(fabs(1 - this->spring(step / kStep, velocity)) > kSpringRest)) {
        step--;
    }

    const double last = (step + 1) / kStep * 1000;

    if (velocity == 0) {
        m_Duration = last;
    }

    return last;
}
// }}}

// {{{ The properties of a canvas
namespace {

/* What a canvas has for a property. |known| : a number, an animation can start from it or go to it */
struct Shown
{
    double value = NAN;
    bool percent = false;

    bool known() const
    {
        return std::isfinite(value);
    }
};

Shown ReadGap(CanvasHandler *canvas, YGGutter gutter)
{
    const YGValue value = static_cast<YGValue>(
        facebook::yoga::resolveRef(canvas->getYogaNode())->style().gap(facebook::yoga::scopedEnum(gutter)));

    if (value.unit == YGUnitUndefined || value.unit == YGUnitAuto) {
        return {};
    }

    return { value.value, value.unit == YGUnitPercent };
}

void WriteGap(CanvasHandler *canvas, YGGutter gutter, float value)
{
    if (ReadGap(canvas, gutter).percent) {
        YGNodeStyleSetGapPercent(canvas->getYogaNode(), gutter, std::max(0.f, value));
    } else {
        YGNodeStyleSetGap(canvas->getYogaNode(), gutter, std::max(0.f, value));
    }
}

Shown Read(CanvasHandler *canvas, AnimatedProperty property)
{
    switch (property) {
#define X(name, least)                                                                          \
        case AnimatedProperty::k##name:                                                         \
            return { canvas->getProp##name(), canvas->p_##name.isPercentageValue() };
        NIDIUM_ANIMATED_LENGTHS(X)
#undef X
#define X(name, field)                                                                          \
        case AnimatedProperty::k##name:                                                         \
            return { canvas->getTransform().field };
        NIDIUM_ANIMATED_TRANSFORMS(X)
#undef X
        case AnimatedProperty::kOpacity:
            return { canvas->getPropOpacity() };
        case AnimatedProperty::kScrollLeft:
            return { canvas->getScrollLeft() };
        case AnimatedProperty::kScrollTop:
            return { canvas->getScrollTop() };
        case AnimatedProperty::kGap:
            return ReadGap(canvas, YGGutterAll);
        case AnimatedProperty::kRowGap:
            return ReadGap(canvas, YGGutterRow);
        case AnimatedProperty::kColumnGap:
            return ReadGap(canvas, YGGutterColumn);
    }

    return {};
}

/* With the unit it has */
void Write(CanvasHandler *canvas, AnimatedProperty property, double value)
{
    switch (property) {
/* A size under 0 would be none : an easing can go past its end */
#define X(name, least)                                                                          \
        case AnimatedProperty::k##name:                                                         \
            canvas->setProp##name(static_cast<float>(std::max<double>(least, value)));          \
            break;
        NIDIUM_ANIMATED_LENGTHS(X)
#undef X
#define X(name, field)                                                                          \
        case AnimatedProperty::k##name: {                                                       \
            CanvasTransform transform = canvas->getTransform();                                 \
                                                                                                \
            transform.field = value;                                                            \
            canvas->setTransform(transform);                                                    \
            break;                                                                              \
        }
        NIDIUM_ANIMATED_TRANSFORMS(X)
#undef X
        case AnimatedProperty::kOpacity:
            canvas->setPropOpacity(value);
            break;
        case AnimatedProperty::kScrollLeft:
            canvas->setScrollLeft(value);
            break;
        case AnimatedProperty::kScrollTop:
            canvas->setScrollTop(value);
            break;
        case AnimatedProperty::kGap:
            WriteGap(canvas, YGGutterAll, value);
            break;
        case AnimatedProperty::kRowGap:
            WriteGap(canvas, YGGutterRow, value);
            break;
        case AnimatedProperty::kColumnGap:
            WriteGap(canvas, YGGutterColumn, value);
            break;
    }
}

} // namespace

double AnimatedTrack::value(double elapsed) const
{
    const double distance = to - from;
    const double progress = animation->progress(elapsed, distance != 0 ? velocity / distance : 0);

    /* Exactly what was asked, at both ends */
    return progress == 1 ? to : from + distance * progress;
}

double AnimatedTrack::end() const
{
    /* While the block runs, what it reads is what it wrote */
    return animation->m_State != Animation::kNew && animation->m_Options.reverse ? from : to;
}

AnimatedSetter::AnimatedSetter(CanvasHandler *canvas, AnimatedProperty property)
    : m_Canvas(canvas), m_Property(property), m_Active(Animation::s_Block || canvas->m_AnimatedTracks)
{
    if (m_Active) {
        this->begin();
    }
}

AnimatedSetter::~AnimatedSetter()
{
    if (m_Active) {
        this->end();
    }
}

void AnimatedSetter::begin()
{
    const Shown shown    = Read(m_Canvas, m_Property);
    AnimatedTrack *track = Animation::Find(m_Canvas, m_Property);

    m_From    = shown.value;
    m_Percent = shown.percent;

    if (track && track->animation == Animation::s_Block) {
        m_Again = track;
    } else if (track) {
        const Animation *animation = track->animation;
        const double elapsed       = animation->elapsed();

        /* The speed it has now, for a spring that takes it over */
        if (animation->isPlaying() && elapsed >= 1) {
            m_Velocity = (track->value(elapsed) - track->value(elapsed - 1)) * 1000 * animation->m_Options.speed;
        }

        Animation::Detach(track);
    }
}

void AnimatedSetter::end()
{
    Animation *block = Animation::s_Block;
    const Shown to   = Read(m_Canvas, m_Property);

    if (!block) {
        return;
    }

    /* From nothing, or from points to a percentage : there is nothing in between, it's set */
    if (!to.known() || !std::isfinite(m_From) || to.percent != m_Percent) {
        if (m_Again) {
            Animation::Detach(m_Again);
        }

        return;
    }

    if (m_Again) {
        m_Again->to = to.value;
    } else if (to.value != m_From) {
        auto track = std::make_unique<AnimatedTrack>();

        track->animation = block;
        track->canvas    = m_Canvas;
        track->property  = m_Property;
        track->from      = m_From;
        track->to        = to.value;
        track->velocity  = m_Velocity;
        track->next      = m_Canvas->m_AnimatedTracks;

        m_Canvas->m_AnimatedTracks = track.get();
        block->m_Tracks.push_back(std::move(track));
        block->m_Alive++;
    }

    Write(m_Canvas, m_Property, m_From);
}
// }}}

// {{{ Animation
Animation *Animation::s_Block = nullptr;
std::vector<Animation *> Animation::s_Running;

Animation::~Animation()
{
    this->removeFromRunning();

    for (auto &track : m_Tracks) {
        Detach(track.get());
    }
}

void Animation::beginBlock()
{
    m_Outer = s_Block;
    s_Block = this;
}

void Animation::endBlock()
{
    s_Block = m_Outer;
    m_Outer = nullptr;
}

void Animation::start(const Options &options)
{
    if (m_State != kNew) {
        return;
    }

    m_Options = options;

    if (m_Options.duration < 0) {
        m_Options.duration = m_Easing.duration();

        /* What it takes over can have a speed, which takes longer to stop */
        for (const auto &track : m_Tracks) {
            if (track->canvas && track->velocity != 0 && track->to != track->from) {
                m_Options.duration = std::max(m_Options.duration,
                                              m_Easing.duration(track->velocity / (track->to - track->from)));
            }
        }
    } else if (m_Easing.isSpring() && m_Options.duration > 0) {
        m_SpringRate = m_Easing.duration() / m_Options.duration;
    }

    m_State = kRunning;

    if (!m_Alive && !this->hasMore()) {
        this->over(true);
        return;
    }

    this->addToRunning();
}

void Animation::pause()
{
    if (m_State == kRunning) {
        m_State = kPaused;
        this->removeFromRunning();
    }
}

void Animation::resume()
{
    if (m_State == kPaused) {
        m_State = kRunning;
        m_Last  = 0;
        this->addToRunning();
    }
}

void Animation::stop()
{
    if (m_State == kRunning || m_State == kPaused) {
        this->over(false);
    }
}

void Animation::finish()
{
    if (m_State != kRunning && m_State != kPaused) {
        return;
    }

    if (m_Options.loops == kEndless) {
        m_Options.loops = 1;
    }

    m_Elapsed = this->total();
    this->apply();
    this->onFrame();

    if (m_State != kOver) {
        this->over(true);
    }
}

double Animation::total() const
{
    if (m_Options.loops == kEndless) {
        return INFINITY;
    }

    return m_Options.delay + m_Options.duration * (m_Options.reverse ? 2 : 1) * m_Options.loops;
}

double Animation::progress(double elapsed, double velocity) const
{
    const double duration = m_Options.duration, cycle = duration * (m_Options.reverse ? 2 : 1);
    double at = elapsed - m_Options.delay;

    if (at < 0) {
        return 0;
    }

    if (elapsed >= this->total() || duration <= 0) {
        return m_Options.reverse ? 0 : 1;
    }

    if (at >= cycle) {
        at       = fmod(at, cycle);
        velocity = 0;
    }

    if (at > duration) {
        at = cycle - at;
    }

    if (m_Easing.isSpring()) {
        return at >= duration ? 1 : m_Easing.spring(at / 1000 * m_SpringRate, velocity / m_SpringRate);
    }

    return m_Easing.at(at / duration);
}

void Animation::apply()
{
    for (size_t i = 0; i < m_Tracks.size(); i++) {
        const AnimatedTrack *track = m_Tracks[i].get();

        if (track->canvas) {
            Write(track->canvas, track->property, track->value(m_Elapsed));
        }
    }
}

void Animation::sample(uint64_t time)
{
    if (m_Last) {
        m_Elapsed += (time - m_Last) / 1000000. * m_Options.speed;
    }

    m_Last = time;

    /* All it had was taken by others */
    if (!m_Alive && !this->hasMore()) {
        this->over(false);
        return;
    }

    if (m_Elapsed < m_Options.delay) {
        return;
    }

    this->apply();
    this->onFrame();

    /* (which can have paused it, or stopped it) */
    if (m_State == kRunning && m_Elapsed >= this->total()) {
        this->over(true);
    }
}

void Animation::over(bool finished)
{
    m_State = kOver;
    this->removeFromRunning();

    for (auto &track : m_Tracks) {
        Detach(track.get());
    }

    this->onOver(finished);
}

void Animation::addToRunning()
{
    s_Running.push_back(this);
}

void Animation::removeFromRunning()
{
    /* Only emptied : Frame() can be going through them */
    std::replace(s_Running.begin(), s_Running.end(), this, static_cast<Animation *>(nullptr));
}

void Animation::Frame(uint64_t time)
{
    /* One that ends can start others, which start now */
    for (size_t i = 0; i < s_Running.size(); i++) {
        if (s_Running[i]) {
            s_Running[i]->sample(time);
        }
    }

    std::erase(s_Running, nullptr);
}

bool Animation::NeedsFrame(uint64_t time)
{
    for (const Animation *animation : s_Running) {
        if (!animation) {
            continue;
        }

        if (!animation->m_Last || animation->m_Elapsed >= animation->m_Options.delay
            || (time > animation->m_Last
                && animation->m_Elapsed + (time - animation->m_Last) / 1000000. * animation->m_Options.speed
                       >= animation->m_Options.delay)) {
            return true;
        }
    }

    return false;
}

uint64_t Animation::NextFrame(uint64_t time)
{
    double next = INFINITY;

    for (const Animation *animation : s_Running) {
        if (animation && animation->m_Last && animation->m_Options.speed > 0) {
            const double since = time > animation->m_Last
                                     ? (time - animation->m_Last) / 1000000.
                                     : 0;

            next = std::min(next,
                            (animation->m_Options.delay - animation->m_Elapsed)
                                    / animation->m_Options.speed
                                - since);
        }
    }

    return next == INFINITY
               ? UINT64_MAX
               : static_cast<uint64_t>(std::max(next, 0.) * 1000000);
}

AnimatedTrack *Animation::Find(const CanvasHandler *canvas, AnimatedProperty property)
{
    AnimatedTrack *track = canvas->m_AnimatedTracks;

    while (track && track->property != property) {
        track = track->next;
    }

    return track;
}

void Animation::Detach(AnimatedTrack *track)
{
    if (!track->canvas) {
        return;
    }

    AnimatedTrack **link = &track->canvas->m_AnimatedTracks;

    while (*link != track) {
        link = &(*link)->next;
    }

    *link         = track->next;
    track->canvas = nullptr;
    track->animation->m_Alive--;
}

void Animation::Forget(CanvasHandler *canvas)
{
    while (canvas->m_AnimatedTracks) {
        Detach(canvas->m_AnimatedTracks);
    }
}

void Animation::Release(CanvasHandler *canvas, AnimatedProperty property)
{
    if (AnimatedTrack *track = Find(canvas, property)) {
        Detach(track);
    }
}
// }}}

} // namespace Graphics
} // namespace Nidium
