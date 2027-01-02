#include "Pch.h"

#include "Machines/Apple2/Common/PrinterCard.h"
#include "Debugger/Events/ICommEventSink.h"
#include "Core/MachineConfig.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterCard
//
//  Computes the 16-byte I/O window from the slot number. The base and stride
//  place slot 1 at $C090-$C09F, slot 2 at $C0A0, and so on.
//
////////////////////////////////////////////////////////////////////////////////

PrinterCard::PrinterCard (int slot)
    : m_rom (slot, *this)
{
    char    path[MAX_PATH] = {};
    size_t  length         = 0;



    (void) getenv_s (&length, path, kTextPathVariable);
    m_textPath = (length > 0) ? path : "";
    m_slot     = slot;
    m_ioStart  = (Word) (kSlotIoBase + slot * kSlotIoStride);
    m_ioEnd    = (Word) (m_ioStart + kSlotIoSize - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Create
//
//  ComponentRegistry factory. The parallel printer defaults to slot 1 (Apple
//  II convention) when the config does not pin a slot.
//
////////////////////////////////////////////////////////////////////////////////

unique_ptr<MemoryDevice> PrinterCard::Create (const DeviceConfig & config, MemoryBus & bus)
{
    int   slot = config.hasSlot ? config.slot : 1;



    (void) bus;

    return make_unique<PrinterCard> (slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Read
//
//  Every offset in the window reads as status (tolerant decode -- some
//  drivers read the latch address for status, others read +$1 or beyond).
//
////////////////////////////////////////////////////////////////////////////////

Byte PrinterCard::Read (Word address)
{
    (void) address;

    return PollStatus();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PollStatus
//
//  The value depends on the ring's free space, which the host changes, so a
//  status that differs from the last one read is journaled.
//
////////////////////////////////////////////////////////////////////////////////

Byte PrinterCard::PollStatus()
{
    Byte  status = ReadStatus();



    if (status != m_readStatus && m_inputJournal != nullptr && !IsBehindLive())
    {
        m_inputJournal->RecordObserved (m_inputJournal->GetCycle(), InputKind::PrinterStatus, status, (uint16_t) m_slot, 0);
    }

    m_readStatus = status;

    return status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Write
//
//  A write to +$0 latches the byte into the ring and arms the first-touch
//  flag; writes to any other offset are ignored, as are all writes with no
//  printer attached.
//
//  A full ring drops the byte. A guest that ignores the busy status gets
//  there, and so would one honoring it if the drain stalled; neither is an
//  emulator fault to stop on.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterCard::Write (Word address, Byte value)
{
    Word     offset     = (Word) (address - m_ioStart);
    bool     isAttached = IsBehindLive() ? m_isAttached : m_ring != nullptr;
    bool     pushed     = false;
    IoEvent  event;



    if (offset != kDataOffset || !isAttached)
    {
        return;
    }

    m_everTouched = true;
    AddToLastLine (value);

    if (m_commSink != nullptr)
    {
        event.kind    = IoEventKind::PrinterByte;
        event.slot    = (Byte) m_slot;
        event.address = address;
        event.value   = value;

        m_commSink->OnCommEvent (event, {});
    }

    if (m_isMuted || m_ring == nullptr)
    {
        return;
    }

    pushed = m_ring->TryPush (value);
    IGNORE_RETURN_VALUE (pushed, false);
    WriteTextCopy (value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AddToLastLine
//
//  The last line printed, for the panel. The first character after a carriage
//  return starts the next line. Control codes and graphics aren't in it.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterCard::AddToLastLine (Byte value)
{
    constexpr Byte    kAsciiMask      = 0x7F;
    constexpr Byte    kCarriageReturn = 0x0D;
    constexpr Byte    kFirstPrintable = 0x20;
    constexpr Byte    kDelete         = 0x7F;
    constexpr size_t  kLongestLine    = 132;
    Byte              key             = (Byte) (value & kAsciiMask);



    if (key == kCarriageReturn)
    {
        m_isLineEnded = true;
        return;
    }

    if (key < kFirstPrintable || key == kDelete)
    {
        return;
    }

    if (m_isLineEnded || m_lastLine.size() >= kLongestLine)
    {
        m_lastLine.clear();
        m_isLineEnded = false;
    }

    m_lastLine += (char) key;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteTextCopy
//
//  A copy of what the guest prints, as text, for whoever set
//  CASSO_PRINTER_TEXT to a path. The printer itself renders dots on paper,
//  which is right for a printout and useless for reading the words back, so
//  this tee exists to capture a program's printed output: the high bit the
//  Apple II sets is dropped, and its carriage returns end lines.
//
//  Nothing is written when the variable is unset, which is every ordinary
//  run.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterCard::WriteTextCopy (Byte value)
{
    static constexpr Byte  kCarriageReturn = 0x0D;
    static constexpr Byte  kLineFeed       = 0x0A;
    char                   ch              = (char) (value & 0x7F);



    if (m_textPath.empty())
    {
        return;
    }

    if (!m_text.is_open())
    {
        m_text.open (m_textPath, std::ios::binary | std::ios::app);

        if (!m_text.is_open())
        {
            m_textPath.clear();
            return;
        }
    }

    //  The Apple II ends a line with a carriage return; a driver that adds
    //  a line feed of its own would otherwise double-space the copy.
    if (ch == kLineFeed)
    {
        return;
    }

    if (ch == kCarriageReturn)
    {
        m_text << '\n';
    }
    else
    {
        m_text << ch;
    }

    m_text.flush();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
//  Re-arms the first-touch reveal for a fresh engagement. In-flight ring
//  bytes and the downstream paper strip are unaffected -- the strip persists
//  across resets (FR-026) and the ring is drained by the presenter.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterCard::Reset()
{
    m_everTouched = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadStatus
//
//  Ready while the ring has comfortable headroom; busy within the high-water
//  margin so a handshake-honoring guest waits instead of overflowing, and
//  busy with no printer attached. Behind live, the status read there, which
//  ApplyInput or LoadState stored.
//
////////////////////////////////////////////////////////////////////////////////

Byte PrinterCard::ReadStatus() const
{
    bool  ready = m_ring != nullptr && m_ring->GetFreeBytes() > kReadyHighWater;



    if (IsBehindLive())
    {
        return m_readStatus;
    }

    return ready ? kStatusReady : kStatusBusy;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyInput
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterCard::ApplyInput (const InputRecord & record)
{
    bool  isApplied = record.kind == InputKind::PrinterStatus && record.detail == m_slot;



    if (isApplied)
    {
        m_readStatus = record.value;
    }

    return isApplied;
}





////////////////////////////////////////////////////////////////////////////////
//
//  UseCurrentAttachment
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterCard::UseCurrentAttachment()
{
    bool  isAttached = m_ring != nullptr;
    bool  isChanged  = isAttached != m_isAttached;



    m_isAttached = isAttached;

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterCard::GetDiagnostics
//
//  The status byte as the guest reads it: bit 7 ready, and the low three bits
//  the Centronics lines a Grappler-style driver tests.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterCard::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    DiagnosticsGroup  group { "Card", {} };



    group.rows.push_back (MakeTextRow ("Slot",          std::format ("{}", m_slot)));
    group.rows.push_back (MakeTextRow ("Printer",       (m_ring != nullptr) ? "ImageWriter II" : "none"));
    group.rows.push_back (MakeTextRow ("Last text",     m_lastLine.empty() ? std::string ("none") : m_lastLine));
    group.rows.push_back (MakeByteRow ("Status",        ReadStatus(), { "READY", "", "", "", "", "PAPER OUT", "FAULT#", "SELECT" }));
    group.rows.push_back (MakeFlagRow ("Used",          m_everTouched));
    //  An empty connector has no ring, and nothing waiting.
    if (m_ring != nullptr)
    {
        group.rows.push_back (MakeTextRow ("Bytes waiting", std::format ("{}", m_ring->GetApproxSize())));
        group.rows.push_back (MakeTextRow ("Space left",    std::format ("{}", m_ring->GetFreeBytes())));
    }

    snapshot.groups.push_back (std::move (group));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PrinterCard::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteBool (m_everTouched);
    writer.WriteBool (m_isAttached);
    writer.WriteByte (m_readStatus);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PrinterCard::LoadState (StateReader & reader)
{
    constexpr uint16_t  kFirstWithStatus = 2;
    HRESULT             hr               = S_OK;
    uint16_t            version          = 0;



    m_lastLine.clear();

    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadBool (m_everTouched);

    if (version >= kFirstWithStatus)
    {
        reader.ReadBool (m_isAttached);
        reader.ReadByte (m_readStatus);
    }

    hr = reader.EndSection();
    CHR (hr);

Error:
    return hr;
}
