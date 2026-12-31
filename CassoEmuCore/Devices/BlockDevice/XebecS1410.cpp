#include "Pch.h"

#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Debugger/IDiagnosticsProvider.h"
#include "Devices/BlockDevice/XebecS1410.h"




static constexpr Byte      s_kLunShift     = 5;
static constexpr Byte      s_kAddressMask  = 0x1F;
static constexpr uint32_t  s_kCountOf0     = 256;
static constexpr Byte      s_kEccBurst     = 11;





////////////////////////////////////////////////////////////////////////////////
//
//  XebecS1410
//
////////////////////////////////////////////////////////////////////////////////

XebecS1410::XebecS1410 (int slot, uint16_t cylinders, Byte heads) :
    m_slot         (slot),
    m_sectorBuffer (kSectorBytes, 0)
{
    SetGeometry (cylinders, heads);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetGeometry
//
//  The drive model's parameters, as initialize drive characteristics would
//  set them.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::SetGeometry (uint16_t cylinders, Byte heads)
{
    m_parameters.cylinders           = cylinders;
    m_parameters.heads               = heads;
    m_parameters.reducedWriteCurrent = cylinders;
    m_parameters.precompensation     = cylinders;
    m_parameters.eccBurst            = s_kEccBurst;

    ApplyMechanics();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetRealTiming
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::SetRealTiming (bool isOn, uint32_t cpuClockHz)
{
    m_realTiming = isOn;
    m_clockHz    = cpuClockHz;
    m_readyCycle = 0;

    ApplyMechanics();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyMechanics
//
//  Both Siders have 612-cylinder drives of the Seagate ST-225 class: 20 ms
//  track to track and 65 ms average, from Seagate's ST-225 manual. The
//  S1410's overhead and the Sider's interleave aren't documented, so they
//  are estimates.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::ApplyMechanics()
{
    DriveMechanics  mechanics;



    mechanics.cylinders       = m_parameters.cylinders;
    mechanics.heads           = m_parameters.heads;
    mechanics.sectorsPerTrack = kSectorsPerTrack;
    mechanics.interleave      = 1;
    mechanics.rpm             = 3600;
    mechanics.trackToTrackMs  = 20;
    mechanics.averageSeekMs   = 65;
    mechanics.overheadMs      = 2;

    m_timing.SetMechanics (mechanics, m_clockHz);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsRequesting
//
//  REQ waits for the drive with real timing on.
//
////////////////////////////////////////////////////////////////////////////////

bool XebecS1410::IsRequesting() const
{
    return m_phase != SasiPhase::Idle && (!m_realTiming || GetNow() >= m_readyCycle);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Delay
//
//  The drive is busy for `cycles` from now, with real timing on.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::Delay (uint64_t cycles)
{
    if (m_realTiming)
    {
        m_readyCycle = GetNow() + cycles;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSectorCount
//
//  The drive's sectors at its cylinders and heads.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t XebecS1410::GetSectorCount() const
{
    return (uint32_t) m_parameters.cylinders * m_parameters.heads * kSectorsPerTrack;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Select
//
//  SEL with the controller's ID bit on the data lines starts the command
//  phase.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::Select (Byte dataLines)
{
    if (m_phase != SasiPhase::Idle || (dataLines & m_idBit) == 0)
    {
        return;
    }

    m_command.clear();
    m_phase = SasiPhase::Command;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResetController
//
//  The reset line returns the controller to idle from any phase, and drops
//  the transfer in progress.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::ResetController()
{
    HRESULT  hr = m_media.Flush();



    IGNORE_RETURN_VALUE (hr, S_OK);

    m_phase    = SasiPhase::Idle;
    m_position = 0;
    m_command.clear();
    m_buffer.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteByte
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::WriteByte (Byte value)
{
    if (m_phase == SasiPhase::Command)
    {
        m_command.push_back (value);

        if (m_command.size() == kCommandBytes)
        {
            RunCommand();
        }
    }
    else if (m_phase == SasiPhase::DataOut)
    {
        m_buffer[m_position++] = value;

        if (m_position == m_buffer.size())
        {
            FinishDataOut();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadByte
//
//  The next data byte, then the status byte, then the message byte, each
//  read moving the controller on.
//
////////////////////////////////////////////////////////////////////////////////

Byte XebecS1410::ReadByte()
{
    Byte  value = 0;



    switch (m_phase)
    {
        case SasiPhase::DataIn:
            value = m_buffer[m_position++];

            if (m_position == m_buffer.size())
            {
                m_phase = SasiPhase::Status;
            }

            break;

        case SasiPhase::Status:
            value   = m_status;
            m_phase = SasiPhase::Message;
            break;

        case SasiPhase::Message:
            m_phase = SasiPhase::Idle;
            break;

        default:
            break;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetCommandSector
//
////////////////////////////////////////////////////////////////////////////////

uint32_t XebecS1410::GetCommandSector() const
{
    return ((uint32_t) (m_command[1] & s_kAddressMask) << 16) | ((uint32_t) m_command[2] << 8) | m_command[3];
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDataOutLength
//
//  The bytes the host sends for the command, or 0.
//
////////////////////////////////////////////////////////////////////////////////

size_t XebecS1410::GetDataOutLength() const
{
    size_t  count = (m_command[4] == 0) ? s_kCountOf0 : m_command[4];



    switch (m_command[0])
    {
        case kCmdWrite:
            return count * kSectorBytes;

        case kCmdWriteLong:
            return kSectorBytes + kEccBytes;

        case kCmdInitializeDrive:
            return kParameterBytes;

        case kCmdFormatAlternate:
            return kAlternateBytes;

        case kCmdWriteBuffer:
            return kSectorBytes;

        default:
            return 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunCommand
//
//  A command that needs the drive fails as not ready on a unit other than
//  0 or with no image. An unknown code fails as an invalid command.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::RunCommand()
{
    Byte      code       = m_command[0];
    uint32_t  sector     = GetCommandSector();
    uint32_t  count      = m_command[4] == 0 ? s_kCountOf0 : m_command[4];
    bool      isLunZero  = (m_command[1] >> s_kLunShift) == 0;
    bool      isReady    = isLunZero && m_media.IsAttached();
    bool      needsDrive = false;



    switch (code)
    {
        case kCmdTestDriveReady:
        case kCmdRecalibrate:
        case kCmdFormatDrive:
        case kCmdCheckTrackFormat:
        case kCmdFormatTrack:
        case kCmdRead:
        case kCmdWrite:
        case kCmdSeek:
        case kCmdReadLong:
        case kCmdWriteLong:
            needsDrive = true;
            break;

        default:
            break;
    }

    if (needsDrive && !isReady)
    {
        if (isLunZero)
        {
            EmitNotReady (code, sector, count);
        }

        Complete (kSenseNotReady, sector, false);
        return;
    }

    switch (code)
    {
        case kCmdTestDriveReady:
        case kCmdRamDiagnostic:
        case kCmdDriveDiagnostic:
        case kCmdControllerDiagnose:
            Complete (kSenseNone, 0, false);
            break;

        case kCmdRecalibrate:
            RunSeek (0);
            break;

        case kCmdSeek:
            RunSeek (sector);
            break;

        case kCmdRequestSense:
            m_buffer.assign (std::begin (m_sense), std::end (m_sense));
            std::fill (std::begin (m_sense), std::end (m_sense), (Byte) 0);
            StartDataIn();
            break;

        case kCmdFormatDrive:
        case kCmdFormatTrack:
            RunFormat (code, sector);
            break;

        case kCmdCheckTrackFormat:
            Complete (CheckRange (sector, 1), sector, true);
            break;

        case kCmdRead:
        case kCmdWrite:
            RunTransfer (code, sector, count);
            break;

        case kCmdReadLong:
        case kCmdWriteLong:
            RunTransfer (code, sector, 1);
            break;

        case kCmdInitializeDrive:
            StartDataOut();
            break;

        case kCmdReadEccBurst:
            m_buffer.assign (1, m_parameters.eccBurst);
            StartDataIn();
            break;

        case kCmdFormatAlternate:
            StartDataOut();
            break;

        case kCmdWriteBuffer:
            StartDataOut();
            break;

        case kCmdReadBuffer:
            m_buffer = m_sectorBuffer;
            StartDataIn();
            break;

        default:
            Complete (kSenseInvalidCommand, 0, false);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunTransfer
//
//  A read builds its data now; a write waits for its data. A range past the
//  drive's last sector fails with no data moved.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::RunTransfer (Byte code, uint32_t sector, uint32_t count)
{
    bool    isLong  = code == kCmdReadLong || code == kCmdWriteLong;
    bool    isRead  = code == kCmdRead || code == kCmdReadLong;
    size_t  stride  = kSectorBytes + (isLong ? kEccBytes : 0);
    Byte    sense   = CheckRange (sector, count);



    if (sense != kSenseNone)
    {
        Emit (isRead ? BlockDeviceOp::Read : BlockDeviceOp::Write, sector, count, sense);
        Complete (sense, sector, true);
        return;
    }

    if (!isRead)
    {
        StartDataOut();
        return;
    }

    sense = ReadSectors (sector, count, isLong ? kEccBytes : 0);
    Emit (BlockDeviceOp::Read, sector, count, sense, GetData (sense, count));
    Delay (m_timing.GetAccessCycles (GetNow(), sector, count));

    if (sense != kSenseNone)
    {
        Complete (sense, sector, true);
        return;
    }

    StartDataIn();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetData
//
//  The sectors a command moved, in the buffer, for its event; none for a
//  failure.
//
////////////////////////////////////////////////////////////////////////////////

std::span<const Byte> XebecS1410::GetData (Byte sense, uint32_t count) const
{
    return (sense == kSenseNone) ? std::span<const Byte> (m_buffer).first (std::min (m_buffer.size(), (size_t) count * kSectorBytes)) : std::span<const Byte>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunFormat
//
//  Format drive fills from the command's sector to the drive's end; format
//  track fills the track the sector is on.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::RunFormat (Byte code, uint32_t sector)
{
    uint32_t  limit = std::min (GetSectorCount(), GetImageSectors());
    uint32_t  first = sector;
    uint32_t  count = 0;
    Byte      sense = kSenseNone;



    if (code == kCmdFormatTrack)
    {
        first = sector - sector % kSectorsPerTrack;
        count = kSectorsPerTrack;
    }
    else
    {
        count = first < limit ? limit - first : 1;
    }

    sense = CheckRange (first, count);

    if (sense == kSenseNone)
    {
        sense = FillSectors (first, count);
    }

    Emit (BlockDeviceOp::Format, first, count, sense);
    Delay (m_timing.GetAccessCycles (GetNow(), first, count));
    Complete (sense, first, sense != kSenseNone);
}





////////////////////////////////////////////////////////////////////////////////
//
//  RunSeek
//
//  A seek is reported for the drive's sound.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::RunSeek (uint32_t sector)
{
    Byte  sense = CheckRange (sector, 1);



    Emit (BlockDeviceOp::Seek, sector, 0, sense);
    Delay (m_timing.GetSeekCycles (sector));
    Complete (sense, sector, sense != kSenseNone);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishDataOut
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::FinishDataOut()
{
    Byte      code   = m_command[0];
    uint32_t  sector = GetCommandSector();
    uint32_t  count  = m_command[4] == 0 ? s_kCountOf0 : m_command[4];
    Byte      sense  = kSenseNone;



    switch (code)
    {
        case kCmdWrite:
            sense = WriteSectors (sector, count, kSectorBytes);
            Emit (BlockDeviceOp::Write, sector, count, sense, GetData (sense, count));
            Delay (m_timing.GetAccessCycles (GetNow(), sector, count));
            break;

        case kCmdWriteLong:
            sense = WriteSectors (sector, 1, kSectorBytes + kEccBytes);
            Emit (BlockDeviceOp::Write, sector, 1, sense, GetData (sense, 1));
            Delay (m_timing.GetAccessCycles (GetNow(), sector, 1));
            break;

        case kCmdInitializeDrive:
            m_parameters.cylinders           = (uint16_t) ((m_buffer[0] << 8) | m_buffer[1]);
            m_parameters.heads               = m_buffer[2];
            m_parameters.reducedWriteCurrent = (uint16_t) ((m_buffer[3] << 8) | m_buffer[4]);
            m_parameters.precompensation     = (uint16_t) ((m_buffer[5] << 8) | m_buffer[6]);
            m_parameters.eccBurst            = m_buffer[7];
            ApplyMechanics();
            break;

        case kCmdWriteBuffer:
            m_sectorBuffer = m_buffer;
            break;

        default:
            break;
    }

    Complete (sense, sector, sense != kSenseNone);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartDataIn
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::StartDataIn()
{
    m_status   = 0;
    m_position = 0;
    m_phase    = m_buffer.empty() ? SasiPhase::Status : SasiPhase::DataIn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartDataOut
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::StartDataOut()
{
    m_buffer.assign (GetDataOutLength(), 0);
    m_position = 0;
    m_phase    = SasiPhase::DataOut;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Complete
//
//  The status phase, with the error bit and the sense data set for an
//  error.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::Complete (Byte sense, uint32_t sector, bool isAddressValid)
{
    Byte  lun = (Byte) (m_command[1] >> s_kLunShift);



    m_status = 0;

    if (sense != kSenseNone)
    {
        m_status   = kStatusError;
        m_sense[0] = (Byte) (sense | (isAddressValid ? kSenseAddressValid : 0));
        m_sense[1] = (Byte) ((lun << s_kLunShift) | ((sector >> 16) & s_kAddressMask));
        m_sense[2] = (Byte) (sector >> 8);
        m_sense[3] = (Byte) sector;
    }

    m_buffer.clear();
    m_position = 0;
    m_phase    = SasiPhase::Status;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckRange
//
//  The illegal address code for sectors past the drive's last or the
//  image's.
//
////////////////////////////////////////////////////////////////////////////////

Byte XebecS1410::CheckRange (uint32_t sector, uint32_t count) const
{
    uint64_t  end   = (uint64_t) sector + count;
    uint32_t  limit = std::min (GetSectorCount(), GetImageSectors());



    return end > limit ? kSenseIllegalAddress : kSenseNone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadSector
//
//  A 256-byte sector is half of a 512-byte block of the image.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT XebecS1410::ReadSector (uint32_t sector, std::span<Byte> outBytes)
{
    HRESULT            hr    = S_OK;
    std::vector<Byte>  block (BlockDeviceMedia::kBlockBytes, 0);



    hr = m_media.ReadBlock (sector / 2, block);
    CHR (hr);

    std::copy_n (block.begin() + (sector % 2) * kSectorBytes, kSectorBytes, outBytes.begin());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteSector
//
////////////////////////////////////////////////////////////////////////////////

HRESULT XebecS1410::WriteSector (uint32_t sector, std::span<const Byte> bytes)
{
    HRESULT            hr    = S_OK;
    std::vector<Byte>  block (BlockDeviceMedia::kBlockBytes, 0);



    hr = m_media.ReadBlock (sector / 2, block);
    CHR (hr);

    std::copy_n (bytes.begin(), kSectorBytes, block.begin() + (sector % 2) * kSectorBytes);

    hr = m_media.WriteBlock (sector / 2, block);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReadSectors
//
//  The sectors into the data buffer, each followed by `trailing` ECC bytes
//  of zero.
//
////////////////////////////////////////////////////////////////////////////////

Byte XebecS1410::ReadSectors (uint32_t sector, uint32_t count, size_t trailing)
{
    HRESULT  hr     = S_OK;
    size_t   stride = kSectorBytes + trailing;



    m_buffer.assign ((size_t) count * stride, 0);

    for (uint32_t i = 0; i < count; i++)
    {
        hr = ReadSector (sector + i, std::span<Byte> (m_buffer).subspan (i * stride, kSectorBytes));

        if (FAILED (hr))
        {
            return kSenseDataError;
        }
    }

    return kSenseNone;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WriteSectors
//
//  The data buffer's sectors, `stride` bytes apart, to the image.
//
////////////////////////////////////////////////////////////////////////////////

Byte XebecS1410::WriteSectors (uint32_t sector, uint32_t count, size_t stride)
{
    HRESULT  hr    = S_OK;
    Byte     sense = kSenseNone;



    for (uint32_t i = 0; i < count && sense == kSenseNone; i++)
    {
        hr = WriteSector (sector + i, std::span<const Byte> (m_buffer).subspan (i * stride, kSectorBytes));

        if (FAILED (hr))
        {
            sense = kSenseWriteFault;
        }
    }

    hr = m_media.Flush();

    //  When another program changed the file, the sectors are in memory, and
    //  the user picks what to do with the disk.
    if (FAILED (hr) && hr != HRESULT_FROM_WIN32 (ERROR_FILE_INVALID) && sense == kSenseNone)
    {
        sense = kSenseWriteFault;
    }

    return sense;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FillSectors
//
//  The formatter's fill byte over the sectors.
//
////////////////////////////////////////////////////////////////////////////////

Byte XebecS1410::FillSectors (uint32_t sector, uint32_t count)
{
    m_buffer.assign ((size_t) count * kSectorBytes, kFormatFill);

    return WriteSectors (sector, count, kSectorBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitNotReady
//
//  The event for a command that failed because the drive has no image. As on
//  a ready drive, only a read, a write, a seek and a format have one.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::EmitNotReady (Byte code, uint32_t sector, uint32_t count)
{
    switch (code)
    {
        case kCmdRead:
            Emit (BlockDeviceOp::Read, sector, count, kSenseNotReady);
            break;

        case kCmdReadLong:
            Emit (BlockDeviceOp::Read, sector, 1, kSenseNotReady);
            break;

        case kCmdWrite:
            Emit (BlockDeviceOp::Write, sector, count, kSenseNotReady);
            break;

        case kCmdWriteLong:
            Emit (BlockDeviceOp::Write, sector, 1, kSenseNotReady);
            break;

        case kCmdFormatDrive:
        case kCmdFormatTrack:
            Emit (BlockDeviceOp::Format, sector, 1, kSenseNotReady);
            break;

        case kCmdRecalibrate:
            Emit (BlockDeviceOp::Seek, 0, 0, kSenseNotReady);
            break;

        case kCmdSeek:
            Emit (BlockDeviceOp::Seek, sector, 0, kSenseNotReady);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Emit
//
//  The event's blocks are the 512-byte blocks the sectors fall in. The
//  activity cycle is set with or without a sink; cycle 0 is stored as 1.
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::Emit (BlockDeviceOp op, uint32_t sector, uint32_t count, Byte result, std::span<const Byte> data)
{
    BlockDeviceEvent  event;



    event.firstBlock = sector / 2;
    event.blockCount = count == 0 ? 0 : (sector + count - 1) / 2 - sector / 2 + 1;

    m_lastActivity.store (GetNow() == 0 ? 1 : GetNow(), std::memory_order_relaxed);
    m_activity.Record    (op, event.firstBlock, event.blockCount, result, (uint64_t) count * kSectorBytes);

    if (!m_sinks.IsAny())
    {
        return;
    }

    event.cycle      = GetNow();
    event.kind       = BlockDeviceKind::Sider;
    event.slot       = (Byte) m_slot;
    event.unit       = m_unit;
    event.op         = op;
    event.result     = result;
    event.data       = data;

    m_sinks.ForEach ([&event] (IBlockDeviceEventSink & sink) { sink.OnBlockDeviceEvent (event); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT XebecS1410::SaveState (StateWriter & writer) const
{
    writer.WriteByte   (static_cast<Byte> (m_phase));
    writer.WriteUInt32 (static_cast<uint32_t> (m_command.size()));
    writer.WriteBytes  (m_command.data(), m_command.size());
    writer.WriteUInt32 (static_cast<uint32_t> (m_buffer.size()));
    writer.WriteBytes  (m_buffer.data(), m_buffer.size());
    writer.WriteUInt64 (static_cast<uint64_t> (m_position));
    writer.WriteByte   (m_status);
    writer.WriteBytes  (m_sense, kSenseBytes);
    writer.WriteWord   (m_parameters.cylinders);
    writer.WriteByte   (m_parameters.heads);
    writer.WriteWord   (m_parameters.reducedWriteCurrent);
    writer.WriteWord   (m_parameters.precompensation);
    writer.WriteByte   (m_parameters.eccBurst);
    writer.WriteUInt32 (static_cast<uint32_t> (m_sectorBuffer.size()));
    writer.WriteBytes  (m_sectorBuffer.data(), m_sectorBuffer.size());
    writer.WriteUInt32 (m_timing.GetCylinder());
    writer.WriteUInt64 (m_readyCycle);

    m_media.SaveState (writer);

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
//  A phase the controller doesn't have, or a place past the end of the
//  transfer, is bad data. So is a transfer from the host of another length
//  than its command's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT XebecS1410::LoadState (StateReader & reader)
{
    constexpr uint32_t  kMaxBytes = 64 * 1024;
    HRESULT             hr        = S_OK;
    Byte                phase     = 0;
    uint32_t            length    = 0;
    uint64_t            position  = 0;
    uint32_t            cylinder  = 0;
    bool                isInRange = false;
    bool                isMoving  = false;
    bool                isWhole   = false;



    reader.ReadByte   (phase);
    reader.ReadUInt32 (length);

    hr = reader.GetResult();
    CHR (hr);

    CBREx (phase <= static_cast<Byte> (SasiPhase::Message) && length <= kMaxBytes, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_phase = static_cast<SasiPhase> (phase);
    m_command.assign (length, 0);
    reader.ReadBytes  (m_command.data(), m_command.size());
    reader.ReadUInt32 (length);

    hr = reader.GetResult();
    CHR (hr);
    CBREx (length <= kMaxBytes, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_buffer.assign (length, 0);
    reader.ReadBytes  (m_buffer.data(), m_buffer.size());
    reader.ReadUInt64 (position);
    reader.ReadByte   (m_status);
    reader.ReadBytes  (m_sense, kSenseBytes);
    reader.ReadWord   (m_parameters.cylinders);
    reader.ReadByte   (m_parameters.heads);
    reader.ReadWord   (m_parameters.reducedWriteCurrent);
    reader.ReadWord   (m_parameters.precompensation);
    reader.ReadByte   (m_parameters.eccBurst);
    reader.ReadUInt32 (length);

    hr = reader.GetResult();
    CHR (hr);
    isInRange = position <= m_buffer.size() && length <= kMaxBytes;
    CBREx (isInRange, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    isMoving  = m_phase == SasiPhase::DataIn || m_phase == SasiPhase::DataOut;
    isInRange = !isMoving || position < m_buffer.size();
    CBREx (isInRange, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    isWhole = m_phase != SasiPhase::DataOut || (m_command.size() == kCommandBytes && m_buffer.size() == GetDataOutLength());
    CBREx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    m_position = static_cast<size_t> (position);
    m_sectorBuffer.assign (length, 0);
    reader.ReadBytes  (m_sectorBuffer.data(), m_sectorBuffer.size());
    reader.ReadUInt32 (cylinder);
    reader.ReadUInt64 (m_readyCycle);

    hr = reader.GetResult();
    CHR (hr);

    //  The geometry the guest set with Initialize Drive, then the head.
    ApplyMechanics();
    m_timing.SetCylinder (cylinder);

    hr = m_media.LoadState (reader);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  XebecS1410::GetCommandName
//
////////////////////////////////////////////////////////////////////////////////

const char * XebecS1410::GetCommandName (Byte command)
{
    switch (command)
    {
        case kCmdTestDriveReady:     return "test drive ready";
        case kCmdRecalibrate:        return "recalibrate";
        case kCmdRequestSense:       return "request sense";
        case kCmdFormatDrive:        return "format drive";
        case kCmdCheckTrackFormat:   return "check track format";
        case kCmdFormatTrack:        return "format track";
        case kCmdRead:               return "read";
        case kCmdWrite:              return "write";
        case kCmdSeek:               return "seek";
        case kCmdInitializeDrive:    return "initialize drive";
        case kCmdReadEccBurst:       return "read ECC burst";
        case kCmdFormatAlternate:    return "format alternate track";
        case kCmdWriteBuffer:        return "write buffer";
        case kCmdReadBuffer:         return "read buffer";
        case kCmdRamDiagnostic:      return "RAM diagnostic";
        case kCmdDriveDiagnostic:    return "drive diagnostic";
        case kCmdControllerDiagnose: return "controller diagnostic";
        case kCmdReadLong:           return "read long";
        case kCmdWriteLong:          return "write long";
        default:                     return "unknown";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  XebecS1410::AddDiagnostics
//
////////////////////////////////////////////////////////////////////////////////

void XebecS1410::AddDiagnostics (DiagnosticsGroup & group) const
{
    static constexpr const char *  kPhases[] = { "idle", "command", "data in", "data out", "status", "message" };
    using                          Row       = IDiagnosticsProvider;
    Byte                           command   = m_command.empty() ? static_cast<Byte> (0) : m_command[0];



    group.rows.push_back (Row::MakeTextRow ("Phase",    kPhases[static_cast<Byte> (m_phase)]));
    group.rows.push_back (Row::MakeFlagRow ("REQ",      IsRequesting()));
    group.rows.push_back (Row::MakeTextRow ("Command",  m_command.empty() ? std::string ("none") : std::format ("${:02X} {}", command, GetCommandName (command))));
    group.rows.push_back (Row::MakeTextRow ("Position", std::to_string (m_position)));
    group.rows.push_back (Row::MakeHexRow  ("Status",   m_status,   IDiagnosticsProvider::kByteDigits));
    group.rows.push_back (Row::MakeHexRow  ("Sense",    m_sense[0], IDiagnosticsProvider::kByteDigits));
}
