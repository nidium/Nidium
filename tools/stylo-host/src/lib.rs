//! A host for Stylo, the style engine of Servo and Firefox, for nidium:
//! a tree of nodes that is told what the DOM of nidium is told (elements that come
//! and go, classes, ids, attributes, states), stylesheets as text, and one call that styles
//! what has to be (`Doc::flush()`).
//!
//! The traits it implements for Stylo, and what it does of a tree that changes, follow what
//! Blitz does (https://github.com/DioxusLabs/blitz, packages/blitz-dom/src/stylo, MIT or
//! Apache-2.0), cut down to what an element of nidium is.

#![allow(unsafe_code)]

use std::cell::{Cell, UnsafeCell};
use std::collections::HashMap;
use std::ptr::NonNull;
use std::sync::{Mutex, OnceLock};
use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};

use app_units::Au;
use euclid::{Scale, SideOffsets2D};
use euclid::default::Size2D as PlainSize2D;
use euclid::Size2D;
use selectors::attr::{AttrSelectorOperation, CaseSensitivity, NamespaceConstraint};
use selectors::bloom::{BLOOM_HASH_MASK, BloomFilter};
use selectors::matching::{ElementSelectorFlags, MatchingContext, QuirksMode, VisitedHandlingMode};
use selectors::parser::SelectorList;
use selectors::sink::Push;
use selectors::OpaqueElement;
use style::CaseSensitivityExt;
use style::properties::longhands::animation_direction::computed_value::single_value::T as AnimationDirection;
use style::properties::longhands::animation_fill_mode::computed_value::single_value::T as AnimationFillMode;
use style::parser::Parse;
use style::stylesheets::keyframes_rule::KeyframesAnimation;
use style::stylesheets::CssRule;
use style::values::computed::easing::TimingFunction;
use style::values::generics::easing::TimingKeyword;
use style::animation::{Animation, AnimationSetKey, AnimationState, DocumentAnimationSet, ElementAnimationSet, KeyframesIterationState};
use style::properties::animated_properties::AnimationValue;
use style::computed_value_flags::ComputedValueFlags;
use style::applicable_declarations::ApplicableDeclarationBlock;
use style::bloom::each_relevant_element_hash;
use style::context::{
    RegisteredSpeculativePainter, RegisteredSpeculativePainters, SharedStyleContext, StyleContext,
};
use style::data::{ElementDataMut, ElementDataRef, ElementDataWrapper};
use style::device::Device;
use style::device::servo::{FontMetricsProvider, MediaData};
use style::dom_apis;
use style::dom::{LayoutIterator, NodeInfo, OpaqueNode, TDocument, TElement, TNode, TShadowRoot};
use style::font_metrics::FontMetrics;
use style::global_style_data::GLOBAL_STYLE_DATA;
use style::invalidation::element::invalidation_map::{
    Dependency, DependencyInvalidationKind, InvalidationMap, NormalDependencyInvalidationKind,
};
use style::invalidation::element::restyle_hints::RestyleHint;
use style::media_queries::{MediaList, MediaType};
use style::properties::style_structs::Font;
use style::properties::{
    ComputedValues, Importance, LonghandId, LonghandIdSet, PropertyDeclarationBlock, PropertyDeclarationId, PropertyId, ShorthandId,
};
use style::queries::values::{
    PrefersColorScheme, PrefersContrast, PrefersReducedMotion, PrefersReducedTransparency,
};
use style::attr::{AttrIdentifier, AttrValue};
use style::selector_parser::SelectorParser;
use style::selector_parser::{
    AttrValue as SelectorAttrValue, NonTSPseudoClass, PseudoElement, RestyleDamage, SelectorImpl, ServoElementSnapshot,
    SnapshotFlags, SnapshotMap,
};
use style::servo::media_features::PointerCapabilities;
use style::servo_arc::{Arc, ArcBorrow};
use style::shared_lock::{Locked, SharedRwLock, StylesheetGuards};
use style::stylesheets::scope_rule::ImplicitScopeRoot;
use style::stylesheets::import_rule::{ImportLayer, ImportSheet, ImportSupportsCondition};
use style::stylesheets::supports_rule::parse_condition_or_declaration;
use style::stylesheets::{
    AllowImportRules, CssRuleType, CustomMediaEvaluator, DocumentStyleSheet, ImportRule, Origin, Stylesheet,
    StylesheetLoader, UrlExtraData,
};
use style::parser::ParserContext;
use style::values::CssUrl;
use style_traits::ParsingMode;
use cssparser::{Parser, SourceLocation};
use style::stylist::Stylist;
use style::thread_state::{self, ThreadState};
use style::traversal::{DomTraversal, recalc_style_at};
use style::traversal_flags::TraversalFlags;
use style::values::computed::font::{GenericFontFamily, QueryFontMetricsFlags};
use style::color::{AbsoluteColor, ColorSpace};
use style::values::computed::{CSSPixelLength, Length};
use style::values::{AtomIdent, AtomString, GenericAtomIdent};
use style::{Atom, LocalName as StyleLocalName, Namespace as StyleNamespace};
use style_dom::ElementState;
use web_atoms::{LocalName, LocalNameStaticSet, Namespace, NamespaceStaticSet, local_name, ns};

pub mod capi;

// {{{ Nodes
const NONE: u32 = u32::MAX;

/// What Stylo keeps on an element (its styles, what has to be styled again), made when it's first styled.
#[derive(Default)]
struct StyloData(UnsafeCell<Option<ElementDataWrapper>>);

impl StyloData {
    fn has(&self) -> bool {
        unsafe { &*self.0.get() }.is_some()
    }

    fn get(&self) -> Option<ElementDataRef<'_>> {
        unsafe { &*self.0.get() }.as_ref().map(|data| data.borrow())
    }

    fn get_mut(&self) -> Option<ElementDataMut<'_>> {
        unsafe { &mut *self.0.get() }.as_mut().map(|data| data.borrow_mut())
    }

    fn ensure(&self) -> ElementDataMut<'_> {
        if !self.has() {
            unsafe { *self.0.get() = Some(ElementDataWrapper::default()) };
        }

        self.get_mut().unwrap()
    }

    fn clear(&self) {
        unsafe { *self.0.get() = None };
    }
}

/// What the rules with a ":has()" are about, for a change to be looked at only when one may be
#[derive(Default)]
struct Has {
    used: bool,
    /// One looks at the siblings that follow its element (":has(+ a)", ":has(~ a b)")
    siblings: Cell<bool>,
    /// One is followed by a sibling : "a:has(b) + c"
    followed: bool,
}

/// What a change of an attribute may do
fn of_attribute(map: &InvalidationMap, name: &LocalName) -> Option<bool> {
    let mut found = None;

    for dependency in map.other_attribute_affecting_selectors.get(name).into_iter().flatten() {
        join(&mut found, dependency);
    }

    found
}

/// What a change may do, from a dependency on what changed : |found| is whether a sibling of the element that
/// has the ":has()" may be concerned (None : nothing is)
fn join(found: &mut Option<bool>, dependency: &Dependency) {
    let mut last = dependency;
    let mut followed = false;

    while let Some(next) = last.next.as_ref().and_then(|next| next.slice().first()) {
        last = next;
        followed |= matches!(
            last.invalidation_kind(),
            DependencyInvalidationKind::Normal(NormalDependencyInvalidationKind::Siblings)
        );
    }

    *found = Some(found.unwrap_or(false) || followed);
}

pub struct Node {
    doc: *const Doc,
    index: u32,
    parent: u32,
    first: u32,
    last: u32,
    prev: u32,
    next: u32,
    /// The document itself is the node 0, which isn't an element, nor what holds elements out of it (see set_holder())
    element: bool,
    /// What it has are roots : the document, or another one
    document: bool,
    free: bool,
    /// Nothing refers to it anymore : released once it's out of any tree
    released: bool,
    name: LocalName,
    ns: Namespace,
    id: Option<Atom>,
    classes: Vec<Atom>,
    /// The attributes are there, and say nothing : class="", id=""
    empty_class: bool,
    empty_id: bool,
    attrs: Vec<(LocalName, String)>,
    state: ElementState,
    has_text: bool,
    style_attribute: Option<Arc<Locked<PropertyDeclarationBlock>>>,
    changing: Option<Changing>,
    data: StyloData,
    flags: Cell<ElementSelectorFlags>,
    dirty_descendants: AtomicBool,
    /// Something in it has a transition or an animation whose value is another one
    moving_descendants: AtomicBool,
    /// It has, or had, transitions or animations
    animated: AtomicBool,
    /// What moves it needs its style at each frame, whatever it changes (see by_itself())
    by_style: Cell<bool>,
    has_snapshot: Cell<bool>,
    handled_snapshot: AtomicBool,
}

impl Node {
    fn new(doc: *const Doc, index: u32, element: bool, name: &str) -> Node {
        Node {
            doc,
            index,
            parent: NONE,
            first: NONE,
            last: NONE,
            prev: NONE,
            next: NONE,
            element,
            document: !element,
            free: false,
            released: false,
            name: LocalName::from(name),
            ns: ns!(),
            id: None,
            classes: Vec::new(),
            empty_class: false,
            empty_id: false,
            attrs: Vec::new(),
            state: ElementState::READONLY,
            has_text: false,
            style_attribute: None,
            changing: None,
            moving_descendants: AtomicBool::new(false),
            animated: AtomicBool::new(false),
            by_style: Cell::new(false),
            data: StyloData::default(),
            flags: Cell::new(ElementSelectorFlags::empty()),
            dirty_descendants: AtomicBool::new(false),
            has_snapshot: Cell::new(false),
            handled_snapshot: AtomicBool::new(false),
        }
    }
}

impl Node {
    /// The value of an attribute. The id and the classes aren't with the others.
    fn attribute(&self, name: &LocalName) -> Option<std::borrow::Cow<'_, str>> {
        if *name == local_name!("class") {
            if self.classes.is_empty() {
                return if self.empty_class { Some("".into()) } else { None };
            }

            return Some(self.classes.iter().map(|class| &**class).collect::<Vec<&str>>().join(" ").into());
        }

        if *name == local_name!("id") {
            return match &self.id {
                Some(id) => Some((&**id).into()),
                None => if self.empty_id { Some("".into()) } else { None },
            };
        }

        self.attrs.iter().find(|(own, _)| own == name).map(|(_, value)| value.as_str().into())
    }
}

/// A node as Stylo sees it
#[derive(Clone, Copy)]
pub struct N<'a>(&'a Node);

impl PartialEq for N<'_> {
    fn eq(&self, other: &Self) -> bool {
        std::ptr::eq(self.0, other.0)
    }
}

impl Eq for N<'_> {}

impl std::hash::Hash for N<'_> {
    fn hash<H: std::hash::Hasher>(&self, state: &mut H) {
        state.write_u32(self.0.index)
    }
}

impl std::fmt::Debug for N<'_> {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "<{} #{}>", &*self.0.name, self.0.index)
    }
}

impl<'a> N<'a> {
    fn doc(&self) -> &'a Doc {
        unsafe { &*self.0.doc }
    }

    fn at(&self, index: u32) -> Option<N<'a>> {
        if index == NONE { None } else { Some(N(&self.doc().nodes[index as usize])) }
    }
}
// }}}

// {{{ What Stylo asks of a tree
impl<'a> TDocument for N<'a> {
    type ConcreteNode = N<'a>;

    fn as_node(&self) -> Self::ConcreteNode {
        *self
    }

    fn is_html_document(&self) -> bool {
        true
    }

    fn quirks_mode(&self) -> QuirksMode {
        QuirksMode::NoQuirks
    }

    fn shared_lock(&self) -> &SharedRwLock {
        &self.doc().guard
    }
}

impl NodeInfo for N<'_> {
    fn is_element(&self) -> bool {
        self.0.element
    }

    fn is_text_node(&self) -> bool {
        false
    }
}

impl<'a> TShadowRoot for N<'a> {
    type ConcreteNode = N<'a>;

    fn as_node(&self) -> Self::ConcreteNode {
        *self
    }

    fn host(&self) -> <Self::ConcreteNode as TNode>::ConcreteElement {
        unimplemented!("no shadow trees")
    }

    fn style_data<'b>(&self) -> Option<&'b style::stylist::CascadeData>
    where
        Self: 'b,
    {
        None
    }
}

impl<'a> TNode for N<'a> {
    type ConcreteElement = N<'a>;
    type ConcreteDocument = N<'a>;
    type ConcreteShadowRoot = N<'a>;

    fn parent_node(&self) -> Option<Self> {
        self.at(self.0.parent)
    }

    fn first_child(&self) -> Option<Self> {
        self.at(self.0.first)
    }

    fn last_child(&self) -> Option<Self> {
        self.at(self.0.last)
    }

    fn prev_sibling(&self) -> Option<Self> {
        self.at(self.0.prev)
    }

    fn next_sibling(&self) -> Option<Self> {
        self.at(self.0.next)
    }

    fn owner_doc(&self) -> Self::ConcreteDocument {
        N(&self.doc().nodes[0])
    }

    fn is_in_document(&self) -> bool {
        true
    }

    fn traversal_parent(&self) -> Option<Self::ConcreteElement> {
        self.parent_node().and_then(|node| node.as_element())
    }

    fn opaque(&self) -> OpaqueNode {
        OpaqueNode(self.0.index as usize + 1)
    }

    fn debug_id(self) -> usize {
        self.0.index as usize
    }

    fn as_element(&self) -> Option<Self::ConcreteElement> {
        if self.0.element { Some(*self) } else { None }
    }

    fn as_document(&self) -> Option<Self::ConcreteDocument> {
        if self.0.index == 0 { Some(*self) } else { None }
    }

    fn as_shadow_root(&self) -> Option<Self::ConcreteShadowRoot> {
        None
    }
}

impl selectors::Element for N<'_> {
    type Impl = SelectorImpl;

    fn opaque(&self) -> OpaqueElement {
        OpaqueElement::from_ptr(NonNull::new((self.0.index as usize + 1) as *mut ()).unwrap())
    }

    fn parent_element(&self) -> Option<Self> {
        TNode::traversal_parent(self)
    }

    fn parent_node_is_shadow_root(&self) -> bool {
        false
    }

    fn containing_shadow_host(&self) -> Option<Self> {
        None
    }

    fn is_pseudo_element(&self) -> bool {
        false
    }

    /* Only elements are in this tree : the texts of nidium are a flag on their parent */
    fn prev_sibling_element(&self) -> Option<Self> {
        self.at(self.0.prev)
    }

    fn next_sibling_element(&self) -> Option<Self> {
        self.at(self.0.next)
    }

    fn first_element_child(&self) -> Option<Self> {
        self.at(self.0.first)
    }

    fn is_html_element_in_html_document(&self) -> bool {
        self.0.ns == ns!(html)
    }

    fn has_local_name(&self, name: &LocalName) -> bool {
        self.0.name == *name
    }

    fn has_namespace(&self, ns: &Namespace) -> bool {
        self.0.ns == *ns
    }

    fn is_same_type(&self, other: &Self) -> bool {
        self.0.name == other.0.name && self.0.ns == other.0.ns
    }

    fn attr_matches(
        &self,
        _ns: &NamespaceConstraint<&GenericAtomIdent<NamespaceStaticSet>>,
        local_name: &GenericAtomIdent<LocalNameStaticSet>,
        operation: &AttrSelectorOperation<&AtomString>,
    ) -> bool {
        self.0.attribute(&local_name.0).is_some_and(|value| operation.eval_str(&value))
    }

    fn match_non_ts_pseudo_class(
        &self,
        pseudo: &NonTSPseudoClass,
        _context: &mut MatchingContext<Self::Impl>,
    ) -> bool {
        match *pseudo {
            NonTSPseudoClass::Lang(ref range) => self.match_element_lang(None, range),
            /* There are no custom elements : all of them are */
            NonTSPseudoClass::Defined => true,
            _ => self.0.state.intersects(pseudo.state_flag()),
        }
    }

    fn match_pseudo_element(&self, _pseudo: &PseudoElement, _context: &mut MatchingContext<Self::Impl>) -> bool {
        false
    }

    fn apply_selector_flags(&self, flags: ElementSelectorFlags) {
        let own = flags.for_self();

        if !own.is_empty() {
            self.0.flags.set(self.0.flags.get() | own);

            if own.contains(ElementSelectorFlags::RELATIVE_SELECTOR_SEARCH_DIRECTION_SIBLING) {
                self.doc().has.siblings.set(true);
            }
        }

        let parent = flags.for_parent();

        if !parent.is_empty() {
            if let Some(node) = self.at(self.0.parent) {
                node.0.flags.set(node.0.flags.get() | parent);
            }
        }
    }

    fn is_link(&self) -> bool {
        self.0.state.intersects(ElementState::VISITED_OR_UNVISITED)
    }

    fn is_html_slot_element(&self) -> bool {
        false
    }

    fn has_id(&self, id: &AtomIdent, case_sensitivity: CaseSensitivity) -> bool {
        self.0.id.as_ref().is_some_and(|own| case_sensitivity.eq_atom(own, id))
    }

    fn has_class(&self, name: &AtomIdent, case_sensitivity: CaseSensitivity) -> bool {
        self.0.classes.iter().any(|class| case_sensitivity.eq_atom(class, name))
    }

    fn imported_part(&self, _name: &AtomIdent) -> Option<AtomIdent> {
        None
    }

    fn is_part(&self, _name: &AtomIdent) -> bool {
        false
    }

    fn is_empty(&self) -> bool {
        self.0.first == NONE && !self.0.has_text
    }

    fn is_root(&self) -> bool {
        self.at(self.0.parent).is_some_and(|parent| parent.0.document)
    }

    fn has_custom_state(&self, _name: &AtomIdent) -> bool {
        false
    }

    fn add_element_unique_hashes(&self, filter: &mut BloomFilter) -> bool {
        each_relevant_element_hash(*self, |hash| filter.insert_hash(hash & BLOOM_HASH_MASK));
        true
    }
}

pub struct Children<'a>(Option<N<'a>>);

impl<'a> Iterator for Children<'a> {
    type Item = N<'a>;

    fn next(&mut self) -> Option<N<'a>> {
        let node = self.0?;

        self.0 = node.at(node.0.next);

        Some(node)
    }
}

impl<'a> TElement for N<'a> {
    type ConcreteNode = N<'a>;
    type TraversalChildrenIterator = Children<'a>;

    fn as_node(&self) -> Self::ConcreteNode {
        *self
    }

    fn implicit_scope_for_sheet_in_shadow_root(_host: OpaqueElement, _sheet: usize) -> Option<ImplicitScopeRoot> {
        None
    }

    fn traversal_children(&self) -> LayoutIterator<Self::TraversalChildrenIterator> {
        LayoutIterator(Children(self.at(self.0.first)))
    }

    fn is_html_element(&self) -> bool {
        self.0.ns == ns!(html)
    }

    fn is_mathml_element(&self) -> bool {
        false
    }

    fn is_svg_element(&self) -> bool {
        self.0.ns == ns!(svg)
    }

    fn style_attribute(&self) -> Option<ArcBorrow<'_, Locked<PropertyDeclarationBlock>>> {
        self.0.style_attribute.as_ref().map(|block| block.borrow_arc())
    }

    fn state(&self) -> ElementState {
        self.0.state
    }

    fn has_part_attr(&self) -> bool {
        false
    }

    fn exports_any_part(&self) -> bool {
        false
    }

    fn id(&self) -> Option<&Atom> {
        self.0.id.as_ref()
    }

    fn each_class<F>(&self, mut callback: F)
    where
        F: FnMut(&AtomIdent),
    {
        for class in &self.0.classes {
            callback(AtomIdent::cast(class));
        }
    }

    fn each_attr_name<F>(&self, mut callback: F)
    where
        F: FnMut(&StyleLocalName),
    {
        for (name, _) in &self.0.attrs {
            callback(GenericAtomIdent::cast(name));
        }

        if self.0.id.is_some() || self.0.empty_id {
            callback(GenericAtomIdent::cast(&local_name!("id")));
        }

        if !self.0.classes.is_empty() || self.0.empty_class {
            callback(GenericAtomIdent::cast(&local_name!("class")));
        }
    }

    fn has_dirty_descendants(&self) -> bool {
        self.0.dirty_descendants.load(Ordering::Relaxed)
    }

    fn has_snapshot(&self) -> bool {
        self.0.has_snapshot.get()
    }

    fn handled_snapshot(&self) -> bool {
        self.0.handled_snapshot.load(Ordering::Relaxed)
    }

    unsafe fn set_handled_snapshot(&self) {
        self.0.handled_snapshot.store(true, Ordering::Relaxed);
    }

    unsafe fn set_dirty_descendants(&self) {
        self.0.dirty_descendants.store(true, Ordering::Relaxed);
    }

    unsafe fn unset_dirty_descendants(&self) {
        self.0.dirty_descendants.store(false, Ordering::Relaxed);
    }

    fn store_children_to_process(&self, _n: isize) {
        unimplemented!()
    }

    fn did_process_child(&self) -> isize {
        unimplemented!()
    }

    unsafe fn ensure_data(&self) -> ElementDataMut<'_> {
        self.0.data.ensure()
    }

    unsafe fn clear_data(&self) {
        self.0.data.clear()
    }

    fn has_data(&self) -> bool {
        self.0.data.has()
    }

    fn borrow_data(&self) -> Option<ElementDataRef<'_>> {
        self.0.data.get()
    }

    fn mutate_data(&self) -> Option<ElementDataMut<'_>> {
        self.0.data.get_mut()
    }

    fn skip_item_display_fixup(&self) -> bool {
        false
    }

    fn may_have_animations(&self) -> bool {
        self.0.animated.load(Ordering::Relaxed)
    }

    fn set_may_have_animations(&self) {
        self.0.animated.store(true, Ordering::Relaxed);
    }

    fn has_animation_only_dirty_descendants(&self) -> bool {
        self.0.moving_descendants.load(Ordering::Relaxed)
    }

    unsafe fn set_animation_only_dirty_descendants(&self) {
        self.0.moving_descendants.store(true, Ordering::Relaxed);
    }

    unsafe fn unset_animation_only_dirty_descendants(&self) {
        self.0.moving_descendants.store(false, Ordering::Relaxed);
    }

    fn animation_rule(&self, context: &SharedStyleContext) -> Option<Arc<Locked<PropertyDeclarationBlock>>> {
        if !self.may_have_animations() {
            return None;
        }

        let doc = unsafe { &*self.0.doc };

        context.animations.get_animation_declarations(
            &AnimationSetKey::new_for_non_pseudo(TNode::opaque(self)),
            context.current_time_for_animations,
            &doc.guard,
        )
    }

    fn transition_rule(&self, context: &SharedStyleContext) -> Option<Arc<Locked<PropertyDeclarationBlock>>> {
        if !self.may_have_animations() {
            return None;
        }

        let doc = unsafe { &*self.0.doc };

        context.animations.get_transition_declarations(
            &AnimationSetKey::new_for_non_pseudo(TNode::opaque(self)),
            context.current_time_for_animations,
            &doc.guard,
        )
    }

    fn get_attr(&self, attr: &StyleLocalName, _ns: &StyleNamespace) -> Option<String> {
        self.0.attribute(&attr.0).map(|value| value.into_owned())
    }

    fn has_animations(&self, context: &SharedStyleContext) -> bool {
        self.may_have_animations()
            && context
                .animations
                .sets
                .read()
                .contains_key(&AnimationSetKey::new_for_non_pseudo(TNode::opaque(self)))
    }

    fn has_css_animations(&self, context: &SharedStyleContext, pseudo: Option<PseudoElement>) -> bool {
        self.may_have_animations()
            && context.animations.has_active_animations(&AnimationSetKey::new(TNode::opaque(self), pseudo))
    }

    fn has_css_transitions(&self, context: &SharedStyleContext, pseudo: Option<PseudoElement>) -> bool {
        self.may_have_animations()
            && context.animations.has_active_transitions(&AnimationSetKey::new(TNode::opaque(self), pseudo))
    }

    fn shadow_root(&self) -> Option<N<'a>> {
        None
    }

    fn containing_shadow(&self) -> Option<N<'a>> {
        None
    }

    fn lang_attr(&self) -> Option<SelectorAttrValue> {
        self.0.attrs.iter().find(|(name, _)| *name == local_name!("lang")).map(|(_, value)| value.as_str().into())
    }

    /// The language of an element is the one its closest ancestor says, itself first
    fn match_element_lang(&self, own: Option<Option<SelectorAttrValue>>, range: &style::selector_parser::Lang) -> bool {
        let mut lang = own.unwrap_or_else(|| self.lang_attr());
        let mut at = self.at(self.0.parent);

        while lang.is_none() {
            let Some(node) = at else {
                return false;
            };

            lang = node.lang_attr();
            at = node.at(node.0.parent);
        }

        lang.is_some_and(|lang| style::servo::selector_parser::extended_filtering(&lang, range))
    }

    fn is_html_document_body_element(&self) -> bool {
        self.0.ns == ns!(html)
            && self.0.name == local_name!("body")
            && self.at(self.0.parent).is_some_and(|parent| parent.0.parent == 0)
    }

    fn synthesize_presentational_hints_for_legacy_attributes<'h, V>(
        &self,
        _visited_handling: VisitedHandlingMode,
        _hints: &mut V,
    ) where
        V: Push<ApplicableDeclarationBlock<'h>>,
        Self: 'h,
    {
    }

    fn local_name(&self) -> &LocalName {
        &self.0.name
    }

    fn namespace(&self) -> &Namespace {
        &self.0.ns
    }

    fn query_container_size(&self, _display: &style::values::specified::Display) -> PlainSize2D<Option<Au>> {
        Default::default()
    }

    fn each_custom_state<F>(&self, _callback: F)
    where
        F: FnMut(&AtomIdent),
    {
    }

    fn has_selector_flags(&self, flags: ElementSelectorFlags) -> bool {
        self.0.flags.get().contains(flags)
    }

    fn relative_selector_search_direction(&self) -> ElementSelectorFlags {
        let flags = self.0.flags.get();

        if flags.contains(ElementSelectorFlags::RELATIVE_SELECTOR_SEARCH_DIRECTION_ANCESTOR_SIBLING) {
            ElementSelectorFlags::RELATIVE_SELECTOR_SEARCH_DIRECTION_ANCESTOR_SIBLING
        } else if flags.contains(ElementSelectorFlags::RELATIVE_SELECTOR_SEARCH_DIRECTION_ANCESTOR) {
            ElementSelectorFlags::RELATIVE_SELECTOR_SEARCH_DIRECTION_ANCESTOR
        } else if flags.contains(ElementSelectorFlags::RELATIVE_SELECTOR_SEARCH_DIRECTION_SIBLING) {
            ElementSelectorFlags::RELATIVE_SELECTOR_SEARCH_DIRECTION_SIBLING
        } else {
            ElementSelectorFlags::empty()
        }
    }

    fn compute_layout_damage(_old: &ComputedValues, _new: &ComputedValues) -> RestyleDamage {
        RestyleDamage::empty()
    }
}
// }}}

// {{{ The device, the traversal
#[derive(Debug)]
struct NoFonts;

impl FontMetricsProvider for NoFonts {
    fn query_font_metrics(&self, _vertical: bool, _font: &Font, _size: CSSPixelLength, _flags: QueryFontMetricsFlags) -> FontMetrics {
        FontMetrics::default()
    }

    fn base_size_for_generic(&self, generic: GenericFontFamily) -> Length {
        Length::new(if generic == GenericFontFamily::Monospace { 13.0 } else { 16.0 })
    }
}

/// The edges the system covers (env(safe-area-inset-*)) : top, right, bottom, left, in CSS pixels
type SafeArea = SideOffsets2D<f32, style_traits::CSSPixel>;

fn device(width: f32, height: f32, ratio: f32, safe_area: SafeArea, scheme: PrefersColorScheme) -> Device {
    let size = Size2D::new(width, height);

    Device::new(
        ComputedValues::initial_values_with_font_override(Font::initial_values()),
        Box::new(NoFonts),
        "Submit".into(),
        (1, 2),
        MediaData {
            media_type: MediaType::screen(),
            viewport_size: size,
            device_size: size * Scale::new(ratio),
            device_pixel_ratio: Scale::new(ratio),
            quirks_mode: QuirksMode::NoQuirks,
            prefers_color_scheme: scheme,
            prefers_contrast: PrefersContrast::NoPreference,
            prefers_reduced_motion: PrefersReducedMotion::NoPreference,
            prefers_reduced_transparency: PrefersReducedTransparency::NoPreference,
            primary_pointer_capabilities: PointerCapabilities::default(),
            all_pointer_capabilities: PointerCapabilities::default(),
            safe_area_insets: safe_area,
        },
    )
}

struct NoPainters;

impl RegisteredSpeculativePainters for NoPainters {
    fn get(&self, _name: &Atom) -> Option<&dyn RegisteredSpeculativePainter> {
        None
    }
}

struct Recalc<'a> {
    context: SharedStyleContext<'a>,
    styled: AtomicU32,
    /// The elements that were looked at, in the order of the traversal
    visited: Mutex<Vec<u32>>,
}

impl<'dom> DomTraversal<N<'dom>> for Recalc<'_> {
    fn process_preorder<F: FnMut(N<'dom>)>(&self, context: &mut StyleContext<N<'dom>>, node: N<'dom>, note_child: F) {
        if let Some(element) = node.as_element() {
            let mut data = unsafe { element.ensure_data() };

            recalc_style_at(self, context, element, &mut data, note_child);
            self.styled.fetch_add(1, Ordering::Relaxed);
            self.visited.lock().unwrap().push(node.0.index);

            if context.shared.traversal_flags.for_animation_only() {
                unsafe { element.unset_animation_only_dirty_descendants() };
            } else {
                unsafe { element.unset_dirty_descendants() };
            }
        }
    }

    fn needs_postorder_traversal() -> bool {
        false
    }

    fn process_postorder(&self, _context: &mut StyleContext<N<'dom>>, _node: N<'dom>) {
        unreachable!()
    }

    fn shared_context(&self) -> &SharedStyleContext<'_> {
        &self.context
    }
}
// }}}

// {{{ What a sheet imports
/// Gives the text of the sheet at |url| (UTF-8, |length| bytes, kept until the next call), null for one that
/// can't be read
pub type ImportFn = unsafe extern "C" fn(
    context: *mut std::ffi::c_void,
    url: *const u8,
    url_length: usize,
    length: *mut usize,
) -> *const u8;

/// What Stylo asks for each @import of a sheet that is parsed : the sheet is read and parsed at once, with what
/// it imports itself
struct Importer {
    read: Option<(ImportFn, *mut std::ffi::c_void)>,
    origin: Origin,
    /// How many sheets deep : one that imports itself would never end
    depth: Cell<u32>,
}

impl Importer {
    fn text(&self, url: &str) -> Option<String> {
        let (read, context) = self.read?;
        let mut length = 0usize;
        let pointer = unsafe { read(context, url.as_ptr(), url.len(), &mut length) };

        if pointer.is_null() {
            return None;
        }

        Some(String::from_utf8_lossy(unsafe { std::slice::from_raw_parts(pointer, length) }).into_owned())
    }
}

impl StylesheetLoader for Importer {
    fn request_stylesheet(
        &self,
        url: CssUrl,
        location: SourceLocation,
        lock: &SharedRwLock,
        media: Arc<Locked<MediaList>>,
        supports: Option<ImportSupportsCondition>,
        layer: ImportLayer,
    ) -> Arc<Locked<ImportRule>> {
        let wanted = supports.as_ref().is_none_or(|supports| supports.enabled) && self.depth.get() < 8;
        let resolved = url.url().cloned();
        let text = resolved.as_ref().filter(|_| wanted).and_then(|resolved| self.text(resolved.as_str()));

        let stylesheet = match (text, resolved) {
            (Some(text), Some(resolved)) => {
                self.depth.set(self.depth.get() + 1);

                let sheet = Stylesheet::from_str(
                    &known(&text),
                    UrlExtraData(resolved),
                    self.origin,
                    media,
                    lock.clone(),
                    Some(self),
                    None,
                    QuirksMode::NoQuirks,
                    AllowImportRules::Yes,
                );

                self.depth.set(self.depth.get() - 1);

                ImportSheet::new(Arc::new(sheet))
            },
            _ => ImportSheet::new_refused(),
        };

        Arc::new(lock.wrap(ImportRule { url, stylesheet, supports, layer, source_location: location }))
    }
}

/// The URL of what has none
fn blank() -> UrlExtraData {
    static BLANK: OnceLock<UrlExtraData> = OnceLock::new();

    BLANK.get_or_init(|| UrlExtraData(Arc::new(url::Url::parse("about:blank").unwrap()))).clone()
}
// }}}

// {{{ The document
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

pub struct Doc {
    nodes: Vec<Node>,
    unused: Vec<u32>,
    guard: SharedRwLock,
    stylist: Stylist,
    snapshots: SnapshotMap,
    animations: DocumentAnimationSet,
    /// Seconds : what the transitions and the animations are at
    now: f64,
    /// What happened to them since who has the document asked
    pub transition_events: Vec<TransitionEvent>,
    /// What moves() found
    pub moved: Vec<Moved>,
    url: UrlExtraData,
    /// The elements the last flush styled
    pub styled: u32,
    /// The same, each with the key of its style (see style_key()) : index, key, index, key...
    pub restyled: Vec<u64>,
    /// The styles that are retained : a key is an address, which is the one of this style as long as it's kept
    kept: HashMap<usize, Arc<ComputedValues>>,
    /// The sheets, in the order they were put in : the number add_sheet() gave, whether it's one of the user
    /// agent, the sheet
    sheets: Vec<(u32, bool, DocumentStyleSheet)>,
    next_sheet: u32,
    /// What the buttons of a window without title bar leave (x, y, width, height), and the sheet that says it
    titlebar: Option<[f32; 4]>,
    titlebar_sheet: Option<([f32; 4], u32)>,
    /// Who reads what an @import names
    importer: Option<(ImportFn, *mut std::ffi::c_void)>,
    /// The properties computed_list() gives the values of, in order : what each is and the bit of the style
    /// struct that has it
    properties: Vec<(Listed, u32)>,
    has: Has,
    /// A stylesheet came or went since the last flush
    sheets_changed: bool,
    /// The sheets, or what their media queries are asked about, aren't the ones font_faces() last answered for
    fonts_changed: bool,
    /// What C was given of them last
    given_faces: String,
    /// The selectors that were asked (matches(), query()...), parsed once : none for one that isn't a selector
    asked: HashMap<String, Option<SelectorList<SelectorImpl>>>,
    /// What the last query() found
    pub found: Vec<u32>,
    /// See way() : asked each time nothing else runs, for each element that moves
    ways: std::collections::HashMap<u32, (WayOf, Vec<Moved>)>,
    /// What Element.animate() was given, once parsed : a list animates its rows with the same one
    keyframes: std::collections::HashMap<String, Arc<KeyframesAnimation>>,
    /// The last easings of the scripts, by text
    easings: std::collections::HashMap<String, Option<TimingFunction>>,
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

/// A property whose value is asked
enum Listed {
    /// A name that isn't a property here : it has no value
    Nothing,
    Longhand(LonghandId),
    /// A custom property, by its name without the two dashes
    Custom(style::custom_properties::Name),
}

/// The bit of what isn't in a style struct : the custom properties
const CUSTOM_BIT: u32 = 1 << 30;
/// What a replaced element shows is placed another way in its box (object-fit, object-position) : in the struct of
/// what places the box itself, which who draws the element doesn't have to know
const OBJECT_BIT: u32 = 1 << 29;

/// A property of nidium that Stylo doesn't have is a custom property for it : "app-region" (what a window
/// without title bar is dragged from) is "--nidium-app-region". It's inherited where the property isn't,
/// which is what the canvases of nidium do with it anyway (a canvas says what its parent says).
const APP_REGION: &str = "--nidium-app-region";

/// Stylo only has "content-visibility" for Firefox. As a custom property it also tells the author who says "visible"
/// (everything a long list has is made) from the one who says nothing.
const CONTENT_VISIBILITY: &str = "--nidium-content-visibility";

/// Only for Firefox too, and what is in something that says "none" is in it as well.
const OVERFLOW_ANCHOR: &str = "--nidium-overflow-anchor";

/// The names the DOM takes that Stylo doesn't, and what it has for them : the property of nidium, and the
/// prefixed names of the web it has no alias for ("-webkit-line-clamp" is how the web clamps a text). A name
/// that is the end of another one is after it.
const RENAMED: [(&str, &str); 8] = [
    ("overflow-anchor", OVERFLOW_ANCHOR),
    ("content-visibility", CONTENT_VISIBILITY),
    ("-webkit-app-region", APP_REGION),
    ("app-region", APP_REGION),
    ("-webkit-line-clamp", "line-clamp"),
    ("-webkit-opacity", "opacity"),
    ("-webkit-backdrop-filter", "backdrop-filter"),
    ("-moz-appearance", "appearance"),
];

/// The values of env() Stylo doesn't have (what a window without title bar has left beside its buttons) are custom
/// properties of the root : the ones the platform doesn't have leave the fallback, as on the web
const TITLEBAR_AREA: (&str, &str) = ("env(titlebar-area-", "var(--nidium-titlebar-area-");

/// Something asked for them : a window that is resized doesn't style everything again for nothing
static TITLEBAR_AREA_USED: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

/// A stylesheet, or the style of an element, with the names of RENAMED as Stylo knows them
fn known(css: &str) -> std::borrow::Cow<'_, str> {
    if css.contains(TITLEBAR_AREA.0) {
        TITLEBAR_AREA_USED.store(true, std::sync::atomic::Ordering::Relaxed);

        return std::borrow::Cow::Owned(known(&css.replace(TITLEBAR_AREA.0, TITLEBAR_AREA.1)).into_owned());
    }

    if !["app-region", "content-visibility", "overflow-anchor", "-webkit-", "-moz-"].iter().any(|name| css.contains(name)) {
        return std::borrow::Cow::Borrowed(css);
    }

    let part = |c: char| c.is_alphanumeric() || c == '-' || c == '_';
    let mut text = std::borrow::Cow::Borrowed(css);

    for (name, replacement) in RENAMED {
        if !text.contains(name) {
            continue;
        }

        let mut out = String::with_capacity(text.len() + 32);
        let mut rest = &text[..];

        while let Some(at) = rest.find(name) {
            let after = &rest[at + name.len()..];
            /* The name of a property : a name of its own (not ".app-region", nor a part of another one), before
               a colon, in a declaration ("app-region:hover {" is a selector : a block comes before its end) */
            let alone = !rest[..at].ends_with(|c: char| part(c) || c == '.' || c == '#')
                && after.trim_start().starts_with(':')
                && !after[..after.find([';', '}']).unwrap_or(after.len())].contains('{');

            out.push_str(&rest[..at]);
            out.push_str(if alone { replacement } else { name });
            rest = after;
        }

        out.push_str(rest);
        text = std::borrow::Cow::Owned(out);
    }

    text
}

/// Goes through declarations, from |at| : where the one that starts there ends (its semicolon, or the end). None when
/// something in it needs a real parser : a string, an escape, a comment, a block, parentheses that aren't closed.
fn declaration_end(css: &[u8], mut at: usize) -> Option<usize> {
    let mut depth = 0;

    while at < css.len() {
        match css[at] {
            b'"' | b'\'' | b'\\' | b'{' | b'}' | b'[' | b']' => return None,
            b'*' if at > 0 && css[at - 1] == b'/' => return None,
            b'(' => depth += 1,
            b')' if depth == 0 => return None,
            b')' => depth -= 1,
            b';' if depth == 0 => return Some(at),
            _ => {},
        }

        at += 1;
    }

    (depth == 0).then_some(at)
}

/// The name of a declaration, as Stylo knows it : None without one
fn declaration_name(css: &str) -> Option<&str> {
    let name = css[..css.find(':')?].trim();

    Some(RENAMED.iter().find(|(own, _)| name.eq_ignore_ascii_case(own)).map_or(name, |(_, known)| *known))
}

/// The longhands a property sets : itself, or the ones of a shorthand. None for a custom one, "all", and what isn't one
fn longhands_of(name: &str) -> Option<LonghandIdSet> {
    let mut longhands = LonghandIdSet::new();

    match PropertyId::parse_enabled_for_all_content(name).ok()?.as_shorthand() {
        Ok(ShorthandId::All) => return None,
        Ok(shorthand) => shorthand.longhands().for_each(|one| longhands.insert(one)),
        Err(PropertyDeclarationId::Longhand(one)) => longhands.insert(one),
        Err(_) => return None,
    }

    Some(longhands)
}

/// The declarations that changed in the style attribute of an element, which are most often the next ones that do (what a
/// script animates), when it's only their values, and nothing else sets their longhands
struct Changing {
    /// In order
    values: Vec<ChangingValue>,
    /// How much there is after the last one
    rest: usize,
}

struct ChangingValue {
    /// What it sets : one, or the ones of a shorthand
    longhands: LonghandIdSet,
    /// How much there is before it, from the end of the one before, and how much of it is the name (with its colon)
    before: usize,
    name: usize,
}

impl Changing {
    /// More aren't followed : parsing all of it costs the same
    const MOST: usize = 6;

    /// What differs between two style attributes. None when it isn't only values : all of it has to be parsed.
    fn new(old: &str, new: &str) -> Option<Changing> {
        let mut values: Vec<ChangingValue> = Vec::new();
        let mut names = Vec::new();
        let (mut from, mut to, mut last) = (0, 0, 0);

        while to < new.len() || from < old.len() {
            if to > new.len() || from > old.len() {
                return None;
            }

            let (old_end, end) = (declaration_end(old.as_bytes(), from)?, declaration_end(new.as_bytes(), to)?);
            let (was, is) = (&old[from..old_end], &new[to..end]);
            let name = declaration_name(is);

            if was != is {
                let name = name?;

                if values.len() == Self::MOST || was.contains('!') || !declaration_name(was)?.eq_ignore_ascii_case(name) {
                    return None;
                }

                let longhands = longhands_of(name)?;
                let colon = is.find(':')? + 1;

                values.push(ChangingValue { longhands, before: to + colon - last, name: colon });
                last = end;
            } else if let Some(name) = name && !name.starts_with("--") {
                names.push(name);
            }

            from = old_end + 1;
            to = end + 1;
        }

        for (i, one) in values.iter().enumerate() {
            if values[..i].iter().any(|other| other.longhands.contains_any(&one.longhands)) {
                return None;
            }
        }

        /* The others are about something else */
        for name in names {
            if name.eq_ignore_ascii_case("all") {
                return None;
            }

            if let Some(longhands) = longhands_of(name) && values.iter().any(|one| one.longhands.contains_any(&longhands)) {
                return None;
            }
        }

        (!values.is_empty()).then(|| Changing { values, rest: new.len() - last })
    }

    /// The declarations of |new|, made of |block|, the ones of |old| (which these are of) : only the values that are others
    /// are parsed. None when something else changed, or when one isn't valid.
    fn patched(&self, old: &str, new: &str, block: &PropertyDeclarationBlock, url: &UrlExtraData) -> Option<PropertyDeclarationBlock> {
        let mut parsed: Vec<PropertyDeclarationBlock> = Vec::with_capacity(self.values.len());
        let (mut from, mut to) = (0, 0);
        let (was, is) = (old.as_bytes(), new.as_bytes());

        for one in &self.values {
            if was.get(from..from + one.before)? != is.get(to..to + one.before)? {
                return None;
            }

            from += one.before;
            to += one.before;

            let (old_end, end) = (declaration_end(was, from)?, declaration_end(is, to)?);

            if was[from..old_end] != is[to..end] {
                if is[to..end].contains(&b'!') {
                    return None;
                }

                let value = parse_declarations(&known(&new[to - one.name..end]), url);

                if value.is_empty() || !value.declarations().iter().all(|own| own.id().as_longhand().is_some_and(|id| one.longhands.contains(id))) {
                    return None;
                }

                parsed.push(value);
            }

            from = old_end;
            to = end;
        }

        if new.len() - to != self.rest || was[from..] != is[to..] {
            return None;
        }

        /* At the same places : the order counts between "margin-left" and "margin-inline-start" */
        let mut out = PropertyDeclarationBlock::new();
        let mut found = 0usize;

        for (own, importance) in block.declaration_importance_iter() {
            let id = own.id();

            if let Some(value) = parsed.iter().flat_map(|value| value.declarations()).find(|value| value.id() == id) {
                found += 1;
                out.push(value.clone(), importance);
            } else {
                out.push(own.clone(), importance);
            }
        }

        (found == parsed.iter().map(PropertyDeclarationBlock::len).sum::<usize>()).then_some(out)
    }
}

fn parse_declarations(css: &str, url: &UrlExtraData) -> PropertyDeclarationBlock {
    style::properties::parse_style_attribute(css, url, None, QuirksMode::NoQuirks, style::stylesheets::CssRuleType::Style)
}

/// The style struct each property the display reads is in, as a bit (see style_changes()). A name that isn't
/// here has the last bit : it's always taken for changed.
fn struct_bit(name: &str) -> u32 {
    let index = match name {
        "background-color" | "background-image" | "background-size" | "background-position-x"
        | "background-position-y" | "background-repeat" | "background-origin" | "background-clip" => 0,
        name if name.starts_with("border-") => 1,
        "display" | "position" | "overflow-x" | "overflow-y" | "overscroll-behavior-x" | "overscroll-behavior-y"
        | "baseline-shift" | "alignment-baseline" | "line-clamp" => 2,
        "box-shadow" | "backdrop-filter" => 5,
        "font-size" | "font-weight" | "font-style" | "font-family" | "line-height" => 6,
        "visibility" | "direction" => 7,
        "color" | "white-space-collapse" | "text-wrap-mode" | "letter-spacing" | "word-spacing" | "text-shadow"
        | "text-align" | "text-transform" | "overflow-wrap" | "word-break" => 10,
        name if name.starts_with("margin-") => 13,
        name if name.starts_with("outline-") => 14,
        name if name.starts_with("padding-") => 15,
        "box-sizing" | "flex-direction" | "flex-wrap" | "justify-content" | "align-items" | "align-content"
        | "align-self" | "row-gap" | "column-gap" | "width" | "height" | "min-width" | "min-height" | "max-width"
        | "max-height" | "aspect-ratio" | "top" | "right" | "bottom" | "left" | "flex-grow" | "flex-shrink"
        | "flex-basis" | "object-fit" | "object-position" => 16,
        "text-decoration-line" | "text-decoration-style" | "text-decoration-color" | "text-overflow" => 19,
        _ => 31,
    };

    1 << index
}

/// The colors of a computed value as what displays reads them : the ones that aren't "rgb()" (a color of
/// another space, which is computed to itself : "oklch(0.6 0.2 250)", "color(display-p3 1 0 0)") are the sRGB
/// color that is the closest, so that who paints only has to know one way to write a color.
fn displayed_colors(value: String) -> String {
    const FUNCTIONS: [(&str, Option<ColorSpace>); 5] = [
        ("oklch(", Some(ColorSpace::Oklch)),
        ("oklab(", Some(ColorSpace::Oklab)),
        ("lch(", Some(ColorSpace::Lch)),
        ("lab(", Some(ColorSpace::Lab)),
        ("color(", None),
    ];

    /* (most values have no function, and it's asked for each) */
    if !value.contains('(') || (!value.contains("lch(") && !value.contains("lab(") && !value.contains("color(")) {
        return value;
    }

    let part = |c: char| c.is_alphanumeric() || c == '-' || c == '_';
    let mut out = String::with_capacity(value.len());
    let mut rest = &value[..];

    'next: while !rest.is_empty() {
        for (name, space) in FUNCTIONS {
            if !rest.starts_with(name) || out.ends_with(part) {
                continue;
            }

            let Some(end) = rest.find(')') else {
                break;
            };
            let mut parts = rest[name.len()..end].split_ascii_whitespace().filter(|part| *part != "/");
            let space = space.or_else(|| match parts.next()? {
                "srgb" => Some(ColorSpace::Srgb),
                "srgb-linear" => Some(ColorSpace::SrgbLinear),
                "display-p3" => Some(ColorSpace::DisplayP3),
                "a98-rgb" => Some(ColorSpace::A98Rgb),
                "prophoto-rgb" => Some(ColorSpace::ProphotoRgb),
                "rec2020" => Some(ColorSpace::Rec2020),
                "xyz-d50" => Some(ColorSpace::XyzD50),
                "xyz" | "xyz-d65" => Some(ColorSpace::XyzD65),
                _ => None,
            });
            /* A component that is missing ("none") is none of it */
            let numbers: Option<Vec<Option<f32>>> =
                parts.map(|part| if part == "none" { Some(None) } else { part.parse::<f32>().ok().map(Some) }).collect();

            if let (Some(space), Some(numbers)) = (space, numbers)
                && (numbers.len() == 3 || numbers.len() == 4)
            {
                let alpha = numbers.get(3).copied().unwrap_or(Some(1.0));
                let color = AbsoluteColor::new(space, numbers[0], numbers[1], numbers[2], alpha).to_color_space(ColorSpace::Srgb);
                let byte = |c: f32| (c.clamp(0.0, 1.0) * 255.0).round() as u8;
                let (r, g, b) = (byte(color.components.0), byte(color.components.1), byte(color.components.2));

                if color.alpha >= 1.0 {
                    out.push_str(&format!("rgb({r}, {g}, {b})"));
                } else {
                    out.push_str(&format!("rgba({r}, {g}, {b}, {})", color.alpha.max(0.0)));
                }

                rest = &rest[end + 1..];
                continue 'next;
            }
        }

        let length = rest.chars().next().map_or(1, char::len_utf8);

        out.push_str(&rest[..length]);
        rest = &rest[length..];
    }

    out
}

fn running(set: &ElementAnimationSet) -> impl Iterator<Item = &style::animation::Transition> {
    set.transitions.iter().filter(|one| one.state == AnimationState::Running)
}

/// What draws a box once it's laid out
fn only_drawn(property: PropertyDeclarationId) -> bool {
    matches!(
        property,
        PropertyDeclarationId::Longhand(
            LonghandId::Opacity | LonghandId::Transform | LonghandId::Translate | LonghandId::Rotate | LonghandId::Scale
        )
    )
}

/// Does an !important rule set one of them ? It's above the animations.
fn drawn_as_told(style: &ComputedValues) -> bool {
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
fn painted_in_place(property: PropertyDeclarationId) -> bool {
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
fn displayed(nodes: &[Node], index: u32) -> bool {
    nodes[index as usize]
        .data
        .get()
        .is_some_and(|data| data.styles.get_primary().is_some_and(|style| !style.get_box().get_display().is_none()))
}

/// What the style asked for stops. What a script did goes on, wherever its element is.
fn cancel_own(set: &mut ElementAnimationSet) {
    for one in set.animations.iter_mut().filter(|one| one.script == 0) {
        one.state = AnimationState::Canceled;
    }

    for one in set.transitions.iter_mut().filter(|one| one.state != AnimationState::Finished) {
        one.state = AnimationState::Canceled;
    }
}

/// What happened to the ones of |node| is told. False when nothing is left of them
fn follow(set: &mut ElementAnimationSet, node: u32, nodes: &[Node], now: f64, events: &mut Vec<TransitionEvent>) -> bool {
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
struct WayOf {
    style: Arc<ComputedValues>,
    name: Atom,
    script: u32,
}

impl WayOf {
    fn is(&self, other: &WayOf) -> bool {
        Arc::ptr_eq(&self.style, &other.style) && self.name == other.name && self.script == other.script
    }
}

fn displaces(property: PropertyDeclarationId) -> bool {
    only_drawn(property) && property != PropertyDeclarationId::Longhand(LonghandId::Opacity)
}

fn moves_box(one: &Animation) -> bool {
    one.state == AnimationState::Running && one.properties_changed.iter().any(displaces)
}

/// See Doc::animated()
fn how(set: &ElementAnimationSet) -> u32 {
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
fn next_step(set: &ElementAnimationSet) -> f64 {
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
fn values_at(set: &ElementAnimationSet, now: f64) -> Vec<AnimationValue> {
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
fn by_itself(nodes: &[Node], index: u32, set: &ElementAnimationSet) -> bool {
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

fn event(node: u32, step: TransitionStep, one: &style::animation::Transition, elapsed: f64) -> TransitionEvent {
    /* (the durations are written in single precision : 0.3, not 0.30000001) */
    let elapsed = (elapsed * 1e6).round() / 1e6;

    TransitionEvent { node, step, property: one.property_animation.property_id().name().into_owned(), elapsed }
}

/// The seconds an animation was played for, without its delay
fn played(one: &Animation, now: f64) -> f64 {
    let (KeyframesIterationState::Finite(count, _) | KeyframesIterationState::Infinite(count)) = one.iteration_state;
    let progress = match one.state {
        AnimationState::Paused(progress) => progress * one.duration,
        _ => now - one.started_at,
    };

    (count * one.duration + progress).max(0.)
}

fn animation_event(node: u32, step: TransitionStep, one: &Animation, elapsed: f64) -> TransitionEvent {
    TransitionEvent { node, step, property: one.name.to_string(), elapsed: (elapsed * 1e6).round() / 1e6 }
}

/// Is the value of a longhand the same in two styles ? For the ones an animation changes, and the ones of the
/// same structs: false when it isn't known here.
fn same_value(longhand: LonghandId, old: &ComputedValues, new: &ComputedValues) -> bool {
    /* A value that can be the color of the text ("currentcolor") is another one when that color is */
    if matches!(longhand, LonghandId::BoxShadow | LonghandId::BackgroundColor) && old.get_inherited_text().color != new.get_inherited_text().color {
        return false;
    }

    macro_rules! same {
        ($($id:ident => $get:ident.$field:ident),* $(,)?) => {
            match longhand {
                $(LonghandId::$id => old.$get().$field == new.$get().$field,)*
                _ => false,
            }
        };
    }

    same! {
        Left => get_position.left, Top => get_position.top, Right => get_position.right,
        Bottom => get_position.bottom, Width => get_position.width, Height => get_position.height,
        MinWidth => get_position.min_width, MinHeight => get_position.min_height, MaxWidth => get_position.max_width,
        MaxHeight => get_position.max_height, AspectRatio => get_position.aspect_ratio,
        BoxSizing => get_position.box_sizing, FlexDirection => get_position.flex_direction,
        FlexWrap => get_position.flex_wrap, FlexGrow => get_position.flex_grow,
        FlexShrink => get_position.flex_shrink, FlexBasis => get_position.flex_basis,
        JustifyContent => get_position.justify_content, AlignContent => get_position.align_content,
        AlignItems => get_position.align_items, AlignSelf => get_position.align_self, RowGap => get_position.row_gap,
        ColumnGap => get_position.column_gap, MarginTop => get_margin.margin_top,
        MarginRight => get_margin.margin_right, MarginBottom => get_margin.margin_bottom,
        MarginLeft => get_margin.margin_left, PaddingTop => get_padding.padding_top,
        PaddingRight => get_padding.padding_right, PaddingBottom => get_padding.padding_bottom,
        PaddingLeft => get_padding.padding_left, BoxShadow => get_effects.box_shadow,
        BackgroundColor => get_background.background_color,
        Display => get_box.display, Position => get_box.position, OverflowX => get_box.overflow_x,
        OverflowY => get_box.overflow_y,
        LineClamp => get_box.line_clamp, BaselineShift => get_box.baseline_shift,
        AlignmentBaseline => get_box.alignment_baseline, ObjectFit => get_position.object_fit,
        ObjectPosition => get_position.object_position, BackdropFilter => get_effects.backdrop_filter,
    }
}

fn prefs() {
    static ONCE: OnceLock<()> = OnceLock::new();

    ONCE.get_or_init(|| {
        style_config::set_pref!("layout.threads", 1);
        /* (a selector that isn't known drops its whole rule) */
        style_config::set_pref!("layout.css.has-selector.enabled", true);
        style_config::set_pref!("layout.css.nth-child-of.enabled", true);
        style_config::set_pref!("layout.css.at-scope.enabled", true);
        style_config::set_pref!("layout.css.first-line.enabled", true);
        style_config::set_pref!("layout.css.flexbox-balance.enabled", true);
        style_config::set_pref!("layout.css.background-clip.text.enabled", true);
        style_config::set_pref!("layout.css.webkit-text-fill-color.enabled", true);
        style_config::set_pref!("layout.css.columns.enabled", true);
        style_config::set_pref!("layout.css.basic-shape-shape.enabled", true);
        style_config::set_pref!("layout.css.font-variations.enabled", true);
        style_config::set_pref!("layout.css.text-indent-keywords.enabled", true);
        style_config::set_pref!("layout.css.word-break.break-word.enabled", true);
        style_config::set_pref!("layout.css.writing-mode.enabled", true);
        style_config::set_pref!("layout.css.appearance.enabled", true);
        style_config::set_pref!("layout.css.backdrop-filter.enabled", true);
        style_config::set_pref!("layout.css.contain.enabled", true);
        style_config::set_pref!("layout.css.corner-shape.enabled", true);
        style_config::set_pref!("layout.css.counters.enabled", true);
        style_config::set_pref!("layout.css.font-size-adjust.enabled", true);
        style_config::set_pref!("layout.css.line-clamp.enabled", true);
        style_config::set_pref!("layout.css.masking.enabled", true);
        style_config::set_pref!("layout.css.overscroll-behavior.enabled", true);
        style_config::set_pref!("layout.css.scroll-behavior.enabled", true);
        style_config::set_pref!("layout.css.scrollbar-styling.enabled", true);
        style_config::set_pref!("layout.css.text-overflow.enabled", true);
        style_config::set_pref!("layout.css.text-underline-position.enabled", true);
        style_config::set_pref!("layout.css.transform-box.enabled", true);
        style_config::set_pref!("layout.css.zoom.enabled", true);
    });
}

impl Doc {
    pub fn new(width: f32, height: f32, ratio: f32) -> Box<Doc> {
        prefs();

        let mut doc = Box::new(Doc {
            nodes: Vec::new(),
            unused: Vec::new(),
            guard: SharedRwLock::new(),
            stylist: Stylist::new(device(width, height, ratio, SafeArea::zero(), PrefersColorScheme::Light), QuirksMode::NoQuirks),
            snapshots: SnapshotMap::new(),
            animations: DocumentAnimationSet::default(),
            now: 0.,
            transition_events: Vec::new(),
            moved: Vec::new(),
            url: blank(),
            styled: 0,
            restyled: Vec::new(),
            kept: HashMap::new(),
            sheets: Vec::new(),
            next_sheet: 1,
            titlebar: None,
            titlebar_sheet: None,
            importer: None,
            properties: Vec::new(),
            has: Has::default(),
            sheets_changed: false,
            fonts_changed: false,
            given_faces: String::new(),
            asked: HashMap::new(),
            found: Vec::new(),
            ways: Default::default(),
            keyframes: Default::default(),
            easings: Default::default(),
        });
        let pointer: *const Doc = &*doc;

        doc.nodes.push(Node::new(pointer, 0, false, "#document"));

        doc
    }

    /// A stylesheet, from its text : of the user agent, or of the author. |url| is where it comes from (what
    /// its @import and its url() are relative to; empty for none), |media| the media queries it's for (empty
    /// for all), and |before| a sheet of the same kind it goes before (0 : after the others). Gives its number.
    pub fn add_sheet(&mut self, css: &str, user_agent: bool, url: &str, media: &str, before: u32) -> u32 {
        let url = url::Url::parse(url).map_or_else(|_| self.url.clone(), |url| UrlExtraData(Arc::new(url)));
        let origin = if user_agent { Origin::UserAgent } else { Origin::Author };
        let media = self.media_list(media);
        let importer = Importer { read: self.importer, origin, depth: Cell::new(0) };
        let sheet = Stylesheet::from_str(
            &known(css),
            url,
            origin,
            Arc::new(self.guard.wrap(media)),
            self.guard.clone(),
            Some(&importer),
            None,
            QuirksMode::NoQuirks,
            AllowImportRules::Yes,
        );
        let sheet = DocumentStyleSheet(Arc::new(sheet));
        let number = self.next_sheet;
        let at = self.sheets.iter().position(|(other, agent, _)| before != 0 && *other == before && *agent == user_agent);

        self.next_sheet += 1;

        match at {
            Some(at) => {
                self.stylist.insert_stylesheet_before(sheet.clone(), self.sheets[at].2.clone(), &self.guard.read());
                self.sheets.insert(at, (number, user_agent, sheet));
            },
            None => {
                self.stylist.append_stylesheet(sheet.clone(), &self.guard.read());
                self.sheets.push((number, user_agent, sheet));
            },
        }

        self.sheets_changed = true;
        self.fonts_changed = true;
        self.ways.clear();

        number
    }

    /// The sheet add_sheet() gave this number isn't applied anymore : only what its rules can be about is
    /// styled again
    pub fn remove_sheet(&mut self, number: u32) {
        if let Some(at) = self.sheets.iter().position(|(other, _, _)| *other == number) {
            let (_, _, sheet) = self.sheets.remove(at);

            self.stylist.remove_stylesheet(sheet, &self.guard.read());
            self.sheets_changed = true;
            self.fonts_changed = true;
        self.ways.clear();
        }
    }

    /// The @font-face rules that apply, after a flush, when they may be others than the last time : none otherwise.
    /// One record per face, in the order of the cascade, each value followed by 0x1F and each record by 0x1E : its
    /// family, the weights it's for (two numbers), its style ("normal", "italic" or "oblique"), the angles of an oblique
    /// one (two numbers of degrees), its widths (two percentages), its characters ("start-end" in decimal, separated by spaces, nothing for
    /// all of them), then its sources in their order, "url " or "local " before each. A weight or a width that isn't
    /// told is empty.
    pub fn font_faces(&mut self) -> Option<String> {
        use style::font_face::{FontFaceSourceFormat, FontFaceSourceFormatKeyword, FontFaceSourceTechFlags, FontStyleRange, Source};

        if !std::mem::take(&mut self.fonts_changed) {
            return None;
        }

        let guard = self.guard.read();
        let mut out = String::new();

        for (data, _) in self.stylist.iter_extra_data_origins() {
            for (rule, _) in data.font_faces.iter() {
                let face = &rule.read_with(&guard).descriptors;
                let (Some(family), Some(sources)) = (&face.font_family, &face.src) else {
                    continue;
                };
                let mut values = vec![family.name.to_string()];

                match face.font_weight.as_ref().and_then(|weight| weight.compute()) {
                    Some(weight) => values.extend([weight.0.value().to_string(), weight.1.value().to_string()]),
                    None => values.extend([String::new(), String::new()]),
                }

                match &face.font_style {
                    Some(FontStyleRange::Italic) => values.extend(["italic".into(), "0".into(), "0".into()]),
                    Some(FontStyleRange::Oblique(first, second)) => {
                        let (first, second) = (first.degrees().unwrap_or(0.0), second.degrees().unwrap_or(0.0));
                        let style = if first == 0.0 && second == 0.0 { "normal" } else { "oblique" };

                        values.extend([style.into(), first.min(second).to_string(), first.max(second).to_string()]);
                    },
                    None => values.extend(["normal".into(), "0".into(), "0".into()]),
                }

                match face.font_width.as_ref().and_then(|width| width.compute()) {
                    Some(width) => {
                        values.extend([(width.0.to_percentage().0 * 100.0).to_string(), (width.1.to_percentage().0 * 100.0).to_string()])
                    },
                    None => values.extend([String::new(), String::new()]),
                }

                values.push(face.unicode_range.as_ref().map_or_else(String::new, |ranges| {
                    ranges.iter().map(|range| format!("{}-{}", range.start, range.end)).collect::<Vec<_>>().join(" ")
                }));

                let before = values.len();

                for source in &sources.0 {
                    match source {
                        Source::Local(name) => values.push(format!("local {}", name.name)),
                        Source::Url(source) => {
                            /* What no system reads isn't downloaded. "woff2-variations" and the like are strings */
                            let read = match &source.format_hint {
                                None => true,
                                Some(FontFaceSourceFormat::Keyword(format)) => {
                                    !matches!(format, FontFaceSourceFormatKeyword::EmbeddedOpentype | FontFaceSourceFormatKeyword::Svg)
                                },
                                Some(FontFaceSourceFormat::String(format)) => {
                                    ["woff2", "woff", "truetype", "opentype", "collection"]
                                        .contains(&format.to_ascii_lowercase().trim_end_matches("-variations"))
                                },
                            } && !source.tech_flags.intersects(
                                FontFaceSourceTechFlags::INCREMENTAL | FontFaceSourceTechFlags::FEATURES_GRAPHITE,
                            );

                            if let (true, Some(url)) = (read, source.url.url()) {
                                values.push(format!("url {}", url.as_str()));
                            }
                        },
                    }
                }

                if values.len() == before {
                    continue;
                }

                for value in values {
                    out.push_str(&value);
                    out.push('\x1F');
                }

                out.push('\x1E');
            }
        }

        Some(out)
    }

    /// Who is asked for the text of the sheets the next ones import
    pub fn set_importer(&mut self, read: Option<ImportFn>, context: *mut std::ffi::c_void) {
        self.importer = read.map(|read| (read, context));
    }

    fn media_list(&self, text: &str) -> MediaList {
        if text.trim().is_empty() {
            return MediaList::empty();
        }

        let mut parser = Parser::new(text);
        let mut context = ParserContext::new(
            Origin::Author,
            &self.url,
            Some(CssRuleType::Media),
            ParsingMode::DEFAULT,
            QuirksMode::NoQuirks,
            Default::default(),
            None,
            None,
            Default::default(),
        );

        MediaList::parse(&mut context, &mut parser)
    }

    /// Whether media queries ("(min-width: 600px)", "screen and (prefers-color-scheme: dark)") are true of
    /// the window now
    pub fn media_matches(&self, text: &str) -> bool {
        self.media_list(text).evaluate(self.stylist.device(), QuirksMode::NoQuirks, &mut CustomMediaEvaluator::none())
    }

    /// Whether a condition of @supports is true : "(display: grid) and (not (color: nothing))", or a
    /// declaration alone ("display: grid")
    pub fn supports(text: &str) -> bool {
        let text = known(text);
        let mut parser = Parser::new(&text);
        let Ok(condition) = parser.parse_entirely(parse_condition_or_declaration) else {
            return false;
        };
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

        condition.eval(&mut context)
    }

    /// The value of a property in declarations ("margin: 1px 2px; color: red"), as CSS writes it : of a
    /// longhand a shorthand set ("margin-top" : "1px"), or of a shorthand its longhands make. Empty when
    /// they don't say.
    pub fn declared(declarations: &str, property: &str) -> String {
        let block = style::properties::parse_style_attribute(
            &known(declarations),
            &blank(),
            None,
            QuirksMode::NoQuirks,
            CssRuleType::Style,
        );
        let property = RENAMED.iter().find(|(name, _)| *name == property).map_or(property, |(_, known)| known);
        let mut out = String::new();

        let found = if let Some(custom) = property.strip_prefix("--") {
            block.property_value_to_css(&PropertyId::Custom(style::custom_properties::Name::from(custom)), &mut out)
        } else {
            match PropertyId::parse_enabled_for_all_content(property) {
                Ok(id) => block.property_value_to_css(&id, &mut out),
                Err(_) => return String::new(),
            }
        };

        if found.is_err() {
            out.clear();
        }

        out
    }

    /// The names of the longhands there are, one per line
    pub fn longhands() -> String {
        let mut names: Vec<&'static str> = style::properties::NonCustomPropertyId::iter()
            .filter(|id| id.as_longhand().is_some() && id.to_property_id().enabled_for_all_content())
            .map(|id| id.name())
            .collect();

        names.sort_unstable();
        names.join("\n")
    }

    /// The longhands a property sets, one per line : see longhands_of()
    pub fn longhands_set_by(name: &str) -> String {
        let names: Vec<&'static str> = longhands_of(name).iter().flat_map(|set| set.iter()).map(|one| one.name()).collect();

        names.join("\n")
    }

    /// Another device (the window, the system) : the media queries are asked again. It has the font of the root
    /// element, which Stylo only tells a device when it changes : what is in rem counts from it.
    fn set_device(&mut self, device: Device) {
        self.fonts_changed = true;

        let old = self.stylist.device();

        if let Some(root) = self.roots().last() {
            if let Some(style) = self.nodes[*root as usize].data.get().and_then(|data| data.styles.primary.clone()) {
                device.set_root_style(&style);
            }
        }

        /* Asking for one says it's used, which is what has the elements styled again when it changes */
        if old.used_root_font_size() {
            device.root_font_size();
        }

        if old.used_root_line_height() {
            device.root_line_height();
        }

        device.set_root_font_size(old.root_font_size().px());
        device.set_root_line_height(old.root_line_height().px());

        if old.used_root_font_metrics() {
            device.root_font_metrics_ex();
        }

        let guard = self.guard.clone();
        let origins = {
            let guards = StylesheetGuards { author: &guard.read(), ua_or_user: &guard.read() };

            self.stylist.set_device(device, &guards)
        };

        self.stylist.force_stylesheet_origins_dirty(origins);
    }

    /// The window has another size : the media queries are asked again, and what has a length of the viewport
    /// is styled again. With another ratio everything is: the lines are a whole number of pixels
    pub fn set_viewport(&mut self, width: f32, height: f32, ratio: f32) {
        let used = self.stylist.device().used_viewport_size()
            || self.stylist.device().device_pixel_ratio().get() != ratio;
        let safe_area = self.stylist.device().safe_area_insets();
        let scheme = self.stylist.device().color_scheme();
        self.set_device(device(width, height, ratio, safe_area, scheme));

        if used {
            for root in self.roots() {
                self.hint(root, RestyleHint::recascade_subtree());
            }
        }
    }

    /// What the buttons of the system leave at the top of a window without title bar, for env(titlebar-area-*). None :
    /// there is a title bar
    pub fn set_titlebar_area(&mut self, area: Option<[f32; 4]>) {
        self.titlebar = area;
    }

    fn titlebar_area(&mut self) {
        if self.titlebar == self.titlebar_sheet.map(|(area, _)| area)
            || !TITLEBAR_AREA_USED.load(std::sync::atomic::Ordering::Relaxed)
        {
            return;
        }

        if let Some((_, sheet)) = self.titlebar_sheet.take() {
            self.remove_sheet(sheet);
        }

        if let Some(area) = self.titlebar {
            let [x, y, width, height] = area;
            let name = "--nidium-titlebar-area";
            let css = format!(":root{{{name}-x:{x}px;{name}-y:{y}px;{name}-width:{width}px;{name}-height:{height}px}}");
            let sheet = self.add_sheet(&css, true, "", "", 0);

            self.titlebar_sheet = Some((area, sheet));
        }
    }

    /// What the system covers at the edges of the window (the bar of the status, the island, the indicator of
    /// home...), for env(safe-area-inset-*) : everything is styled again, any value can use it
    pub fn set_safe_area(&mut self, top: f32, right: f32, bottom: f32, left: f32) {
        let safe_area = SafeArea::new(top, right, bottom, left);
        let current = self.stylist.device();

        if current.safe_area_insets() == safe_area {
            return;
        }

        let size = current.au_viewport_size();
        let (width, height) = (size.width.to_f32_px(), size.height.to_f32_px());
        let ratio = current.device_pixel_ratio().get();
        let scheme = current.color_scheme();
        self.set_device(device(width, height, ratio, safe_area, scheme));

        for root in self.roots() {
            self.hint(root, RestyleHint::recascade_subtree());
        }
    }

    /// Whether the system is dark (prefers-color-scheme) : the media queries are asked again, everything
    /// is styled again
    pub fn set_color_scheme(&mut self, dark: bool) {
        let scheme = if dark { PrefersColorScheme::Dark } else { PrefersColorScheme::Light };
        let current = self.stylist.device();

        if current.color_scheme() == scheme {
            return;
        }

        let size = current.au_viewport_size();
        let (width, height) = (size.width.to_f32_px(), size.height.to_f32_px());
        let ratio = current.device_pixel_ratio().get();
        let safe_area = current.safe_area_insets();
        self.set_device(device(width, height, ratio, safe_area, scheme));

        for root in self.roots() {
            self.hint(root, RestyleHint::recascade_subtree());
        }
    }

    /// The elements at the top of the tree : each one is styled with what is in it, and is a ":root"
    fn roots(&self) -> Vec<u32> {
        let mut roots = Vec::new();
        let mut at = self.nodes[0].first;

        while at != NONE {
            roots.push(at);
            at = self.nodes[at as usize].next;
        }

        roots
    }

    /// The sheets of the author are forgotten
    pub fn clear_author_sheets(&mut self) {
        let (agent, author): (Vec<_>, Vec<_>) = std::mem::take(&mut self.sheets).into_iter().partition(|(_, agent, _)| *agent);

        self.sheets = agent;

        for (_, _, sheet) in author {
            self.stylist.remove_stylesheet(sheet, &self.guard.read());
        }

        self.sheets_changed = true;
        self.fonts_changed = true;
        self.ways.clear();
    }

    /// Keeps the style an element has now, and gives its key : the same number for the elements that have the
    /// same computed values, until release_style() (0 for an element that has no style)
    pub fn retain_style(&mut self, index: u32) -> usize {
        let style = self.nodes[index as usize].data.get().and_then(|data| data.styles.get_primary().cloned());

        match style {
            Some(style) => {
                let key = &*style as *const ComputedValues as usize;

                self.kept.entry(key).or_insert(style);
                key
            },
            None => 0,
        }
    }

    pub fn release_style(&mut self, key: usize) {
        self.kept.remove(&key);
    }

    /// The properties computed_list() gives : their names, one per line. Returns the bit of the struct of each
    /// (0 for a name that isn't a longhand here : it has no value, and never changes).
    pub fn set_properties(&mut self, names: &str) -> Vec<u32> {
        self.properties = names
            .lines()
            .map(|name| {
                if let Some(custom) = name.strip_prefix("--") {
                    return (Listed::Custom(style::custom_properties::Name::from(custom)), CUSTOM_BIT);
                }

                match PropertyId::parse_enabled_for_all_content(name).ok().and_then(|id| id.longhand_id()) {
                    Some(longhand) => (Listed::Longhand(longhand), struct_bit(name)),
                    None => (Listed::Nothing, 0),
                }
            })
            .collect();

        self.properties.iter().map(|(_, bit)| *bit).collect()
    }

    /// The computed values of the properties of set_properties() whose struct is in |structs|, in order, each
    /// followed by the unit separator (0x1F). A value that is the one of the style |key| (one that is retained, 0
    /// for none) is only the record separator (0x1E): writing the values is what takes time.
    pub fn computed_list(&self, index: u32, structs: u32, key: usize, out: &mut String) {
        let style = self.nodes[index as usize].data.get().and_then(|data| data.styles.get_primary().cloned());
        let before = self.kept.get(&key);

        for (longhand, bit) in &self.properties {
            if bit & structs == 0 && structs != u32::MAX {
                continue;
            }

            if let Some(style) = &style {
                match longhand {
                    Listed::Longhand(longhand) if before.is_some_and(|before| same_value(*longhand, before, style)) => {
                        out.push('\u{1e}')
                    },
                    Listed::Longhand(longhand) => out.push_str(&displayed_colors(
                        style.computed_value_to_string(PropertyDeclarationId::Longhand(*longhand)),
                    )),
                    Listed::Custom(name) => {
                        out.push_str(style.computed_value_to_string(PropertyDeclarationId::Custom(name)).trim())
                    },
                    Listed::Nothing => {},
                }
            }

            out.push('\u{1f}');
        }
    }

    /// How the box of an element is drawn once laid out : whether it has a transform, then its matrix (a, b, c, d, x, y ; x and
    /// y for each point of width, then of height), its origin (x and y, then in parts of the width and of the height), and its opacity.
    /// The 3D functions are seen from the front, without perspective.
    pub fn drawn(&self, index: u32) -> Option<[f32; 16]> {
        self.drawn_with(index, &[])
    }

    /// The same, with other values than the ones of its style
    fn drawn_with(&self, index: u32, values: &[AnimationValue]) -> Option<[f32; 16]> {
        use style::values::animated::ToAnimatedValue;
        use style::values::computed::transform::{Rotate, Scale, Translate};
        use style::values::generics::transform::{ToMatrix, TransformOperation};

        let style = self.nodes[index as usize].data.get().and_then(|data| data.styles.get_primary().cloned())?;
        let own = style.get_box();
        let mut opacity = style.get_effects().opacity;
        let (mut translate, mut rotate, mut scale, mut transform) = (None, None, None, None);

        for value in values {
            match value {
                AnimationValue::Opacity(value) => opacity = ToAnimatedValue::from_animated_value(value.clone()),
                AnimationValue::Translate(value) => translate = Some(ToAnimatedValue::from_animated_value(value.clone())),
                AnimationValue::Rotate(value) => rotate = Some(ToAnimatedValue::from_animated_value(value.clone())),
                AnimationValue::Scale(value) => scale = Some(ToAnimatedValue::from_animated_value(value.clone())),
                AnimationValue::Transform(value) => transform = Some(ToAnimatedValue::from_animated_value(value.clone())),
                _ => {},
            }
        }

        let translate = translate.as_ref().unwrap_or(&own.translate);
        let rotate = rotate.as_ref().unwrap_or(&own.rotate);
        let scale = scale.as_ref().unwrap_or(&own.scale);
        let transform = transform.as_ref().unwrap_or(&own.transform);
        let mut out = [0., 1., 0., 0., 1., 0., 0., 0., 0., 0., 0., 0., 0., 0.5, 0.5, opacity];
        let mut first = Vec::new();

        if let Translate::Translate(x, y, z) = translate {
            first.push(TransformOperation::Translate3D(x.clone(), y.clone(), *z));
        }

        match rotate {
            Rotate::None => {},
            Rotate::Rotate(angle) => first.push(TransformOperation::Rotate(*angle)),
            Rotate::Rotate3D(x, y, z, angle) => first.push(TransformOperation::Rotate3D(*x, *y, *z, *angle)),
        }

        if let Scale::Scale(x, y, z) = scale {
            first.push(TransformOperation::Scale3D(*x, *y, *z));
        }

        if first.is_empty() && transform.0.is_empty() {
            return Some(out);
        }

        let parts = Cell::new(false);
        let matrix = |width: f32, height: f32| {
            let size = euclid::default::Rect::new(euclid::default::Point2D::zero(), PlainSize2D::new(Length::new(width), Length::new(height)));
            let mut all = euclid::default::Transform3D::<f64>::identity();

            for one in first.iter().chain(transform.0.iter()) {
                let percentage = match one {
                    TransformOperation::Translate(x, y) | TransformOperation::Translate3D(x, y, _) => {
                        x.has_percentage() || y.has_percentage()
                    },
                    TransformOperation::TranslateX(by) | TransformOperation::TranslateY(by) => by.has_percentage(),
                    TransformOperation::Perspective(_) => continue,
                    _ => false,
                };

                parts.set(parts.get() || percentage);

                if let Ok(matrix) = one.to_3d_matrix(Some(&size)) {
                    all = matrix.then(&all);
                }
            }

            all
        };
        /* (a quarter of a turn has zeros, not nearly) */
        let value = |value: f64| if value.abs() < 1e-10 { 0. } else { value as f32 };
        const SIZE: f32 = 1024.;
        let all = matrix(0., 0.);

        out[..7].copy_from_slice(&[1., value(all.m11), value(all.m12), value(all.m21), value(all.m22), value(all.m41), value(all.m42)]);

        if parts.get() {
            let (wide, high) = (matrix(SIZE, 0.), matrix(0., SIZE));
            let part = |with: f64, without: f64| value((with - without) / SIZE as f64);

            out[7..11].copy_from_slice(&[part(wide.m41, all.m41), part(wide.m42, all.m42), part(high.m41, all.m41), part(high.m42, all.m42)]);
        }

        for (at, side) in [(11, &own.transform_origin.horizontal), (12, &own.transform_origin.vertical)] {
            let points = side.resolve(Length::new(0.)).px();

            out[at] = points;
            out[at + 2] = if side.has_percentage() { (side.resolve(Length::new(SIZE)).px() - points) / SIZE } else { 0. };
        }

        Some(out)
    }

    /// The style structs that differ between a style that is retained (its key) and the one an element has
    /// now : a bit for each, in the order of their names (background, border, box, column, counters, effects,
    /// font, inherited_box, inherited_svg, inherited_table, inherited_text, inherited_ui, list, margin, outline,
    /// padding, position, svg, table, text, ui), then the bit 29 for object-fit and object-position (with the one of position)
    /// and the bit 30 for the custom properties. Every bit when one of
    /// the two isn't known.
    pub fn style_changes(&self, key: usize, index: u32) -> u32 {
        let new = self.nodes[index as usize].data.get().and_then(|data| data.styles.get_primary().cloned());
        let (Some(old), Some(new)) = (self.kept.get(&key), new) else {
            return u32::MAX;
        };
        let mut changes = 0;

        macro_rules! compare {
            ($($bit:expr => $get:ident),*) => {
                $(
                    if !std::ptr::eq(old.$get(), new.$get()) && old.$get() != new.$get() {
                        changes |= 1 << $bit;
                    }
                )*
            };
        }

        compare!(0 => get_background, 1 => get_border, 2 => get_box, 3 => get_column, 4 => get_counters,
                 5 => get_effects, 6 => get_font, 7 => get_inherited_box, 8 => get_inherited_svg,
                 9 => get_inherited_table, 10 => get_inherited_text, 11 => get_inherited_ui, 12 => get_list,
                 13 => get_margin, 14 => get_outline, 15 => get_padding, 16 => get_position, 17 => get_svg,
                 18 => get_table, 19 => get_text, 20 => get_ui);

        let (place, placed) = (old.get_position(), new.get_position());

        if place.object_fit != placed.object_fit || place.object_position != placed.object_position {
            changes |= OBJECT_BIT;
        }

        if old.custom_properties() != new.custom_properties() {
            changes |= CUSTOM_BIT;
        }

        /* The color of the text is also what "currentcolor" is, in a border, a shadow, an outline, a background,
           a line under the text, a caret : values of other structs, that didn't change */
        if old.get_inherited_text().color != new.get_inherited_text().color {
            changes |= 1 << 0 | 1 << 1 | 1 << 3 | 1 << 5 | 1 << 11 | 1 << 14 | 1 << 19;
        }

        changes
    }

    // {{{ Selectors, asked by who has the tree
    fn selector(&mut self, text: &str) -> Option<SelectorList<SelectorImpl>> {
        if let Some(known) = self.asked.get(text) {
            return known.clone();
        }

        if self.asked.len() >= 1024 {
            self.asked.clear();
        }

        let parsed = SelectorParser::parse_author_origin_no_namespace(text, &self.url).ok();

        self.asked.insert(text.to_string(), parsed.clone());

        parsed
    }

    /// Does an element match a selector ? None for what isn't a selector.
    pub fn matches(&mut self, index: u32, selector: &str) -> Option<bool> {
        let list = self.selector(selector)?;

        Some(dom_apis::element_matches(&N(&self.nodes[index as usize]), &list, QuirksMode::NoQuirks))
    }

    /// The closest element that matches a selector, from an element up : NONE when none does
    pub fn closest(&mut self, index: u32, selector: &str) -> Option<u32> {
        let list = self.selector(selector)?;
        let found = dom_apis::element_closest(N(&self.nodes[index as usize]), &list, QuirksMode::NoQuirks);

        Some(found.map_or(NONE, |element| element.0.index))
    }

    /// The elements under a node (0 : the whole tree) that match a selector, in the order of the tree, in
    /// |found| : only the first one unless |all|. False for what isn't a selector.
    pub fn query(&mut self, index: u32, selector: &str, all: bool) -> bool {
        self.found.clear();

        let Some(list) = self.selector(selector) else {
            return false;
        };
        let root = N(&self.nodes[index as usize]);

        if all {
            let mut results = dom_apis::QuerySelectorAllResult::new();

            dom_apis::query_selector::<N, dom_apis::QueryAll>(root, &list, &mut results, dom_apis::MayUseInvalidation::No);
            self.found.extend(results.iter().map(|element| element.0.index));
        } else {
            let mut result = None;

            dom_apis::query_selector::<N, dom_apis::QueryFirst>(root, &list, &mut result, dom_apis::MayUseInvalidation::No);
            self.found.extend(result.map(|element| element.0.index));
        }

        true
    }
    // }}}

    // {{{ The tree
    pub fn create(&mut self, name: &str) -> u32 {
        let pointer: *const Doc = self;
        let index = match self.unused.pop() {
            Some(index) => {
                self.nodes[index as usize] = Node::new(pointer, index, true, name);
                index
            },
            None => {
                self.nodes.push(Node::new(pointer, self.nodes.len() as u32, true, name));
                self.nodes.len() as u32 - 1
            },
        };

        index
    }

    /// |index| isn't an element : it holds the ones of another document, or of a fragment, which are only asked about
    pub fn set_holder(&mut self, index: u32, document: bool) {
        let node = &mut self.nodes[index as usize];

        node.element = false;
        node.document = document;
    }

    fn mark_ancestors_dirty(&self, index: u32) {
        let mut at = self.nodes[index as usize].parent;

        while at != NONE {
            let node = &self.nodes[at as usize];

            if node.dirty_descendants.swap(true, Ordering::Relaxed) {
                break;
            }

            at = node.parent;
        }
    }

    fn hint(&self, index: u32, hint: RestyleHint) {
        if let Some(mut data) = self.nodes[index as usize].data.get_mut() {
            data.hint.insert(hint);
        }

        self.mark_ancestors_dirty(index);
    }

    /// Something of |index| changed, that a ":has()" may be about : |concerned| is given what the rules of a
    /// stylesheet depend on, and says whether it is (see join())
    fn has_changed(&self, index: u32, concerned: impl Fn(&InvalidationMap) -> Option<bool>) {
        let mut found = None;

        self.stylist.for_each_cascade_data_with_scope(N(&self.nodes[index as usize]), |data, _| {
            if let Some(followed) = concerned(data.relative_selector_invalidation_map()) {
                found = Some(found.unwrap_or(false) || followed);
            }
        });

        if let Some(followed) = found {
            self.restyle_anchors(index, followed);
        }
    }

    /// The elements a ":has()" was asked about that may see |index| : the ones it's in, and the ones that come
    /// before it, or before one it's in, in the same parent
    fn restyle_anchors(&self, index: u32, followed: bool) {
        let mut at = index;

        while at != NONE && self.nodes[at as usize].element {
            if self.has.siblings.get() {
                let mut before = self.nodes[at as usize].prev;

                while before != NONE {
                    self.restyle_anchor(before, followed);
                    before = self.nodes[before as usize].prev;
                }
            }

            at = self.nodes[at as usize].parent;

            if at != NONE {
                self.restyle_anchor(at, followed);
            }
        }
    }

    fn restyle_anchor(&self, index: u32, followed: bool) {
        let flags = self.nodes[index as usize].flags.get();

        if flags.contains(ElementSelectorFlags::ANCHORS_RELATIVE_SELECTOR_NON_SUBJECT) {
            /* "a:has(b) c" : what is in it */
            self.hint(index, RestyleHint::restyle_subtree());

            if followed {
                let mut after = self.nodes[index as usize].next;

                while after != NONE {
                    self.hint(after, RestyleHint::restyle_subtree());
                    after = self.nodes[after as usize].next;
                }
            }
        } else if flags.contains(ElementSelectorFlags::ANCHORS_RELATIVE_SELECTOR) {
            self.hint(index, RestyleHint::RESTYLE_SELF);
        }
    }

    /// What the ":has()" of the stylesheets are about : is there one, and is one followed by a sibling
    fn look_for_has(&self) -> (bool, bool) {
        let mut used = false;
        let mut found = None;

        self.stylist.for_each_cascade_data_with_scope(N(&self.nodes[0]), |data, _| {
            let map = data.relative_selector_invalidation_map();
            let more = data.relative_invalidation_map_attributes();

            used |= more.used;

            for dependencies in map.class_to_selector.iter().map(|(_, all)| all)
                .chain(map.id_to_selector.iter().map(|(_, all)| all))
                .chain(map.other_attribute_affecting_selectors.iter().map(|(_, all)| all))
                .chain(more.type_to_selector.iter().map(|(_, all)| all))
            {
                for dependency in dependencies {
                    join(&mut found, dependency);
                }
            }

            for dependency in &more.any_to_selector {
                join(&mut found, dependency);
            }
        });

        (used, found.unwrap_or(false))
    }

    /// The children of |parent| changed around |child| (which came, or is about to go) : what the
    /// rules that look at the place of an element among its siblings make of it
    fn children_changed(&self, parent: u32, child: u32) {
        let over = &self.nodes[parent as usize];

        if !over.element {
            return;
        }

        let flags = over.flags.get();
        let node = &self.nodes[child as usize];
        let mut hint = RestyleHint::empty();

        if flags.intersects(
            ElementSelectorFlags::HAS_EMPTY_SELECTOR
                | ElementSelectorFlags::ANCHORS_RELATIVE_SELECTOR
                | ElementSelectorFlags::ANCHORS_RELATIVE_SELECTOR_NON_SUBJECT,
        ) {
            hint |= RestyleHint::RESTYLE_SELF;
        }

        if flags.intersects(ElementSelectorFlags::HAS_SLOW_SELECTOR | ElementSelectorFlags::HAS_SLOW_SELECTOR_NTH_OF)
            || (flags.contains(ElementSelectorFlags::HAS_SLOW_SELECTOR_LATER_SIBLINGS) && node.prev == NONE)
        {
            hint |= RestyleHint::RESTYLE_DESCENDANTS;
        } else {
            if flags.contains(ElementSelectorFlags::HAS_SLOW_SELECTOR_LATER_SIBLINGS) {
                let mut at = node.next;

                while at != NONE {
                    self.hint(at, RestyleHint::restyle_subtree());
                    at = self.nodes[at as usize].next;
                }
            }

            if flags.contains(ElementSelectorFlags::HAS_EDGE_CHILD_SELECTOR) {
                /* The one that was, or becomes, the first or the last */
                if node.prev == NONE && node.next != NONE {
                    self.hint(node.next, RestyleHint::restyle_subtree());
                }

                if node.next == NONE && node.prev != NONE {
                    self.hint(node.prev, RestyleHint::restyle_subtree());
                }
            }
        }

        if !hint.is_empty() {
            if let Some(mut data) = over.data.get_mut() {
                data.hint.insert(hint);
            }
        }

        over.dirty_descendants.store(true, Ordering::Relaxed);
        self.mark_ancestors_dirty(parent);

        if self.has.used {
            self.restyle_anchors(child, self.has.followed);
        }
    }

    fn unlink(&mut self, child: u32) {
        let (parent, prev, next) = {
            let node = &self.nodes[child as usize];
            (node.parent, node.prev, node.next)
        };

        if parent == NONE {
            return;
        }

        self.children_changed(parent, child);

        if prev != NONE {
            self.nodes[prev as usize].next = next;
        } else {
            self.nodes[parent as usize].first = next;
        }

        if next != NONE {
            self.nodes[next as usize].prev = prev;
        } else {
            self.nodes[parent as usize].last = prev;
        }

        let node = &mut self.nodes[child as usize];

        node.parent = NONE;
        node.prev = NONE;
        node.next = NONE;
    }

    /// Puts |child| in |parent| before |before| (at the end without) : it leaves where it was
    pub fn insert(&mut self, parent: u32, child: u32, before: u32) {
        self.unlink(child);

        let prev = if before == NONE { self.nodes[parent as usize].last } else { self.nodes[before as usize].prev };

        {
            let node = &mut self.nodes[child as usize];

            node.parent = parent;
            node.prev = prev;
            node.next = before;
        }

        if prev != NONE {
            self.nodes[prev as usize].next = child;
        } else {
            self.nodes[parent as usize].first = child;
        }

        if before != NONE {
            self.nodes[before as usize].prev = child;
        } else {
            self.nodes[parent as usize].last = child;
        }

        /* What it was styled as was for where it was */
        if let Some(mut data) = self.nodes[child as usize].data.get_mut() {
            data.hint.insert(RestyleHint::restyle_subtree());
        }

        self.children_changed(parent, child);
    }

    pub fn remove(&mut self, child: u32) {
        /* (it isn't in the document anymore, nor what it has) */
        self.forget_styles(child);
        self.unlink(child);

        if self.nodes[child as usize].released {
            self.free(child);
        }
    }

    /// Nothing refers to |index| anymore : it goes when it's in no tree, and what it has becomes trees of their own
    pub fn release(&mut self, index: u32) {
        self.nodes[index as usize].released = true;

        if self.nodes[index as usize].parent == NONE {
            self.free(index);
        }
    }

    fn free(&mut self, index: u32) {
        let mut child = self.nodes[index as usize].first;

        while child != NONE {
            let next = self.nodes[child as usize].next;
            let node = &mut self.nodes[child as usize];

            node.parent = NONE;
            node.prev = NONE;
            node.next = NONE;

            if node.released {
                self.free(child);
            }

            child = next;
        }

        self.snapshots.remove(&OpaqueNode(index as usize + 1));

        /* (its number will be the one of another node) */
        if self.nodes[index as usize].animated.swap(false, Ordering::Relaxed) {
            self.ways.remove(&index);
            self.animations.sets.write().remove(&AnimationSetKey::new_for_non_pseudo(OpaqueNode(index as usize + 1)));
            self.transition_events.retain(|one| one.node != index);
        }

        let node = &mut self.nodes[index as usize];

        node.data.clear();
        node.first = NONE;
        node.last = NONE;
        node.free = true;
        node.element = false;
        self.unused.push(index);
    }
    // }}}

    // {{{ What an element is
    /// Before an element that was styled changes : Stylo compares what it was with what it is
    fn snapshot(&mut self, index: u32, attr: Option<&LocalName>) {
        let node = &self.nodes[index as usize];

        if !node.data.has() {
            return;
        }

        let opaque = OpaqueNode(index as usize + 1);

        node.has_snapshot.set(true);
        node.handled_snapshot.store(false, Ordering::Relaxed);

        if self.snapshots.get(&N(node)).is_none() {
            self.snapshots.insert(opaque, ServoElementSnapshot { state: Some(node.state), ..Default::default() });
        }

        let Some(attr) = attr else {
            return;
        };

        let node = &self.nodes[index as usize];
        let attrs = if self.snapshots.get(&N(node)).unwrap().attrs.is_none() {
            let ident = |name: &LocalName| AttrIdentifier {
                local_name: GenericAtomIdent(name.clone()),
                name: GenericAtomIdent(name.clone()),
                namespace: GenericAtomIdent(ns!()),
                prefix: None,
            };
            let mut attrs: Vec<_> =
                node.attrs.iter().map(|(name, value)| (ident(name), AttrValue::String(value.clone()))).collect();

            if let Some(id) = &node.id {
                attrs.push((ident(&local_name!("id")), AttrValue::Atom(id.clone())));
            } else if node.empty_id {
                attrs.push((ident(&local_name!("id")), AttrValue::Atom(Atom::from(""))));
            }

            if !node.classes.is_empty() || node.empty_class {
                let text = node.classes.iter().map(|class| class.to_string()).collect::<Vec<_>>().join(" ");

                attrs.push((ident(&local_name!("class")), AttrValue::TokenList(OnceLock::from(text), node.classes.clone())));
            }

            Some(attrs)
        } else {
            None
        };
        let snapshot = self.snapshots.get_mut(&opaque).unwrap();

        if attrs.is_some() {
            snapshot.attrs = attrs;
        }

        if !snapshot.changed_attrs.iter().any(|name| name.0 == *attr) {
            snapshot.changed_attrs.push(GenericAtomIdent(attr.clone()));
        }

        snapshot.flags |= if *attr == local_name!("class") {
            SnapshotFlags::CLASS_CHANGED
        } else if *attr == local_name!("id") {
            SnapshotFlags::ID_CHANGED
        } else {
            SnapshotFlags::OTHER_ATTRIBUTES_CHANGED
        };

        self.mark_ancestors_dirty(index);
    }

    pub fn set_classes(&mut self, index: u32, classes: &str) {
        self.snapshot(index, Some(&local_name!("class")));

        self.nodes[index as usize].empty_class = false;

        let new: Vec<Atom> = classes.split_ascii_whitespace().map(Atom::from).collect();
        let old = std::mem::replace(&mut self.nodes[index as usize].classes, new);

        if self.has.used {
            let new = &self.nodes[index as usize].classes;
            let changed = old.iter().filter(|class| !new.contains(class)).chain(new.iter().filter(|class| !old.contains(class)));
            let changed: Vec<&Atom> = changed.collect();

            self.has_changed(index, |map| {
                let mut found = None;

                for class in &changed {
                    for dependency in map.class_to_selector.get(class, QuirksMode::NoQuirks).into_iter().flatten() {
                        join(&mut found, dependency);
                    }
                }

                found.or_else(|| of_attribute(map, &local_name!("class")))
            });
        }
    }

    pub fn set_id(&mut self, index: u32, id: &str) {
        self.snapshot(index, Some(&local_name!("id")));

        self.nodes[index as usize].empty_id = false;

        let new = if id.is_empty() { None } else { Some(Atom::from(id)) };
        let old = std::mem::replace(&mut self.nodes[index as usize].id, new);

        if self.has.used {
            let ids = [old, self.nodes[index as usize].id.clone()];

            self.has_changed(index, |map| {
                let mut found = None;

                for id in ids.iter().flatten() {
                    for dependency in map.id_to_selector.get(id, QuirksMode::NoQuirks).into_iter().flatten() {
                        join(&mut found, dependency);
                    }
                }

                found.or_else(|| of_attribute(map, &local_name!("id")))
            });
        }
    }

    fn keep_attribute(&mut self, index: u32, name: &LocalName, value: Option<&str>) {
        let attrs = &mut self.nodes[index as usize].attrs;
        let at = attrs.iter().position(|(own, _)| own == name);

        match (at, value) {
            (Some(at), Some(value)) => attrs[at].1 = value.to_string(),
            (Some(at), None) => {
                attrs.remove(at);
            },
            (None, Some(value)) => attrs.push((name.clone(), value.to_string())),
            (None, None) => {},
        }
    }

    /// An attribute; None : it isn't there anymore
    pub fn set_attribute(&mut self, index: u32, name: &str, value: Option<&str>) {
        if name == "style" {
            /* What the element declares itself */
            let node = &self.nodes[index as usize];
            let old = node.attrs.iter().find(|(own, _)| *own == local_name!("style")).map(|(_, old)| old.as_str());
            let mut changing = None;
            let mut known_one = false;

            let block = value.filter(|text| !text.is_empty()).map(|text| {
                let next = old.zip(node.style_attribute.as_ref()).and_then(|(old, block)| {
                    let guard = self.guard.read();
                    let block = block.read_with(&guard);

                    if let Some(next) = node.changing.as_ref().and_then(|one| one.patched(old, text, block, &self.url)) {
                        known_one = true;
                        return Some(next);
                    }

                    changing = Changing::new(old, text);
                    changing.as_ref()?.patched(old, text, block, &self.url)
                });

                Arc::new(self.guard.wrap(next.unwrap_or_else(|| {
                    changing = None;
                    parse_declarations(&known(text), &self.url)
                })))
            });

            if !known_one {
                self.nodes[index as usize].changing = changing;
            }

            self.nodes[index as usize].style_attribute = block;
            self.hint(index, RestyleHint::RESTYLE_STYLE_ATTRIBUTE);

            let name = local_name!("style");
            let mut asked = false;

            self.stylist.for_each_cascade_data_with_scope(N(&self.nodes[index as usize]), |data, _| {
                asked |= data.might_have_attribute_dependency(GenericAtomIdent::cast(&name));
            });

            /* Following it costs more than the rest, and it can change at each frame : for "[style]" in a sheet only */
            if asked {
                self.snapshot(index, Some(&name));
            }

            self.keep_attribute(index, &name, value.filter(|text| !text.is_empty()));

            if self.has.used {
                self.has_changed(index, |map| of_attribute(map, &name));
            }

            return;
        }

        /* The two that are kept apart. Unlike with set_classes() and set_id(), an empty one is there. */
        if name == "class" {
            self.set_classes(index, value.unwrap_or(""));
            self.nodes[index as usize].empty_class = value.is_some() && self.nodes[index as usize].classes.is_empty();
            return;
        }

        if name == "id" {
            self.set_id(index, value.unwrap_or(""));
            self.nodes[index as usize].empty_id = value == Some("");
            return;
        }

        let name = LocalName::from(name);

        self.snapshot(index, Some(&name));

        self.keep_attribute(index, &name, value);

        if name == local_name!("lang") {
            /* What is in it speaks it too */
            self.hint(index, RestyleHint::restyle_subtree());

            if self.has.used {
                self.restyle_anchors(index, self.has.followed);
            }
        } else if self.has.used {
            self.has_changed(index, |map| of_attribute(map, &name));
        }
    }

    /// The bits of ElementState (stylo_dom) that are set
    pub fn set_state(&mut self, index: u32, state: u64) {
        let mut state = ElementState::from_bits_truncate(state);

        /* What can't be written in can only be read */
        state.set(ElementState::READONLY, !state.contains(ElementState::READWRITE));

        let old = self.nodes[index as usize].state;

        if old != state {
            self.snapshot(index, None);
            self.mark_ancestors_dirty(index);
            self.nodes[index as usize].state = state;

            if self.has.used {
                let changed = old.symmetric_difference(state);

                self.has_changed(index, |map| {
                    let mut found = None;

                    map.state_affecting_selectors.lookup_with_additional(
                        N(&self.nodes[index as usize]), QuirksMode::NoQuirks, None, &[], changed,
                        |dependency| {
                            if dependency.state.intersects(changed) {
                                join(&mut found, &dependency.dep);
                            }

                            true
                        },
                    );

                    found
                });
            }
        }
    }

    pub fn set_namespace(&mut self, index: u32, ns: &str) {
        self.nodes[index as usize].ns = Namespace::from(ns);
    }

    pub fn set_has_text(&mut self, index: u32, has: bool) {
        let node = &mut self.nodes[index as usize];

        if node.has_text != has {
            node.has_text = has;

            if node.flags.get().contains(ElementSelectorFlags::HAS_EMPTY_SELECTOR) {
                let alone = node.first == NONE;

                self.hint(index, RestyleHint::restyle_subtree());

                /* ":has(:empty)" : it is, or isn't anymore */
                if alone && self.has.used {
                    self.restyle_anchors(index, self.has.followed);
                }
            }
        }
    }
    // }}}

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
    fn moving(&self, node: u32, hint: RestyleHint) {
        if let Some(mut data) = self.nodes[node as usize].data.get_mut() {
            data.hint.insert(hint);
        }

        let mut at = self.nodes[node as usize].parent;

        while at != NONE && !self.nodes[at as usize].moving_descendants.swap(true, Ordering::Relaxed) {
            at = self.nodes[at as usize].parent;
        }
    }

    /// timing_function(), kept : a spring is a long list, that many elements can have
    fn easing(&mut self, text: &str) -> Option<TimingFunction> {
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
    fn keyframes(&mut self, css: &str) -> Option<Arc<KeyframesAnimation>> {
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
    fn way_of(&self, index: u32) -> Option<WayOf> {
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
    fn moving_value(&self, index: u32, property: &str) -> Option<String> {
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
    fn follow_transitions(&mut self) {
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
    fn forget_styles(&mut self, index: u32) {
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

    /// Styles what has to be : the elements that came, and the ones that may match something else
    pub fn flush(&mut self) -> u32 {
        self.titlebar_area();

        let roots = self.roots();

        self.styled = 0;
        self.restyled.clear();

        if roots.is_empty() {
            return 0;
        }

        let visited: Vec<u32>;

        thread_state::enter(ThreadState::LAYOUT);

        {
            let guard = self.guard.clone();
            let guards = StylesheetGuards { author: &guard.read(), ua_or_user: &guard.read() };
            let pointer: *const Doc = self;
            /* The stylist is changed while the nodes are read : two parts of the same document */
            let nodes: &Vec<Node> = unsafe { &(&*pointer).nodes };
            let invalid = self.stylist.flush(&guards);

            for root in &roots {
                invalid.process_style(N(&nodes[*root as usize]), Some(&self.snapshots));
            }

            let sheets_changed = self.sheets_changed;

            if sheets_changed {
                self.sheets_changed = false;
                (self.has.used, self.has.followed) = self.look_for_has();
            }

            let context = SharedStyleContext {
                traversal_flags: TraversalFlags::empty(),
                stylist: &self.stylist,
                options: GLOBAL_STYLE_DATA.options.clone(),
                guards,
                visited_styles_enabled: false,
                animations: self.animations.clone(),
                current_time_for_animations: self.now,
                snapshot_map: &self.snapshots,
                registered_speculative_painters: &NoPainters,
            };
            let traversal = Recalc { context, styled: AtomicU32::new(0), visited: Mutex::new(Vec::new()) };

            /* What only moved, first : its rules are the same ones */
            let traversal = if roots.iter().any(|root| {
                let root = &nodes[*root as usize];

                root.moving_descendants.load(Ordering::Relaxed)
                    || root.data.get().is_some_and(|data| data.hint.has_animation_hint())
            }) {
                let mut only = traversal;

                only.context.traversal_flags = TraversalFlags::AnimationOnly;

                for root in &roots {
                    let token = Recalc::pre_traverse(N(&nodes[*root as usize]), &only.context);

                    if token.should_traverse() {
                        style::driver::traverse_dom(&only, token, None);
                    }
                }

                only
            } else {
                traversal
            };
            let mut traversal = traversal;

            /* (the @keyframes can be other ones) */
            traversal.context.traversal_flags =
                if sheets_changed { TraversalFlags::ForCSSRuleChanges } else { TraversalFlags::empty() };

            for root in &roots {
                let token = Recalc::pre_traverse(N(&nodes[*root as usize]), &traversal.context);

                if token.should_traverse() {
                    style::driver::traverse_dom(&traversal, token, None);
                }
            }

            self.styled = traversal.styled.load(Ordering::Relaxed);
            visited = std::mem::take(&mut *traversal.visited.lock().unwrap());
        }

        let changed: Vec<usize> = self.snapshots.keys().map(|opaque| opaque.0 - 1).collect();

        for index in changed {
            self.nodes[index].has_snapshot.set(false);
        }

        self.snapshots.clear();

        for index in visited {
            let key = self.style_key(index);

            if key != 0 {
                self.restyled.push(index as u64);
                self.restyled.push(key as u64);
            }
        }

        self.follow_transitions();
        self.stylist.rule_tree().maybe_gc();

        thread_state::exit(ThreadState::LAYOUT);

        self.styled
    }

    /// The computed value of a property of an element, as text; empty before it's styled
    pub fn computed(&self, index: u32, property: &str) -> String {
        self.computed_as(index, property, false)
    }

    /// The same; |displayed| : with its colors as who paints reads them (see displayed_colors())
    pub fn computed_as(&self, index: u32, property: &str, displayed: bool) -> String {
        let node = &self.nodes[index as usize];
        let Some(data) = node.data.get() else {
            return String::new();
        };
        let Some(style) = data.styles.get_primary() else {
            return String::new();
        };

        let value = self.moving_value(index, property).unwrap_or_else(|| Self::value_of(style, property));

        if displayed { displayed_colors(value) } else { value }
    }

    /// The same for a pseudo-element of an element ("before", "placeholder"...) : what the rules about it
    /// give, on what it inherits from the element. Empty for one that isn't known, or before the element
    /// is styled.
    pub fn computed_pseudo(&self, index: u32, pseudo: &str, property: &str) -> String {
        let pseudo = match pseudo {
            "before" => PseudoElement::Before,
            "after" => PseudoElement::After,
            "selection" => PseudoElement::Selection,
            "first-letter" => PseudoElement::FirstLetter,
            "first-line" => PseudoElement::FirstLine,
            "backdrop" => PseudoElement::Backdrop,
            "marker" => PseudoElement::Marker,
            "placeholder" => PseudoElement::Placeholder,
            "file-selector-button" => PseudoElement::FileSelectorButton,
            _ => return String::new(),
        };
        let node = &self.nodes[index as usize];
        let Some(data) = node.data.get() else {
            return String::new();
        };
        let Some(primary) = data.styles.get_primary() else {
            return String::new();
        };

        /* The ones every element is styled with are there when a rule is about them; the others are asked */
        let style = if pseudo.is_eager() {
            data.styles.pseudos.get(&pseudo).cloned()
        } else {
            let guard = self.guard.clone();
            let guards = StylesheetGuards { author: &guard.read(), ua_or_user: &guard.read() };

            thread_state::enter(ThreadState::LAYOUT);

            let style = self.stylist.lazily_compute_pseudo_element_style(
                &guards,
                N(node),
                &pseudo,
                style::stylist::RuleInclusion::All,
                primary,
                false,
                None,
            );

            thread_state::exit(ThreadState::LAYOUT);

            style
        };

        match style {
            Some(style) => Self::value_of(&style, property),
            /* No rule is about it : it only has what it inherits */
            None => {
                let style = style::properties::StyleBuilder::for_inheritance(
                    self.stylist.device(),
                    Some(&self.stylist),
                    Some(primary),
                    Some(&pseudo),
                )
                .build();

                Self::value_of(&style, property)
            },
        }
    }

    fn value_of(style: &ComputedValues, property: &str) -> String {
        /* A property of nidium, kept as a custom one */
        let property = match property {
            "app-region" => APP_REGION,
            "content-visibility" => CONTENT_VISIBILITY,
            "overflow-anchor" => OVERFLOW_ANCHOR,
            _ => property,
        };

        if let Some(custom) = property.strip_prefix("--") {
            let name = style::custom_properties::Name::from(custom);

            return style.computed_value_to_string(PropertyDeclarationId::Custom(&name)).trim().to_string();
        }

        match PropertyId::parse_enabled_for_all_content(property) {
            Ok(id) => match id.longhand_id() {
                Some(longhand) => style.computed_value_to_string(PropertyDeclarationId::Longhand(longhand)),
                None => id.as_shorthand().map_or(String::new(), |shorthand| Self::shorthand_of(style, shorthand)),
            },
            Err(_) => String::new(),
        }
    }

    /// The computed value of a shorthand : what its longhands computed to, written as it ("" when they
    /// can't be). Some longhands of the DOM are shorthands here ("background-position" is its two axes).
    fn shorthand_of(style: &ComputedValues, shorthand: ShorthandId) -> String {
        let mut block = PropertyDeclarationBlock::new();

        for longhand in shorthand.longhands() {
            let mut context = style::values::resolved::Context {
                style,
                for_property: PropertyId::NonCustom(shorthand.into()),
                current_longhand: Some(longhand),
            };

            block.push(style.computed_or_resolved_declaration(longhand, Some(&mut context)), Importance::Normal);
        }

        let mut out = String::new();

        if block.shorthand_to_css(shorthand, &mut out).is_err() {
            out.clear();
        }

        out
    }

    /// What tells two elements have the same computed values : the same number (0 before it's styled)
    pub fn style_key(&self, index: u32) -> usize {
        self.nodes[index as usize]
            .data
            .get()
            .and_then(|data| data.styles.get_primary().map(|style| &**style as *const ComputedValues as usize))
            .unwrap_or(0)
    }
}
// }}}

#[cfg(test)]
mod tests {
    use super::*;

    /// A document from a small markup : "main#a.b[lang=fr] > p.c" is a path, each call adds one and gives its last element
    fn doc(css: &str) -> Box<Doc> {
        let mut doc = Doc::new(800.0, 600.0, 1.0);

        doc.add_sheet("html, body, div, p { display: block }", true, "", "", 0);
        doc.add_sheet(css, false, "", "", 0);

        doc
    }

    /// An element without a namespace
    fn named(doc: &mut Doc, name: &str, classes: &str) -> u32 {
        let index = doc.create(name);

        doc.set_classes(index, classes);

        index
    }

    /// An element of HTML
    fn add(doc: &mut Doc, parent: u32, name: &str, classes: &str) -> u32 {
        let index = named(doc, name, classes);

        doc.set_namespace(index, "http://www.w3.org/1999/xhtml");

        if parent != NONE {
            doc.insert(parent, index, NONE);
        }

        index
    }

    const RED: &str = "rgb(255, 0, 0)";
    const BLACK: &str = "rgb(0, 0, 0)";

    fn color(doc: &mut Doc, index: u32) -> String {
        doc.flush();
        doc.computed(index, "color")
    }

    #[test]
    fn the_color_scheme_is_the_system_s() {
        let mut doc = Doc::new(800.0, 600.0, 2.0);

        assert!(!doc.media_matches("(prefers-color-scheme: dark)"));
        doc.set_color_scheme(true);
        assert!(doc.media_matches("(prefers-color-scheme: dark)"));
        doc.set_viewport(400.0, 300.0, 2.0);
        assert!(doc.media_matches("(prefers-color-scheme: dark)"), "kept when the window changes");
        doc.set_color_scheme(false);
        assert!(doc.media_matches("(prefers-color-scheme: light)"));
    }

    #[test]
    fn the_font_faces_are_told_when_they_change() {
        let mut doc = Doc::new(800.0, 600.0, 1.0);
        let faces = |doc: &mut Doc| {
            doc.flush();
            doc.font_faces().map(|text| text.replace('\x1F', "|").replace('\x1E', "\n"))
        };

        add(&mut doc, 0, "html", "");
        doc.add_sheet(
            "@font-face { font-family: 'Inter Variable'; font-weight: 100 900; src: url(a.eot) format('embedded-opentype'), \
             url(./files/a.woff2) format('woff2-variations'); unicode-range: U+20, U+4?? }
             @font-face { font-family: B; font-style: oblique 0deg 10deg; font-stretch: 75%; src: local('B C'), url(/b.ttf) }
             @font-face { font-family: C; src: url(c.svg) format(svg) }
             @font-face { font-family: D }
             @media (max-width: 500px) { @font-face { font-family: E; font-style: italic; font-weight: bold; src: url(e.ttf) } }",
            false, "http://host/css/main.css", "", 0,
        );

        let all = "Inter Variable|100|900|normal|0|0|||32-32 1024-1279|url http://host/css/files/a.woff2|\n\
                   B|||oblique|0|10|75|75||local B C|url http://host/b.ttf|\n";

        assert_eq!(faces(&mut doc).as_deref(), Some(all));
        assert_eq!(faces(&mut doc), None, "nothing changed");
        doc.set_viewport(400.0, 600.0, 1.0);
        assert_eq!(faces(&mut doc), Some(format!("{all}E|700|700|italic|0|0||||url http://host/css/e.ttf|\n")));
        doc.clear_author_sheets();
        assert_eq!(faces(&mut doc).as_deref(), Some(""));
    }

    #[test]
    fn rem_is_the_font_of_the_root_on_any_device() {
        let mut doc = doc("html { font-size: 10px; line-height: 20px } .rem { width: 10rem; height: 2rlh } .big { font-size: 30px }");
        let root = add(&mut doc, 0, "html", "");
        let old = add(&mut doc, root, "div", "rem");

        doc.flush();
        assert_eq!(doc.computed(old, "width"), "100px");

        for step in 0..3 {
            match step {
                0 => doc.set_viewport(400.0, 300.0, 2.0),
                1 => doc.set_color_scheme(true),
                _ => doc.set_safe_area(10.0, 0.0, 0.0, 0.0),
            }

            let new = add(&mut doc, root, "div", "rem");

            doc.flush();

            for index in [old, new] {
                assert_eq!(doc.computed(index, "width"), "100px", "step {step}");
                assert_eq!(doc.computed(index, "height"), "40px", "step {step}");
            }
        }

        /* A window resized before the root has another font : what is in rem still follows it */
        doc.set_viewport(500.0, 300.0, 2.0);
        doc.set_classes(root, "big");
        doc.flush();
        assert_eq!(doc.computed(old, "width"), "300px");
    }

    #[test]
        fn safe_area_is_what_the_embedder_says() {
        let mut doc = doc("div { padding-top: env(safe-area-inset-top, 7px); padding-left: env(safe-area-inset-left) }");
        let root = add(&mut doc, 0, "div", "");

        doc.flush();
        assert_eq!(doc.computed(root, "padding-top"), "0px");

        doc.set_safe_area(59.0, 0.0, 34.0, 12.0);
        doc.flush();
        assert_eq!(doc.computed(root, "padding-top"), "59px");
        assert_eq!(doc.computed(root, "padding-left"), "12px");

        /* A resize keeps it */
        doc.set_viewport(400.0, 800.0, 3.0);
        doc.flush();
        assert_eq!(doc.computed(root, "padding-top"), "59px");

        doc.set_safe_area(0.0, 0.0, 0.0, 0.0);
        doc.flush();
        assert_eq!(doc.computed(root, "padding-top"), "0px");
    }

    #[test]
    fn titlebar_area_is_what_the_embedder_says() {
        let mut doc = doc("div { padding-left: env(titlebar-area-x, 7px); width: calc(env(titlebar-area-width, 100px) - 10px) }");
        let root = add(&mut doc, 0, "div", "");

        doc.flush();
        assert_eq!(doc.computed(root, "padding-left"), "7px");
        assert_eq!(doc.computed(root, "width"), "90px");

        for width in [462.0, 300.0] {
            doc.set_titlebar_area(Some([0.0, 0.0, width, 32.0]));
            doc.flush();
            assert_eq!(doc.computed(root, "padding-left"), "0px");
            assert_eq!(doc.computed(root, "width"), format!("{}px", width - 10.0));
        }

        doc.set_titlebar_area(None);
        doc.flush();
        assert_eq!(doc.computed(root, "width"), "90px");
    }

    #[test]
    fn has_with_where() {
        let mut doc = doc("div.foo:has(div:where(.bar)) div:where(.baz) { color: red }");
        let root = add(&mut doc, 0, "div", "");
        let foo = add(&mut doc, root, "div", "foo");
        let one = add(&mut doc, foo, "div", "");
        add(&mut doc, one, "div", "bar");
        let two = add(&mut doc, foo, "div", "");
        let baz = add(&mut doc, two, "div", "baz");

        assert_eq!(color(&mut doc, baz), RED);
    }

    #[test]
    fn has_with_where_in_a_sheet_that_comes_later() {
        let mut doc = doc("");
        let root = add(&mut doc, 0, "div", "");
        let foo = add(&mut doc, root, "div", "foo");
        let one = add(&mut doc, foo, "div", "");
        add(&mut doc, one, "div", "bar");
        let two = add(&mut doc, foo, "div", "");
        let baz = add(&mut doc, two, "div", "baz");

        assert_eq!(color(&mut doc, baz), BLACK);
        doc.add_sheet("div.foo:has(div:where(.bar)) div:where(.baz) { color: red }", false, "", "", 0);
        assert_eq!(color(&mut doc, baz), RED);
    }

    #[test]
    fn has_follows_what_is_inside() {
        let mut doc = doc(":has(.a) { color: red } .b:has(.c) .d { color: red } .e:has(+ .f) { color: red }");
        let root = add(&mut doc, 0, "div", "");
        let holder = add(&mut doc, root, "div", "");
        let child = add(&mut doc, holder, "div", "");

        assert_eq!(color(&mut doc, root), BLACK);
        doc.set_classes(child, "a");
        assert_eq!(color(&mut doc, root), RED);
        doc.set_classes(child, "");
        assert_eq!(color(&mut doc, root), BLACK);

        let b = add(&mut doc, root, "div", "b");
        let c = add(&mut doc, b, "div", "");
        let d = add(&mut doc, b, "div", "d");

        assert_eq!(color(&mut doc, d), BLACK);
        doc.set_classes(c, "c");
        assert_eq!(color(&mut doc, d), RED);
        doc.remove(c);
        assert_eq!(color(&mut doc, d), BLACK);
        doc.insert(b, c, d);
        assert_eq!(color(&mut doc, d), RED);

        let e = add(&mut doc, root, "div", "e");
        let f = add(&mut doc, root, "div", "");

        assert_eq!(color(&mut doc, e), BLACK);
        doc.set_classes(f, "f");
        assert_eq!(color(&mut doc, e), RED);
        doc.remove(f);
        assert_eq!(color(&mut doc, e), BLACK);
    }

    #[test]
    fn empty_in_has_follows_the_texts() {
        let mut doc = doc(".a:has(:not(:empty)) { color: red }");
        let root = add(&mut doc, 0, "div", "");
        let a = add(&mut doc, root, "div", "a");
        let child = add(&mut doc, a, "div", "");

        assert_eq!(color(&mut doc, a), BLACK);
        doc.set_has_text(child, true);
        assert_eq!(color(&mut doc, a), RED);
        doc.set_has_text(child, false);
        assert_eq!(color(&mut doc, a), BLACK);
        add(&mut doc, child, "div", "");
        assert_eq!(color(&mut doc, a), RED);
    }

    #[test]
    fn the_style_attribute_is_one() {
        let mut doc = doc("[style*=top] { color: red } [style] + div { color: red }");
        let root = add(&mut doc, 0, "div", "");
        let a = add(&mut doc, root, "div", "");
        let b = add(&mut doc, root, "div", "");

        assert_eq!(color(&mut doc, a), BLACK);
        doc.set_attribute(a, "style", Some("left: 1px"));
        assert_eq!(color(&mut doc, a), BLACK);
        assert_eq!(color(&mut doc, b), RED);
        doc.set_attribute(a, "style", Some("top: 1px"));
        assert_eq!(color(&mut doc, a), RED);
        assert_eq!(doc.matches(a, "[style='top: 1px']"), Some(true));
        doc.set_attribute(a, "style", None);
        assert_eq!(color(&mut doc, a), BLACK);
        assert_eq!(color(&mut doc, b), BLACK);
    }

    #[test]
    fn a_holder_is_no_element() {
        let mut doc = doc("");
        let fragment = add(&mut doc, 0, "#fragment", "");
        doc.remove(fragment);
        doc.set_holder(fragment, false);
        let child = add(&mut doc, fragment, "div", "a");
        let inside = add(&mut doc, child, "p", "");

        assert_eq!(doc.matches(child, ":root"), Some(false));
        assert_eq!(doc.matches(child, "* > div"), Some(false));
        assert_eq!(doc.closest(inside, "#fragment, .a"), Some(child));
        assert!(doc.query(fragment, "div, p", true));
        assert_eq!(doc.found, vec![child, inside]);
        doc.set_holder(fragment, true);
        assert_eq!(doc.matches(child, ":root"), Some(true));
        assert_eq!(doc.matches(inside, ":root"), Some(false));
    }

    #[test]
    fn lang_is_inherited() {
        let mut doc = doc(":lang(fr) { color: red } :not(:lang(fr)) { color: black }");
        let root = add(&mut doc, 0, "div", "");
        let child = add(&mut doc, root, "div", "");

        assert_eq!(color(&mut doc, child), BLACK);
        doc.set_attribute(root, "lang", Some("fr-CA"));
        assert_eq!(color(&mut doc, child), RED);
        doc.set_attribute(child, "lang", Some("en"));
        assert_eq!(color(&mut doc, child), BLACK);
        doc.set_attribute(child, "lang", None);
        assert_eq!(color(&mut doc, child), RED);
        doc.set_attribute(root, "lang", Some("frr"));
        assert_eq!(color(&mut doc, child), BLACK);
    }

    #[test]
    fn states_are_matched() {
        for name in ["hover", "required", "optional", "read-write", "placeholder-shown", "indeterminate", "default",
                     "valid", "checked", "disabled"] {
            let mut doc = doc(&format!("div:{name} {{ color: red }} div:has(:{name}) {{ color: red }}"));
            let root = add(&mut doc, 0, "div", "");
            let child = add(&mut doc, root, "div", "");
            let bit = unsafe { capi::nstylo_state_bit(name.as_ptr(), name.len()) };

            assert_ne!(bit, 0, ":{name} isn't a state");
            assert_eq!(color(&mut doc, child), BLACK, ":{name}");
            doc.set_state(child, bit);
            assert_eq!(color(&mut doc, child), RED, ":{name}");
            assert_eq!(color(&mut doc, root), RED, ":has(:{name})");
            doc.set_state(child, 0);
            assert_eq!(color(&mut doc, root), BLACK, ":has(:{name})");
        }
    }

    #[test]
    fn what_cant_be_written_in_is_read_only() {
        let mut doc = doc("p:read-only { color: red } p:defined { opacity: 0.5 }");
        let root = add(&mut doc, 0, "div", "");
        let p = add(&mut doc, root, "p", "");

        assert_eq!(color(&mut doc, p), RED);
        assert_eq!(doc.computed(p, "opacity"), "0.5");
        doc.set_state(p, ElementState::READWRITE.bits());
        assert_eq!(color(&mut doc, p), BLACK);
        doc.set_state(p, 0);
        assert_eq!(color(&mut doc, p), RED);
    }

    #[test]
    fn has_and_what_follows() {
        let mut doc = doc(".a:has(.b) + .c { color: red } .d:has(~ .e .f) { color: red }");
        let root = add(&mut doc, 0, "div", "");
        let a = add(&mut doc, root, "div", "a");
        let b = add(&mut doc, a, "div", "");
        let c = add(&mut doc, root, "div", "c");
        let d = add(&mut doc, root, "div", "d");
        add(&mut doc, root, "div", "");
        let e = add(&mut doc, root, "div", "e");

        assert_eq!(color(&mut doc, c), BLACK);
        doc.set_classes(b, "b");
        assert_eq!(color(&mut doc, c), RED);
        doc.set_classes(b, "x");
        assert_eq!(color(&mut doc, c), BLACK);

        assert_eq!(color(&mut doc, d), BLACK);
        let f = add(&mut doc, e, "div", "f");
        assert_eq!(color(&mut doc, d), RED);
        doc.remove(f);
        assert_eq!(color(&mut doc, d), BLACK);
    }

    #[test]
    fn has_of_an_attribute_and_an_id() {
        let mut doc = doc(".a:has([open]) { color: red } .b:has(#here) { color: red } .c:has([class~=x]) { color: red }");
        let root = add(&mut doc, 0, "div", "");
        let (a, b, c) = (add(&mut doc, root, "div", "a"), add(&mut doc, root, "div", "b"), add(&mut doc, root, "div", "c"));
        let (in_a, in_b, in_c) = (add(&mut doc, a, "div", ""), add(&mut doc, b, "div", ""), add(&mut doc, c, "div", ""));

        doc.flush();
        doc.set_attribute(in_a, "open", Some(""));
        doc.set_id(in_b, "here");
        doc.set_classes(in_c, "x");
        assert_eq!([color(&mut doc, a), color(&mut doc, b), color(&mut doc, c)], [RED, RED, RED]);
        doc.set_attribute(in_a, "open", None);
        doc.set_id(in_b, "");
        doc.set_classes(in_c, "y");
        assert_eq!([color(&mut doc, a), color(&mut doc, b), color(&mut doc, c)], [BLACK, BLACK, BLACK]);
    }

    /// A change no ":has()" is about styles nothing more than the element
    #[test]
    fn has_ignores_what_it_isnt_about() {
        let mut doc = doc(".a:has(.b) p { color: red } p:hover { opacity: 0.5 }");
        let root = add(&mut doc, 0, "div", "a");
        let mut last = 0;

        for _ in 0..100 {
            last = add(&mut doc, root, "p", "");
        }

        doc.flush();
        doc.set_state(last, ElementState::HOVER.bits());
        assert!(doc.flush() <= 2);
        doc.set_classes(last, "c");
        assert!(doc.flush() <= 2);
        doc.set_classes(last, "b");
        assert!(doc.flush() >= 100);
    }

    #[test]
    fn nth_child_of() {
        let mut doc = doc("p:nth-child(2 of .a) { color: red }");
        let root = add(&mut doc, 0, "div", "");
        add(&mut doc, root, "p", "a");
        add(&mut doc, root, "p", "");
        let third = add(&mut doc, root, "p", "a");

        assert_eq!(color(&mut doc, third), RED);
    }

    #[test]
    fn scope_is_from_its_root_to_its_limit() {
        let mut doc = doc("@scope (.card) to (.hole) { p { color: red } } \
                           @scope (.far) { b { color: blue } } @scope (.near) { b { color: red } } @scope (.far) { b { color: blue } }");
        let outside = add(&mut doc, 0, "p", "");
        let card = add(&mut doc, 0, "div", "card");
        let inside = add(&mut doc, card, "p", "");
        let hole = add(&mut doc, card, "div", "hole");
        let deep = add(&mut doc, hole, "p", "");
        let far = add(&mut doc, 0, "div", "far");
        let near = add(&mut doc, far, "div", "near");
        let bold = add(&mut doc, near, "b", "");

        assert_eq!([color(&mut doc, outside), color(&mut doc, inside), color(&mut doc, deep)], [BLACK, RED, BLACK]);
        assert_eq!(color(&mut doc, bold), RED, "the closest root, before the order of the rules");
        doc.set_classes(hole, "");
        assert_eq!(color(&mut doc, deep), RED);
        doc.set_classes(hole, "hole");
        assert_eq!(color(&mut doc, deep), BLACK);
        doc.set_classes(card, "");
        assert_eq!(color(&mut doc, inside), BLACK);
        doc.set_classes(card, "card");
        assert_eq!(color(&mut doc, inside), RED);
    }

    /// What docs/guide/dom/css.md gives to keep the styles of an application out of a part of it
    #[test]
    fn an_island_has_none_of_the_styles_around() {
        let mut doc = doc("@scope (:root) to (.island > *) { :scope { color: red } p { color: red } .in p { color: red } } \
                           .island { all: initial; display: block }");
        let html = add(&mut doc, 0, "html", "");
        let outside = add(&mut doc, html, "p", "");
        let island = add(&mut doc, html, "div", "island in");
        let text = add(&mut doc, island, "p", "");
        let deep = add(&mut doc, text, "p", "");

        assert_eq!([color(&mut doc, outside), color(&mut doc, island), color(&mut doc, text), color(&mut doc, deep)],
                   [RED, BLACK, BLACK, BLACK]);
        assert_eq!(doc.computed(island, "display"), "block");
        doc.set_classes(island, "in");
        assert_eq!([color(&mut doc, text), color(&mut doc, deep)], [RED, RED]);
    }

    #[test]
    fn attributes_that_are_kept_apart() {
        let mut doc = doc("[class*=icon-] { color: red } [id^=row] { color: red } [class='a b'] { color: red }");
        let root = add(&mut doc, 0, "div", "");
        let (a, b, c) = (add(&mut doc, root, "div", "x icon-home"), add(&mut doc, root, "div", ""), add(&mut doc, root, "div", "a b"));

        assert_eq!([color(&mut doc, a), color(&mut doc, b), color(&mut doc, c)], [RED, BLACK, RED]);
        doc.set_id(b, "row-3");
        doc.set_classes(a, "x");
        doc.set_classes(c, "a");
        assert_eq!([color(&mut doc, a), color(&mut doc, b), color(&mut doc, c)], [BLACK, RED, BLACK]);
    }

    #[test]
    fn attributes_that_are_empty() {
        let mut doc = doc("[class] { color: red } p[id] { color: red }");
        let root = add(&mut doc, 0, "div", "");
        let (a, b) = (add(&mut doc, root, "div", ""), add(&mut doc, root, "p", ""));

        assert_eq!([color(&mut doc, a), color(&mut doc, b)], [BLACK, BLACK]);
        doc.set_attribute(a, "class", Some(""));
        doc.set_attribute(b, "id", Some(""));
        assert_eq!([color(&mut doc, a), color(&mut doc, b)], [RED, RED]);
        doc.set_attribute(a, "class", None);
        doc.set_attribute(b, "id", None);
        assert_eq!([color(&mut doc, a), color(&mut doc, b)], [BLACK, BLACK]);
    }

    /// An element without namespace : its name is the one it was given
    fn plain(doc: &mut Doc, parent: u32, name: &str) -> u32 {
        let index = doc.create(name);

        doc.insert(parent, index, NONE);

        index
    }

    #[test]
    fn names_keep_their_case_out_of_html() {
        let mut doc = doc("Card { color: red } panel { color: red }");
        let card = plain(&mut doc, 0, "Card");
        let lower = plain(&mut doc, 0, "card");
        let panel = plain(&mut doc, 0, "Panel");
        let html = add(&mut doc, 0, "card", "");

        assert_eq!(color(&mut doc, card), RED);
        assert_eq!(color(&mut doc, lower), BLACK, "another name");
        assert_eq!(color(&mut doc, panel), BLACK, "another name");
        /* An element of HTML is matched whatever the case of the selector */
        assert_eq!(color(&mut doc, html), RED);
    }

    #[test]
    fn every_top_element_is_styled() {
        let mut doc = doc(".a { color: red } :root.b { color: red }");
        let first = plain(&mut doc, 0, "first");
        let second = plain(&mut doc, 0, "second");
        let inner = plain(&mut doc, second, "inner");

        doc.set_classes(second, "a");
        assert_eq!(color(&mut doc, first), BLACK);
        assert_eq!(color(&mut doc, second), RED);
        assert_eq!(color(&mut doc, inner), RED);

        let third = plain(&mut doc, 0, "third");

        doc.set_classes(third, "b");
        assert_eq!(color(&mut doc, third), RED, "one that comes later, a root too");
        doc.set_classes(second, "");
        assert_eq!(color(&mut doc, inner), BLACK, "a change in one that isn't the first");
    }

    #[test]
    fn colors_are_displayed_as_srgb() {
        let shown = |text: &str| displayed_colors(text.to_string());

        assert_eq!(shown("rgb(1, 2, 3)"), "rgb(1, 2, 3)");
        assert_eq!(shown("color(srgb 0.5 0 0.5)"), "rgb(128, 0, 128)");
        assert_eq!(shown("color(srgb 1 0 0 / 0.5)"), "rgba(255, 0, 0, 0.5)");
        assert_eq!(shown("oklch(0.627955 0.257683 29.2339)"), "rgb(255, 0, 0)");
        assert_eq!(shown("oklab(1 0 0) 0px 2px 4px 0px, lab(0 0 0) 1px 1px"), "rgb(255, 255, 255) 0px 2px 4px 0px, rgb(0, 0, 0) 1px 1px");
        assert_eq!(shown("linear-gradient(oklch(none 0 0), color(display-p3 1 1 1))"), "linear-gradient(rgb(0, 0, 0), rgb(255, 255, 255))");
        /* What isn't a color, or isn't written as one is */
        assert_eq!(shown("url(color(1).png)"), "url(color(1).png)");
        assert_eq!(shown("mycolor(srgb 1 1 1)"), "mycolor(srgb 1 1 1)");
    }

    #[test]
    fn what_only_places_a_box_is_told_from_what_is_drawn_in_it() {
        let mut doc = doc(".moved { left: 3px; width: 9px; margin-top: 2px } .fit { object-fit: cover } .at { object-position: 0 0 }");
        let image = add(&mut doc, 0, "img", "");

        doc.flush();

        let key = doc.retain_style(image);
        let mut changes = |class: &str| {
            doc.set_classes(image, class);
            doc.flush();
            doc.style_changes(key, image)
        };

        assert_eq!(changes("moved"), 1 << 13 | 1 << 16);
        assert_eq!(changes("fit"), 1 << 16 | OBJECT_BIT);
        assert_eq!(changes("at"), 1 << 16 | OBJECT_BIT);
    }

    /// A property that is said to be in another struct than its own (struct_bit()) changes without being displayed
    #[test]
    fn the_properties_are_in_the_struct_that_is_told() {
        /* The ones the display reads : what asks for them is the source of truth */
        let source = include_str!("../../../src/Graphics/ComputedDisplayStyle.cpp");
        let names: Vec<&str> = source
            .lines()
            .filter_map(|line| line.trim().strip_prefix("{ \"")?.split_once("\", ComputedValues::k").map(|(name, _)| name))
            .filter(|name| !name.starts_with("--"))
            .collect();
        /* One of them is another value than the first one */
        let tried = ["1px", "7px", "50%", "3", "2", "0.5", "red", "none", "hidden", "scroll", "flex", "absolute", "border-box", "column",
                     "wrap", "center", "end", "solid", "underline", "dotted", "contain", "cover", "bold", "italic", "monospace", "nowrap",
                     "preserve", "anywhere", "break-all", "uppercase", "rtl", "ellipsis", "sub", "middle", "no-repeat", "content-box",
                     "padding-box", "blur(2px)", "1px 1px red", "url(a.png)", "translateX(3px)", "1 / 2", "super", "pre"];

        assert!(names.len() > 70, "{} properties found", names.len());

        for name in names {
            let mut doc = doc("div { border-style: solid; outline-style: solid; position: relative }");
            let div = add(&mut doc, 0, "div", "");
            let bit = doc.set_properties(name)[0];

            if bit == 0 {
                /* (a shorthand here : it has no value) */
                continue;
            }

            doc.flush();

            let key = doc.retain_style(div);
            let before = doc.computed(div, name);
            let mut other = false;

            for value in tried {
                doc.set_attribute(div, "style", Some(&format!("{name}: {value}")));
                doc.flush();

                if doc.computed(div, name) != before {
                    assert_ne!(doc.style_changes(key, div) & bit, 0, "{name}: {value}");
                    other = true;
                }
            }

            assert!(other, "no other value for {name}");
        }
    }

    #[test]
    fn what_follows_the_color_of_the_text_changes_with_it() {
        let mut doc = doc("div { color: blue; border: 2px solid; box-shadow: 0 0 2px } .r { color: red }");
        let div = add(&mut doc, 0, "div", "");

        doc.flush();

        let key = doc.retain_style(div);

        doc.set_classes(div, "r");
        doc.flush();

        let changes = doc.style_changes(key, div);
        let mut values = String::new();

        assert_ne!(changes & 1 << 1, 0, "the borders are to be read again");
        doc.set_properties("border-top-color\nbox-shadow\nbackground-color\nwidth");
        doc.computed_list(div, u32::MAX, key, &mut values);
        assert_eq!(values, "rgb(255, 0, 0)\u{1f}rgb(255, 0, 0) 0px 0px 2px 0px\u{1f}rgba(0, 0, 0, 0)\u{1f}\u{1e}\u{1f}");
    }

    #[test]
    fn selectors_are_asked() {
        let mut doc = doc("");
        let list = add(&mut doc, 0, "ul", "list");
        let first = add(&mut doc, list, "li", "item");
        let second = add(&mut doc, list, "li", "item on");
        let link = add(&mut doc, second, "a", "");
        let alone = add(&mut doc, NONE, "li", "item");

        assert_eq!(doc.matches(second, "ul > .item.on:last-child"), Some(true));
        assert_eq!(doc.matches(first, ".on"), Some(false));
        assert_eq!(doc.matches(first, "li:has(+ .on)"), Some(true));
        assert_eq!(doc.matches(first, "li >"), None, "not a selector");
        assert_eq!(doc.closest(link, ".item"), Some(second));
        assert_eq!(doc.closest(link, "ul"), Some(list));
        assert_eq!(doc.closest(link, "table"), Some(NONE));
        assert!(doc.query(0, ".item", true));
        assert_eq!(doc.found, [first, second], "in the order of the tree, and only what is in it");
        assert!(doc.query(list, "li a, .on", true));
        assert_eq!(doc.found, [second, link]);
        assert!(doc.query(list, ":scope > .on", false));
        assert_eq!(doc.found, [second]);
        assert!(doc.query(second, "li", true));
        assert_eq!(doc.found, [], "under the element, not the element");
        assert!(!doc.query(0, "li:nope(", true));
        /* An element that is nowhere is asked too */
        assert_eq!(doc.matches(alone, "li.item:only-child"), Some(true));
        assert_eq!(doc.matches(alone, "ul li"), Some(false));
    }

    #[test]
    fn names_that_arent_properties_are_left() {
        assert_eq!(known(".app-region { app-region: drag }"), ".app-region { --nidium-app-region: drag }");
        assert_eq!(known("#app-region:hover { -webkit-app-region : no-drag }"), "#app-region:hover { --nidium-app-region : no-drag }");
        assert_eq!(known("app-region:hover { color: red }"), "app-region:hover { color: red }");
        assert_eq!(known("ul { content-visibility: visible }"), "ul { --nidium-content-visibility: visible }");
        assert_eq!(known("ul { overflow-anchor: none }"), "ul { --nidium-overflow-anchor: none }");
        assert_eq!(known("a { background: url(-webkit-opacity.png); -webkit-opacity: 0.5 }"),
                   "a { background: url(-webkit-opacity.png); opacity: 0.5 }");
        assert_eq!(known("a{transition:-webkit-opacity 1s}"), "a{transition:-webkit-opacity 1s}");
    }


    unsafe extern "C" fn read_import(_context: *mut std::ffi::c_void, url: *const u8, length: usize, out: *mut usize) -> *const u8 {
        static PART: &str = "@import url(deeper.css); .imported { color: rgb(1, 2, 3) }";
        static DEEPER: &str = ".deeper { color: rgb(4, 5, 6) }";
        let url = unsafe { std::str::from_utf8(std::slice::from_raw_parts(url, length)).unwrap() };
        let text = match url {
            "file:///app/css/part.css" => PART,
            "file:///app/css/deeper.css" => DEEPER,
            _ => return std::ptr::null(),
        };

        unsafe { *out = text.len() };
        text.as_ptr()
    }

    /// The sheets a sheet imports are read by who was given, relative to where the sheet is, in the layer
    /// and under the conditions the rule says
    #[test]
    fn imports() {
        let mut doc = Doc::new(800.0, 600.0, 1.0);
        let root = doc.create("html");
        let a = named(&mut doc, "div", "imported");
        let b = named(&mut doc, "div", "deeper");
        let c = named(&mut doc, "div", "missing");

        doc.insert(0, root, NONE);
        doc.insert(root, a, NONE);
        doc.insert(root, b, NONE);
        doc.insert(root, c, NONE);
        doc.set_importer(Some(read_import), std::ptr::null_mut());
        doc.add_sheet(
            "@import 'part.css'; @import 'nothing.css'; @import 'part.css' (max-width: 100px); .missing { color: rgb(7, 8, 9) }",
            false,
            "file:///app/css/main.css",
            "",
            0,
        );
        doc.flush();

        assert_eq!(doc.computed(a, "color"), "rgb(1, 2, 3)");
        assert_eq!(doc.computed(b, "color"), "rgb(4, 5, 6)");
        assert_eq!(doc.computed(c, "color"), "rgb(7, 8, 9)");
    }

    /// A sheet is removed, or put before another, by its number : the others stay
    #[test]
    fn sheets_by_number() {
        let mut doc = Doc::new(800.0, 600.0, 1.0);
        let root = doc.create("html");
        let a = named(&mut doc, "div", "a");

        doc.insert(0, root, NONE);
        doc.insert(root, a, NONE);

        let first = doc.add_sheet(".a { color: rgb(1, 1, 1); width: 10px }", false, "", "", 0);
        let second = doc.add_sheet(".a { color: rgb(2, 2, 2) }", false, "", "", 0);

        doc.flush();
        assert_eq!(doc.computed(a, "color"), "rgb(2, 2, 2)");

        /* Before the second one : it loses to it */
        let third = doc.add_sheet(".a { color: rgb(3, 3, 3); height: 30px }", false, "", "", second);

        doc.flush();
        assert_eq!(doc.computed(a, "color"), "rgb(2, 2, 2)");
        assert_eq!(doc.computed(a, "height"), "30px");

        doc.remove_sheet(second);
        doc.flush();
        assert_eq!(doc.computed(a, "color"), "rgb(3, 3, 3)");

        doc.remove_sheet(third);
        doc.flush();
        assert_eq!(doc.computed(a, "color"), "rgb(1, 1, 1)");
        assert_eq!(doc.computed(a, "height"), "auto");

        /* A sheet for other media isn't applied */
        doc.add_sheet(".a { color: rgb(9, 9, 9) }", false, "", "(max-width: 100px)", 0);
        doc.flush();
        assert_eq!(doc.computed(a, "color"), "rgb(1, 1, 1)");

        /* Until the window is one of them, and the same for what a sheet imports for some media */
        doc.set_viewport(90.0, 600.0, 1.0);
        doc.flush();
        assert_eq!(doc.computed(a, "color"), "rgb(9, 9, 9)");
        doc.set_viewport(800.0, 600.0, 1.0);
        doc.flush();
        assert_eq!(doc.computed(a, "color"), "rgb(1, 1, 1)");

        doc.remove_sheet(first);
        doc.flush();
        assert_eq!(doc.computed(a, "width"), "auto");
    }

    #[test]
    fn media_supports_and_declarations() {
        let doc = Doc::new(800.0, 600.0, 2.0);

        assert!(doc.media_matches("(min-width: 600px)"));
        assert!(!doc.media_matches("(min-width: 900px)"));
        assert!(doc.media_matches("screen and (min-resolution: 2dppx), print"));
        assert!(!doc.media_matches("print"));
        assert!(doc.media_matches(""));
        assert!(!doc.media_matches("(nothing: 1)"));

        assert!(Doc::supports("(display: flex)"));
        assert!(Doc::supports("display: flex"));
        assert!(!Doc::supports("(display: nothing)"));
        assert!(Doc::supports("(display: nothing) or (color: red)"));
        assert!(Doc::supports("not (display: nothing)"));
        assert!(Doc::supports("selector(a > b)"));
        assert!(!Doc::supports("nothing"));

        assert_eq!(Doc::declared("margin: 1px 2px", "margin-top"), "1px");
        assert_eq!(Doc::declared("margin: 1px 2px", "margin-left"), "2px");
        assert_eq!(Doc::declared("margin-top: 1px; margin-right: 1px; margin-bottom: 1px; margin-left: 1px", "margin"), "1px");
        assert_eq!(Doc::declared("margin-top: 1px", "margin"), "");
        assert_eq!(Doc::declared("font: italic bold 12px/20px Arial, sans-serif", "font-size"), "12px");
        assert_eq!(Doc::declared("font: italic bold 12px/20px Arial, sans-serif", "font-family"), "Arial, sans-serif");
        assert_eq!(Doc::declared("font: nothing", "font-size"), "");
        assert_eq!(Doc::declared("--a: 1; color: red", "--a"), "1");
        assert_eq!(Doc::declared("color: red", "nothing"), "");

        let longhands = Doc::longhands();

        assert!(longhands.lines().any(|name| name == "margin-top"));
        assert!(!longhands.lines().any(|name| name == "margin"));
    }

    /// The transforms : what the display reads of them, and only them when one changes
    #[test]
    fn transforms() {
        let mut doc = doc("p { transform: translate(calc(50% - 10px), 1em) rotate(0.5turn); transform-origin: left 10px; font-size: 20px }");
        let root = add(&mut doc, 0, "div", "");
        let p = add(&mut doc, root, "p", "");

        color(&mut doc, p);
        assert_eq!(doc.computed(p, "transform"), "translate(calc(50% - 10px), 20px) rotate(180deg)");
        assert_eq!(doc.computed(p, "transform-origin"), "0% 10px 0px");
        assert_eq!(doc.computed(p, "scale"), "none");

        let drawn = doc.drawn(p).unwrap();

        assert_eq!(&drawn[..7], &[1., -1., 0., 0., -1., -10., 20.]);
        assert_eq!(&drawn[7..], &[0.5, 0., 0., 0., 0., 10., 0., 0., 1.]);

        /* In the middle of an animation, and each time from the style attribute */
        let mut with = |style: &str| {
            doc.set_attribute(p, "style", Some(style));
            color(&mut doc, p);
            doc.drawn(p).unwrap().map(|value| (value * 1000.).round() / 1000.)
        };

        assert_eq!(with("transform: rotate(90deg)")[..7], [1., 0., 1., -1., 0., 0., 0.]);
        assert_eq!(with("transform: rotate(90deg) translate(10px, 20%)")[..11], [1., 0., 1., -1., 0., 0., 10., 0., 0., -0.2, 0.]);
        assert_eq!(with("transform: perspective(100px) translateZ(50px) rotateY(60deg)")[..7], [1., 0.5, 0., 0., 1., 0., 0.]);
        assert_eq!(with("transform: none; translate: 1px 2px; rotate: 90deg; scale: 2 3; opacity: 0.5")[..7], [1., 0., 2., -3., 0., 1., 2.]);
        assert_eq!(with("transform: none; opacity: 0.25")[0], 0.);
        assert_eq!(with("transform: none; opacity: 0.25")[15], 0.25);
    }

    /// The transitions, from the change of a value to their events
    #[test]
    fn transitions() {
        let mut doc = doc("p { opacity: 1; color: rgb(0, 0, 0); transition: opacity 1s linear, color 1s linear 1s } p.a { opacity: 0 } p.b { color: rgb(100, 0, 0) }");
        let root = add(&mut doc, 0, "div", "");
        let p = add(&mut doc, root, "p", "");
        let span = add(&mut doc, p, "span", "");
        let steps = |doc: &mut Doc| -> Vec<String> {
            doc.transition_events.drain(..).map(|one| format!("{:?} {} {:.2}", one.step, one.property, one.elapsed)).collect()
        };
        let at = |doc: &mut Doc, time: f64| {
            let more = doc.set_time(time);

            doc.flush();
            more
        };

        /* The first style isn't a change */
        at(&mut doc, 10.);
        assert_eq!(doc.computed(p, "opacity"), "1");
        assert!(steps(&mut doc).is_empty() && !doc.has_transitions());

        doc.set_attribute(p, "class", Some("a"));
        doc.flush();
        assert_eq!(doc.computed(p, "opacity"), "1");
        assert_eq!(steps(&mut doc), ["Run opacity 0.00"]);
        assert!(at(&mut doc, 10.25));
        assert_eq!(doc.computed(p, "opacity"), "0.75");
        assert_eq!(steps(&mut doc), ["Start opacity 0.00"]);

        /* Something else changes while it runs */
        doc.set_attribute(p, "style", Some("left: 3px"));
        doc.flush();
        assert_eq!(doc.computed(p, "opacity"), "0.75");
        assert!(steps(&mut doc).is_empty());

        /* Back from where it is, in the time it took */
        doc.set_attribute(p, "class", None);
        doc.flush();
        assert_eq!(doc.computed(p, "opacity"), "0.75");
        assert_eq!(steps(&mut doc), ["Cancel opacity 0.25", "Run opacity 0.00"]);
        at(&mut doc, 10.375);
        assert_eq!(doc.computed(p, "opacity"), "0.875");
        assert!(!at(&mut doc, 10.51));
        assert_eq!(doc.computed(p, "opacity"), "1");
        assert_eq!(steps(&mut doc), ["Start opacity 0.00", "End opacity 0.25"]);

        /* Once over, the same again */
        doc.set_attribute(p, "class", Some("a"));
        doc.flush();
        at(&mut doc, 10.75);
        assert_eq!(doc.computed(p, "opacity"), "0.76");
        at(&mut doc, 11.6);
        assert_eq!(doc.computed(p, "opacity"), "0");
        doc.set_attribute(p, "class", None);
        doc.flush();
        at(&mut doc, 12.7);
        assert_eq!(doc.computed(p, "opacity"), "1");
        steps(&mut doc);
        doc.now = 10.51;

        /* A delay, and what inherits */
        doc.set_attribute(p, "class", Some("b"));
        doc.flush();
        assert!(at(&mut doc, 11.4));
        assert_eq!(doc.computed(span, "color"), "rgb(0, 0, 0)");
        assert!(at(&mut doc, 12.01));
        assert_eq!(doc.computed(p, "color"), "rgb(50, 0, 0)");
        assert_eq!(doc.computed(span, "color"), "rgb(50, 0, 0)");
        assert!(!at(&mut doc, 13.));
        assert_eq!(doc.computed(span, "color"), "rgb(100, 0, 0)");
        assert_eq!(steps(&mut doc), ["Run color 0.00", "Start color 0.00", "End color 1.00"]);

        /* Not displayed, then taken out, while it runs */
        doc.set_attribute(p, "class", Some("a b"));
        doc.flush();
        at(&mut doc, 13.5);
        doc.set_attribute(p, "style", Some("display: none"));
        doc.flush();
        assert!(!doc.has_transitions());
        assert_eq!(steps(&mut doc), ["Run opacity 0.00", "Start opacity 0.00", "Cancel opacity 0.50"]);
        doc.set_attribute(p, "style", None);
        doc.flush();
        assert!(!doc.has_transitions());
        doc.set_attribute(p, "class", Some("b"));
        doc.flush();
        assert!(doc.has_transitions());
        doc.remove(p);
        assert!(!doc.has_transitions());
        assert_eq!(steps(&mut doc), ["Run opacity 0.00", "Cancel opacity 0.00"]);

        /* Put back, with another class */
        doc.set_attribute(p, "class", Some("a"));
        doc.insert(root, p, NONE);
        doc.flush();
        assert_eq!(doc.computed(p, "opacity"), "0");
        assert!(!doc.has_transitions() && steps(&mut doc).is_empty());
    }

    fn steps(doc: &mut Doc) -> Vec<String> {
        doc.transition_events.drain(..).map(|one| format!("{:?} {} {:.2}", one.step, one.property, one.elapsed)).collect()
    }

    fn at(doc: &mut Doc, time: f64) -> bool {
        let more = doc.set_time(time);

        doc.flush();
        more
    }

    /// The @keyframes, from the class that names them to their events
    #[test]
    fn animations() {
        let mut doc = doc(
            "@keyframes wide { from { width: 0px } 50% { width: 80px } to { width: 100px } }
             @keyframes tall { to { height: 100px } }
             p { width: 10px; height: 0px }
             .a { animation: wide 1s linear }
             .twice { animation: wide 1s linear 0.5s 2 alternate both }
             .both { animation: wide 1s linear, tall 1s linear }
             .kept { animation: tall 1s linear forwards }
             .now { animation: tall 0s forwards }
             .paused { animation: wide 1s linear paused }
             .hidden { display: none }",
        );
        let root = add(&mut doc, 0, "div", "");
        let p = add(&mut doc, root, "p", "a");

        /* From its first style */
        at(&mut doc, 10.);
        assert_eq!(doc.computed(p, "width"), "0px");
        assert_eq!(doc.next_transition(), 10.);
        assert!(at(&mut doc, 10.25));
        assert_eq!(doc.computed(p, "width"), "40px");
        assert_eq!(steps(&mut doc), ["AnimationStart wide 0.00"]);

        /* Something else changes : it goes on */
        doc.set_attribute(p, "style", Some("left: 3px"));
        doc.flush();
        assert!(at(&mut doc, 10.75));
        assert_eq!(doc.computed(p, "width"), "90px");
        assert!(steps(&mut doc).is_empty());
        assert!(!at(&mut doc, 11.1));
        assert_eq!(doc.computed(p, "width"), "10px");
        assert_eq!(steps(&mut doc), ["AnimationEnd wide 1.00"]);
        assert_eq!(doc.next_transition(), f64::INFINITY);

        /* A second one : the first isn't played again, nor by a new sheet */
        doc.set_attribute(p, "class", Some("both"));
        doc.flush();
        at(&mut doc, 11.6);
        assert_eq!((doc.computed(p, "width"), doc.computed(p, "height")), ("10px".into(), "50px".into()));
        assert_eq!(steps(&mut doc), ["AnimationStart tall 0.00"]);

        /* Canceled : its values go at once */
        doc.set_attribute(p, "class", None);
        doc.flush();
        assert_eq!(doc.computed(p, "height"), "0px");
        assert_eq!(steps(&mut doc), ["AnimationCancel tall 0.50"]);
        assert!(!doc.has_transitions());

        /* Its delay, its iterations (one is missed), its direction, what it leaves */
        doc.set_attribute(p, "class", Some("twice"));
        doc.now = 20.;
        doc.flush();
        assert_eq!((doc.computed(p, "width"), doc.next_transition()), ("0px".into(), 20.5));
        at(&mut doc, 21.);
        assert_eq!(doc.computed(p, "width"), "80px");
        at(&mut doc, 21.75);
        assert_eq!(doc.computed(p, "width"), "90px");
        assert_eq!(steps(&mut doc), ["AnimationStart wide 0.00", "AnimationIteration wide 1.00"]);
        assert!(!at(&mut doc, 23.));
        assert_eq!(doc.computed(p, "width"), "0px");
        assert_eq!(steps(&mut doc), ["AnimationEnd wide 2.00"]);

        /* The end stays, whatever is styled after */
        doc.set_attribute(p, "class", Some("kept"));
        doc.flush();
        at(&mut doc, 23.5);
        assert_eq!(doc.computed(p, "height"), "50px");
        at(&mut doc, 24.);
        doc.set_attribute(p, "style", Some("left: 4px"));
        doc.flush();
        assert_eq!((doc.computed(p, "height"), doc.has_transitions()), ("100px".into(), false));
        steps(&mut doc);

        /* Without a duration, the end is there at once */
        doc.set_attribute(p, "class", None);
        doc.flush();
        doc.set_attribute(p, "class", Some("now"));
        doc.flush();
        assert_eq!(doc.computed(p, "height"), "100px");
        at(&mut doc, 24.1);
        assert_eq!((doc.computed(p, "height"), doc.has_transitions()), ("100px".into(), false));
        assert_eq!(steps(&mut doc), ["AnimationStart tall 0.00", "AnimationEnd tall 0.00"]);

        /* Paused, then not */
        doc.set_attribute(p, "class", Some("a"));
        doc.flush();
        at(&mut doc, 24.35);
        doc.set_attribute(p, "class", Some("paused"));
        doc.flush();
        assert!(!at(&mut doc, 30.));
        assert_eq!(doc.computed(p, "width"), "40px");
        doc.set_attribute(p, "class", Some("a"));
        doc.flush();
        at(&mut doc, 30.25);
        assert_eq!(doc.computed(p, "width"), "80px");
        assert_eq!(steps(&mut doc), ["AnimationStart wide 0.00"]);

        /* Not displayed, then again : from the start. The same when it's taken out and put back. */
        doc.set_attribute(root, "class", Some("hidden"));
        doc.flush();
        assert!(!doc.has_transitions());
        assert_eq!(steps(&mut doc), ["AnimationCancel wide 0.50"]);
        doc.set_attribute(root, "class", None);
        doc.flush();
        at(&mut doc, 30.5);
        assert_eq!((doc.computed(p, "width"), steps(&mut doc)), ("40px".into(), vec!["AnimationStart wide 0.00".to_string()]));
        doc.remove(p);
        assert!(!doc.has_transitions());
        assert_eq!(steps(&mut doc), ["AnimationCancel wide 0.25"]);
        doc.insert(root, p, NONE);
        doc.flush();
        assert_eq!(doc.computed(p, "width"), "0px");
    }

    /// The ones that only move or fade a box, and what is above them
    #[test]
    fn animations_without_styles() {
        let mut doc = doc(
            "@keyframes go { from { transform: translateX(0px); opacity: 1 } to { transform: translateX(100px); opacity: 0 } }
             @keyframes in { from { opacity: 0 } }
             .go { animation: go 1s linear infinite }
             .important { opacity: 0.8 !important }
             .in { animation: in 1s linear }
             .half { opacity: 0.5 }",
        );
        let root = add(&mut doc, 0, "div", "");
        let p = add(&mut doc, root, "p", "go");
        let at = |doc: &mut Doc, time: f64| {
            doc.set_time(time);
            let styled = doc.flush();
            doc.moves();
            (styled, doc.moved.iter().map(|one| (one.node == p, one.values[5].round(), (one.values[15] * 100.).round())).collect::<Vec<_>>())
        };

        at(&mut doc, 10.);
        assert_eq!(at(&mut doc, 10.25), (0, vec![(true, 25., 75.)]));
        assert_eq!((doc.computed(p, "opacity"), doc.computed(p, "transform")), ("0.75".into(), "translateX(25px)".into()));
        /* A minute later, in the same place */
        assert_eq!(at(&mut doc, 70.5), (0, vec![(true, 50., 50.)]));
        assert_eq!(steps(&mut doc), ["AnimationStart go 0.00", "AnimationIteration go 60.00"]);

        /* An !important value is above */
        doc.set_attribute(p, "class", Some("go important"));
        at(&mut doc, 70.6);
        let (styled, moved) = at(&mut doc, 70.7);
        assert!(styled > 0 && moved.is_empty());
        assert_eq!((doc.computed(p, "opacity"), doc.computed(p, "transform")), ("0.8".into(), "translateX(70px)".into()));

        /* To the value it has */
        doc.set_attribute(p, "class", Some("in half"));
        at(&mut doc, 80.);
        assert_eq!(at(&mut doc, 80.5), (0, vec![(true, 0., 25.)]));
        let (styled, moved) = at(&mut doc, 81.);
        assert!(styled > 0 && moved.is_empty());
        assert_eq!(doc.computed(p, "opacity"), "0.5");
    }

    /// Which ones can be left alone when they aren't seen, and until when
    #[test]
    fn animations_out_of_view() {
        let mut doc = doc(
            "@keyframes spin { to { transform: rotate(360deg) } }
             @keyframes slide { from { transform: translateX(-300px) } }
             @keyframes grow { to { width: 100px } }
             @keyframes glow { to { background-color: red; opacity: 0.5 } }
             .spin { animation: spin 1s linear infinite } .slide { animation: slide 2s linear }
             .grow { animation: grow 1s infinite } .glow { animation: glow 1s 1.5 } .both { animation: spin 1s infinite, slide 3s }
             .later { animation: glow 1s 5s } .fade { opacity: 0.2; transition: opacity 1s }",
        );
        let root = add(&mut doc, 0, "div", "");
        let all: Vec<u32> = ["spin", "slide", "grow", "glow", "both", "later", ""].iter().map(|class| add(&mut doc, root, "p", class)).collect();

        at(&mut doc, 10.);
        doc.set_attribute(all[6], "class", Some("fade"));
        at(&mut doc, 10.1);
        at(&mut doc, 10.2);
        assert_eq!(all.iter().map(|one| doc.animated(*one)).collect::<Vec<_>>(), [3, 3, 1, 2, 1, 0, 2]);
        doc.running();
        assert_eq!(doc.found.len(), 6);
        assert_eq!(doc.next_step(), 11.);

        doc.way(all[1]);
        assert_eq!((doc.moved.len(), doc.moved[0].values[5], doc.moved[16].values[5]), (33, -300., -150.));
        assert!(doc.moved[32].values[5].abs() < 0.01);
        doc.way(all[0]);
        assert!((doc.moved[8].values[2] - 1.).abs() < 0.001);

        /* It's kept, until its animation or its style is another one */
        assert_eq!(doc.ways.len(), 2);
        doc.way(all[0]);
        assert!(doc.moved.len() == 33 && (doc.moved[8].values[2] - 1.).abs() < 0.001);
        doc.set_attribute(all[0], "class", Some("slide"));
        at(&mut doc, 10.3);
        doc.way(all[0]);
        assert_eq!(doc.moved[0].values[5], -300.);
        doc.remove(all[1]);
        doc.add_sheet("@keyframes slide { from { transform: translateX(-90px) } }", false, "about:blank", "", 0);
        at(&mut doc, 10.4);
        doc.way(all[0]);
        assert_eq!(doc.moved[0].values[5], -90.);
    }

    /// The timing functions of what is played backwards are too
    #[test]
    fn animations_in_reverse() {
        let mut doc = doc(
            "@keyframes go { from { width: 0px } to { width: 100px } } p { animation: go 1s cubic-bezier(0.42, 0, 1, 1) both }
             .back { animation-direction: reverse }",
        );
        let root = add(&mut doc, 0, "div", "");
        let (p, back) = (add(&mut doc, root, "p", ""), add(&mut doc, root, "p", "back"));
        let width = |doc: &Doc, node: u32| doc.computed(node, "width").trim_end_matches("px").parse::<f64>().unwrap();

        at(&mut doc, 10.);
        assert_eq!((width(&doc, p), width(&doc, back)), (0., 100.));
        at(&mut doc, 10.25);
        let early = width(&doc, p);
        at(&mut doc, 10.75);
        assert!(early < 20. && (width(&doc, back) - early).abs() < 0.5);
        at(&mut doc, 11.);
        assert_eq!((width(&doc, p), width(&doc, back)), (100., 0.));
    }

    /// Its duration goes while it's played, and two keyframes at one place with an easing that goes past them
    #[test]
    fn animations_without_length() {
        let mut doc = doc("@keyframes go { from { width: 0px } to { width: 100px } } p { width: 7px } .a { animation: go 1s linear }");
        let p = add(&mut doc, 0, "p", "a");

        at(&mut doc, 10.);
        at(&mut doc, 10.5);
        assert_eq!(doc.computed(p, "width"), "50px");
        doc.set_attribute(p, "style", Some("animation-duration: 0s"));
        doc.flush();
        assert_eq!((doc.computed(p, "width"), doc.has_transitions()), ("7px".into(), false));
        assert_eq!(steps(&mut doc), ["AnimationStart go 0.00", "AnimationCancel go 0.50"]);

        let timing = Timing { started_at: 0., duration: 1., iterations: 1., paused: 0.1, direction: 0, fill: 3 };
        let css = "from { width: 20px } 0.0% { width: 30px } to { width: 40px }";

        assert!(doc.animate(p, 1, css, "cubic-bezier(0.5, -2, 0.5, 1)", &timing));
        doc.flush();

        let width = doc.computed(p, "width");

        assert!(width.trim_end_matches("px").parse::<f64>().is_ok_and(|width| width.is_finite()), "{width}");
    }

    /// What Element.animate() asks for
    #[test]
    fn animations_of_blocks() {
        let mut doc = doc("p { width: auto; height: 10px; top: 5px }");
        let p = add(&mut doc, 0, "p", "");
        let timing = |fill: u32| Timing { started_at: 0., duration: 1., iterations: 1., paused: 0.25, direction: 0, fill };
        let css = "from { width: 100px; height: 50px; top: 25% }";

        at(&mut doc, 10.);
        assert!(doc.animate(p, 1, css, "linear", &timing(3)));
        doc.flush();
        assert_eq!((doc.computed(p, "width"), doc.computed(p, "height")), ("100px".into(), "40px".into()));
        doc.time_animation(p, 1, None);

        /* As a transition does : nothing is between a width and "auto" */
        assert!(doc.animate(p, 2, css, "linear", &timing(3 | 4)));
        doc.flush();
        assert_eq!((doc.computed(p, "width"), doc.computed(p, "height")), ("auto".into(), "40px".into()));
        assert!(doc.computed(p, "top").starts_with("calc("));

        let mut names: Vec<_> = Doc::longhands_set_by("margin").lines().map(String::from).collect();

        names.sort();
        assert_eq!(names, ["margin-bottom", "margin-left", "margin-right", "margin-top"]);
        assert_eq!((Doc::longhands_set_by("left"), Doc::longhands_set_by("--a")), ("left".into(), "".into()));
    }

    #[test]
    fn animations_of_scripts() {
        let mut doc = doc(
            "p { width: 40px; transition: width 1s linear } .css { animation: other 1s linear infinite } @keyframes other { to { width: 1000px } }
             .hidden { display: none }",
        );
        let root = add(&mut doc, 0, "div", "");
        let p = add(&mut doc, root, "p", "css");
        let timing = |started_at: f64, paused: f64, fill: u32| Timing { started_at, duration: 1., iterations: 1., paused, direction: 0, fill };
        const RUNS: f64 = f64::NAN;

        at(&mut doc, 10.);
        assert!(!doc.animate(p, 1, "to { nothing: 3 }", "linear", &timing(10., RUNS, 0)));
        /* Above the one of the style, from the value of the element, with an easing for the whole of it */
        assert!(doc.animate(p, 1, "50% { width: 100px } to { width: 240px }", "steps(4, end)", &timing(10., RUNS, 3)));
        doc.flush();
        assert_eq!(doc.computed(p, "width"), "40px");
        at(&mut doc, 10.3);
        assert_eq!(doc.computed(p, "width"), "70px");
        at(&mut doc, 10.8);
        assert_eq!(doc.computed(p, "width"), "170px");
        at(&mut doc, 11.5);
        assert_eq!(doc.computed(p, "width"), "240px");

        /* Another one above it, paused, then moved, then both are taken away : no transition comes of it */
        doc.set_attribute(p, "class", None);
        assert!(doc.animate(p, 2, "from { width: 0px } to { width: 10px }", "linear", &timing(0., 0.5, 0)));
        doc.flush();
        assert_eq!(doc.computed(p, "width"), "5px");
        doc.time_animation(p, 2, Some(&timing(0., 0.9, 0)));
        assert!(!at(&mut doc, 12.));
        assert_eq!(doc.computed(p, "width"), "9px");
        doc.time_animation(p, 2, None);
        doc.flush();
        assert_eq!(doc.computed(p, "width"), "240px");
        doc.time_animation(p, 1, None);
        doc.flush();
        assert_eq!((doc.computed(p, "width"), doc.has_transitions()), ("40px".into(), false));

        /* It goes on while its element isn't displayed, or is out of the document, and runs nothing */
        assert!(doc.animate(p, 3, "from { width: 0px } to { width: 100px }", "linear", &timing(12., RUNS, 1)));
        at(&mut doc, 12.1);
        doc.set_attribute(root, "class", Some("hidden"));
        at(&mut doc, 12.2);
        assert_eq!((doc.next_transition(), doc.next_step()), (f64::INFINITY, f64::INFINITY));
        doc.set_attribute(root, "class", None);
        at(&mut doc, 12.4);
        assert_eq!(doc.computed(p, "width"), "40px");
        doc.remove(p);
        assert_eq!(doc.next_transition(), f64::INFINITY);
        at(&mut doc, 12.5);
        doc.insert(root, p, NONE);
        at(&mut doc, 12.6);
        assert_eq!(doc.computed(p, "width"), "60px");
        at(&mut doc, 13.5);
        assert_eq!(doc.computed(p, "width"), "100px");
        doc.transition_events.clear();

        /* An animation of the style isn't a change either, a change of the element during it is one */
        assert!(doc.time_animation(p, 3, None) && !doc.time_animation(p, 7, None));
        doc.flush();

        /* The order is the one they were made in, and they are above a transition */
        assert!(doc.animate(p, 9, "from { width: 9px } to { width: 9px }", "linear", &timing(13.5, RUNS, 0)));
        doc.flush();
        assert!(doc.animate(p, 8, "from { width: 8px } to { width: 8px }", "linear", &timing(13.5, RUNS, 0)));
        doc.flush();
        assert_eq!(doc.computed(p, "width"), "9px");
        doc.set_attribute(p, "style", Some("width: 90px"));
        at(&mut doc, 13.52);
        assert_eq!((doc.computed(p, "width"), doc.has_transitions()), ("9px".into(), true));
        doc.time_animation(p, 8, None);
        doc.time_animation(p, 9, None);
        doc.set_attribute(p, "style", Some("transition: none"));
        doc.flush();
        doc.set_attribute(p, "style", None);
        doc.flush();
        doc.transition_events.clear();
        doc.set_attribute(p, "class", Some("css"));
        doc.flush();
        at(&mut doc, 13.6);
        assert!(doc.transition_events.iter().all(|one| one.property == "other"));
        doc.set_attribute(p, "style", Some("width: 80px"));
        doc.flush();
        assert!(doc.transition_events.iter().any(|one| one.property == "width"));
        assert!(timing_function("ease-out").is_some() && timing_function("nope").is_none());
    }

    /// The ones that only move or fade a box, without another style
    #[test]
    fn transitions_without_styles() {
        let mut doc = doc("p { opacity: 1; left: 0; transition: opacity 1s linear, transform 1s linear, left 1s linear 1s } p.a { opacity: 0; transform: translateX(100px) } p.b { left: 100px } .i { opacity: inherit }");
        let root = add(&mut doc, 0, "div", "");
        let p = add(&mut doc, root, "p", "");
        let span = add(&mut doc, p, "span", "");
        /* (how many were styled, how the box is drawn) */
        let at = |doc: &mut Doc, time: f64| {
            doc.set_time(time);
            let styled = doc.flush();
            doc.moves();
            (styled, doc.moved.iter().map(|one| (one.node == p, one.values[5].round(), (one.values[15] * 100.).round())).collect::<Vec<_>>())
        };

        at(&mut doc, 10.);
        doc.set_attribute(p, "class", Some("a"));
        doc.flush();
        assert_eq!(at(&mut doc, 10.25), (0, vec![(true, 25., 75.)]));
        assert_eq!(at(&mut doc, 10.5), (0, vec![(true, 50., 50.)]));
        assert_eq!((doc.computed(p, "opacity"), doc.computed(p, "transform")), ("0.5".into(), "translateX(50px)".into()));
        assert_eq!(doc.computed(span, "opacity"), "1");

        /* Another style meanwhile, then another property that needs one, then alone again */
        doc.set_attribute(p, "style", Some("top: 1px"));
        assert_eq!(at(&mut doc, 10.6).1, vec![(true, 60., 40.)]);
        assert_eq!(at(&mut doc, 10.7), (0, vec![(true, 70., 30.)]));

        /* A child that inherits it */
        doc.set_attribute(span, "class", Some("i"));
        at(&mut doc, 10.75);
        let (styled, moved) = at(&mut doc, 10.8);
        assert!(styled > 0 && moved.is_empty());
        assert_eq!((doc.computed(p, "opacity"), doc.computed(span, "opacity")), ("0.2".into(), "0.2".into()));
        doc.set_attribute(span, "class", None);
        at(&mut doc, 10.85);
        assert_eq!(at(&mut doc, 10.9), (0, vec![(true, 90., 10.)]));

        /* The end is in its style */
        let (styled, moved) = at(&mut doc, 11.);
        assert!(styled > 0 && moved.is_empty());
        assert_eq!((doc.computed(p, "opacity"), doc.drawn(p).unwrap()[5]), ("0".into(), 100.));
        assert_eq!(at(&mut doc, 11.1), (0, vec![]));

        /* With one that is laid out */
        doc.set_attribute(p, "class", Some("b"));
        doc.flush();
        assert_eq!(at(&mut doc, 11.6).1.len(), 1);
        assert_eq!(at(&mut doc, 12.2).1.len(), 0);
        assert_eq!(doc.computed(p, "left"), "10px");

        doc.move_by_style(p);
        doc.set_attribute(p, "class", Some("a b"));
        doc.flush();
        let (styled, moved) = at(&mut doc, 12.5);
        assert!(styled > 0 && moved.is_empty());
    }

    /// A style attribute made of the one before is the one that is parsed, whatever changed
    #[test]
    fn a_style_is_patched_as_it_would_be_parsed() {
        const DECLARATIONS: [&str; 56] = [
            "left: 1px", "left: 2px", "left: 3em", "left: calc(1px + 2%)", "left: nothing", "LEFT: 4px", "left: var(--a)",
            "left: 5px !important", "left:6px", "left: inherit", "left: ", "inset: 0", "inset: 1px 2px", "inset-inline-start: 9px",
            "margin: 1px", "margin-left: 1px", "margin-left: 2px", "margin-inline-start: 3px", "margin-inline-start: 4px",
            "transform: translateX(1px)", "transform: translateX(2px) rotate(3deg)", "transform: none", "-webkit-transform: scale(2)",
            "transform: rotate(", "opacity: 0.5", "opacity: 1", "-webkit-opacity: 0.2", "-webkit-line-clamp: 2", "line-clamp: 3",
            "background: red", "background: url(a;b.png) blue", "background-color: green", "background-color: rgb(1, 2, 3)",
            "background: url(\"a;b\")", "font: bold 12px/2 a, b", "font: 13px a", "font-size: 14px", "background: var(--b)", "margin: 2px 3px",
            "border: 1px solid", "border: none", "border-left: 2px solid red", "border-width: 3px", "border-left-color: blue", "flex: 1", "flex: 2 1 0", "color: red", "color: currentcolor", "all: unset", "--a: 1px", "--a: 2px", "app-region: drag",
            "left: 1px /* a; b */", "nothing", "content: 'left: 1px;'", "color: r\\65 d",
        ];
        let url = blank();
        let write = |block: &PropertyDeclarationBlock| {
            block.declaration_importance_iter().map(|(own, importance)| format!("{own:?} {}", importance.important())).collect::<Vec<_>>()
        };
        let mut seed = 1u64;
        let mut random = |most: usize| {
            seed = seed.wrapping_mul(6364136223846793005).wrapping_add(1442695040888963407);
            (seed >> 33) as usize % most
        };
        let (mut count, mut again) = (0, 0);

        for _ in 0..200_000 {
            let mut list: Vec<&str> = (0..1 + random(5)).map(|_| DECLARATIONS[random(DECLARATIONS.len())]).collect();
            let separator = ["; ", ";", " ;\n"][random(3)];
            let end = ["", ";"][random(2)];
            let old = list.join(separator) + end;
            let changed: Vec<usize> = (0..1 + random(3)).map(|_| random(list.len())).collect();

            for &at in &changed {
                /* (most often the same property) */
                let name = list[at].split(':').next().unwrap();
                let same: Vec<&str> = DECLARATIONS.iter().copied().filter(|one| one.split(':').next() == Some(name)).collect();

                list[at] = if random(4) == 0 { DECLARATIONS[random(DECLARATIONS.len())] } else { same[random(same.len())] };
            }

            let new = list.join(separator) + end;
            let before = parse_declarations(&known(&old), &url);

            if let Some(one) = Changing::new(&old, &new) && let Some(block) = one.patched(&old, &new, &before, &url) {
                assert_eq!(write(&block), write(&parse_declarations(&known(&new), &url)), "{old} -> {new}");
                count += 1;

                /* And the next one, as it's remembered */
                let list: Vec<String> = list.iter().enumerate().map(|(i, own)| {
                    if changed.contains(&i) {
                        let value = ["3px", "none", "bad", "0.3 !important", "1px; color: red", "blue", "", "0.7", "scale(3)"][random(9)];

                        format!("{}: {value}", own.split(':').next().unwrap())
                    } else {
                        own.to_string()
                    }
                }).collect();
                let last = list.join(separator) + end;

                if let Some(next) = one.patched(&new, &last, &block, &url) {
                    assert_eq!(write(&next), write(&parse_declarations(&known(&last), &url)), "{new} -> {last}");
                    again += 1;
                }
            }
        }

        /* (it's used) */
        assert!(count > 3_000 && again > 500, "{count} {again}");

        let used = |old: &str, new: &str| Changing::new(old, new).is_some_and(|one| one.patched(old, new, &parse_declarations(&known(old), &url), &url).is_some());

        assert!(used("position: absolute; background: red; transform: scale(1);", "position: absolute; background: red; transform: scale(2);"));
        assert!(used("background: red; left: 1px", "background: url(a.png) 1px 2px blue; left: 1px"));
        assert!(used("margin: 1px; font: 12px a", "margin: 1px 2px; font: bold 13px b"));
        assert!(!used("background: red; background-color: blue", "background: green; background-color: blue"));
        assert!(!used("left: 1px; inset: 0", "left: 2px; inset: 0"));
        assert!(used("left: 1px; top: 1px", "left: 22px; top: 2px"));
        assert!(!used("left: 1px; top: 1px", "left: 1px; bottom: 1px"));
        assert!(!used("left: 1px", "left: 1px; top: 1px"));
    }
}
