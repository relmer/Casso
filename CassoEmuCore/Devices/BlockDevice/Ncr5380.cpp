#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Devices/BlockDevice/Ncr5380.h"
#include "Devices/BlockDevice/ScsiBus.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReadRegister
//
//  EvaluateRegister's byte, with its changes made.
//
////////////////////////////////////////////////////////////////////////////////

Byte Ncr5380::ReadRegister (int reg)
{
    ReadResult  result = EvaluateRegister (reg);



    Apply (result);
    return result.value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EvaluateRegister
//
//  A register read's byte and the changes the read makes. Every read
//  starts arbitration when ARBITRATE is set and the bus is free, so the
//  byte is worked out from the bus as the chip then drives it.
//
////////////////////////////////////////////////////////////////////////////////

Ncr5380::ReadResult Ncr5380::EvaluateRegister (int reg) const
{
    constexpr Byte  kIcrWritable = 0x9F;
    constexpr Byte  kTcrMask     = 0x0F;
    ReadResult      result       = StartRead();
    bool            isTaking     = result.takesBus;



    switch (reg & kRegisterMask)
    {
        case 0:
            result.value = isTaking ? (Byte) (m_odr | m_bus.GetTargetData()) : m_bus.GetData();
            break;

        case 1:
            result.value = (Byte) ((m_icr & kIcrWritable) | ((m_arbitrating || isTaking) ? kIcrAip : 0));
            break;

        case 2:
            result.value = m_mode;
            break;

        case 3:
            result.value = (Byte) (m_tcr & kTcrMask);
            break;

        case 4:
            result.value = (Byte) (GetBusStatus() | (isTaking ? kBusBsy : 0));
            break;

        case 5:
            EvaluatePhaseCheck (result);
            result.value = GetBusAndStatus (result);
            break;

        case 6:
            result.value = m_idr;
            break;

        default:
            result.irq       = false;
            result.busyError = false;
            break;
    }

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteRegister
//
////////////////////////////////////////////////////////////////////////////////

void Ncr5380::WriteRegister (int reg, Byte value)
{
    constexpr Byte  kIcrWritable = 0x9F;
    constexpr Byte  kTcrMask     = 0x0F;



    switch (reg & kRegisterMask)
    {
        case 0:
            m_odr = value;
            break;

        case 1:
            m_icr = (Byte) (value & kIcrWritable);

            if ((m_icr & kIcrAssertRst) != 0)
            {
                m_irq = true;
            }

            break;

        case 2:
            m_mode = value;

            if ((m_mode & kModeArbitrate) == 0)
            {
                m_arbitrating = false;
            }

            if ((m_mode & kModeDma) == 0)
            {
                m_dma = DmaMode::None;
            }

            break;

        case 3:
            m_tcr = (Byte) (value & kTcrMask);
            break;

        case 4:
            m_ser = value;
            break;

        case 5:
            m_dma = ((m_mode & kModeDma) != 0) ? DmaMode::Send : DmaMode::None;
            break;

        case 6:
            break;

        default:
            m_dma = ((m_mode & kModeDma) != 0) ? DmaMode::InitiatorReceive : DmaMode::None;
            break;
    }

    Drive();
    UpdateArbitration();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadDma
//
//  A DACK read: the byte the target offers, taken with one REQ/ACK
//  handshake. With no request pending, the last byte is read again.
//
////////////////////////////////////////////////////////////////////////////////

Byte Ncr5380::ReadDma()
{
    ReadResult  result = EvaluateDma();



    Apply (result);
    return result.value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EvaluateDma
//
//  ReadDma's byte: the byte on the bus while a receive has a request
//  pending, which the read takes, otherwise the last byte read.
//
////////////////////////////////////////////////////////////////////////////////

Ncr5380::ReadResult Ncr5380::EvaluateDma() const
{
    ReadResult  result = EvaluateDrq();



    result.takesByte = result.isDrq && m_dma == DmaMode::InitiatorReceive;
    result.value     = result.takesByte ? m_bus.GetData() : m_idr;

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteDma
//
//  A DACK write: the byte goes on the bus with one REQ/ACK handshake.
//
////////////////////////////////////////////////////////////////////////////////

void Ncr5380::WriteDma (Byte value)
{
    bool  isDrq = IsDrq();



    m_odr = value;

    if (isDrq && m_dma == DmaMode::Send)
    {
        PulseAck();
    }
    else
    {
        Drive();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsDrq
//
////////////////////////////////////////////////////////////////////////////////

bool Ncr5380::IsDrq()
{
    ReadResult  result = EvaluateDrq();



    Apply (result);
    return result.isDrq;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EvaluateDrq
//
//  DRQ, and the phase check that comes with it. A phase mismatch ends the
//  transfer and fails the phase match, so DRQ is off either way.
//
////////////////////////////////////////////////////////////////////////////////

Ncr5380::ReadResult Ncr5380::EvaluateDrq() const
{
    ReadResult  result    = { .irq = m_irq, .busyError = m_busyError };
    bool        isDmaMode = (m_mode & kModeDma) != 0;



    EvaluatePhaseCheck (result);
    result.isDrq = m_dma != DmaMode::None && isDmaMode && m_bus.IsReq() && IsPhaseMatch();

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void Ncr5380::Reset()
{
    m_odr         = 0;
    m_icr         = 0;
    m_mode        = 0;
    m_tcr         = 0;
    m_ser         = 0;
    m_idr         = 0;
    m_arbitrating = false;
    m_irq         = false;
    m_busyError   = false;
    m_dma         = DmaMode::None;

    Drive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Drive
//
//  Puts the chip's lines on the bus from its registers. Arbitration drives
//  BSY and the chip's ID on the data lines.
//
////////////////////////////////////////////////////////////////////////////////

void Ncr5380::Drive()
{
    ScsiInitiatorLines  lines;



    lines.data      = m_odr;
    lines.driveData = (m_icr & kIcrAssertData) != 0 || m_arbitrating;
    lines.bsy       = (m_icr & kIcrAssertBsy)  != 0 || m_arbitrating;
    lines.sel       = (m_icr & kIcrAssertSel)  != 0;
    lines.atn       = (m_icr & kIcrAssertAtn)  != 0;
    lines.ack       = (m_icr & kIcrAssertAck)  != 0;
    lines.rst       = (m_icr & kIcrAssertRst)  != 0;

    m_bus.SetInitiatorLines (lines);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartRead
//
//  A register read's changes before its register is chosen: arbitration
//  starts when ARBITRATE is set, the chip isn't arbitrating and the bus
//  is free.
//
////////////////////////////////////////////////////////////////////////////////

Ncr5380::ReadResult Ncr5380::StartRead() const
{
    bool        wantsBus = (m_mode & kModeArbitrate) != 0 && !m_arbitrating;
    bool        isFree   = !m_bus.IsBsy() && !m_bus.IsSel();
    ReadResult  result   = { .irq = m_irq, .busyError = m_busyError };



    result.takesBus = wantsBus && isFree;
    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateArbitration
//
//  With ARBITRATE set, the chip takes the bus as soon as it is free.
//
////////////////////////////////////////////////////////////////////////////////

void Ncr5380::UpdateArbitration()
{
    Apply (StartRead());
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsPhaseMatch
//
//  The bus's MSG, C/D and I/O lines against the target command register's.
//
////////////////////////////////////////////////////////////////////////////////

bool Ncr5380::IsPhaseMatch() const
{
    constexpr Byte  kPhaseBits  = 0x07;
    constexpr int   kPhaseShift = 2;
    Byte            busPhase    = (Byte) ((GetBusStatus() >> kPhaseShift) & kPhaseBits);



    return busPhase == (m_tcr & kPhaseBits);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBusStatus
//
////////////////////////////////////////////////////////////////////////////////

Byte Ncr5380::GetBusStatus() const
{
    Byte  value = 0;



    value |= m_bus.IsRst() ? kBusRst : 0;
    value |= m_bus.IsBsy() ? kBusBsy : 0;
    value |= m_bus.IsReq() ? kBusReq : 0;
    value |= m_bus.IsMsg() ? kBusMsg : 0;
    value |= m_bus.IsCd()  ? kBusCd  : 0;
    value |= m_bus.IsIo()  ? kBusIo  : 0;
    value |= m_bus.IsSel() ? kBusSel : 0;

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBusAndStatus
//
//  The bus and status register, with the interrupt and busy error as they
//  are after the read.
//
////////////////////////////////////////////////////////////////////////////////

Byte Ncr5380::GetBusAndStatus (const ReadResult & result) const
{
    ReadResult  drq   = EvaluateDrq();
    Byte        value = 0;



    value |= drq.isDrq           ? kBsrDrq        : 0;
    value |= result.irq          ? kBsrIrq        : 0;
    value |= IsPhaseMatch()      ? kBsrPhaseMatch : 0;
    value |= result.busyError    ? kBsrBusyError  : 0;
    value |= m_bus.IsAtn()       ? kBsrAtn        : 0;
    value |= m_bus.IsAck()       ? kBsrAck        : 0;

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  EvaluatePhaseCheck
//
//  A target that requests in a phase other than the one the transfer is for
//  raises the interrupt, and the transfer ends. With MONITOR BUSY set, a
//  target that lets go of BSY is a busy error. A read that starts
//  arbitration asserts BSY.
//
////////////////////////////////////////////////////////////////////////////////

void Ncr5380::EvaluatePhaseCheck (ReadResult & result) const
{
    bool  isMonitoring = (m_mode & kModeMonitorBsy) != 0;
    bool  isBusy       = m_bus.IsBsy() || result.takesBus;



    if (m_dma != DmaMode::None && m_bus.IsReq() && !IsPhaseMatch())
    {
        result.irq     = true;
        result.endsDma = true;
    }

    if (isMonitoring && !isBusy)
    {
        result.busyError = true;
        result.irq       = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apply
//
//  Makes a read's changes: arbitration, the interrupt and busy error, the
//  end of the transfer, and a DMA byte taken with its handshake.
//
////////////////////////////////////////////////////////////////////////////////

void Ncr5380::Apply (const ReadResult & result)
{
    if (result.takesBus)
    {
        m_arbitrating = true;
        Drive();
    }

    m_irq       = result.irq;
    m_busyError = result.busyError;

    if (result.endsDma)
    {
        m_dma = DmaMode::None;
    }

    if (result.takesByte)
    {
        m_idr = result.value;
        PulseAck();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PulseAck
//
//  One byte's handshake: ACK asserted with the chip's byte on the data lines
//  for a send, then released.
//
////////////////////////////////////////////////////////////////////////////////

void Ncr5380::PulseAck()
{
    ScsiInitiatorLines  lines;



    lines.data      = m_odr;
    lines.driveData = m_dma == DmaMode::Send;
    lines.bsy       = (m_icr & kIcrAssertBsy) != 0;
    lines.atn       = (m_icr & kIcrAssertAtn) != 0;
    lines.ack       = true;

    m_bus.SetInitiatorLines (lines);

    lines.ack = false;
    m_bus.SetInitiatorLines (lines);

    Drive();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ncr5380::SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ncr5380::SaveState (StateWriter & writer) const
{
    writer.WriteByte (m_odr);
    writer.WriteByte (m_icr);
    writer.WriteByte (m_mode);
    writer.WriteByte (m_tcr);
    writer.WriteByte (m_ser);
    writer.WriteByte (m_idr);
    writer.WriteBool (m_arbitrating);
    writer.WriteBool (m_irq);
    writer.WriteBool (m_busyError);
    writer.WriteByte (static_cast<Byte> (m_dma));

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ncr5380::LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ncr5380::LoadState (StateReader & reader)
{
    HRESULT  hr  = S_OK;
    Byte     dma = 0;



    reader.ReadByte (m_odr);
    reader.ReadByte (m_icr);
    reader.ReadByte (m_mode);
    reader.ReadByte (m_tcr);
    reader.ReadByte (m_ser);
    reader.ReadByte (m_idr);
    reader.ReadBool (m_arbitrating);
    reader.ReadBool (m_irq);
    reader.ReadBool (m_busyError);
    reader.ReadByte (dma);

    hr = reader.GetResult();
    CHR (hr);

    CBREx (dma <= static_cast<Byte> (DmaMode::InitiatorReceive), HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    m_dma = static_cast<DmaMode> (dma);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ncr5380::AddDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void Ncr5380::AddDiagnostics (DiagnosticsGroup & group) const
{
    static constexpr int  kInitiator = 1;
    static constexpr int  kBusStatus = 4;
    static constexpr int  kStatus    = 5;
    static constexpr int  kData      = 0;
    using                 Row        = IDiagnosticsProvider;



    group.rows.push_back (Row::MakeHexRow  ("Bus data",          PeekRegister (kData),      IDiagnosticsProvider::kByteDigits));
    group.rows.push_back (Row::MakeHexRow  ("Output data",       m_odr,                     IDiagnosticsProvider::kByteDigits));
    group.rows.push_back (Row::MakeHexRow  ("Input data",        m_idr,                     IDiagnosticsProvider::kByteDigits));
    group.rows.push_back (Row::MakeByteRow ("Initiator command", PeekRegister (kInitiator), { "RST", "AIP", "LA", "ACK", "BSY", "SEL", "ATN", "data" }));
    group.rows.push_back (Row::MakeByteRow ("Mode",              m_mode,                    { "block DMA", "target", "parity", "parity IRQ", "EOP IRQ", "monitor BSY", "DMA", "arbitrate" }));
    group.rows.push_back (Row::MakeByteRow ("Target command",    m_tcr,                     { "", "", "", "", "REQ", "MSG", "C/D", "I/O" }));
    group.rows.push_back (Row::MakeHexRow  ("Select enable",     m_ser,                     IDiagnosticsProvider::kByteDigits));
    group.rows.push_back (Row::MakeByteRow ("Bus status",        PeekRegister (kBusStatus), { "RST", "BSY", "REQ", "MSG", "C/D", "I/O", "SEL", "parity" }));
    group.rows.push_back (Row::MakeByteRow ("Bus and status",    PeekRegister (kStatus),    { "end of DMA", "DRQ", "parity error", "IRQ", "phase match", "busy error", "ATN", "ACK" }));
}
