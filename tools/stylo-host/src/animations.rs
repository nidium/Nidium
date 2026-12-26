//! What moves : the transitions, the animations of CSS and the ones of the scripts, and how a box is drawn
//! while it moves without another style

use style::animation::{Animation, AnimationState, ElementAnimationSet, KeyframesIterationState};
use style::computed_value_flags::ComputedValueFlags;
use style::parser::Parse;
use style::properties::longhands::animation_direction::computed_value::single_value::T as AnimationDirection;
use style::properties::longhands::animation_fill_mode::computed_value::single_value::T as AnimationFillMode;
use style::stylesheets::CssRule;
use style::values::generics::easing::TimingKeyword;

use super::*;

/// When an animation of a script is played, in seconds : |started_at| is the end of its delay
#[repr(C)]
pub struct Timing {
    pub started_at: f64,
    pub duration: f64,
    pub iterations: f64,
    /// The iterations it's paused at, NaN when it isn't
    pub paused: f64,
    /// 0 : normal, 1 : reverse, 2 : alternate, 3 : alternate-reverse
    pub direction: u32,
    /// 0 : none, 1 : forwards, 2 : backwards, 3 : both. And 4 : what has nothing in between isn't animated
    pub fill: u32,
}

impl Timing {
    fn direction(&self) -> AnimationDirection {
        match self.direction {
            1 => AnimationDirection::Reverse,
            2 => AnimationDirection::Alternate,
            3 => AnimationDirection::AlternateReverse,
            _ => AnimationDirection::Normal,
        }
    }

    fn give(&self, one: &mut Animation, now: f64) {
        let fill = match self.fill & 3 {
            1 => AnimationFillMode::Forwards,
            2 => AnimationFillMode::Backwards,
            3 => AnimationFillMode::Both,
            _ => AnimationFillMode::None,
        };
        let paused = (!self.paused.is_nan()).then_some(self.paused);

        one.duration = self.duration;
        one.started_at = self.started_at;
        one.fill_mode = fill;
        one.direction = self.direction();
        one.current_direction = match one.direction {
            AnimationDirection::Normal | AnimationDirection::Alternate => AnimationDirection::Normal,
            _ => AnimationDirection::Reverse,
        };
        one.iteration_state = if self.iterations.is_infinite() {
            KeyframesIterationState::Infinite(0.)
        } else {
            KeyframesIterationState::Finite(0., self.iterations)
        };
        one.state = match paused {
            Some(progress) => AnimationState::Paused(progress),
            None if self.started_at > now => AnimationState::Pending,
            None => AnimationState::Running,
        };
        one.iterate_by(paused.unwrap_or((now - self.started_at) / self.duration));
    }
}

/// "ease-out", "cubic-bezier(...)" : none for what isn't one
pub fn timing_function(text: &str) -> Option<TimingFunction> {
    let url = blank();
    let mut context = ParserContext::new(
        Origin::Author,
        &url,
        Some(CssRuleType::Style),
        ParsingMode::DEFAULT,
        QuirksMode::NoQuirks,
        Default::default(),
        None,
        None,
        Default::default(),
    );

    Parser::new(text)
        .parse_entirely(|input| style::values::specified::TimingFunction::parse(&mut context, input))
        .ok()
        .map(|function| function.to_computed_value_without_context())
}

/// How a box is drawn while it moves without another style : see drawn()
#[derive(Clone)]
#[repr(C)]
pub struct Moved {
    pub node: u32,
    pub values: [f32; 16],
}

#[derive(Clone, Copy, Debug, PartialEq)]
pub enum TransitionStep {
    Run,
    Start,
    End,
    Cancel,
    /* The ones of a CSS animation */
    AnimationStart,
    AnimationIteration,
    AnimationEnd,
    AnimationCancel,
}

pub struct TransitionEvent {
    pub node: u32,
    pub step: TransitionStep,
    /// Or the name of the animation
    pub property: String,
    /// Seconds, without the delay
    pub elapsed: f64,
}

pub(crate) fn running(set: &ElementAnimationSet) -> impl Iterator<Item = &style::animation::Transition> {
    set.transitions.iter().filter(|one| one.state == AnimationState::Running)
}

/// What draws a box once it's laid out
pub(crate) fn only_drawn(property: PropertyDeclarationId) -> bool {
    matches!(
        property,
        PropertyDeclarationId::Longhand(
            LonghandId::Opacity | LonghandId::Transform | LonghandId::Translate | LonghandId::Rotate | LonghandId::Scale
        )
    )
}

/// Does an !important rule set one of them ? It's above the animations.
pub(crate) fn drawn_as_told(style: &ComputedValues) -> bool {
    let guard = |rule: &style::rule_tree::StrongRuleNode| {
        rule.style_source().is_some_and(|source| {
            let block = source.get();
            let block = unsafe { block.read_unchecked() };

            block.declaration_importance_iter().any(|(one, importance)| importance.important() && only_drawn(one.id()))
        })
    };

    style
        .rules()
        .self_and_ancestors()
        .take_while(|rule| rule.cascade_level().origin() != style::rule_tree::CascadeOrigin::Animations)
        .any(|rule| rule.cascade_level().is_important() && guard(rule))
}

/// Does it only change the pixels of what the element draws, and of what it has ? (not a shadow nor a filter, which can
/// reach further)
pub(crate) fn painted_in_place(property: PropertyDeclarationId) -> bool {
    use LonghandId::*;

    matches!(
        property,
        PropertyDeclarationId::Longhand(
            Opacity
                | Color
                | BackgroundColor
                | BackgroundImage
                | BackgroundPositionX
                | BackgroundPositionY
                | BackgroundSize
                | BackgroundRepeat
                | BackgroundOrigin
                | BackgroundClip
                | BackgroundAttachment
                | BorderTopColor
                | BorderRightColor
                | BorderBottomColor
                | BorderLeftColor
                | BorderTopLeftRadius
                | BorderTopRightRadius
                | BorderBottomLeftRadius
                | BorderBottomRightRadius
                | OutlineColor
        )
    )
}

/// Is an element styled, and displayed ? What is in one that isn't has no style.
pub(crate) fn displayed(nodes: &[Node], index: u32) -> bool {
    nodes[index as usize]
        .data
        .get()
        .is_some_and(|data| data.styles.get_primary().is_some_and(|style| !style.get_box().get_display().is_none()))
}

/// What the style asked for stops. What a script did goes on, wherever its element is.
pub(crate) fn cancel_own(set: &mut ElementAnimationSet) {
    for one in set.animations.iter_mut().filter(|one| one.script == 0) {
        one.state = AnimationState::Canceled;
    }

    for one in set.transitions.iter_mut().filter(|one| one.state != AnimationState::Finished) {
        one.state = AnimationState::Canceled;
    }
}

/// What happened to the ones of |node| is told. False when nothing is left of them
pub(crate) fn follow(set: &mut ElementAnimationSet, node: u32, nodes: &[Node], now: f64, events: &mut Vec<TransitionEvent>) -> bool {
    if !displayed(nodes, node) {
        set.animations.retain(|one| one.script != 0 || one.state != AnimationState::Finished);
        cancel_own(set);
    }

    for one in set.transitions.iter_mut() {
        if one.state == AnimationState::Canceled {
            /* (one that comes and goes in the same flush was never there) */
            if !one.is_new {
                let elapsed = (now - one.start_time).clamp(0., one.property_animation.duration);

                events.push(event(node, TransitionStep::Cancel, one, elapsed));
            }
        } else if one.is_new {
            one.is_new = false;
            events.push(event(node, TransitionStep::Run, one, (-one.delay).max(0.)));
        }
    }

    for one in set.animations.iter_mut() {
        if one.state == AnimationState::Canceled {
            if !one.is_new && one.script == 0 {
                events.push(animation_event(node, TransitionStep::AnimationCancel, one, played(one, now)));
            }
        } else if one.is_new {
            one.is_new = false;

            /* It's paused where it starts, but it has started */
            if matches!(one.state, AnimationState::Paused(progress) if progress >= 0.) {
                events.push(animation_event(node, TransitionStep::AnimationStart, one, (-one.delay).max(0.)));
            }
        }
    }

    set.animations.retain(|one| one.state != AnimationState::Canceled);

    /* The ones that are over are in the style now */
    set.transitions.retain(|one| !matches!(one.state, AnimationState::Canceled | AnimationState::Finished));
    !set.is_empty()
}

/// The way of a box is the same as long as this is
pub(crate) struct WayOf {
    style: Arc<ComputedValues>,
    name: Atom,
    script: u32,
}

impl WayOf {
    fn is(&self, other: &WayOf) -> bool {
        Arc::ptr_eq(&self.style, &other.style) && self.name == other.name && self.script == other.script
    }
}

pub(crate) fn displaces(property: PropertyDeclarationId) -> bool {
    only_drawn(property) && property != PropertyDeclarationId::Longhand(LonghandId::Opacity)
}

pub(crate) fn moves_box(one: &Animation) -> bool {
    one.state == AnimationState::Running && one.properties_changed.iter().any(displaces)
}

/// See Doc::animated()
pub(crate) fn how(set: &ElementAnimationSet) -> u32 {
    let mut any = false;
    let mut movers = 0;
    let mut elsewhere = false;
    let mut look = |property: PropertyDeclarationId| {
        elsewhere |= !painted_in_place(property) && !only_drawn(property);
    };

    for one in running(set) {
        any = true;
        look(one.property_animation.property_id());
        movers += displaces(one.property_animation.property_id()) as u32;
    }

    for one in set.animations.iter().filter(|one| one.state == AnimationState::Running) {
        any = true;
        one.properties_changed.iter().for_each(&mut look);
        movers += moves_box(one) as u32;
    }

    match (any, elsewhere, movers) {
        (false, ..) => 0,
        (_, false, 0) => 2,
        /* (two that aren't at the same point of their way : anywhere) */
        (_, false, 1) => 3,
        _ => 1,
    }
}

/// When something of an animation or of a transition happens next, but for its values
pub(crate) fn next_step(set: &ElementAnimationSet) -> f64 {
    let transitions = set.transitions.iter().map(|one| match one.state {
        AnimationState::Pending => one.start_time,
        AnimationState::Running => one.start_time + one.property_animation.duration,
        _ => f64::INFINITY,
    });
    let animations = set.animations.iter().map(|one| match one.state {
        AnimationState::Pending => one.started_at,
        AnimationState::Running => one.started_at + one.current_iteration_duration(),
        _ => f64::INFINITY,
    });

    transitions.chain(animations).fold(f64::INFINITY, f64::min)
}

/// The values of what moves : a transition is above an animation
pub(crate) fn values_at(set: &ElementAnimationSet, now: f64) -> Vec<AnimationValue> {
    let mut values: Vec<AnimationValue> =
        set.get_value_map_for_active_animations(now).map(|map| map.into_values().collect()).unwrap_or_default();

    let scripts = set.get_values_of_scripts(now);

    for one in running(set) {
        let value = one.calculate_value(now);

        if scripts.contains_key(&value.id().to_owned()) {
            continue;
        }

        values.retain(|own| own.id() != value.id());
        values.push(value);
    }

    values
}

/// Do the transitions and the animations that run only change how the box is drawn once laid out ? It's then moved or faded as it is : the
/// element isn't styled again before they end. Not when one of its children inherits these values, which it doesn't
/// unless it's told to.
pub(crate) fn by_itself(nodes: &[Node], index: u32, set: &ElementAnimationSet) -> bool {
    let node = &nodes[index as usize];
    let mut any = false;

    for one in running(set) {
        any = true;

        if !only_drawn(one.property_animation.property_id()) {
            return false;
        }
    }

    let mut animated = false;

    for one in set.animations.iter().filter(|one| one.state == AnimationState::Running) {
        animated = true;

        if !one.properties_changed.iter().all(only_drawn) {
            return false;
        }
    }

    if !(any || animated) || node.by_style.get() {
        return false;
    }

    if animated && node.data.get().is_some_and(|data| data.styles.get_primary().is_some_and(|style| drawn_as_told(style))) {
        return false;
    }

    let mut child = node.first;

    while child != NONE {
        let own = &nodes[child as usize];

        if own.data.get().is_some_and(|data| {
            data.styles.get_primary().is_some_and(|style| style.flags.contains(ComputedValueFlags::INHERITS_RESET_STYLE))
        }) {
            return false;
        }

        child = own.next;
    }

    true
}

pub(crate) fn event(node: u32, step: TransitionStep, one: &style::animation::Transition, elapsed: f64) -> TransitionEvent {
    /* (the durations are written in single precision : 0.3, not 0.30000001) */
    let elapsed = (elapsed * 1e6).round() / 1e6;

    TransitionEvent { node, step, property: one.property_animation.property_id().name().into_owned(), elapsed }
}

/// The seconds an animation was played for, without its delay
pub(crate) fn played(one: &Animation, now: f64) -> f64 {
    let (KeyframesIterationState::Finite(count, _) | KeyframesIterationState::Infinite(count)) = one.iteration_state;
    let progress = match one.state {
        AnimationState::Paused(progress) => progress * one.duration,
        _ => now - one.started_at,
    };

    (count * one.duration + progress).max(0.)
}

pub(crate) fn animation_event(node: u32, step: TransitionStep, one: &Animation, elapsed: f64) -> TransitionEvent {
    TransitionEvent { node, step, property: one.name.to_string(), elapsed: (elapsed * 1e6).round() / 1e6 }
}

impl Doc {
    /// The time of the next flush, in seconds. The elements whose transitions or animations run are styled again by it.
    /// Returns whether there is one.
    pub fn set_time(&mut self, now: f64) -> bool {
        self.now = now;

        let mut moving = Vec::new();

        for (key, set) in self.animations.sets.write().iter_mut() {
            let node = key.node.0 as u32 - 1;

            if !displayed(&self.nodes, node) {
                continue;
            }

            let mut moves = false;
            let mut hint = RestyleHint::empty();

            for one in set.transitions.iter_mut() {
                if one.state == AnimationState::Pending && now >= one.start_time {
                    one.state = AnimationState::Running;
                    self.transition_events.push(event(node, TransitionStep::Start, one, (-one.delay).max(0.)));
                }

                if one.state == AnimationState::Running {
                    moves = true;

                    if one.has_ended(now) {
                        hint |= RestyleHint::RESTYLE_CSS_TRANSITIONS;
                        one.state = AnimationState::Finished;
                        self.transition_events.push(event(node, TransitionStep::End, one, one.property_animation.duration));
                    }
                }
            }

            for one in set.animations.iter_mut() {
                if one.state == AnimationState::Pending && now >= one.started_at {
                    one.state = AnimationState::Running;

                    if one.script == 0 {
                        self.transition_events.push(animation_event(node, TransitionStep::AnimationStart, one, (-one.delay).max(0.)));
                    }
                }

                if one.state != AnimationState::Running {
                    continue;
                }

                moves = true;

                if one.iterate_if_necessary(now) && !one.has_ended(now) && one.script == 0 {
                    let (KeyframesIterationState::Finite(count, _) | KeyframesIterationState::Infinite(count)) = one.iteration_state;

                    self.transition_events.push(animation_event(node, TransitionStep::AnimationIteration, one, count * one.duration));
                }

                if one.has_ended(now) {
                    let count = match one.iteration_state {
                        KeyframesIterationState::Finite(_, count) | KeyframesIterationState::Infinite(count) => count,
                    };

                    hint |= RestyleHint::RESTYLE_CSS_ANIMATIONS;
                    one.state = AnimationState::Finished;

                    if one.script == 0 {
                        self.transition_events.push(animation_event(node, TransitionStep::AnimationEnd, one, count * one.duration));
                    }
                }
            }

            if moves && !by_itself(&self.nodes, node, set) {
                hint |= RestyleHint::RESTYLE_CSS_TRANSITIONS | RestyleHint::RESTYLE_CSS_ANIMATIONS;
            }

            if !hint.is_empty() {
                moving.push((node, hint));
            }
        }

        for &(node, hint) in &moving {
            self.moving(node, hint);
        }

        self.has_transitions()
    }

    /// Only what moves in |node| is styled by the next flush
    pub(crate) fn moving(&self, node: u32, hint: RestyleHint) {
        if let Some(mut data) = self.nodes[node as usize].data.get_mut() {
            data.hint.insert(hint);
        }

        let mut at = self.nodes[node as usize].parent;

        while at != NONE && !self.nodes[at as usize].moving_descendants.swap(true, Ordering::Relaxed) {
            at = self.nodes[at as usize].parent;
        }
    }

    /// timing_function(), kept : a spring is a long list, that many elements can have
    pub(crate) fn easing(&mut self, text: &str) -> Option<TimingFunction> {
        const KEPT: usize = 64;

        if let Some(easing) = self.easings.get(text) {
            return easing.clone();
        }

        if self.easings.len() >= KEPT {
            self.easings.clear();
        }

        let easing = timing_function(text);

        self.easings.insert(text.into(), easing.clone());

        easing
    }

    /// What an @keyframes that has |css| animates. None when it's nothing.
    pub(crate) fn keyframes(&mut self, css: &str) -> Option<Arc<KeyframesAnimation>> {
        const KEPT: usize = 64;

        if let Some(keyframes) = self.keyframes.get(css) {
            return Some(keyframes.clone());
        }

        let sheet = Stylesheet::from_str(
            &format!("@keyframes a{{{}}}", known(css)),
            self.url.clone(),
            Origin::Author,
            Arc::new(self.guard.wrap(MediaList::empty())),
            self.guard.clone(),
            None,
            None,
            QuirksMode::NoQuirks,
            AllowImportRules::No,
        );
        let guard = self.guard.read();
        let Some(CssRule::Keyframes(rule)) = sheet.contents.read_with(&guard).rules(&guard).first() else {
            return None;
        };
        let keyframes = KeyframesAnimation::from_keyframes(&rule.read_with(&guard).keyframes, None, &guard);

        if keyframes.steps.is_empty() {
            return None;
        }

        let keyframes = Arc::new(keyframes);

        drop(guard);

        if self.keyframes.len() >= KEPT {
            self.keyframes.clear();
        }

        self.keyframes.insert(css.into(), keyframes.clone());

        Some(keyframes)
    }

    /// Plays an animation a script asks for (`Element.animate()`), above the ones of the style : |css| is what an @keyframes
    /// has. |id| isn't 0. False when nothing of it can be animated.
    pub fn animate(&mut self, node: u32, id: u32, css: &str, easing: &str, timing: &Timing) -> bool {
        self.ways.remove(&node);

        let Some(keyframes) = self.keyframes(css) else {
            return false;
        };
        let easing = self.easing(easing).filter(|easing| *easing != TimingFunction::Keyword(TimingKeyword::Linear));
        let mut one = Animation::for_script(id, &keyframes, easing);

        one.smooth = timing.fill & 4 != 0;

        timing.give(&mut one, self.now);
        self.nodes[node as usize].animated.store(true, Ordering::Relaxed);
        self.animations
            .sets
            .write()
            .entry(AnimationSetKey::new_for_non_pseudo(OpaqueNode(node as usize + 1)))
            .or_default()
            .asked
            .push((keyframes, one));
        self.hint(node, RestyleHint::RESTYLE_SELF);

        true
    }

    /// The time of one of them was changed by the script, or it's stopped (no |timing|). False when |node| doesn't have it.
    pub fn time_animation(&mut self, node: u32, id: u32, timing: Option<&Timing>) -> bool {
        let mut known = false;

        {
            let mut sets = self.animations.sets.write();
            let Some(set) = sets.get_mut(&AnimationSetKey::new_for_non_pseudo(OpaqueNode(node as usize + 1))) else {
                return false;
            };

            if timing.is_none() {
                set.asked.retain(|(_, one)| one.script != id);
            }

            for one in set.asked.iter_mut().map(|(_, one)| one).chain(set.animations.iter_mut()).filter(|one| one.script == id) {
                known = true;

                match timing {
                    Some(timing) => timing.give(one, self.now),
                    None => one.state = AnimationState::Canceled,
                }
            }
        }

        if known {
            self.moving(node, RestyleHint::RESTYLE_CSS_ANIMATIONS);
        }

        known
    }

    /// How the element is animated now : 0 (it isn't), 1 (what is around can change, or it isn't known), 2 (only its pixels),
    /// 3 (it's also moved, see way())
    pub fn animated(&self, index: u32) -> u32 {
        let sets = self.animations.sets.read();

        match sets.get(&AnimationSetKey::new_for_non_pseudo(OpaqueNode(index as usize + 1))) {
            Some(set) if displayed(&self.nodes, index) => how(set),
            _ => 0,
        }
    }

    /// The elements something animates now, in |found|
    pub fn running(&mut self) {
        let sets = self.animations.sets.read();

        self.found.clear();
        self.found.extend(
            sets.iter()
                .map(|(key, set)| (key.node.0 as u32 - 1, set))
                .filter(|(node, set)| how(set) != 0 && displayed(&self.nodes, *node))
                .map(|(node, _)| node),
        );
    }

    /// Where the box of an element that is moved goes, from the start to the end : in |moved|
    pub fn way(&mut self, index: u32) {
        const STEPS: u32 = 32;

        let mut moved = std::mem::take(&mut self.moved);
        let known = self.way_of(index);

        moved.clear();

        if let (Some(key), Some((of, way))) = (&known, self.ways.get(&index)) {
            if key.is(of) {
                moved.extend_from_slice(way);
                self.moved = moved;
                return;
            }
        }

        if let Some(set) = self.animations.sets.read().get(&AnimationSetKey::new_for_non_pseudo(OpaqueNode(index as usize + 1))) {
            let now = values_at(set, self.now);
            let mut alone = ElementAnimationSet::default();
            let once = Timing { started_at: 0., duration: 1., iterations: 1., paused: f64::NAN, direction: 0, fill: 3 };

            for one in set.animations.iter().filter(|one| moves_box(one)) {
                let mut one = one.clone();

                once.give(&mut one, 0.);
                alone.animations.push(one);
            }

            for one in running(set).filter(|one| displaces(one.property_animation.property_id())) {
                let mut one = one.clone();

                one.start_time = 0.;
                one.property_animation.duration = 1.;
                alone.transitions.push(one);
            }

            for step in 0..=STEPS {
                /* (not the end itself, where it isn't animated anymore) */
                let mut values = values_at(&alone, (step as f64 / STEPS as f64).min(0.999999));

                values.extend(now.iter().filter(|own| !values.iter().any(|one| one.id() == own.id())).cloned().collect::<Vec<_>>());

                if let Some(values) = self.drawn_with(index, &values) {
                    moved.push(Moved { node: index, values });
                }
            }
        }

        if let Some(key) = known {
            self.ways.insert(index, (key, moved.clone()));
        }

        self.moved = moved;
    }

    /// What the way of an element depends on. None when it's on more than its style and one animation.
    pub(crate) fn way_of(&self, index: u32) -> Option<WayOf> {
        let sets = self.animations.sets.read();
        let set = sets.get(&AnimationSetKey::new_for_non_pseudo(OpaqueNode(index as usize + 1)))?;
        let mut movers = set
            .animations
            .iter()
            .filter(|one| one.state != AnimationState::Canceled && one.properties_changed.iter().any(displaces));
        let one = movers.next()?;

        if movers.next().is_some() || running(set).any(|one| displaces(one.property_animation.property_id())) {
            return None;
        }

        let style = self.nodes[index as usize].data.get()?.styles.get_primary()?.clone();

        Some(WayOf { style, name: one.name.clone(), script: one.script })
    }

    /// When something happens to what is animated, but for the values : the next frame when none of it can be seen
    pub fn next_step(&self) -> f64 {
        self.animations
            .sets
            .read()
            .iter()
            .filter(|(key, _)| displayed(&self.nodes, key.node.0 as u32 - 1))
            .fold(f64::INFINITY, |next, (_, set)| next.min(next_step(set)))
    }

    /// The boxes that move without another style, as they are drawn now : in |moved|
    pub fn moves(&mut self) {
        let mut moved = std::mem::take(&mut self.moved);

        moved.clear();

        for (key, set) in self.animations.sets.read().iter() {
            let node = key.node.0 as u32 - 1;

            if by_itself(&self.nodes, node, set) {
                if let Some(values) = self.drawn_with(node, &values_at(set, self.now)) {
                    moved.push(Moved { node, values });
                }
            }
        }

        self.moved = moved;
    }

    /// The box of |index| isn't all in its canvas : what moves it gives it a style at each frame
    pub fn move_by_style(&mut self, index: u32) {
        self.nodes[index as usize].by_style.set(true);
    }

    /// The value of a property that moves without its style, as text
    pub(crate) fn moving_value(&self, index: u32, property: &str) -> Option<String> {
        if !self.nodes[index as usize].animated.load(Ordering::Relaxed) {
            return None;
        }

        let sets = self.animations.sets.read();
        let set = sets.get(&AnimationSetKey::new_for_non_pseudo(OpaqueNode(index as usize + 1)))?;

        if !by_itself(&self.nodes, index, set) {
            return None;
        }

        let value = values_at(set, self.now).into_iter().find(|one| one.id().name() == property)?;
        let mut out = String::new();

        value.uncompute().to_css(&mut out).ok()?;
        Some(out)
    }

    /// When the next one moves, in seconds : 0 when one runs, infinity when there is none
    pub fn next_transition(&self) -> f64 {
        let sets = self.animations.sets.read();

        let shown = || sets.iter().filter(|(key, _)| displayed(&self.nodes, key.node.0 as u32 - 1)).map(|(_, set)| set);
        let transitions = shown().flat_map(|set| set.transitions.iter()).map(|one| (&one.state, one.start_time));
        let animations = shown().flat_map(|set| set.animations.iter()).map(|one| (&one.state, one.started_at));

        transitions.chain(animations).fold(f64::INFINITY, |next, (state, start)| match state {
            AnimationState::Pending => next.min(start),
            AnimationState::Running => 0.,
            _ => next,
        })
    }

    /// Is there one that runs, or waits for its delay
    pub fn has_transitions(&self) -> bool {
        self.animations.sets.read().values().any(|set| set.needs_animation_ticks())
    }

    /// The transitions and the animations a flush made or canceled
    pub(crate) fn follow_transitions(&mut self) {
        let events = &mut self.transition_events;
        let nodes = &self.nodes;
        let now = self.now;

        /* ::before and ::after aren't displayed */
        self.animations
            .sets
            .write()
            .retain(|key, set| key.pseudo_element.is_none() && follow(set, key.node.0 as u32 - 1, nodes, now, events));
    }

    /// What leaves the document has no style before the one it gets when it's put back : nothing goes from one to the other
    pub(crate) fn forget_styles(&mut self, index: u32) {
        let node = &mut self.nodes[index as usize];
        let moves = node.animated.load(Ordering::Relaxed) || node.data.get().is_some_and(|data| {
            data.styles.get_primary().is_some_and(|style| style.get_ui().specifies_transitions() || style.get_ui().specifies_animations())
        });

        if moves {
            node.data.clear();
        }

        let mut child = node.first;

        if node.animated.load(Ordering::Relaxed) {
            let mut sets = self.animations.sets.write();
            let key = AnimationSetKey::new_for_non_pseudo(OpaqueNode(index as usize + 1));

            if let Some(set) = sets.get_mut(&key) {
                cancel_own(set);

                if !follow(set, index, &self.nodes, self.now, &mut self.transition_events) {
                    sets.remove(&key);
                }
            }
        }

        while child != NONE {
            self.forget_styles(child);
            child = self.nodes[child as usize].next;
        }
    }
}
