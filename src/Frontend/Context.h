/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef frontend_context_h__
#define frontend_context_h__

#include <stdint.h>
#include <stddef.h>
#include <algorithm>
#include <deque>
#include <vector>
#include <unordered_map>

#include <ape_netlib.h>

#include <GLSLANG/ShaderLang.h>

#include "include/core/SkImage.h"
#include "Binding/NidiumJS.h"
#include "Binding/ThreadLocalContext.h"

#include "Graphics/BoxLayers.h"
#include "Graphics/Geometry.h"
#include "Graphics/Transform.h"

#include "Core/Context.h"
#include "Frontend/InputHandler.h"

#include "Graphics/SurfaceCache.h"

#include "include/core/SkRefCnt.h"

class SkSurface;
class SkRegion;
class SkCanvas;

#include <yoga/Yoga.h>

#include "Graphics/SkiaGPU.h"

namespace Nidium {
namespace Interface {
class UIInterface;
}

namespace Graphics {
class SkiaContext;
struct ComposeContext;
class CanvasHandler;
class KeptTextures;
class CanvasContext;
class DisplayTree;
class GLState;
}
namespace Binding {
class NidiumJS;
class JSWindow;
}
namespace Frontend {
struct FrameSection;
}
namespace Frontend {

class NML;

class LocalContext {
public:

    SkiaGPU *getGrContext() {
        return m_GrContext;
    }

    void setGrContext(SkiaGPU *grcontext) {
        m_GrContext = grcontext;
    }

    static LocalContext *Get() {
        Binding::NidiumLocalContext *nlc = Binding::NidiumLocalContext::Get();

        if (!nlc) {
            return nullptr;
        }

        return (LocalContext *)nlc->ptr;
    }
private:
    SkiaGPU *m_GrContext = nullptr;
};

// {{{ Context
class Context : public Core::Context
{
public:
    /* The time of the last frame, in nanoseconds (Utils::GetTick()) */
    uint64_t getFrameTime() const
    {
        return m_LastFrameTime;
    }

    friend class Nidium::Graphics::CanvasHandler;

    Context(ape_global *net);
    virtual ~Context();

    Interface::UIInterface *getUI() const
    {
        return m_UI;
    }
    Graphics::CanvasHandler *getRootHandler() const
    {
        return m_RootHandler;
    }

    NML *getNML() const
    {
        return m_NML;
    }

    Binding::JSWindow *getJSWindow() const
    {
        return m_JSWindow;
    }

    inline Graphics::GLState *getGLState() const
    {
        return m_GLState;
    }

    void setGLState(Graphics::GLState *state)
    {
        m_GLState = state;
    }

    ShBuiltInResources *getShaderResources()
    {
        return &m_ShResources;
    }

    ShShaderOutput getShaderOutputVersion()
    {
        return m_ShShaderOutput;
    }


    void callFrame();
    void createDebugCanvas();
    void paintWindowButtons();
    void postDraw();
    /*
        Runs a frame : the callbacks of requestAnimationFrame(), the layout,
        the events, then draws the window. False if the window wasn't drawn,
        because it would have been with what it already shows : the canvases
        composed are the same ones, at the same place, and nothing was drawn
        on them (see Composition). There is then nothing to present.
    */
    bool frame();
    void bounce();

    /* The next frame draws the window whatever it shows (it was resized, exposed...) */
    void forceDraw()
    {
        m_ForceDraw = true;
    }

    /* The window has another device (WindowRenderer::recover()) : what was of the previous one is made again */
    void deviceLost();
    /* The window is on a display with another number of pixels in a point (SystemInterface has it) */
    void pixelRatioChanged();

    /* Frames run, and the ones of them that drew the window */
    uint64_t getFrameCount() const
    {
        return m_FrameCount;
    }

    uint64_t getDrawnFrameCount() const
    {
        return m_DrawnFrameCount;
    }

    /*
        The frames that only drew a part of the window (see frame()), the
        pixels drawn by all the frames, and with NIDIUM_VERIFY_REDRAW=1 the
        frames whose window wasn't what drawing everything gives
    */
    uint64_t getPartialFrameCount() const
    {
        return m_PartialFrameCount;
    }

    uint64_t getPixelsDrawn() const
    {
        return m_PixelsDrawn;
    }

    /* How many times what is under a canvas was filtered for its background effect */
    /* The textures that were drawn of what moves as a whole */
    uint64_t getKeptCount() const;
    uint64_t getMovingCount() const
    {
        return m_MovingCount;
    }

    /* The frames that went through the canvases : the others found that nothing had changed (isAtRest()) */
    uint64_t getWalkedFrameCount() const
    {
        return m_WalkedFrames;
    }

    uint64_t getBackdropCount() const
    {
        return m_BackdropCount;
    }

    uint64_t getRedrawMismatches() const
    {
        return m_RedrawMismatches;
    }

    /*
        Frames are only drawn when something may have changed.

        needsFrame() is asked by the loop at each tick : it's true for a few
        frames after some JS code ran, a message was delivered, a callback of
        requestAnimationFrame() is waiting, or requestFrame() was called.
        Native code that changes what is displayed without any of these (a
        new frame of a video, an event of the window) calls requestFrame().
    */
    void requestFrame();
    /* requestFrame() was called, and no frame ran since */
    bool frameRequested() const
    {
        return m_FramesNeeded > 0;
    }
    /* When needsFrame() is false : in how many nanoseconds an animation that waits needs one, UINT64_MAX if none does */
    uint64_t nextFrame() const;

    /*
        Where a press drags the window, for a window without title bar : the canvases that show,
        in the order they are drawn, each with what it says (or what its closest parent that says
        does, CanvasHandler::setWindowDrag()). Worked out by each frame once a canvas said
        something; the canvas a point is on is the last one of the list that has it.
    */
    bool tracksDragRegions() const
    {
        return m_TrackDragRegions;
    }
    void trackDragRegions()
    {
        m_TrackDragRegions = true;
    }
    void addDragRegion(const Graphics::Rect &rect, bool drag)
    {
        const SkRect area = SkRect::MakeLTRB(rect.m_fLeft, rect.m_fTop,
                                             rect.m_fRight, rect.m_fBottom);

        if (drag) {
            m_DragArea.join(area);
        } else if (area.left() > m_DragArea.right()
                   || area.right() < m_DragArea.left()
                   || area.top() > m_DragArea.bottom()
                   || area.bottom() < m_DragArea.top()) {
            /* What doesn't drag only matters over what does : nothing else is asked of the list */
            return;
        }

        m_DragRegions.push_back({ rect, drag });
    }
    bool isWindowDragAt(double x, double y) const;

    /*
        The buttons of a window whose title bar isn't drawn by the system (Windows) : over everything, at the top
        right. They only show here, the platform says what the mouse does to them. |dark| of |buttons| is what the
        application says, unless |automatic| : it's then what the boxes under them are, as of the last frame.
        Null : without them.
    */
    void setWindowButtons(const Graphics::BoxWindowButtons *buttons, bool automatic);
    bool hasWindowButtons() const
    {
        return m_ButtonsHandler != nullptr;
    }
    /* What each frame says : a box is drawn there with this color, over the ones before */
    void paintedUnderButtons(const Graphics::Rect &rect, uint32_t color);
    /* The background of the window is this color */
    void setWindowBackground(uint32_t color)
    {
        m_WindowBackground = color;
        m_AtRest.known     = false;
    }

    /*
        Time of the refresh of the display the next frame is drawn for, given
        to the requestAnimationFrame() callbacks. Without it they get the
        time the frame starts at.
    */
    void setFrameTime(uint64_t time)
    {
        m_FrameTime = time;
    }
    bool needsFrame();

    // called during offline rendering

    void setWindowSize(int width, int height);

    /* The files of the application are loaded, and its scripts ran */
    bool isApplicationReady() const
    {
        return m_ApplicationReady;
    }
    void setApplicationReady()
    {
        m_ApplicationReady = true;
    }
    void setWindowFrame(int x, int y, int width, int height);
    void sizeChanged(int w, int h);

    void setUIObject(Interface::UIInterface *ui);

    void sizeNeedUpdate()
    {
        m_SizeDirty = true;
    }

    bool isSizeDirty() const
    {
        return m_SizeDirty;
    }


    Graphics::CanvasHandler *getCanvasById(const char *str)
    {
        return m_CanvasList.get(str);
    }

    Graphics::CanvasHandler *getCanvasByIdx(uint64_t idx)
    {
        if (m_CanvasListIdx.count(idx)) {
            return m_CanvasListIdx.at(idx);
        }

        return nullptr;
    }

    InputHandler *getInputHandler()
    {
        return &m_InputHandler;
    }


    uint64_t getCurrentFrame() {
        return m_Stats.nframe;
    }

    /* The number of the last walk of the canvases (CanvasHandler::layerize()) */
    uint64_t getWalk() const
    {
        return m_Walk;
    }

    /*
        What a canvas keeps when it was placed : another number after each walk, and when the canvases were laid
        out or scrolled out of a frame (replace()). See CanvasHandler::place().
    */
    /* For the walk : what a canvas with a transform is drawn in, until the next one */
    const Graphics::TransformScope *addScope(
        const SkMatrix &own,
        const Graphics::TransformScope *outer,
        const Graphics::Rect *clip,
        bool whole,
        const Graphics::Rect *inside,
        const SkMatrix *onPixels = nullptr);
    /*
        What moves as a whole : a canvas whose transform or opacity isn't the one of the last frame (|moved|), and that has
        others (|content| in all), is drawn once in a texture, which is what moves for as long as what is in it is
        the same.
    */
    bool movesAsOne(const Graphics::CanvasHandler *canvas, bool moved, bool translucent, size_t content);
    /* {{{ The sections of the list (FrameSection), for CanvasHandler::InSection */
    enum SectionState {
        /* It's in the list */
        kSection_Taken,
        /* What it has can be another : to walk */
        kSection_Other,
        /* A script drew in one of its canvases */
        kSection_Drawn,
        /* It could have been, and is made again to be compared (NIDIUM_VERIFY_REDRAW) */
        kSection_Verify
    };
    SectionState takeSection(const std::shared_ptr<FrameSection> &section,
                             std::vector<Graphics::ComposeContext> &list);
    /* What the walk finds from here goes in |list|. |like| : what it has to be the same as, if any */
    std::shared_ptr<FrameSection> openSection(
        Graphics::CanvasHandler *canvas,
        const Graphics::TransformScope *scope,
        const std::shared_ptr<FrameSection> &like,
        std::vector<Graphics::ComposeContext> **list);
    /* False when it can't be one, or has fewer than |least| : what was found is in |list|. |never| : nor until something changes */
    bool closeSection(const std::shared_ptr<FrameSection> &section,
                      std::vector<Graphics::ComposeContext> &list,
                      size_t least,
                      bool *never);
    /* No canvas shows in it */
    static bool IsNothing(const FrameSection &section);
    bool isInSection() const
    {
        return m_Open != nullptr;
    }
    /* What was found can't be in a section. |stays| : for as long as it's there */
    void notInSection(bool stays);
    /* A canvas a script draws in : only when it's a record, which is asked for at each frame */
    void foreignInSection(Graphics::CanvasContext *context);
    /* For the places the window is dragged from, and its buttons */
    void tellSection(const Graphics::Rect &rect, bool drag);
    /* The canvases this walk found */
    size_t listed() const
    {
        return m_Listed;
    }
    void setListed(size_t listed)
    {
        m_Listed = listed;
    }
    /* }}} */
    /* For the walk, with the place in the list where it starts : they return their index, and end at |end| */
    int addGroup(const Graphics::CanvasHandler *canvas, float opacity, int outer, size_t first);
    int addUnit(const Graphics::CanvasHandler *canvas, const Graphics::TransformScope *scope, const Graphics::Rect *clip,
                int group, int outer, size_t first);
    void endWhole(int group, int unit, size_t end);
    /* What is drawn from a texture as soon as it moves (will-change: transform) */
    Graphics::KeptTextures &keptTextures()
    {
        return *m_KeptTextures;
    }
    /* What the walk found in a canvas isn't drawn on its own : the groups are the ones there were */
    size_t groupsInside() const
    {
        return m_Groups.size();
    }
    void leaveInside(size_t groups)
    {
        m_Groups.resize(groups);
    }
    /* A texture can be made of what has this size, in points */
    bool canKeep(float width, float height) const;
    /* A canvas is shown past the end of what it scrolls : each frame moves it, until it's back */
    void bouncing(Graphics::CanvasHandler *canvas, bool goes);
    /* Another gesture starts : the end of the one that pulled a canvas may never have come */
    void letGo(const Graphics::CanvasHandler *but);
    uint64_t getPlacement() const
    {
        return m_Placement;
    }

    void replace()
    {
        m_Placement++;
    }

    /* The canvases are being gone through : what a listener does then can't lay them out */
    bool isWalking() const
    {
        return m_Walking;
    }

    void log(const char *str) override;
    void onMessage(const Core::SharedMessages::Message &msg) override;
    void logClear() override;
    void logShow() override;
    void logHide() override;

    /* The trees that make boxes of their nodes : looked at by each frame, before and after the layout */
    void addDisplayTree(Graphics::DisplayTree *tree)
    {
        m_DisplayTrees.push_back(tree);
    }

    /* A font was loaded (document.loadFont()) : the texts that name it have it */
    void fontsChanged(const std::string &family);
    void removeDisplayTree(Graphics::DisplayTree *tree);

    uint64_t m_Walk             = 0;
    uint64_t m_Placement        = 0;
    bool m_Walking              = false;
    /* A frame was asked during the walk of this one */
    bool m_FrameInWalk          = false;
    uint64_t m_CanvasCreatedIdx = 8;
    Graphics::SurfaceCache m_ContextCache;
private:
    bool m_ApplicationReady = false;
    Graphics::CanvasHandler *m_RootHandler;
    Graphics::CanvasHandler *m_DebugHandler;
    Interface::UIInterface *m_UI;
    NML *m_NML;
    InputHandler m_InputHandler;

    Graphics::GLState *m_GLState;
    ShBuiltInResources m_ShResources;
    ShShaderOutput m_ShShaderOutput;
    Binding::JSWindow *m_JSWindow;
    bool m_SizeDirty;

    /*
        What a canvas gave to the last frame that drew the window : the
        canvas, where it is and what identifies its pixels
    */
    struct Composition
    {
        /* What |kind| is made of */
        enum Kind {
            kClipped = 1,
            kRecord  = 2,
            kImage   = 4,
            kPicture = kRecord | kImage,
            /* It has nothing to show yet */
            kNothing = 8,
            kKept    = 16,
            kSection = 32
        };

        const void *context;
        int kind;
        uint64_t content;
        float left, top, opacity;
        float clip[4];
        int32_t x, y, width, height;
        /* The pixels of the window it can change : left, top, right, bottom */
        int32_t bounds[4];
        /* The size an image is stretched to, when it's not its own */
        float stretchWidth = 0, stretchHeight = 0;
        /* The rounded corners of the box it fills (CanvasHandler::innerCorner()) */
        float corner = 0;
        /*
            What is drawn behind it : its effect, and what that one reads of the window (0 without effect), in pixels
            of its own (|bounds| are the ones of the canvas alone : what changes there doesn't change these)
        */
        uint64_t effect         = 0;
        int32_t effectBounds[4] = { 0, 0, 0, 0 };
        /* The transforms it's drawn with (TransformScope::id) */
        uint64_t transform = 0;
        /* The texture it's in, 0 when it's drawn on the window (see Moving) */
        uint64_t moving = 0;
        /* The translucent canvases it's in, and which ones are layers. 0 without */
        uint64_t group = 0;
        /* Many canvases at once : |bounds| is what they can change */
        FrameSection *section = nullptr;

        bool operator==(const Composition &) const = default;

        bool sameEffect(const Composition &other) const
        {
            return effect == other.effect && std::equal(effectBounds, effectBounds + 4, other.effectBounds);
        }

        /* But for its effect */
        bool sameContent(const Composition &other) const
        {
            Composition copy = other;

            copy.effect = effect;
            std::copy(effectBounds, effectBounds + 4, copy.effectBounds);

            return *this == copy;
        }
    };

    std::vector<Composition> m_Drawn;
    /* The sections of |m_Drawn|, the ones of the list that is being made, and the ones that are in one of them are in that one */
    using Sections = std::vector<std::shared_ptr<FrameSection>>;
    Sections m_DrawnSections, m_WalkSections;

    /*
        What the last walk found is still what a walk would find, as long as nothing changes : the frame stops there, it goes
        through no canvas. |changes| : CanvasHandler::Changes() before that walk.
    */
    struct AtRest
    {
        /* A canvas of |m_Drawn| that has to be asked : a script draws in its context, or it has a background effect */
        struct Asked
        {
            Graphics::CanvasHandler *canvas;
            const void *context;
            size_t index;
            uint64_t effect;
            bool translucent, larger;
            /* A box whose record can be put in a texture, or not anymore : only asked for by a section */
            bool box;
        };

        bool known       = false;
        uint64_t changes = 0;
        float ratio      = 0;
        std::vector<Asked> asked;
        /* The sections of |m_Drawn| that have some */
        std::vector<FrameSection *> sections;
    };

    AtRest m_AtRest;
    friend struct FrameSection;
    /* The one the walk is in, the innermost */
    FrameSection *m_Open = nullptr;
    size_t m_Listed      = 0;
    /* It displays what |shown| says. |walks| : for a frame that goes through the canvases, the boxes are asked too */
    bool showsTheSame(const AtRest::Asked &one,
                      const Composition &shown,
                      bool walks);
    /* For all that is asked in a section. Once per walk */
    SectionState askSection(FrameSection *section, bool walks);
    bool isToldApart(const SkRect &told) const;
    void addSection(const std::shared_ptr<FrameSection> &section,
                    std::vector<Graphics::ComposeContext> &list);
    /* Some of a list : the ones that follow |first|, or |apart| when there are sections among them */
    struct Items
    {
        const Composition *first = nullptr;
        size_t count             = 0;
        std::vector<const Composition *> apart;

        size_t size() const
        {
            return count;
        }
        const Composition &operator[](size_t i) const
        {
            return first ? first[i] : *apart[i];
        }
    };
    static void Expand(const std::vector<Composition> &before,
                       const std::vector<Composition> &after,
                       size_t first,
                       Items *from,
                       Items *to);
    static bool SameItems(const Items &before,
                          const Items &after,
                          bool pictures);
    bool isAtRest(const SkISize &window);
    bool endFrame(bool drawn);
    /* The frames that went through the canvases */
    uint64_t m_WalkedFrames = 0;

    /* What a frame makes for each canvas (see frame()) */
    struct Composed;
    struct Frame;
    class TakenFrame;
    /* (shared : it deletes what is only known in Frame.cpp) */
    std::shared_ptr<Frame> m_Frame;

    /* The steps of a frame, in their order */
    void layOut();
    void walk(Frame &frame);
    void resolve(Frame &frame);
    void resolveItem(Frame &frame,
                     const Graphics::ComposeContext &com,
                     size_t index,
                     Composed &item,
                     Composition &key,
                     FrameSection *in);
    void resolveSection(Frame &frame, FrameSection *section);
    void openGroups(const Frame &frame);
    void settleUnits(const Frame &frame);
    void settleGroups(Frame &frame);
    void signBackdrops(Frame &frame);
    void redrawAreas(Frame &frame, const SkRegion &damage, bool whole);
    void drawMoving(const Frame &frame);
    void compose(Frame &frame,
                 SkCanvas *canvas,
                 const SkIRect *area,
                 bool fresh = false);
    void verifyRedraw(Frame &frame);
    static void ResolveEffect(const Graphics::ComposeContext &com,
                              const SkMatrix &toWindow,
                              float ratio,
                              const SkISize &window,
                              Composed *item,
                              Composition *key);
    static bool DamageBetween(const Items &before,
                              const Items &after,
                              SkRegion *out);

    /* What moves as a whole, see movesAsOne() */
    struct Moving
    {
        uint64_t frame = 0;
        /* The frames since it moved */
        int still = 0;
        /* The frames that found something else in it, since its texture was used */
        int changes = 0;
        /* It has what can't be in a texture, or changes too often : drawn as usual until it stops */
        bool refused = false;
        /* What was in it at the last frame, and what is in its texture */
        uint64_t content = 0, drawn = 0;
        /* The textures made in the same frame are one image, where this one starts at |place| */
        sk_sp<SkImage> image;
        SkIPoint place = SkIPoint::Make(0, 0);
        /* What the texture has, in pixels where the layout put it, and its pixels for one of these */
        SkRect bounds = SkRect::MakeEmpty();
        float scale   = 1;
    };

    std::unordered_map<const Graphics::CanvasHandler *, Moving> m_Moving;

    /*
        A translucent canvas that has others, in the list of the last walk : they are drawn in a layer, that gets the
        opacity. Not |live| : each of them has it instead.
    */
    struct Group
    {
        const Graphics::CanvasHandler *canvas;
        float opacity;
        int outer;
        size_t first, end;
        bool live;
        /* The pixels of the window it can change */
        SkRect bounds;
    };

    /* What moves as a whole in the list of the last walk : its own group, the one around it, and what clips it */
    struct Unit
    {
        Moving *moving;
        const Graphics::TransformScope *scope;
        bool clips;
        Graphics::Rect clip;
        int group, outer;
        size_t first, end;
        uint64_t content;
        float opacity;
    };

    class Layers;

    static float OpacityIn(const std::vector<Group> &groups, int group, int stop);
    std::vector<Group> m_Groups;
    std::vector<Graphics::CanvasHandler *> m_Bouncing;
    std::vector<Unit> m_Units;
    uint64_t m_MovingCount = 0;
    std::unique_ptr<Graphics::KeptTextures> m_KeptTextures;
    /* Of the last walk. The list of the canvases points to them, a section keeps its own */
    std::vector<std::shared_ptr<Graphics::TransformScope>> m_Scopes;
    static void MeasureScope(Graphics::TransformScope &scope, float ratio);
    /* Frames drawn with m_Drawn */
    int m_DrawnTimes             = 0;
    int m_DrawnWidth             = 0;
    int m_DrawnHeight            = 0;
    bool m_ForceDraw             = true;
    uint64_t m_FrameCount        = 0;
    uint64_t m_DrawnFrameCount   = 0;
    uint64_t m_PartialFrameCount = 0;
    uint64_t m_PixelsDrawn       = 0;
    uint64_t m_BackdropCount     = 0;
    uint64_t m_RedrawMismatches  = 0;
    /* NIDIUM_VERIFY_REDRAW : the whole window, drawn to compare */
    sk_sp<SkSurface> m_VerifySurface;

    /* See needsFrame() */
    int m_FramesNeeded           = 0;
    uint64_t m_FrameTime         = 0;
    /* The time the callbacks of the last frame were given : the one of the next isn't before */
    uint64_t m_LastFrameTime     = 0;
    struct DragRegion
    {
        Graphics::Rect rect;
        bool drag;
    };
    std::vector<DragRegion> m_DragRegions;
    /* Around the ones that drag */
    SkRect m_DragArea = SkRect::MakeEmpty();
    std::vector<Graphics::DisplayTree *> m_DisplayTrees;
    bool m_TrackDragRegions = false;

    Graphics::CanvasHandler *m_ButtonsHandler = nullptr;
    Graphics::BoxWindowButtons m_Buttons;
    bool m_ButtonsAutomatic     = true;
    uint32_t m_WindowBackground = 0xFFFFFFFF;
    uint32_t m_UnderButtons     = 0xFFFFFFFF;

    uint64_t m_FrameEntryCount   = 0;
    uint64_t m_FrameMessageCount = 0;

    struct
    {
        uint64_t nframe;
        uint64_t starttime;
        uint64_t lastmeasuredtime;
        uint64_t lastdifftime;
        uint32_t cumulframe;
        float cumultimems;
        float samples[60];
        float fps;

        int repaint = 0;
        int resize = 0;
        int composed = 0;
    } m_Stats;

    void statsIncRepaint() {
        m_Stats.repaint++;
    }

    void statsIncResize() {
        m_Stats.resize++;
    }

    void loadNativeObjects(int width, int height);

    void initStats();
    bool initShaderLang();
    void initHandlers(int width, int height);


    /* Hash of all canvases (key: numeric identifier) */
    std::unordered_map<uint64_t, Graphics::CanvasHandler *> m_CanvasListIdx;
    /* Hash of all canvases (key: string identifier) */
    Core::Hash<Graphics::CanvasHandler *> m_CanvasList;

    void triggerEvents();

    static bool WriteStructuredCloneOp(v8::Isolate *cx,
                                       v8::ValueSerializer *w,
                                       v8::Local<v8::Object> obj,
                                       void *closure);

    static v8::Local<v8::Object> ReadStructuredCloneOp(v8::Isolate *cx,
                                                       v8::ValueDeserializer *r,
                                                       uint32_t tag,
                                                       void *closure);
};
// }}}

} // namespace Frontend
} // namespace Nidium

#endif
