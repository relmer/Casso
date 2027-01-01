#include "Pch.h"

#include "Machines/Apple2/Common/PaddleTimers.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PaddleTimers::Strobe
//
//  The position is read here, so moving the paddle has no effect on a timer
//  that is running.
//
////////////////////////////////////////////////////////////////////////////////

void PaddleTimers::Strobe (int axis, Byte position, uint64_t cycle)
{
    if (!IsRunning (axis, cycle))
    {
        m_startCycle[axis] = cycle;
        m_position[axis]   = position;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaddleTimers::IsRunning
//
//  A cycle count that went back since the strobe counts as past the timer's
//  end. Otherwise a paddle read could wait on it for a very long time.
//
////////////////////////////////////////////////////////////////////////////////

bool PaddleTimers::IsRunning (int axis, uint64_t cycle) const
{
    return GetElapsed (axis, cycle) < m_position[axis] * s_knCyclesPerUnit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaddleTimers::Reset
//
////////////////////////////////////////////////////////////////////////////////

void PaddleTimers::Reset()
{
    *this = PaddleTimers();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaddleTimers::Save
//
////////////////////////////////////////////////////////////////////////////////

void PaddleTimers::Save (StateWriter & writer) const
{
    for (int axis = 0; axis < s_knAxisCount; axis++)
    {
        writer.WriteUInt64 (m_startCycle[axis]);
        writer.WriteByte   (m_position[axis]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PaddleTimers::Load
//
////////////////////////////////////////////////////////////////////////////////

void PaddleTimers::Load (StateReader & reader)
{
    for (int axis = 0; axis < s_knAxisCount; axis++)
    {
        reader.ReadUInt64 (m_startCycle[axis]);
        reader.ReadByte   (m_position[axis]);
    }
}
