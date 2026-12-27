#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Machines/Apple2/Apple2cPlus/Apple2cPlusAccelerator.h"




static constexpr Word      s_kSpeakerStart  = 0xC030;
static constexpr Word      s_kSpeakerEnd    = 0xC03F;
static constexpr Word      s_kRegisterStart = 0xC058;
static constexpr Word      s_kRegisterEnd   = 0xC05F;
static constexpr Word      s_kPaddleStart   = 0xC070;
static constexpr Word      s_kPaddleEnd     = 0xC07F;
static constexpr Word      s_kSlotIoStart   = 0xC080;
static constexpr Byte      s_kPaddleDelay   = 0x40;
static constexpr Byte      s_kDelaysOffBit  = 0x80;
static constexpr Byte      s_kCacheOffBit   = 0x80;
static constexpr Byte      s_kCacheSize     = 0x03;
static constexpr Byte      s_kSlowedBit     = 0x08;
static constexpr Byte      s_kOffBit        = 0x10;
static constexpr Byte      s_kCacheOffFlag  = 0x20;
static constexpr Byte      s_kTickBit       = 0x80;
static constexpr uint64_t  s_kTickShift     = 9;
static constexpr uint64_t  s_kMsPerSecond   = 1000;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusAccelerator
//
////////////////////////////////////////////////////////////////////////////////

Apple2cPlusAccelerator::Apple2cPlusAccelerator (const uint64_t * busCycles, uint32_t busHz) :
    m_busCycles (busCycles),
    m_busHz     (busHz)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnIoAccess
//
//  Watches the slowdown triggers and takes the register accesses: writes to
//  $C05A-$C05F while unlocked or while unlocking, and reads of them while
//  unlocked.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2cPlusAccelerator::OnIoAccess (Word address, bool isWrite, Byte value, Byte & outValue)
{
    constexpr Word  kSlotShift = 4;
    constexpr Word  kSlotMask  = 0x07;
    bool            isRegister = address >= s_kRegisterStart && address <= s_kRegisterEnd;
    bool            taken      = false;
    int             slot       = 0;



    if (address >= s_kSpeakerStart && address <= s_kSpeakerEnd && (m_mask & 1) != 0)
    {
        SlowFor (kShortDelayMs, SlowdownReason::Speaker);
    }
    else if (address >= s_kPaddleStart && address <= s_kPaddleEnd && (m_gameIo & s_kPaddleDelay) != 0)
    {
        SlowFor (kShortDelayMs, SlowdownReason::Paddle);
    }
    else if (address >= s_kSlotIoStart)
    {
        slot = (address >> kSlotShift) & kSlotMask;

        if (slot != 0 && (m_mask & (1 << slot)) != 0)
        {
            SlowFor (kSlotDelayMs, GetSlotReason (slot));
        }
    }

    if (isWrite)
    {
        taken = isRegister && (m_unlocked || (address == s_kRegisterStart + 2 && value == kUnlockValue));

        if (isRegister)
        {
            WriteRegister (address, value);
        }
        else
        {
            m_unlockCount = 0;
        }
    }
    else if (isRegister && m_unlocked)
    {
        taken = ReadRegister (address, outValue);
    }

    return taken;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scale
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple2cPlusAccelerator::Scale (Byte cpuCycles)
{
    uint64_t  machine = 0;



    if (!m_fast || IsSlowedNow())
    {
        m_sample.cycles     += cpuCycles;
        m_sample.slowCycles += cpuCycles;
        m_sample.reason      = GetSlowdownReason();

        return cpuCycles;
    }

    m_remainder     += (uint64_t) cpuCycles * m_busHz;
    machine          = m_remainder / kFastHz;
    m_remainder     %= kFastHz;
    m_sample.cycles += machine;

    return (Byte) machine;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TakeSpeedSample
//
////////////////////////////////////////////////////////////////////////////////

AcceleratorSpeedSample Apple2cPlusAccelerator::TakeSpeedSample()
{
    return std::exchange (m_sample, {});
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSlowdownReason
//
////////////////////////////////////////////////////////////////////////////////

SlowdownReason Apple2cPlusAccelerator::GetSlowdownReason() const
{
    if (!m_fast)
    {
        return SlowdownReason::Off;
    }

    return IsSlowedNow() ? m_slowReason : SlowdownReason::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSlotReason
//
//  Slots 1 and 2 are the serial ports, and slots 5 and 6 the disk port.
//
////////////////////////////////////////////////////////////////////////////////

SlowdownReason Apple2cPlusAccelerator::GetSlotReason (int slot)
{
    constexpr int  kSerialPort1Slot = 1;
    constexpr int  kSerialPort2Slot = 2;
    constexpr int  kFirstDiskSlot   = 5;
    constexpr int  kLastDiskSlot    = 6;



    if (slot == kSerialPort1Slot || slot == kSerialPort2Slot)
    {
        return (slot == kSerialPort1Slot) ? SlowdownReason::SerialPort1 : SlowdownReason::SerialPort2;
    }

    return (slot >= kFirstDiskSlot && slot <= kLastDiskSlot) ? SlowdownReason::Disk : SlowdownReason::Slot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusAccelerator::Reset()
{
    m_fast        = true;
    m_unlocked    = false;
    m_unlockCount = 0;
    m_slowUntil   = 0;
    m_remainder   = 0;
    m_slowReason  = SlowdownReason::None;
    m_sample      = {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsSlowedNow
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2cPlusAccelerator::IsSlowedNow() const
{
    return m_busCycles != nullptr && *m_busCycles < m_slowUntil;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteRegister
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusAccelerator::WriteRegister (Word address, Byte value)
{
    constexpr Word  kLockOffset  = 2;
    constexpr Word  kFastOffset  = 3;
    constexpr Word  kMaskOffset  = 4;
    constexpr Word  kDelayOffset = 6;
    constexpr Word  kGameOffset  = 7;
    Word            offset       = (Word) (address - s_kRegisterStart);



    if (offset == kLockOffset && value == kUnlockValue)
    {
        m_unlockCount++;
        m_unlocked = m_unlocked || m_unlockCount >= kUnlockWrites;
        return;
    }

    m_unlockCount = 0;

    if (offset == kDelayOffset)
    {
        m_delaysOff = (value & s_kDelaysOffBit) != 0;
        m_slowUntil = m_delaysOff ? 0 : m_slowUntil;
        return;
    }

    if (!m_unlocked)
    {
        return;
    }

    if (offset == kLockOffset)
    {
        m_unlocked = value != kLockValue;
        m_fast     = (value == kLockValue) ? m_fast : false;
    }
    else if (offset == kFastOffset && value == kFastValue)
    {
        m_fast = true;
    }
    else if (offset == kMaskOffset)
    {
        m_mask = value;
    }
    else if (offset == kGameOffset)
    {
        m_gameIo = value;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadRegister
//
//  The values the accelerator returns while unlocked. $C05B is its status:
//  the cache size, the slowdown and off flags, and a bit that changes every
//  512 cycles.
//
////////////////////////////////////////////////////////////////////////////////

bool Apple2cPlusAccelerator::ReadRegister (Word address, Byte & outValue) const
{
    constexpr Word  kStatusOffset = 3;
    constexpr Word  kMaskOffset   = 4;
    constexpr Word  kMmuOffset    = 6;
    constexpr Byte  kC058Value    = 0xC0;
    constexpr Byte  kC059Value    = 0x20;
    Word            offset        = (Word) (address - s_kRegisterStart);
    uint64_t        now           = (m_busCycles != nullptr) ? *m_busCycles : 0;



    switch (offset)
    {
        case 0:             outValue = kC058Value;  break;
        case 1:             outValue = kC059Value;  break;
        case kMaskOffset:   outValue = m_mask;      break;

        case kStatusOffset:
            outValue = (Byte) (s_kCacheSize                                   |
                               (IsSlowedNow() ? s_kSlowedBit : 0)             |
                               (m_fast ? 0 : s_kOffBit)                       |
                               ((m_gameIo & s_kCacheOffBit) != 0 ? s_kCacheOffFlag : 0) |
                               (((now >> s_kTickShift) & 1) != 0 ? s_kTickBit : 0));
            break;

        case kMmuOffset:
            return false;

        default:
            outValue = 0;
            break;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SlowFor
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusAccelerator::SlowFor (uint32_t milliseconds, SlowdownReason reason)
{
    uint64_t  now   = (m_busCycles != nullptr) ? *m_busCycles : 0;
    uint64_t  until = now + (uint64_t) m_busHz * milliseconds / s_kMsPerSecond;



    //  The reason is the one that ends the slowdown, so a speaker click during
    //  a disk access doesn't replace it.
    if (m_fast && !m_delaysOff && until >= m_slowUntil)
    {
        m_slowUntil  = until;
        m_slowReason = reason;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusAccelerator::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2cPlusAccelerator::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteUInt64 (m_slowUntil);
    writer.WriteUInt64 (m_remainder);
    writer.WriteUInt32 (static_cast<uint32_t> (m_unlockCount));
    writer.WriteBool   (m_unlocked);
    writer.WriteBool   (m_fast);
    writer.WriteBool   (m_delaysOff);
    writer.WriteByte   (m_mask);
    writer.WriteByte   (m_gameIo);

    hr = writer.EndSection();

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusAccelerator::LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple2cPlusAccelerator::LoadState (StateReader & reader)
{
    HRESULT   hr          = S_OK;
    uint16_t  version     = 0;
    uint32_t  unlockCount = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadUInt64 (m_slowUntil);
    reader.ReadUInt64 (m_remainder);
    reader.ReadUInt32 (unlockCount);
    reader.ReadBool   (m_unlocked);
    reader.ReadBool   (m_fast);
    reader.ReadBool   (m_delaysOff);
    reader.ReadByte   (m_mask);
    reader.ReadByte   (m_gameIo);

    hr = reader.GetResult();
    CHR (hr);

    CBREx (unlockCount <= kUnlockWrites, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    m_unlockCount = static_cast<int> (unlockCount);

    hr = reader.EndSection();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusAccelerator::GetReasonText
//
////////////////////////////////////////////////////////////////////////////////

const char * Apple2cPlusAccelerator::GetReasonText (SlowdownReason reason)
{
    switch (reason)
    {
        case SlowdownReason::None:         return "nothing";
        case SlowdownReason::Disk:         return "disk access";
        case SlowdownReason::SerialPort1:  return "serial port 1 access";
        case SlowdownReason::SerialPort2:  return "serial port 2 access";
        case SlowdownReason::Speaker:      return "speaker sound";
        case SlowdownReason::Paddle:       return "paddle or joystick reads";
        case SlowdownReason::Slot:         return "slot access";
        case SlowdownReason::Off:          return "software";
    }

    return "";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusAccelerator::GetDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusAccelerator::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    SlowdownReason    reason = GetSlowdownReason();
    DiagnosticsGroup  speed     { "Speed",     {} };
    DiagnosticsGroup  registers { "Registers", {} };



    speed.rows.push_back (MakeTextRow ("Speed",     (reason == SlowdownReason::None) ? "4 MHz" : "1 MHz"));
    speed.rows.push_back (MakeTextRow ("Slowed by", GetReasonText (reason)));

    registers.rows.push_back (MakeTextRow ("Lock",                m_unlocked ? "unlocked" : "locked"));
    registers.rows.push_back (MakeFlagRow ("Fast",                m_fast));
    registers.rows.push_back (MakeByteRow ("Slow for",            m_mask, { "slot 7", "slot 6", "slot 5", "slot 4", "slot 3", "slot 2", "slot 1", "speaker" }));
    registers.rows.push_back (MakeFlagRow ("Slow for paddles",    (m_gameIo & s_kPaddleDelay) != 0));
    registers.rows.push_back (MakeFlagRow ("Temporary slowdowns", !m_delaysOff));

    snapshot.groups.push_back (std::move (speed));
    snapshot.groups.push_back (std::move (registers));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cPlusAccelerator::AddIoRegisters
//
////////////////////////////////////////////////////////////////////////////////

void Apple2cPlusAccelerator::AddIoRegisters (std::vector<DiagnosticsIoRegister> & registers) const
{
    static constexpr std::pair<Word, const char *>  kRegisters[] =
    {
        { 0xC05A, "the lock: $5A written four times unlocks, $A5 locks" },
        { 0xC05B, "$08 written selects 4 MHz; a read returns the status" },
        { 0xC05C, "the slots, and the speaker, that slow the machine" },
        { 0xC05E, "bit 7 set turns the temporary slowdowns off" },
        { 0xC05F, "paddle and cache flags" },
    };



    //  The //c Plus's soft switches at these addresses apply while the
    //  registers are locked.
    if (!m_unlocked)
    {
        return;
    }

    for (const auto & [address, text] : kRegisters)
    {
        registers.push_back ({ address, std::format ("{}: {}", GetDiagnosticsTitle(), text) });
    }
}
