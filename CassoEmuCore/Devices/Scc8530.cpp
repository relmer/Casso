#include "Pch.h"

#include "Devices/Scc8530.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::Scc8530
//
////////////////////////////////////////////////////////////////////////////////

Scc8530::Scc8530 (Word baseAddress, const Scc8530Clocks & clocks)
    : m_baseAddress (baseAddress),
      m_channelA    (*this, clocks, (Word) (baseAddress + kChannelACommand)),
      m_channelB    (*this, clocks, (Word) (baseAddress + kChannelBCommand))
{
    ResetChip();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::Read
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530::Read (Word address)
{
    Word              offset   = (Word) (address - m_baseAddress);
    bool              isA      = offset == kChannelACommand || offset == kChannelAData;
    bool              isData   = offset == kChannelAData || offset == kChannelBData;
    Scc8530Channel  & channel  = isA ? m_channelA : m_channelB;
    int             & selected = isA ? m_selectedA : m_selectedB;
    Byte              value    = 0;



    if (isData)
    {
        return channel.ReadData();
    }

    value    = (selected == kDataRegister) ? channel.ReadData() : GetReadRegister (isA, selected);
    selected = 0;

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::TryPeekIo
//
//  Read's byte, with the selected register and the FIFO left as they are.
//
////////////////////////////////////////////////////////////////////////////////

bool Scc8530::TryPeekIo (Word address, Byte & value)
{
    Word                    offset  = (Word) (address - m_baseAddress);
    bool                    isA     = offset == kChannelACommand || offset == kChannelAData;
    bool                    isData  = offset == kChannelAData || offset == kChannelBData;
    const Scc8530Channel  & channel = isA ? m_channelA : m_channelB;



    value = isData ? channel.PeekData() : GetReadRegister (isA, isA ? m_selectedA : m_selectedB);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::Write
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530::Write (Word address, Byte value)
{
    switch (address - m_baseAddress)
    {
    case kChannelBCommand: WriteCommand (false, value);     break;
    case kChannelACommand: WriteCommand (true, value);      break;
    case kChannelBData:    m_channelB.WriteData (value);    break;
    case kChannelAData:    m_channelA.WriteData (value);    break;
    default:                                                break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::WriteCommand
//
//  With register 0 selected, a write runs its command and selects the register
//  for the next access. Otherwise it writes the selected register.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530::WriteCommand (bool isA, Byte value)
{
    constexpr Byte    kPointerMask = 0x07;
    constexpr Byte    kCommandMask = 0x38;
    constexpr int     kHighOffset  = 8;
    Scc8530Channel  & channel      = isA ? m_channelA : m_channelB;
    int             & selected     = isA ? m_selectedA : m_selectedB;
    int               index        = selected;
    Byte              command      = value & kCommandMask;



    selected = 0;

    switch (index)
    {
    case 0:
        selected = (value & kPointerMask) + (command == Scc8530Channel::kCommandPointHigh ? kHighOffset : 0);
        channel.RunCommand (command);
        break;

    case kVectorRegister:
        m_vector = value;
        break;

    case kDataRegister:
        channel.WriteData (value);
        break;

    case kMasterRegister:
        WriteMasterControl (value);
        break;

    default:
        channel.WriteRegister (index, value);
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::WriteMasterControl
//
//  Write register 9. Its two high bits reset a channel or the chip. A hardware
//  reset clears the rest of the register, and the value written then sets it.
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530::WriteMasterControl (Byte value)
{
    switch (value & kWr9ResetMask)
    {
    case kWr9ResetB:        m_channelB.Reset (false); break;
    case kWr9ResetA:        m_channelA.Reset (false); break;
    case kWr9ResetHardware: ResetChip();              break;
    default:                                          break;
    }

    m_master = value & (Byte) ~kWr9ResetMask;
    OnInterruptsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::GetReadRegister
//
//  Registers 4 to 7 are 0 to 3 again, and 9, 11, and 14 are 13, 15, and 10.
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530::GetReadRegister (bool isA, int index) const
{
    constexpr Byte          kUnusedWr15 = 0x05;
    const Scc8530Channel  & channel     = isA ? m_channelA : m_channelB;
    Byte                    value       = 0;



    switch (index)
    {
    case 0: case 4:   value = channel.GetStatus();                                            break;
    case 1: case 5:   value = channel.GetErrors();                                            break;
    case 2: case 6:   value = GetVector (isA);                                                break;
    case 3: case 7:   value = isA ? GetPendingBits() : 0;                                     break;
    case 8:           value = channel.PeekData();                                             break;
    case 12:          value = channel.GetWriteRegister (12);                                  break;
    case 9: case 13:  value = channel.GetWriteRegister (13);                                  break;
    case 11: case 15: value = channel.GetWriteRegister (15) & (Byte) ~kUnusedWr15;            break;
    default:                                                                                  break;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::GetPendingBits
//
//  Read register 3.
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530::GetPendingBits() const
{
    constexpr int  kChannelAShift = 3;
    Byte           a              = 0;
    Byte           b              = 0;



    a |= m_channelA.IsExternalPending() ? kRr3External : 0;
    a |= m_channelA.IsTxPending()       ? kRr3Tx       : 0;
    a |= m_channelA.IsRxPending()       ? kRr3Rx       : 0;
    b |= m_channelB.IsExternalPending() ? kRr3External : 0;
    b |= m_channelB.IsTxPending()       ? kRr3Tx       : 0;
    b |= m_channelB.IsRxPending()       ? kRr3Rx       : 0;

    return (Byte) ((a << kChannelAShift) | b);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::GetVectorStatus
//
//  The code of the highest interrupt pending: channel A before B, and in each
//  receive, transmit, then external/status. With none pending it is the same as
//  channel B's special condition.
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530::GetVectorStatus() const
{
    constexpr Byte  kChannelA = 4;
    constexpr Byte  kTx       = 0;
    constexpr Byte  kExternal = 1;
    constexpr Byte  kRx       = 2;
    constexpr Byte  kSpecial  = 3;
    Byte            status    = kSpecial;



    for (const Scc8530Channel * channel : { &m_channelA, &m_channelB })
    {
        Byte  base = (channel == &m_channelA) ? kChannelA : 0;

        if (channel->IsRxPending())
        {
            status = base + (channel->HasSpecialCondition() ? kSpecial : kRx);
            break;
        }

        if (channel->IsTxPending())
        {
            status = base + kTx;
            break;
        }

        if (channel->IsExternalPending())
        {
            status = base + kExternal;
            break;
        }
    }

    return status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::GetVector
//
//  Read register 2: from channel A the vector as written, and from channel B
//  with the status in it, in bits 3 to 1, or in bits 4 to 6 in the reverse
//  order when write register 9 selects status high.
//
////////////////////////////////////////////////////////////////////////////////

Byte Scc8530::GetVector (bool isA) const
{
    constexpr Byte  kLowMask  = 0x0E;
    constexpr Byte  kHighMask = 0x70;
    Byte            status    = GetVectorStatus();
    Byte            vector    = m_vector;
    Byte            high      = (Byte) (((status & 4) << 2) | ((status & 2) << 4) | ((status & 1) << 6));



    if (!isA)
    {
        vector = (m_master & kWr9StatusHigh) ? (Byte) ((vector & ~kHighMask) | high)
                                             : (Byte) ((vector & ~kLowMask) | (status << 1));
    }

    return vector;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::AttachInterruptController
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Scc8530::AttachInterruptController (IInterruptController * ic)
{
    HRESULT  hr = S_OK;



    CBRAEx (ic, E_INVALIDARG);

    hr = ic->RegisterSource (m_irqSource);
    CHR (hr);

    m_ic = ic;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::OnInterruptsChanged
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530::OnInterruptsChanged()
{
    bool  isOn = (m_master & kWr9MasterEnable) != 0 && GetPendingBits() != 0;



    if (isOn == m_isInterrupting)
    {
        return;
    }

    m_isInterrupting = isOn;

    if (m_ic != nullptr && isOn)
    {
        m_ic->Assert (m_irqSource);
    }
    else if (m_ic != nullptr)
    {
        m_ic->Clear (m_irqSource);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::SetCpuClockHz
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530::SetCpuClockHz (uint32_t hz)
{
    m_channelA.SetCpuClockHz (hz);
    m_channelB.SetCpuClockHz (hz);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::PowerCycle
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530::PowerCycle (Prng & prng)
{
    UNREFERENCED_PARAMETER (prng);

    ResetChip();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::ResetChip
//
////////////////////////////////////////////////////////////////////////////////

void Scc8530::ResetChip()
{
    m_selectedA = 0;
    m_selectedB = 0;
    m_vector    = 0;
    m_master    = 0;

    m_channelA.Reset (true);
    m_channelB.Reset (true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Scc8530::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteByte (m_vector);
    writer.WriteByte (m_master);
    writer.WriteByte ((Byte) m_selectedA);
    writer.WriteByte ((Byte) m_selectedB);

    m_channelA.SaveState (writer);
    m_channelB.SaveState (writer);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Scc8530::LoadState
//
//  The interrupt controller saves whether the line is on, so it isn't driven
//  here.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Scc8530::LoadState (StateReader & reader)
{
    constexpr Byte  kRegisterMask = Scc8530Channel::kRegisterCount - 1;
    HRESULT         hr            = S_OK;
    uint16_t        version       = 0;
    Byte            selected      = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    CBREx (version == kStateVersion, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    reader.ReadByte (m_vector);
    reader.ReadByte (m_master);
    reader.ReadByte (selected);
    m_selectedA = selected & kRegisterMask;
    reader.ReadByte (selected);
    m_selectedB = selected & kRegisterMask;

    hr = m_channelA.LoadState (reader);
    CHR (hr);

    hr = m_channelB.LoadState (reader);
    CHR (hr);

    hr = reader.EndSection();
    CHR (hr);

    m_isInterrupting = (m_master & kWr9MasterEnable) != 0 && GetPendingBits() != 0;

Error:
    return hr;
}
