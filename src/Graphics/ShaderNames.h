/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_shadernames_h__
#define graphics_shadernames_h__

#include <string.h>

#include <string>

/*
    Every shader goes through the translator of ANGLE, which prefixes the names
    declared by the shader with "_u" : `uniform sampler2D texture` is valid in
    WebGL, but `texture` is a function of the GLSL given to OpenGL.

    The names given to OpenGL (glGetUniformLocation(), glBindAttribLocation()...)
    are the ones of the translated shader, and the ones it returns
    (glGetActiveUniform()...) have to be translated back.

    "lights[0].color" <=> "_ulights[0]._ucolor"
*/

namespace Nidium {
namespace Graphics {

static const char kShaderNamePrefix[] = "_u";

static inline std::string ShaderMappedName(const char *name)
{
    std::string out;
    bool start = true;

    for (const char *c = name; *c != '\0'; c++) {
        // The builtins (gl_Position...) keep their name
        if (start && strncmp(c, "gl_", 3) != 0) {
            out += kShaderNamePrefix;
        }

        out += *c;
        start = (*c == '.');
    }

    return out;
}

static inline std::string ShaderOriginalName(const char *name)
{
    const size_t prefixLen = sizeof(kShaderNamePrefix) - 1;
    std::string out;
    bool start = true;

    for (const char *c = name; *c != '\0'; c++) {
        if (start && strncmp(c, kShaderNamePrefix, prefixLen) == 0) {
            c += prefixLen;

            if (*c == '\0') {
                break;
            }
        }

        out += *c;
        start = (*c == '.');
    }

    return out;
}

} // namespace Graphics
} // namespace Nidium

#endif
