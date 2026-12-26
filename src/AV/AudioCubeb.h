/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef av_audiocubeb_h__
#define av_audiocubeb_h__

#include <string>

#include <cubeb/cubeb.h>

namespace Nidium {
namespace AV {

/*
    A context of cubeb, from any thread : false, and null, when there is no
    device at all.
*/
bool AudioCubeb_Init(cubeb **context);

/*
    The device of |context| that has this id. Null is the default one : for an
    empty id, and with |found| false when there is no such device. What cubeb
    calls a device is only good for the context it was asked to.
*/
cubeb_devid AudioCubeb_Device(cubeb *context,
                              bool input,
                              const std::string &id,
                              bool *found);

} // namespace AV
} // namespace Nidium

#endif
