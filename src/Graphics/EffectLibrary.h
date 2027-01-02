/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_effectlibrary_h__
#define graphics_effectlibrary_h__

#include <string>
#include <vector>

#include "include/core/SkRefCnt.h"

class SkRuntimeEffect;

namespace Nidium {
namespace Graphics {

/*
    The effects nidium has for what is behind a canvas (BackgroundEffect), each a function next to the ones of
    the "filter" of CSS : "blur(1px) liquid-glass(depth 40px, shine 0.5)", in backdrop-filter and in the
    "filter" of a BackgroundEffect. To add one : an entry in EffectLibrary.cpp, Stylo is told what is there.
*/
struct LibraryEffect
{
    struct Parameter
    {
        /* In lower case, letters only : also the name of the uniform */
        const char *name;
        /* Points (px), or a number (which can be written as a percentage) */
        bool length;
        /* When it isn't given. Never negative, and 0 for all of them has to show the backdrop as it is : it's
           what a transition from "none" starts from */
        float value;
    };

    /* In lower case, letters and dashes */
    const char *name;
    std::vector<Parameter> parameters;
    /*
        What setShader() takes, with one float uniform for each parameter that nidium declares, and also :
          uniform float2 extent    half the size of what is drawn, its spread included : its center is resolution / 2
          uniform float4 corners   the radius of its corners, in points : top left, top right, bottom right, bottom left
        It doesn't have to cut its corners, what draws it does.
    */
    const char *shader;

    const Parameter *parameter(const std::string &parameter) const;
    /* Compiled once for the process. Null, with a message in the log, when it doesn't compile */
    sk_sp<SkRuntimeEffect> program() const;

    /* Null when there is none */
    static const LibraryEffect *Find(const std::string &name);
    /* As nstylo_set_effects() reads them : one per line, "name parameter:px:48 parameter::0.5" */
    static std::string Describe();
};

} // namespace Graphics
} // namespace Nidium

#endif
