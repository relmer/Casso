#include "Pch.h"

#include "Machines/Apple2/Common/HostTimeInput.h"
#include "Debugger/Reverse/InputJournal.h"
#include "Shell/HostInputGate.h"





////////////////////////////////////////////////////////////////////////////////
//
//  HostTimeInput
//
////////////////////////////////////////////////////////////////////////////////

HostTimeInput::HostTimeInput (TimeSource timeSource, uint16_t clockId)
    : m_timeSource (std::move (timeSource)),
      m_clockId    (clockId)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  Live, reads the time source and journals the result, stamped with the
//  cycle the reading instruction began at. Behind live, returns the next
//  journaled time instead; with none left, which happens only when the
//  live run was not recording, it reads the time source and journals
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

HostTime HostTimeInput::Read()
{
    bool      isHeld = m_inputGate != nullptr && m_inputGate->IsHeld();
    HostTime  result;



    if (isHeld && !m_replayed.empty())
    {
        result = UnpackTime (m_replayed.front());
        m_replayed.pop_front();
    }
    else
    {
        m_replayed.clear();

        result = m_timeSource();

        if (!isHeld && m_inputJournal != nullptr)
        {
            m_inputJournal->RecordObserved (m_inputJournal->GetCycle(), InputKind::ClockRead, 0, m_clockId, PackTime (result));
        }
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Peek
//
////////////////////////////////////////////////////////////////////////////////

HostTime HostTimeInput::Peek() const
{
    bool  isHeld = m_inputGate != nullptr && m_inputGate->IsHeld();



    return (isHeld && !m_replayed.empty()) ? UnpackTime (m_replayed.front()) : m_timeSource();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyInput
//
//  A journaled host time goes in the queue ahead of the instruction that
//  read it, for Read to return when the replay makes the same read. False for
//  another clock's time.
//
////////////////////////////////////////////////////////////////////////////////

bool HostTimeInput::ApplyInput (const InputRecord & record)
{
    bool  isApplied = record.kind == InputKind::ClockRead && record.detail == m_clockId;



    if (isApplied)
    {
        m_replayed.push_back (record.data);
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PackTime
//
//  A host time as hundredths of a second since 2000-01-01 00:00:00, in two's
//  complement. The day of the week is not in it; UnpackTime derives it from
//  the date.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t HostTimeInput::PackTime (const HostTime & time)
{
    int64_t  hundredths = HostClock::ToSeconds (time) * kHundredthsPerSecond + time.hundredths;



    return static_cast<uint64_t> (hundredths);
}





////////////////////////////////////////////////////////////////////////////////
//
//  UnpackTime
//
////////////////////////////////////////////////////////////////////////////////

HostTime HostTimeInput::UnpackTime (uint64_t packed)
{
    int64_t  hundredths = static_cast<int64_t> (packed);
    int64_t  seconds    = hundredths / kHundredthsPerSecond;
    int64_t  fraction   = hundredths % kHundredthsPerSecond;



    if (fraction < 0)
    {
        fraction += kHundredthsPerSecond;
        seconds--;
    }

    return HostClock::FromSeconds (seconds, static_cast<int> (fraction));
}
