#include "Pch.h"

#include "Machines/Apple2/Common/Disk2AddressMarkWatcher.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/Disk/DiskFieldFormat.h"
#include "Machines/Apple2/Common/IDisk2EventSink.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ObserveNibble
//
//  A gap since the last nibble drops whatever was in progress, then the
//  nibble counts toward a read stall and goes to both the address-field
//  and the data-field machines. An address field decoded from this nibble
//  resets the count it was just added to. Each call is wait-free; the
//  watcher MUST NOT mutate the nibble stream or back-pressure the
//  controller (FR-008).
//
//  PRECONDITION: callers MUST gate on the LSS "byte ready" rising edge
//  (Disk2NibbleEngine::ConsumeFreshNibble) and pass each assembled nibble
//  exactly once. Feeding every CPU poll of $C0EC here floods the state
//  machines with repeated bytes and partial-assembly garbage, and no real
//  prologue ever matches. Spec-006 regression: see Disk2Controller::Read.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::ObserveNibble (uint8_t nibble, uint64_t cycle, Word instruction) noexcept
{
    bool  isGap = cycle != 0 && m_lastCycle != 0 && cycle - m_lastCycle > kGapCycles;



    if (cycle != 0)
    {
        m_lastCycle = cycle;
    }

    if (isGap)
    {
        m_isGapSinceAddress = true;
        AcceptUncheckedAddress();

        m_addrState  = AddrState::Idle;
        m_read.state = FieldState::Idle;
    }

    //  The instruction that reads an address prologue's first nibble.
    if (nibble == kAddrMarkPrologue0 && m_addrState != AddrState::SawD5)
    {
        m_prologueInstruction = instruction;
    }

    CountForStall();
    StepAddrMarkState (nibble);
    StepDataMarkState (nibble, instruction);

    //  The checksum nibble of a data field after an address field: read, or
    //  passed over by a search.
    if (m_read.state == FieldState::Body && !m_isReadReported && !m_isReadOrphan && m_readTrack >= 0 &&
        m_read.count == (m_isRead13 ? kBodyNibbles53 : kBodyNibbles62))
    {
        m_isReadReported = true;

        if (instruction == 0 || instruction != m_readAddressInstruction)
        {
            ReportReadField();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ObserveWrittenNibble
//
//  Feeds one nibble the program loaded into the write latch to the
//  write-side data-field machine.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::ObserveWrittenNibble (uint8_t nibble) noexcept
{
    StepWriteState (nibble);
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteHeadMoved
//
//  A field half read on the track the head left has no end to read.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::NoteHeadMoved (int quarterTrack) noexcept
{
    m_quarterTrack      = quarterTrack;
    m_stallNibbles      = 0;
    m_isStallFired      = false;
    m_addrState         = AddrState::Idle;
    m_read.state        = FieldState::Idle;
    m_isAddressPending  = false;
    m_isGapSinceAddress = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CountForStall
//
//  Adds one nibble read toward a read stall and fires OnReadStall when the
//  count is kStallNibbles. No further nibble is counted until an address
//  field or a head step resets the count, so one stall fires once however
//  long it lasts.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::CountForStall() noexcept
{
    if (m_isStallFired)
    {
        return;
    }

    m_stallNibbles++;

    if (m_stallNibbles >= kStallNibbles)
    {
        m_isStallFired = true;

        if (m_eventSinks.IsAny())
        {
            m_eventSinks.ForEach ([&] (IDisk2EventSink & sink) { sink.OnReadStall (m_quarterTrack); });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepAddrMarkState
//
//  Walks the 4-and-4 address-field machine one nibble at a time. The
//  prologue is D5 AA 96 or D5 AA B5; eight field nibbles follow (vol, trk,
//  sec and chk in hi/lo pairs). On the ChkLo terminal the watcher verifies
//  the XOR checksum (chk == vol XOR trk XOR sec) and fires OnAddressMark on
//  a match and OnAddressChecksumError otherwise. D5 and AA are in neither
//  translate table, so a prologue never appears inside a data field's body.
//
//  Any nibble out of the prologue's sequence resets to Idle, with one
//  overlap shortcut: an unexpected D5 restarts at SawD5 instead of Idle so
//  back-to-back marks (D5 D5 AA 96 ...) re-anchor correctly.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::StepAddrMarkState (uint8_t nibble) noexcept
{
    uint8_t  vol   = 0;
    uint8_t  trk   = 0;
    uint8_t  sec   = 0;
    uint8_t  chk   = 0;



    switch (m_addrState)
    {
        case AddrState::Idle:
            if (nibble == kAddrMarkPrologue0)
            {
                m_addrState = AddrState::SawD5;
            }

            break;

        case AddrState::SawD5:
            if (nibble == kAddrMarkPrologue1)
            {
                m_addrState = AddrState::SawAA;
            }
            else if (nibble != kAddrMarkPrologue0)
            {
                m_addrState = AddrState::Idle;
            }

            break;

        case AddrState::SawAA:
            if (nibble == kAddrMarkPrologue2 || nibble == kAddrMarkPrologue13)
            {
                m_addrState    = AddrState::VolHi;
                m_isPrologue13 = nibble == kAddrMarkPrologue13;
            }
            else if (nibble == kAddrMarkPrologue0)
            {
                m_addrState = AddrState::SawD5;
            }
            else
            {
                m_addrState = AddrState::Idle;
            }

            break;

        case AddrState::VolHi:  m_volHi = nibble;  m_addrState = AddrState::VolLo;  break;
        case AddrState::VolLo:  m_volLo = nibble;  m_addrState = AddrState::TrkHi;  break;
        case AddrState::TrkHi:  m_trkHi = nibble;  m_addrState = AddrState::TrkLo;  break;
        case AddrState::TrkLo:  m_trkLo = nibble;  m_addrState = AddrState::SecHi;  break;
        case AddrState::SecHi:  m_secHi = nibble;  m_addrState = AddrState::SecLo;  break;
        case AddrState::SecLo:  m_secLo = nibble;  m_addrState = AddrState::ChkHi;  break;
        case AddrState::ChkHi:  m_chkHi = nibble;  m_addrState = AddrState::ChkLo;  break;

        case AddrState::ChkLo:
            vol         = Decode4and4 (m_volHi, m_volLo);
            trk         = Decode4and4 (m_trkHi, m_trkLo);
            sec         = Decode4and4 (m_secHi, m_secLo);
            chk         = Decode4and4 (m_chkHi, nibble);
            m_addrState = AddrState::Idle;

            if (chk != (uint8_t) (vol ^ trk ^ sec))
            {
                if (m_eventSinks.IsAny())
                {
                    m_eventSinks.ForEach ([&] (IDisk2EventSink & sink) { sink.OnAddressChecksumError ((int) trk, (int) sec, (int) vol); });
                }

                break;
            }

            AcceptAddressField (vol, trk, sec);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  AcceptUncheckedAddress
//
//  A gap at the address field's checksum: the volume, track and sector were
//  read and the checksum wasn't. The boot ROM reads a field this way. It
//  compares the sector before it reads on, and doesn't check the checksum,
//  so at some positions of the disk it misses a checksum nibble. The field
//  counts as read, as it does for the ROM.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::AcceptUncheckedAddress() noexcept
{
    if (m_addrState != AddrState::ChkHi && m_addrState != AddrState::ChkLo)
    {
        return;
    }

    AcceptAddressField (Decode4and4 (m_volHi, m_volLo), Decode4and4 (m_trkHi, m_trkLo), Decode4and4 (m_secHi, m_secLo));
}





////////////////////////////////////////////////////////////////////////////////
//
//  AcceptAddressField
//
//  The address field the next data field follows, and the end of a read
//  stall.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::AcceptAddressField (uint8_t vol, uint8_t trk, uint8_t sec) noexcept
{
    m_cachedSector       = (int) sec;
    m_cachedTrack        = (int) trk;
    m_cachedVolume       = (int) vol;
    m_addressInstruction = m_prologueInstruction;
    m_isAddress13        = m_isPrologue13;
    m_isAddressPending   = true;
    m_isGapSinceAddress  = false;
    m_stallNibbles       = 0;
    m_isStallFired       = false;

    if (m_eventSinks.IsAny())
    {
        m_eventSinks.ForEach ([&] (IDisk2EventSink & sink) { sink.OnAddressMark ((int) trk, (int) sec, (int) vol); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepField
//
//  One nibble of a data field, read or written: the D5 AA AD prologue,
//  then the body until DE AA. A D5 inside the body, which no translate
//  table has, or a body past the longest length, ends the field cut off.
//  Back to Idle at either end.
//
////////////////////////////////////////////////////////////////////////////////

Disk2AddressMarkWatcher::FieldEnd Disk2AddressMarkWatcher::StepField (DataField & field, uint8_t nibble) noexcept
{
    FieldEnd  end = FieldEnd::Open;



    switch (field.state)
    {
        case FieldState::Idle:
            field.state = (nibble == kAddrMarkPrologue0) ? FieldState::SawD5 : FieldState::Idle;
            break;

        case FieldState::SawD5:
            if (nibble == kAddrMarkPrologue1)
            {
                field.state = FieldState::SawAA;
            }
            else if (nibble != kAddrMarkPrologue0)
            {
                field.state = FieldState::Idle;
            }

            break;

        case FieldState::SawAA:
            if (nibble == kDataMarkPrologue2)
            {
                field.state = FieldState::Body;
                field.count = 0;
            }
            else
            {
                field.state = (nibble == kAddrMarkPrologue0) ? FieldState::SawD5 : FieldState::Idle;
            }

            break;

        case FieldState::Body:
            if (nibble == kAddrMarkPrologue0)
            {
                field.state = FieldState::SawD5;
                end         = FieldEnd::CutOff;
                break;
            }

            field.nibbles[field.count] = nibble;
            field.count++;

            if (field.count >= 2 && field.nibbles[field.count - 2] == kSectorEpilogue0 && nibble == kSectorEpilogue1)
            {
                field.count -= 2;
                field.state  = FieldState::Idle;
                end          = (field.count == kBodyNibbles62 || field.count == kBodyNibbles53) ? FieldEnd::Complete : FieldEnd::CutOff;
            }
            else if (field.count >= kMaxFieldNibbles)
            {
                field.state = FieldState::Idle;
                end         = FieldEnd::CutOff;
            }

            break;
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepDataMarkState
//
//  The read side's data field: its start notes the address it follows,
//  its end decodes it or reports it cut off.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::StepDataMarkState (uint8_t nibble, Word instruction) noexcept
{
    FieldState  before = m_read.state;
    FieldEnd    end    = StepField (m_read, nibble);



    if (before == FieldState::SawAA && m_read.state == FieldState::Body)
    {
        BeginReadField();
    }

    if (end == FieldEnd::Complete)
    {
        FinishReadField (instruction);
    }
    else if (end == FieldEnd::CutOff)
    {
        FireCutOff();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BeginReadField
//
//  A data field takes the address field read just before it. Without one,
//  it is an orphan unless a gap came after the last address field, and the
//  read test compares against the instruction that read the field's
//  prologue.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::BeginReadField() noexcept
{
    m_readTrack              = m_isAddressPending ? m_cachedTrack  : -1;
    m_readSector             = m_isAddressPending ? m_cachedSector : -1;
    m_readVolume             = m_isAddressPending ? m_cachedVolume : -1;
    m_readAddressInstruction = m_isAddressPending ? m_addressInstruction : m_prologueInstruction;
    m_isRead13               = m_isAddressPending && m_isAddress13;
    m_isReadOrphan           = !m_isAddressPending && !m_isGapSinceAddress;
    m_isReadReported         = false;
    m_isAddressPending       = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishReadField
//
//  A complete field not reported at its checksum nibble: an orphan, or one
//  whose length its address field did not set. An orphan is reported
//  however it was read. Any other field is reported only when an
//  instruction other than its prologue's reads its epilogue: a search that
//  read the whole field passed over it.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::FinishReadField (Word instruction) noexcept
{
    bool  isRead = m_isReadOrphan || instruction == 0 || instruction != m_readAddressInstruction;



    if (!m_isReadReported && isRead)
    {
        ReportReadField();
    }

    m_isReadReported = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReportReadField
//
//  The field's bytes, as a sector read, a data checksum error or an
//  orphan; the field ends at its checksum nibble.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::ReportReadField() noexcept
{
    std::array<Byte, 256>  bytes  = {};
    bool                   isGood = false;



    if (!m_eventSinks.IsAny() || !TryDecode (m_read, bytes, isGood))
    {
        return;
    }

    m_eventSinks.ForEach ([&] (IDisk2EventSink & sink)
    {
        if (m_isReadOrphan)
        {
            sink.OnDataWithoutAddress (bytes);
        }
        else if (!isGood)
        {
            sink.OnDataChecksumError (m_readTrack, m_readSector, m_readVolume, bytes);
        }
        else
        {
            sink.OnDataMarkRead (m_readTrack, m_readSector, m_readVolume, bytes);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FireCutOff
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::FireCutOff() noexcept
{
    if (m_eventSinks.IsAny())
    {
        m_eventSinks.ForEach ([&] (IDisk2EventSink & sink) { sink.OnDataFieldCutOff (m_readTrack, m_readSector, m_readVolume); });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TryDecode
//
//  The field's length picks the encoding; the last body nibble is the
//  checksum. False for a field of neither length.
//
////////////////////////////////////////////////////////////////////////////////

bool Disk2AddressMarkWatcher::TryDecode (const DataField & field, std::array<Byte, 256> & outBytes, bool & outIsGood)
{
    DataFieldDecode  decode;
    DiskFieldKind    kind   = DiskFieldKind::Sixteen;



    if (field.count != kBodyNibbles62 && field.count != kBodyNibbles53)
    {
        return false;
    }

    kind = (field.count == kBodyNibbles62) ? DiskFieldKind::Sixteen : DiskFieldKind::Thirteen;

    DiskFieldFormat::DecodeData (kind, std::span<const Byte> (field.nibbles.data(), field.count - 1), field.nibbles[field.count - 1], decode);

    outBytes  = decode.bytes;
    outIsGood = decode.isChecksumGood;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StepWriteState
//
//  The write-side data field, run on the nibbles the program writes. A
//  complete field fires OnDataMarkWrite with its bytes and the address
//  field read last, which is the one RWTS found before it switched to
//  writing. Written address fields (a format) fire nothing.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::StepWriteState (uint8_t nibble) noexcept
{
    std::array<Byte, 256>  bytes  = {};
    bool                   isGood = false;



    if (StepField (m_write, nibble) != FieldEnd::Complete || !m_eventSinks.IsAny() || !TryDecode (m_write, bytes, isGood))
    {
        return;
    }

    m_eventSinks.ForEach ([&] (IDisk2EventSink & sink) { sink.OnDataMarkWrite (m_cachedTrack, m_cachedSector, m_cachedVolume, bytes); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveField
//
//  The field's state, its count, and its whole buffer: the nibbles read so
//  far, then zeros. The saved size is the same whatever the field's
//  progress, so successive keyframes of a turning disk keep one size and
//  pack as differences against their group's whole snapshot.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2AddressMarkWatcher::SaveField (StateWriter & writer, const DataField & field)
{
    uint32_t  i = 0;



    writer.WriteByte   ((Byte) field.state);
    writer.WriteUInt32 (field.count);
    writer.WriteBytes  (field.nibbles.data(), field.count);

    for (i = field.count; i < kMaxFieldNibbles; i++)
    {
        writer.WriteByte (0);
    }

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadField
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2AddressMarkWatcher::LoadField (StateReader & reader, DataField & field, uint16_t version)
{
    HRESULT   hr    = S_OK;
    Byte      state = 0;
    uint32_t  count = 0;
    uint32_t  saved = 0;



    reader.ReadByte   (state);
    reader.ReadUInt32 (count);

    //  A field in its body has room for the next nibble.
    CBREx (state <= (Byte) FieldState::Body && count <= kMaxFieldNibbles, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (state != (Byte) FieldState::Body || count < kMaxFieldNibbles,  HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    // From version 4 the whole buffer is saved, zeros past count, so the
    // state is the same size whatever the field's progress.
    saved = (version >= kFixedFieldVersion) ? kMaxFieldNibbles : count;

    field.nibbles.fill (0);
    reader.ReadBytes (field.nibbles.data(), saved);

    field.state = (FieldState) state;
    field.count = count;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2AddressMarkWatcher::SaveState (StateWriter & writer) const
{
    HRESULT  hr = S_OK;



    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteByte   ((Byte) m_addrState);
    writer.WriteByte   (m_volHi);
    writer.WriteByte   (m_volLo);
    writer.WriteByte   (m_trkHi);
    writer.WriteByte   (m_trkLo);
    writer.WriteByte   (m_secHi);
    writer.WriteByte   (m_secLo);
    writer.WriteByte   (m_chkHi);

    writer.WriteUInt32 ((uint32_t) m_cachedSector);
    writer.WriteUInt32 ((uint32_t) m_cachedTrack);
    writer.WriteUInt32 ((uint32_t) m_cachedVolume);
    writer.WriteBool   (m_isAddressPending);
    writer.WriteBool   (m_isGapSinceAddress);

    hr = SaveField (writer, m_read);
    CHR (hr);

    writer.WriteUInt32 ((uint32_t) m_readTrack);
    writer.WriteUInt32 ((uint32_t) m_readSector);
    writer.WriteUInt32 ((uint32_t) m_readVolume);
    writer.WriteBool   (m_isReadOrphan);

    hr = SaveField (writer, m_write);
    CHR (hr);

    writer.WriteUInt64 (m_lastCycle);
    writer.WriteUInt32 (m_stallNibbles);
    writer.WriteBool   (m_isStallFired);
    writer.WriteUInt32 ((uint32_t) m_quarterTrack);

    writer.WriteUInt32 (m_prologueInstruction);
    writer.WriteUInt32 (m_addressInstruction);
    writer.WriteUInt32 (m_readAddressInstruction);
    writer.WriteBool   (m_isPrologue13);
    writer.WriteBool   (m_isAddress13);
    writer.WriteBool   (m_isRead13);
    writer.WriteBool   (m_isReadReported);

    hr = writer.EndSection();
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
//  Reads into a watcher of its own and checks each machine's state against
//  its range before committing anything. A version 1 state, from before the
//  fields' nibbles were saved, loads its address-field machine and caches,
//  and both data fields start at Idle.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Disk2AddressMarkWatcher::LoadState (StateReader & reader)
{
    HRESULT                  hr            = S_OK;
    uint16_t                 version       = 0;
    Disk2AddressMarkWatcher  loaded;
    Byte                     addrState     = 0;
    uint32_t                 cachedSector  = 0;
    uint32_t                 cachedTrack   = 0;
    uint32_t                 cachedVolume  = 0;
    uint32_t                 readTrack     = 0;
    uint32_t                 readSector    = 0;
    uint32_t                 readVolume    = 0;
    uint32_t                 quarterTrack  = 0;
    Byte                     skippedByte   = 0;
    uint32_t                 skippedWord   = 0;
    uint32_t                 prologueAt    = 0;
    uint32_t                 addressAt     = 0;
    uint32_t                 readAddressAt = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadByte (addrState);
    reader.ReadByte (loaded.m_volHi);
    reader.ReadByte (loaded.m_volLo);
    reader.ReadByte (loaded.m_trkHi);
    reader.ReadByte (loaded.m_trkLo);
    reader.ReadByte (loaded.m_secHi);
    reader.ReadByte (loaded.m_secLo);
    reader.ReadByte (loaded.m_chkHi);

    if (version >= 2)
    {
        reader.ReadUInt32 (cachedSector);
        reader.ReadUInt32 (cachedTrack);
        reader.ReadUInt32 (cachedVolume);
        reader.ReadBool   (loaded.m_isAddressPending);
        reader.ReadBool   (loaded.m_isGapSinceAddress);

        hr = LoadField (reader, loaded.m_read, version);
        CHR (hr);

        reader.ReadUInt32 (readTrack);
        reader.ReadUInt32 (readSector);
        reader.ReadUInt32 (readVolume);
        reader.ReadBool   (loaded.m_isReadOrphan);

        hr = LoadField (reader, loaded.m_write, version);
        CHR (hr);

        reader.ReadUInt64 (loaded.m_lastCycle);
    }
    else
    {
        // Version 1: the data machine and its peek window, the caches, then
        // the write machine and its window.
        reader.ReadByte   (skippedByte);
        reader.ReadUInt32 (skippedWord);
        reader.ReadByte   (skippedByte);
        reader.ReadByte   (skippedByte);
        reader.ReadByte   (skippedByte);
        reader.ReadUInt32 (cachedSector);
        reader.ReadUInt32 (cachedTrack);
        reader.ReadUInt32 (cachedVolume);
        reader.ReadByte   (skippedByte);
        reader.ReadUInt32 (skippedWord);
        reader.ReadByte   (skippedByte);
        reader.ReadByte   (skippedByte);
        reader.ReadByte   (skippedByte);
    }

    reader.ReadUInt32 (loaded.m_stallNibbles);
    reader.ReadBool   (loaded.m_isStallFired);
    reader.ReadUInt32 (quarterTrack);

    //  Version 3 adds the read test's instructions; a field under way in an
    //  older state is reported at its checksum nibble or, past it, at its
    //  epilogue.
    if (version >= 3)
    {
        reader.ReadUInt32 (prologueAt);
        reader.ReadUInt32 (addressAt);
        reader.ReadUInt32 (readAddressAt);
        reader.ReadBool   (loaded.m_isPrologue13);
        reader.ReadBool   (loaded.m_isAddress13);
        reader.ReadBool   (loaded.m_isRead13);
        reader.ReadBool   (loaded.m_isReadReported);
    }


    hr = reader.EndSection();
    CHR (hr);

    CBREx (addrState              <= (Byte) AddrState::ChkLo, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    CBREx (loaded.m_stallNibbles  <= kStallNibbles,           HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    loaded.m_addrState    = (AddrState) addrState;
    loaded.m_cachedSector = (int) cachedSector;
    loaded.m_cachedTrack  = (int) cachedTrack;
    loaded.m_cachedVolume = (int) cachedVolume;
    loaded.m_readTrack    = (int) readTrack;
    loaded.m_readSector   = (int) readSector;
    loaded.m_readVolume   = (int) readVolume;
    loaded.m_quarterTrack = (int) quarterTrack;
    loaded.m_prologueInstruction    = (Word) prologueAt;
    loaded.m_addressInstruction     = (Word) addressAt;
    loaded.m_readAddressInstruction = (Word) readAddressAt;
    loaded.m_eventSinks   = m_eventSinks;

    *this = loaded;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResetState
//
//  Every machine back to Idle and the caches to unknown, as at power-on.
//  The listeners are set again after the reset.
//
////////////////////////////////////////////////////////////////////////////////

void Disk2AddressMarkWatcher::ResetState() noexcept
{
    ObserverSlots<IDisk2EventSink>  sinks = m_eventSinks;



    *this        = Disk2AddressMarkWatcher();
    m_eventSinks = sinks;
}
