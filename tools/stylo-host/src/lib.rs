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
use style::stylesheets::keyframes_rule::KeyframesAnimation;
use style::values::computed::easing::TimingFunction;
use style::animation::{AnimationSetKey, DocumentAnimationSet};
use style::properties::animated_properties::AnimationValue;
use style::applicable_declarations::ApplicableDeclarationBlock;
use style::rule_tree::{CascadeLevel, CascadeOrigin, StyleSourceBorrow};
use style::stylesheets::layer_rule::LayerOrder;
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
use style::values::embedder_effects::{self, EffectDefinition, EffectParameter, EffectUnit};
use style_traits::ParsingMode;
use cssparser::{Parser, SourceLocation};
use style::stylist::{CascadeData, Stylist};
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

mod animations;
pub use animations::*;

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
    /// What its width="" and its height="" declare (see size_of_attributes())
    hints: Option<Arc<Locked<PropertyDeclarationBlock>>>,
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
            hints: None,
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

    fn each_attr_value<F>(&self, mut callback: F)
    where
        F: FnMut(&StyleLocalName, &str),
    {
        for (name, value) in &self.0.attrs {
            callback(GenericAtomIdent::cast(name), value);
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
        hints: &mut V,
    ) where
        V: Push<ApplicableDeclarationBlock<'h>>,
        Self: 'h,
    {
        if let Some(block) = &self.0.hints {
            hints.push(ApplicableDeclarationBlock::from_declarations(
                StyleSourceBorrow::from_declarations(block.borrow_arc()),
                CascadeLevel::new(CascadeOrigin::PresHints),
                LayerOrder::root(),
            ));
        }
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
    /// What the attributes that are a size declare, by text : elements that have the same share their style
    hints: std::collections::HashMap<String, Arc<Locked<PropertyDeclarationBlock>>>,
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

/// The width="" and the height="" of an image, a video or an <svg>, as CSS : what any rule wins over
/// ("height: auto"). The ones of a <canvas> are the size of its bitmap, not its own.
fn size_of_attributes(node: &Node) -> String {
    let svg = match &*node.name {
        "svg" => true,
        "img" | "video" => false,
        _ => return String::new(),
    };
    let mut out = String::new();

    for name in ["width", "height"] {
        let Some((_, value)) = node.attrs.iter().find(|(own, _)| &**own == name) else { continue };
        let value = value.trim();
        let digits = value.find(|c: char| !c.is_ascii_digit() && c != '.').unwrap_or(value.len());
        let (number, unit) = value.split_at(digits);

        if number.parse::<f32>().is_err() {
            continue;
        }

        /* A number is pixels. HTML only knows percentages, and ignores what else follows ; SVG has the units of CSS. */
        let unit = match unit {
            "" => "px",
            unit if svg => if unit.chars().all(|c| c.is_ascii_alphanumeric() || c == '%') { unit } else { continue },
            unit if unit.starts_with('%') => "%",
            _ => "px",
        };

        out.push_str(&format!("{name}:{number}{unit};"));
    }

    out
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
        | "baseline-shift" | "alignment-baseline" | "line-clamp" | "will-change" => 2,
        "box-shadow" | "backdrop-filter" => 5,
        "font-size" | "font-weight" | "font-style" | "font-family" | "line-height" | "font-variant-ligatures"
        | "font-feature-settings" => 6,
        "visibility" | "direction" => 7,
        "pointer-events" => 11,
        "color" | "white-space-collapse" | "text-wrap-mode" | "letter-spacing" | "word-spacing" | "text-shadow"
        | "text-align" | "text-transform" | "overflow-wrap" | "word-break" => 10,
        name if name.starts_with("margin-") => 13,
        name if name.starts_with("outline-") => 14,
        name if name.starts_with("padding-") => 15,
        "box-sizing" | "flex-direction" | "flex-wrap" | "justify-content" | "align-items" | "align-content"
        | "align-self" | "row-gap" | "column-gap" | "width" | "height" | "min-width" | "min-height" | "max-width"
        | "max-height" | "aspect-ratio" | "top" | "right" | "bottom" | "left" | "flex-grow" | "flex-shrink"
        | "flex-basis" | "order" | "object-fit" | "object-position" => 16,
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

/// The functions of `backdrop-filter` nidium has, one per line : its name, then its parameters, "name:px:48" for a
/// length and "name::0.5" for a number, with their default. Before anything is parsed, only the first call counts.
pub fn set_effects(text: &str) {
    let effects = text.lines().filter_map(|line| {
        let mut words = line.split(' ');
        let name = words.next()?.to_owned();
        let parameters = words.filter_map(|word| {
            let mut parts = word.split(':');

            Some(EffectParameter {
                name: parts.next()?.to_owned(),
                unit: if parts.next()? == "px" { EffectUnit::Length } else { EffectUnit::Factor },
                default: parts.next()?.parse().ok()?,
            })
        });

        Some(EffectDefinition { name, parameters: parameters.collect() })
    });

    embedder_effects::set_effects(effects.collect());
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
            hints: std::collections::HashMap::new(),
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

        /* Even for no origin, it has the selectors of everything matched again */
        if !origins.is_empty() {
            self.stylist.force_stylesheet_origins_dirty(origins);
        }
    }

    /// The window has another size : the media queries are asked again, and what has a length of the viewport
    /// is styled again. With another ratio everything is: the lines are a whole number of pixels
    pub fn set_viewport(&mut self, width: f32, height: f32, ratio: f32) {
        let ratio_changed = self.stylist.device().device_pixel_ratio().get() != ratio;
        let safe_area = self.stylist.device().safe_area_insets();
        let scheme = self.stylist.device().color_scheme();
        self.set_device(device(width, height, ratio, safe_area, scheme));

        for root in self.roots() {
            if ratio_changed {
                self.hint(root, RestyleHint::recascade_subtree());
            } else if style::invalidation::viewport_units::invalidate(N(&self.nodes[root as usize])) {
                self.mark_ancestors_dirty(root);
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
    /// the two isn't known, or with another zoom.
    pub fn style_changes(&self, key: usize, index: u32) -> u32 {
        let new = self.nodes[index as usize].data.get().and_then(|data| data.styles.get_primary().cloned());
        let (Some(old), Some(new)) = (self.kept.get(&key), new) else {
            return u32::MAX;
        };

        /* The lengths of a struct have the zoom, their text doesn't: equal structs aren't the same values */
        if old.effective_zoom != new.effective_zoom {
            return u32::MAX;
        }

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

    /// The same number for the elements that match the same rules, whatever their style attribute says : their styles have
    /// most in common. Only a hint, the number can be the one of other rules later. 0 before it's styled.
    pub fn rules_key(&self, index: u32) -> usize {
        let node = &self.nodes[index as usize];
        let style = node.data.get().and_then(|data| data.styles.get_primary().cloned());
        let mut rules = style.as_ref().and_then(|style| style.rules.as_ref());

        while let (Some(rule), Some(own)) = (rules, &node.style_attribute) {
            if !rule.style_source().is_some_and(|source| Arc::ptr_eq(source.get(), own)) {
                break;
            }

            rules = rule.parent();
        }

        rules.map_or(0, |rule| rule.style_source().map_or(0, |source| &**source.get() as *const _ as usize))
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

    /// Something of |index| changed, that the list of a ":nth-child(2 of .a)" may be about (|concerned|) : its siblings
    /// aren't counted the same anymore. Stylo only follows what |index| itself matches.
    fn nth_changed(&self, index: u32, concerned: impl Fn(&CascadeData) -> bool) {
        let node = &self.nodes[index as usize];

        if node.parent == NONE {
            return;
        }

        let parent = &self.nodes[node.parent as usize];
        let flags = parent.flags.get();

        if !flags.contains(ElementSelectorFlags::HAS_SLOW_SELECTOR_NTH_OF) {
            return;
        }

        let mut found = false;

        self.stylist.for_each_cascade_data_with_scope(N(node), |data, _| found |= concerned(data));

        if !found {
            return;
        }

        /* From the end, the ones before are concerned too */
        let mut at = if flags.contains(ElementSelectorFlags::HAS_SLOW_SELECTOR) { parent.first } else { node.next };

        while at != NONE {
            self.hint(at, RestyleHint::restyle_subtree());
            at = self.nodes[at as usize].next;
        }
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

        self.nth_changed(index, |data| {
            let new = &self.nodes[index as usize].classes;

            old.iter().filter(|class| !new.contains(class)).chain(new.iter().filter(|class| !old.contains(class)))
                .any(|class| data.might_have_nth_of_class_dependency(class))
                || data.might_have_nth_of_attribute_dependency(GenericAtomIdent::cast(&local_name!("class")))
        });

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
        let ids = [old, self.nodes[index as usize].id.clone()];

        self.nth_changed(index, |data| {
            ids.iter().flatten().any(|id| data.might_have_nth_of_id_dependency(id))
                || data.might_have_nth_of_attribute_dependency(GenericAtomIdent::cast(&local_name!("id")))
        });

        if self.has.used {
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

    /// What the attributes of an element that are its size declare now. False when that's what they did.
    fn hint_sizes(&mut self, index: u32) -> bool {
        let text = size_of_attributes(&self.nodes[index as usize]);

        if text.is_empty() {
            return self.nodes[index as usize].hints.take().is_some();
        }

        if self.hints.len() >= 1024 && !self.hints.contains_key(&text) {
            self.hints.clear();
        }

        let (guard, url) = (&self.guard, &self.url);
        let block = self.hints.entry(text).or_insert_with_key(|text| Arc::new(guard.wrap(parse_declarations(text, url)))).clone();
        let node = &mut self.nodes[index as usize];

        if node.hints.as_ref().is_some_and(|old| Arc::ptr_eq(old, &block)) {
            return false;
        }

        node.hints = Some(block);

        true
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
            self.nth_changed(index, |data| data.might_have_nth_of_attribute_dependency(GenericAtomIdent::cast(&name)));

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
        self.nth_changed(index, |data| data.might_have_nth_of_attribute_dependency(GenericAtomIdent::cast(&name)));

        if (name == local_name!("width") || name == local_name!("height")) && self.hint_sizes(index) {
            self.hint(index, RestyleHint::RESTYLE_SELF);
        }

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

            let changed = old.symmetric_difference(state);

            self.nth_changed(index, |data| data.has_nth_of_state_dependency(changed));

            if self.has.used {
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
mod tests;
