#include "Pch.h"

#include "Machines/Apple2/Common/NoSlotClock.h"





////////////////////////////////////////////////////////////////////////////////
//
//  NoSlotClock
//
////////////////////////////////////////////////////////////////////////////////

NoSlotClock::NoSlotClock (TimeSource timeSource)
    : m_timeSource (std::move (timeSource))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnRomWindowAccess
//
//  Takes no access. The byte the clock returns depends on the ROM byte of the
//  access, which this call does not provide; the router uses
//  OnInternalRomAccess.
//
////////////////////////////////////////////////////////////////////////////////

bool NoSlotClock::OnRomWindowAccess (Word address, bool isWrite, Byte value, Byte & outValue)
{
    UNREFERENCED_PARAMETER (address);
    UNREFERENCED_PARAMETER (isWrite);
    UNREFERENCED_PARAMETER (value);
    UNREFERENCED_PARAMETER (outValue);

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnInternalRomAccess
//
//  One read or write of $C3xx or $C8xx that resolved to internal ROM. Address
//  bit 2 set is a read and address bit 2 clear is a write of address bit 0,
//  whichever way the CPU drives the bus. Returns the byte the CPU reads:
//  `romByte`, except data bit 0 of a read while the clock is unlocked.
//
////////////////////////////////////////////////////////////////////////////////

Byte NoSlotClock::OnInternalRomAccess (Word address, Byte romByte)
{
    bool  isRead = (address & kReadBit) != 0;
    int   bit    = static_cast<int> (address & kDataBit);
    Byte  result = romByte;



    if (m_unlocked)
    {
        result = AccessUnlocked (isRead, bit, romByte);
    }
    else
    {
        AccessLocked (isRead, bit);
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessLocked
//
//  A read restarts the pattern. A write bit advances the pattern when it
//  matches the next pattern bit and restarts it when it does not. The last
//  matching bit captures the time and unlocks the clock.
//
////////////////////////////////////////////////////////////////////////////////

void NoSlotClock::AccessLocked (bool isRead, int bit)
{
    if (isRead || bit != GetPatternBit (m_bitIndex))
    {
        m_bitIndex = 0;
        return;
    }

    m_bitIndex++;

    if (m_bitIndex == kBitCount)
    {
        CaptureTime();

        m_unlocked   = true;
        m_bitIndex   = 0;
        m_writeCount = 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AccessUnlocked
//
//  A read returns the next register bit in data bit 0. A write stores the
//  next bit. After 64 accesses the clock locks, and sets the time if all 64
//  were writes.
//
////////////////////////////////////////////////////////////////////////////////

Byte NoSlotClock::AccessUnlocked (bool isRead, int bit, Byte romByte)
{
    int   byteIndex = m_bitIndex / kBitsPerByte;
    int   bitIndex  = m_bitIndex % kBitsPerByte;
    Byte  result    = romByte;



    if (isRead)
    {
        result = static_cast<Byte> ((romByte & ~kDataBit) | ((m_readBuffer[byteIndex] >> bitIndex) & kDataBit));
    }
    else
    {
        if (m_writeCount == 0)
        {
            m_writeBuffer.fill (0);
        }

        m_writeBuffer[byteIndex] = static_cast<Byte> (m_writeBuffer[byteIndex] | (bit << bitIndex));
        m_writeCount++;
    }

    m_bitIndex++;

    if (m_bitIndex == kBitCount)
    {
        if (m_writeCount == kBitCount)
        {
            CommitWrite();
        }

        Lock();
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureTime
//
//  Fills the read buffer with the host time plus the offset, as BCD
//  registers in 24-hour mode.
//
////////////////////////////////////////////////////////////////////////////////

void NoSlotClock::CaptureTime()
{
    HostTime  host = m_timeSource();
    HostTime  now  = HostClock::FromSeconds (HostClock::ToSeconds (host) + m_offsetSeconds, host.hundredths);



    m_readBuffer[kHundredths] = EncodeBcd (now.hundredths);
    m_readBuffer[kSeconds]    = EncodeBcd (now.second);
    m_readBuffer[kMinutes]    = EncodeBcd (now.minute);
    m_readBuffer[kHours]      = EncodeBcd (now.hour);
    m_readBuffer[kDayOfWeek]  = static_cast<Byte> (now.dayOfWeek | (m_resetDisable ? kResetDisableBit : 0));
    m_readBuffer[kDayOfMonth] = EncodeBcd (now.day);
    m_readBuffer[kMonth]      = EncodeBcd (now.month);
    m_readBuffer[kYear]       = EncodeBcd (now.year % kYearModulus);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommitWrite
//
//  Sets the offset to the written time minus the host time, and records the
//  reset-disable bit.
//
////////////////////////////////////////////////////////////////////////////////

void NoSlotClock::CommitWrite()
{
    HostTime  written = DecodeRegisters (m_writeBuffer);
    HostTime  host    = m_timeSource();



    m_offsetSeconds = HostClock::ToSeconds (written) - HostClock::ToSeconds (host);
    m_resetDisable  = (m_writeBuffer[kDayOfWeek] & kResetDisableBit) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DecodeRegisters
//
//  The HostTime of a register set. A year is 2000 plus its two digits, and
//  a month or day outside its range is limited to the range.
//
////////////////////////////////////////////////////////////////////////////////

HostTime NoSlotClock::DecodeRegisters (const Registers & registers)
{
    HostTime  result;
    Byte      hours = registers[kHours];



    if ((hours & kTwelveHourBit) != 0)
    {
        result.hour = DecodeBcd (hours & kTwelveHourMask) % kHoursPerHalfDay;

        if ((hours & kPmBit) != 0)
        {
            result.hour += kHoursPerHalfDay;
        }
    }
    else
    {
        result.hour = DecodeBcd (hours & kTwentyFourHourMask);
    }

    result.hundredths = DecodeBcd (registers[kHundredths]);
    result.second     = DecodeBcd (registers[kSeconds]);
    result.minute     = DecodeBcd (registers[kMinutes]);
    result.dayOfWeek  = registers[kDayOfWeek] & kDayOfWeekMask;
    result.day        = std::clamp (DecodeBcd (registers[kDayOfMonth]), 1, kMaxDayOfMonth);
    result.month      = std::clamp (DecodeBcd (registers[kMonth]), 1, kMonthsPerYear);
    result.year       = kYearBase + DecodeBcd (registers[kYear]);

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EncodeBcd
//
////////////////////////////////////////////////////////////////////////////////

Byte NoSlotClock::EncodeBcd (int value)
{
    return static_cast<Byte> (((value / kBcdBase) << kBcdShift) | (value % kBcdBase));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DecodeBcd
//
////////////////////////////////////////////////////////////////////////////////

int NoSlotClock::DecodeBcd (Byte value)
{
    return (value >> kBcdShift) * kBcdBase + (value & kNibbleMask);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPatternBit
//
//  Bit `index` of the unlock pattern, byte 0 first and bit 0 of a byte first.
//
////////////////////////////////////////////////////////////////////////////////

int NoSlotClock::GetPatternBit (int index)
{
    return (kPattern[index / kBitsPerByte] >> (index % kBitsPerByte)) & kDataBit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Lock
//
////////////////////////////////////////////////////////////////////////////////

void NoSlotClock::Lock()
{
    m_unlocked   = false;
    m_bitIndex   = 0;
    m_writeCount = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
//  Abandons a partial unlock or read, unless the reset-disable bit is set.
//  The time and the offset are not affected.
//
////////////////////////////////////////////////////////////////////////////////

void NoSlotClock::Reset()
{
    if (!m_resetDisable)
    {
        Lock();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PowerCycle
//
//  Locks the clock and returns it to host time with reset enabled.
//
////////////////////////////////////////////////////////////////////////////////

void NoSlotClock::PowerCycle()
{
    Lock();

    m_offsetSeconds = 0;
    m_resetDisable  = false;
}
