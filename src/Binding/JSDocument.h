/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef binding_jsdocument_h__
#define binding_jsdocument_h__

#include "Binding/ClassMapper.h"

#include "include/core/SkRefCnt.h"
#include "include/core/SkTypeface.h"


namespace Nidium {
namespace Binding {

// {{{ NidiumFont
class NidiumFont
{
public:
    sk_sp<SkTypeface> m_Typeface;

    enum Style
    {
        kFontStyle_Bold,
        kFontStyle_Normal,
        kFontStyle_Italic
    } m_Style;

    int m_Weight;

    NidiumFont *m_Next;
};
// }}}

// {{{ JSDocument
class JSDocument : public ClassMapper<JSDocument>
{
public:
    virtual ~JSDocument(){};

    static JSFunctionSpec *ListMethods();

    static bool m_ShowFPS;
    static v8::Local<v8::Object> RegisterObject(v8::Isolate *cx);

    Core::Hash<NidiumFont *> m_Fonts{64000};

    bool loadFont(const char *path,
                  const char *name,
                  int weight        = 400,
                  NidiumFont::Style = NidiumFont::kFontStyle_Normal);

    sk_sp<SkTypeface> getFont(const char *name);
protected:

    NIDIUM_DECL_JSCALL(run);
    NIDIUM_DECL_JSCALL(reload);
    NIDIUM_DECL_JSCALL(showFPS);
    NIDIUM_DECL_JSCALL(setPasteBuffer);
    NIDIUM_DECL_JSCALL(getPasteBuffer);
    NIDIUM_DECL_JSCALL(loadFont);
    NIDIUM_DECL_JSCALL(getCanvasById);
    NIDIUM_DECL_JSCALL(getCanvasByIdx);
    NIDIUM_DECL_JSCALL(getScreenData);
    v8::Local<v8::Object> JS_getFrameStats(v8::Isolate *cx);
    NIDIUM_DECL_JSCALL(toDataArray);
    NIDIUM_DECL_JSCALL(parseNML);
    NIDIUM_DECL_JSCALL(addToRootCanvas);
};
// }}}

} // namespace Binding
} // namespace Nidium

#endif
