/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsdisplay_h__
#define binding_jsdisplay_h__

#include <memory>

#include "Binding/ClassMapper.h"
#include "Graphics/DisplayTree.h"

/*
    The display tree (Graphics/DisplayTree.h) for JS : an interface made of
    nodes and styles, whose boxes nidium makes, lays out and paints.

        const tree = new DisplayTree(canvas);
        const card = new DisplayNode(), label = new DisplayNode("Some text");

        card.setStyle(new DisplayStyle({ layout: { paddingLeft: 8 }, box: new BoxStyle({ background: "#fff" }),
                                         text: new TextStyle({ size: 14 }) }));
        card.appendChild(label);
        tree.root.appendChild(card);
*/

namespace Nidium {
namespace Binding {

/*
    new DisplayStyle({ display, layout, block, flex, atom, box, text, ... }) :
    what the tree needs of the style of an element (Graphics::DisplayStyle).
    It can't be changed : the same object is given to every node that has
    this style.
*/
class JSDisplayStyle : public ClassMapper<JSDisplayStyle>
{
public:
    static JSDisplayStyle *Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);

    const std::shared_ptr<const Graphics::DisplayStyle> &style() const
    {
        return m_Style;
    }

private:
    std::shared_ptr<const Graphics::DisplayStyle> m_Style;
};

/*
    new DisplayNode() is an element, new DisplayNode("a text") a text. A node
    keeps what it's in and what it has alive (each traces the others) : a
    tree lasts as long as one of its nodes is referred to.
*/
class JSDisplayNode : public ClassMapper<JSDisplayNode>
{
public:
    explicit JSDisplayNode(Graphics::DisplayNode::Kind kind) : m_Node(kind)
    {
        m_Node.m_UserData = this;
    }

    static JSDisplayNode *Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);
    static JSFunctionSpec *ListMethods();
    static JSPropertySpec *ListProperties();

    void jsTrace(JSTracer *trc) override;

    /* The JS object of a node, or null */
    static v8::Local<v8::Object> ObjectOf(const Graphics::DisplayNode *node);

    Graphics::DisplayNode m_Node;
    /* What the node stands for, for who made it */
    /* The nodes of its tree keep it alive */
    static constexpr bool kTracedByOthers = true;

    JSHeap<v8::Value> m_Data;
    /* The root of a tree : the object of the tree */
    JSHeap<v8::Object> m_Tree;
    /* The canvas it was given as its box (setCanvas()) */
    JSHeap<v8::Object> m_Canvas;
    /* The Image it shows */
    JSHeap<v8::Object> m_Image;

protected:
    NIDIUM_DECL_JSCALL(appendChild);
    NIDIUM_DECL_JSCALL(insertBefore);
    NIDIUM_DECL_JSCALL(remove);
    NIDIUM_DECL_JSCALL(setStyle);
    NIDIUM_DECL_JSCALL(getBounds);
    NIDIUM_DECL_JSCALL(getOffset);
    NIDIUM_DECL_JSCALL(fromWindow);
    NIDIUM_DECL_JSCALL(toWindow);
    NIDIUM_DECL_JSCALL(getRuns);
    NIDIUM_DECL_JSCALL(toImage);
    /* An element its tree styles (tree.createElement()) : what the selectors read, and what was computed */
    NIDIUM_DECL_JSCALL(setAttribute);
    NIDIUM_DECL_JSCALL(setState);
    NIDIUM_DECL_JSCALL(computed);
    /* Selectors, asked to the engine that styles */
    NIDIUM_DECL_JSCALL(matches);
    NIDIUM_DECL_JSCALL(closest);
    NIDIUM_DECL_JSCALL(animate);
    NIDIUM_DECL_JSCALL(timeAnimation);
    NIDIUM_DECL_JSCALL(stopAnimation);
    NIDIUM_DECL_JSCALL(querySelector);
    NIDIUM_DECL_JSCALL(querySelectorAll);
    NIDIUM_DECL_JSGETTERSETTER(id);
    NIDIUM_DECL_JSGETTERSETTER(className);
    NIDIUM_DECL_JSGETTERSETTER(namespace);
    NIDIUM_DECL_JSGETTERSETTER(styleText);
    NIDIUM_DECL_JSGETTERSETTER(leaf);
    NIDIUM_DECL_JSGETTERSETTER(noBackground);
    NIDIUM_DECL_JSGETTERSETTER(image);
    NIDIUM_DECL_JSGETTER(isStyled);
    /* A box that is the business of who made the node : a canvas of its own, the size of what it shows */
    NIDIUM_DECL_JSCALL(setCanvas);
    NIDIUM_DECL_JSCALL(addSurface);
    NIDIUM_DECL_JSCALL(setIntrinsicSize);
    NIDIUM_DECL_JSGETTER(styleSerial);
    NIDIUM_DECL_JSGETTER(insets);
    NIDIUM_DECL_JSGETTER(hasBackground);
    NIDIUM_DECL_JSGETTERSETTER(told);
    NIDIUM_DECL_JSCALL(getText);
    NIDIUM_DECL_JSCALL(paintBox);
    NIDIUM_DECL_JSCALL(paintContent);
    NIDIUM_DECL_JSCALL(paintBackground);

    NIDIUM_DECL_JSGETTERSETTER(text);
    NIDIUM_DECL_JSGETTERSETTER(data);
    NIDIUM_DECL_JSGETTERSETTER(lineBreak);
    NIDIUM_DECL_JSGETTER(parent);
    NIDIUM_DECL_JSGETTER(firstChild);
    NIDIUM_DECL_JSGETTER(lastChild);
    NIDIUM_DECL_JSGETTER(previousSibling);
    NIDIUM_DECL_JSGETTER(nextSibling);
    NIDIUM_DECL_JSGETTER(isText);
    NIDIUM_DECL_JSGETTER(isSpan);
    NIDIUM_DECL_JSGETTER(hasCanvas);

    /* What it scrolls */
    NIDIUM_DECL_JSCALL(scrollTo);
    NIDIUM_DECL_JSCALL(scrollIntoView);
    NIDIUM_DECL_JSGETTERSETTER(scrollTop);
    NIDIUM_DECL_JSGETTERSETTER(scrollLeft);
    NIDIUM_DECL_JSGETTER(scrollWidth);
    NIDIUM_DECL_JSGETTER(scrollHeight);
    NIDIUM_DECL_JSGETTER(clientWidth);
    NIDIUM_DECL_JSGETTER(clientHeight);
    NIDIUM_DECL_JSGETTERSETTER(keepsWheel);
};

/* new DisplayTree(canvas) : what tree.root has is displayed in this canvas (over what it draws), which keeps the tree */
class JSDisplayTree : public ClassMapper<JSDisplayTree>
{
public:
    static JSDisplayTree *Constructor(v8::Isolate *cx, JSCallArgs &args, v8::Local<v8::Object> obj);
    static void RegisterAllObjects(v8::Isolate *cx);
    static JSFunctionSpec *ListMethods();
    static JSFunctionSpec *ListStaticMethods();
    static JSPropertySpec *ListProperties();

    void jsTrace(JSTracer *trc) override;

protected:
    NIDIUM_DECL_JSCALL(flush);
    NIDIUM_DECL_JSCALL(nodeAt);
    NIDIUM_DECL_JSCALL(takeChanged);
    NIDIUM_DECL_JSCALL(takePictures);
    NIDIUM_DECL_JSCALL(takeTransitions);
    NIDIUM_DECL_JSCALL(now);
    NIDIUM_DECL_JSCALL(setPicture);
    NIDIUM_DECL_JSCALL(takeFonts);
    NIDIUM_DECL_JSCALL(fontLoaded);
    NIDIUM_DECL_JSCALL(takeScrolled);
    NIDIUM_DECL_JSCALL(scrollBarEvent);
    NIDIUM_DECL_JSCALL(scrollBarOf);
    /* Styles : the tree computes the ones of the elements it makes, from stylesheets */
    NIDIUM_DECL_JSCALL(addSheet);
    NIDIUM_DECL_JSCALL(removeSheet);
    NIDIUM_DECL_JSCALL(clearSheets);
    NIDIUM_DECL_JSCALL(matchMedia);
    /* What CSS says, whatever the tree */
    NIDIUM_DECL_JSCALL_STATIC(supports);
    NIDIUM_DECL_JSCALL_STATIC(declared);
    NIDIUM_DECL_JSCALL_STATIC(longhands);
    NIDIUM_DECL_JSCALL(createElement);
    NIDIUM_DECL_JSCALL(createText);
    NIDIUM_DECL_JSCALL(createHolder);
    NIDIUM_DECL_JSGETTER(root);
    NIDIUM_DECL_JSGETTER(paragraphsBuilt);

private:
    std::unique_ptr<Graphics::DisplayTree> m_Tree;
    JSHeap<v8::Object> m_Root;
    JSHeap<v8::Object> m_Canvas;
};

} // namespace Binding
} // namespace Nidium

#endif
