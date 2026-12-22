#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FloppyPhaseGate
//
//  The phases a 5.25-inch drive on a disk port gets. A phase that is on when
//  the drive is connected is ignored until it goes off, since turning a
//  phase on steps the head, and the drive was not connected when it went
//  on.
//
////////////////////////////////////////////////////////////////////////////////

class FloppyPhaseGate
{
public:
    using Phases = std::array<bool, 4>;

    //  The drive is connected while `phases` are on.
    void    Connect (const Phases & phases) { m_ignored = phases; }

    //  The phases the drive gets for the port's `phases`.
    Phases  Filter  (const Phases & phases);

    //  The phases ignored until they go off, for the port's saved state.
    const Phases  & GetIgnored () const { return m_ignored; }

private:
    Phases  m_ignored = {};
};
