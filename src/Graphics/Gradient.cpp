/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#include "Graphics/Gradient.h"

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

#include <vector>

#include "include/effects/SkGradient.h"

#include "Graphics/SkiaContext.h"

namespace Nidium {
namespace Graphics {

Gradient::Gradient(double x1, double y1, double x2, double y2)
{
    m_StartPoint.x = x1;
    m_StartPoint.y = y1;

    m_EndPoint.x = x2;
    m_EndPoint.y = y2;

    m_ColorsStop.count     = 0;
    m_ColorsStop.allocated = 8;

    m_ColorsStop.items = (struct _colorStop *)malloc(sizeof(struct _colorStop)
                                                     * m_ColorsStop.allocated);

    m_NeedUpdate    = 1;
    m_IsRadial      = 0;
    m_CurrentShader = NULL;
}

Gradient::Gradient(
    double x0, double y0, double r0, double x1, double y1, double r1)
{
    m_StartPoint.x      = x0;
    m_StartPoint.y      = y0;
    m_StartPoint.radius = r0;

    m_EndPoint.x      = x1;
    m_EndPoint.y      = y1;
    m_EndPoint.radius = r1;

    m_ColorsStop.count     = 0;
    m_ColorsStop.allocated = 8;

    m_ColorsStop.items = (struct _colorStop *)malloc(sizeof(struct _colorStop)
                                                     * m_ColorsStop.allocated);

    m_NeedUpdate    = 1;
    m_IsRadial      = 1;
    m_CurrentShader = NULL;
}

void Gradient::addColorStop(double position, char *color)
{

    if (m_ColorsStop.count == m_ColorsStop.allocated) {
        m_ColorsStop.allocated = m_ColorsStop.allocated << 1;

        m_ColorsStop.items = (struct _colorStop *)realloc(
            m_ColorsStop.items,
            sizeof(struct _colorStop) * m_ColorsStop.allocated);
    }

    m_ColorsStop.items[m_ColorsStop.count].m_Color
        = SkiaContext::ParseColor(color);
    m_ColorsStop.items[m_ColorsStop.count].m_Position
        = SkDoubleToScalar(position);

    m_ColorsStop.count++;
    m_NeedUpdate = 1;
}

sk_sp<SkShader> Gradient::build()
{
    if (!m_NeedUpdate) {
        return m_CurrentShader;
    }

    if (m_ColorsStop.count < 2) {
        m_CurrentShader = nullptr;
        m_NeedUpdate = 0;
        ndm_logf(NDM_LOG_WARN, "Gradient", "Building gradient with invalid number of (addColorStop) : %d",
               m_ColorsStop.count);
        return NULL;
    }

    SkPoint pts[2];

    pts[0].set(SkDoubleToScalar(m_StartPoint.x),
               SkDoubleToScalar(m_StartPoint.y));
    pts[1].set(SkDoubleToScalar(m_EndPoint.x), SkDoubleToScalar(m_EndPoint.y));

    std::vector<SkColor4f> colors;
    std::vector<float> pos;

    for (unsigned int i = 0; i < m_ColorsStop.count; i++) {
        colors.push_back(SkColor4f::FromColor(m_ColorsStop.items[i].m_Color));
        pos.push_back(m_ColorsStop.items[i].m_Position);
    }

    m_NeedUpdate = 0;

    SkGradient gradient(SkGradient::Colors(colors, pos, SkTileMode::kClamp),
                        SkGradient::Interpolation());

    if (m_IsRadial) {
        m_CurrentShader = SkShaders::TwoPointConicalGradient(
            pts[0], SkDoubleToScalar(m_StartPoint.radius), pts[1],
            SkDoubleToScalar(m_EndPoint.radius), gradient);
    } else {
        m_CurrentShader = SkShaders::LinearGradient(pts, gradient);
    }

    return m_CurrentShader;
}

Gradient::~Gradient()
{
    // if (currentShader)
    // ndm_printf("Free gradient %d for %p", (currentShader ?
    // currentShader->getRefCnt() : 0),
    // currentShader);
    free(m_ColorsStop.items);
}


} // namespace Graphics
} // namespace Nidium
