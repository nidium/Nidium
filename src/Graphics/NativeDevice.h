/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_nativedevice_h__
#define graphics_nativedevice_h__

/*
    In a build with NIDIUM_NO_OPENGL : the device of the system that Skia and ANGLE share, by one name.
    What it's asked for here has the same functions with the two (MakeSharedSurface(), SignalWhenDrawn()...).
*/
#ifdef _WIN32
#include "Graphics/D3D11Context.h"
#else
#include "Graphics/MetalContext.h"
#endif

namespace Nidium {
namespace Graphics {

#ifdef _WIN32
typedef D3D11Context NativeDevice;
#else
typedef MetalContext NativeDevice;
#endif

} // namespace Graphics
} // namespace Nidium

#endif
