/*
   Copyright 2026 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef graphics_damage_h__
#define graphics_damage_h__

#include "include/core/SkRegion.h"

namespace Nidium {
namespace Graphics {

/* What changed in the window since an image was like it : all of it to begin with (see WindowRenderer) */
class Damage
{
public:
    void add(const SkRegion &damage)
    {
        if (m_Whole) {
            return;
        }

        m_Region.op(damage, SkRegion::kUnion_Op);

        /* Too many pieces cost more than what they save */
        if (m_Region.computeRegionComplexity() > 256) {
            m_Region.setRect(m_Region.getBounds());
        }
    }

    void addAll()
    {
        m_Whole = true;
        m_Region.setEmpty();
    }

    void clear()
    {
        m_Whole = false;
        m_Region.setEmpty();
    }

    SkRegion get(int width, int height) const
    {
        const SkIRect all = SkIRect::MakeWH(width, height);
        SkRegion region(all);

        if (!m_Whole) {
            region.op(m_Region, SkRegion::kIntersect_Op);
        }

        return region;
    }

private:
    SkRegion m_Region;
    bool m_Whole = true;
};

} // namespace Graphics
} // namespace Nidium

#endif
