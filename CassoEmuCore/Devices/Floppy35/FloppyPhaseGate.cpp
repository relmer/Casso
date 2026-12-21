#include "Pch.h"

#include "Devices/Floppy35/FloppyPhaseGate.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Filter
//
////////////////////////////////////////////////////////////////////////////////

FloppyPhaseGate::Phases FloppyPhaseGate::Filter (const Phases & phases)
{
    Phases  result = {};



    for (size_t i = 0; i < phases.size(); i++)
    {
        m_ignored[i] = m_ignored[i] && phases[i];
        result[i]    = phases[i] && !m_ignored[i];
    }

    return result;
}
