/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_d3d11interop_h__
#define graphics_d3d11interop_h__

#include <stdint.h>

#include <memory>

struct _LUID;
struct ID3D11Texture2D;

namespace Nidium {
namespace Graphics {

/*
    What the Direct3D 11 device of nidium has with another device of the same GPU (the Direct3D 12 one of WebGPU) :
    textures, and fences that order the commands of the two queues. The GPU waits, never the processor.

    One for each couple of devices. The handles are the ones of the system (HANDLE).
*/
class D3D11Interop
{
public:
    D3D11Interop();
    ~D3D11Interop();

    D3D11Interop(const D3D11Interop &) = delete;
    D3D11Interop &operator=(const D3D11Interop &) = delete;

    /* The GPU of nidium : the other device has to be on the same one */
    static bool AdapterID(_LUID *id);

    /* What another device opens to have |texture| (made to be shared). To give to CloseHandle() */
    static void *Share(ID3D11Texture2D *texture);

    /*
        What nidium draws from now on is executed once |fence|, of the other device, has reached |value|. The
        fence is kept, it's the same one each time
    */
    bool wait(void *fence, uint64_t value);

    /* The fence of nidium, that stays the property of this object. Null when there is none */
    void *fence();
    /* What fence() reaches once the GPU is done with what nidium sent until now. 0 : it can't be known */
    uint64_t signal();

private:
    struct Fences;

    std::unique_ptr<Fences> m_Fences;
};

} // namespace Graphics
} // namespace Nidium

#endif
