/*
   Copyright 2016 Nidium Inc. All rights reserved.
   Use of this source code is governed by a MIT license
   that can be found in the LICENSE file.
*/
#ifndef interface_loopturn_h__
#define interface_loopturn_h__

#include <ape_netlib.h>

namespace Nidium {
namespace Interface {

/*
    What the system calls from its own run loop (UIKit : the display link, the size
    of the view, a warning of memory ; AppKit while an application at rest waits : a
    panel that ended) is outside of the turns of the loop of nidium, where the
    handles of the JS engine are made and freed (NidiumJS : the begin and end hooks
    of the loop). Each one is a turn of its own : without it, what it made of JS
    was kept until the end of the application.
*/
class LoopTurn
{
public:
    explicit LoopTurn(ape_global *ape) : m_Ape(ape)
    {
        if (m_Ape && m_Ape->turn.begin) {
            m_Ape->turn.begin(m_Ape, m_Ape->turn.arg);
        }
    }
    ~LoopTurn()
    {
        if (m_Ape && m_Ape->turn.end) {
            m_Ape->turn.end(m_Ape, m_Ape->turn.arg);
        }
    }

private:
    ape_global *m_Ape;
};

} // namespace Interface
} // namespace Nidium

#endif
