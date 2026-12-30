#include "Pch.h"

#include "Ui/Debugger/Panes/DiskLogText.h"

#include "Core/TextEncoding.h"
#include "Debugger/DeviceEventText.h"
#include "Devices/Disk/DiskImage.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/Panes/EventLogText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetEventLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DiskLogText::GetEventLabel (const Disk2Event & event)
{
    switch (event.type)
    {
        case Disk2EventType::BlockDrive: return GetBlockLabel  (event.payload.block.op);
        case Disk2EventType::Floppy35:   return GetFloppyLabel (event.payload.floppy35.op);
        default:                         return GetDisk2Label  (event.type);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetEventLabels
//
//  Every label there is.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<const wchar_t *> DiskLogText::GetEventLabels()
{
    std::vector<const wchar_t *>  labels = { GetSeekLabel() };



    for (int type = 0; type <= static_cast<int> (Disk2EventType::WriteProtected); type++)
    {
        labels.push_back (GetDisk2Label (static_cast<Disk2EventType> (type)));
    }

    labels.push_back (GetDisk2Label (Disk2EventType::FileChanged));

    for (int op = 0; op <= static_cast<int> (BlockDeviceOp::Eject); op++)
    {
        labels.push_back (GetBlockLabel (static_cast<BlockDeviceOp> (op)));
    }

    for (int op = 0; op <= static_cast<int> (Floppy35Op::DataWrite); op++)
    {
        labels.push_back (GetFloppyLabel (static_cast<Floppy35Op> (op)));
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetDisk2Label
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DiskLogText::GetDisk2Label (Disk2EventType type)
{
    switch (type)
    {
        case Disk2EventType::MotorCommandOn:    return L"Motor command on";
        case Disk2EventType::MotorEngaged:      return L"Motor engaged";
        case Disk2EventType::MotorCommandOff:   return L"Motor command off";
        case Disk2EventType::MotorDisengaged:   return L"Motor disengaged";
        case Disk2EventType::HeadStep:          return L"Head step";
        case Disk2EventType::HeadBump:          return L"Head bump";
        case Disk2EventType::AddrMark:          return L"Address mark";
        case Disk2EventType::DataRead:          return L"Sector read";
        case Disk2EventType::DataWrite:         return L"Sector write";
        case Disk2EventType::AddrChecksumError: return L"Address checksum";
        case Disk2EventType::DataChecksumError: return L"Data checksum";
        case Disk2EventType::DataCutOff:        return L"Data cut off";
        case Disk2EventType::DataNoAddress:     return L"No address field";
        case Disk2EventType::WriteProtected:    return L"Write protected";
        case Disk2EventType::DriveSelect:       return L"Drive select";
        case Disk2EventType::DiskInserted:      return L"Disk inserted";
        case Disk2EventType::DiskEjected:       return L"Disk ejected";
        case Disk2EventType::ReadStall:         return L"Read stall";
        case Disk2EventType::FileChanged:       return L"File changed outside Casso";
        default:                                return L"?";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetBlockLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DiskLogText::GetBlockLabel (BlockDeviceOp op)
{
    switch (op)
    {
        case BlockDeviceOp::Status:  return L"Status";
        case BlockDeviceOp::Read:    return L"Block read";
        case BlockDeviceOp::Write:   return L"Block write";
        case BlockDeviceOp::Format:  return L"Format";
        case BlockDeviceOp::Control: return L"Control";
        case BlockDeviceOp::Init:    return L"Initialize";
        case BlockDeviceOp::SpinUp:  return L"Spin up";
        case BlockDeviceOp::Seek:    return GetSeekLabel();
        case BlockDeviceOp::Attach:  return L"Disk attached";
        case BlockDeviceOp::Eject:   return L"Disk ejected";
    }

    return L"?";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetFloppyLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DiskLogText::GetFloppyLabel (Floppy35Op op)
{
    switch (op)
    {
        case Floppy35Op::MotorOn:     return L"Motor on";
        case Floppy35Op::MotorOff:    return L"Motor off";
        case Floppy35Op::Step:        return L"Head step";
        case Floppy35Op::Side:        return L"Side select";
        case Floppy35Op::Eject:       return L"Disk ejected";
        case Floppy35Op::Insert:      return L"Disk inserted";
        case Floppy35Op::AddressMark: return L"Address mark";
        case Floppy35Op::DataRead:    return L"Block read";
        case Floppy35Op::DataWrite:   return L"Block write";
    }

    return L"?";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::FindDrive
//
////////////////////////////////////////////////////////////////////////////////

DiskLogText::Drive DiskLogText::FindDrive (const Disk2Event & event)
{
    bool            isChange = event.type == Disk2EventType::FileChanged;
    Disk2EventType  type     = isChange ? event.payload.file.drive : event.type;



    if (type == Disk2EventType::BlockDrive)
    {
        return isChange ? Drive { type, event.payload.file.kind,  event.payload.file.unit }
                        : Drive { type, event.payload.block.kind, event.payload.block.unit };
    }

    return { (type == Disk2EventType::Floppy35) ? type : Disk2EventType::DriveSelect, BlockDeviceKind::Scsi, event.drive };
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetDrive
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::GetDrive (const Disk2Event & event)
{
    Drive  drive = FindDrive (event);



    if (drive.type != Disk2EventType::BlockDrive)
    {
        return (drive.unit < 0) ? std::wstring() : std::format (L"{}-inch drive {}", (drive.type == Disk2EventType::Floppy35) ? L"3.5" : L"5.25", drive.unit + 1);
    }

    switch (drive.kind)
    {
        case BlockDeviceKind::Scsi:      return std::format (L"SCSI ID {}", drive.unit);
        case BlockDeviceKind::ProFile:   return L"ProFile";
        case BlockDeviceKind::Sider:     return std::format (L"Sider drive {}", drive.unit + 1);
        case BlockDeviceKind::SmartPort: return std::format (L"SmartPort unit {}", drive.unit);
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::TryGetSector
//
////////////////////////////////////////////////////////////////////////////////

bool DiskLogText::TryGetSector (const Disk2Event & event, int & outTrack, int & outSector)
{
    switch (event.type)
    {
        case Disk2EventType::AddrMark:
        case Disk2EventType::AddrChecksumError:
        case Disk2EventType::DataCutOff:
            outTrack  = event.payload.addrMark.track;
            outSector = event.payload.addrMark.sector;
            return true;

        case Disk2EventType::DataRead:
        case Disk2EventType::DataWrite:
        case Disk2EventType::DataChecksumError:
        case Disk2EventType::DataNoAddress:
            outTrack  = event.payload.dataMark.track;
            outSector = event.payload.dataMark.sector;
            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetLocation
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::GetLocation (const Disk2Event & event)
{
    const Disk2Event::BlockPayload     & block  = event.payload.block;
    const Disk2Event::Floppy35Payload  & floppy = event.payload.floppy35;
    int                                  track  = 0;
    int                                  sector = 0;
    uint32_t                             first  = 0;



    if (TryGetSector (event, track, sector))
    {
        return FormatPlace (track, sector);
    }

    switch (event.type)
    {
        case Disk2EventType::HeadStep:
            return FormatTrack (event.payload.step.newQt);

        case Disk2EventType::HeadBump:
        case Disk2EventType::ReadStall:
            return FormatTrack (event.payload.bump.atQt);

        case Disk2EventType::BlockDrive:
            return (block.op == BlockDeviceOp::Read || block.op == BlockDeviceOp::Write || block.op == BlockDeviceOp::Seek)
                 ? FormatBlocks (block.block, block.block + std::max<uint32_t> (block.count, 1) - 1) : std::wstring();

        case Disk2EventType::Floppy35:
            break;

        default:
            return std::wstring();
    }

    switch (floppy.op)
    {
        case Floppy35Op::Step:
            return std::format (L"Track {}", floppy.track);

        case Floppy35Op::Side:
            return std::format (L"Side {}", floppy.side);

        case Floppy35Op::AddressMark:
        case Floppy35Op::DataRead:
        case Floppy35Op::DataWrite:
            first = DeviceEventText::GetFloppyBlock (floppy.track, floppy.side, floppy.sector);
            return FormatBlocks (first, first);

        default:
            return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetPlaceOrder
//
//  0 for an event without a place.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t DiskLogText::GetPlaceOrder (const Disk2Event & event)
{
    constexpr uint64_t                   kBlocks       = 1ull << 40;
    constexpr int                        kSectorShift  = 8;
    constexpr int                        kQuarterShift = 2;
    const Disk2Event::Floppy35Payload  & floppy        = event.payload.floppy35;
    int                                  track         = 0;
    int                                  sector        = 0;



    if (GetLocation (event).empty())
    {
        return 0;
    }

    if (TryGetSector (event, track, sector))
    {
        return (((uint64_t) std::max (track, 0) << kQuarterShift) << kSectorShift) + (uint64_t) std::max (sector, 0) + 1;
    }

    switch (event.type)
    {
        case Disk2EventType::HeadStep:   return (uint64_t) event.payload.step.newQt << kSectorShift;
        case Disk2EventType::BlockDrive: return kBlocks + event.payload.block.block;
        case Disk2EventType::Floppy35:   return kBlocks + DeviceEventText::GetFloppyBlock (floppy.track, floppy.side, floppy.sector);
        default:                         return (uint64_t) event.payload.bump.atQt << kSectorShift;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetDetail
//
//  What is not in the other columns: where a step came from, a sector's
//  length and first bytes, and what went wrong.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::GetDetail (const Disk2Event & event, const std::vector<Byte> * bytes)
{
    if (HasFilePath (event) && event.type != Disk2EventType::FileChanged)
    {
        return GetFilePath (bytes);
    }

    switch (event.type)
    {
        case Disk2EventType::HeadStep:
            return std::format (L"from track {}", TextEncoding::NarrowToWide (DiskImage::FormatQuarterTrack (event.payload.step.prevQt)));

        case Disk2EventType::AddrMark:
            return (event.payload.addrMark.volume >= 0) ? std::format (L"volume {}", event.payload.addrMark.volume) : std::wstring();

        case Disk2EventType::DataRead:
        case Disk2EventType::DataWrite:
        case Disk2EventType::DataNoAddress:
            return FormatBytes ((size_t) event.payload.dataMark.byteCount, bytes);

        case Disk2EventType::DataChecksumError:
            return L"the checksum doesn't match, " + FormatBytes ((size_t) event.payload.dataMark.byteCount, bytes);

        case Disk2EventType::AddrChecksumError:
            return L"the checksum doesn't match";

        case Disk2EventType::DataCutOff:
            return L"no epilogue at either sector length";

        case Disk2EventType::WriteProtected:
            return L"writing turned on with a write-protected disk in the drive";

        case Disk2EventType::ReadStall:
            return L"no address field in two revolutions";

        case Disk2EventType::FileChanged:
            return GetFileDetail (event.payload.file, bytes);

        case Disk2EventType::BlockDrive:
            return GetBlockDetail (event.payload.block, bytes);

        case Disk2EventType::Floppy35:
            return GetFloppyDetail (event.payload.floppy35, bytes);

        default:
            return std::wstring();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetFilePath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::GetFilePath (const std::vector<Byte> * bytes)
{
    return (bytes != nullptr) ? TextEncoding::Utf8ToWide (std::string (bytes->begin(), bytes->end())) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::HasFilePath
//
////////////////////////////////////////////////////////////////////////////////

bool DiskLogText::HasFilePath (const Disk2Event & event)
{
    switch (event.type)
    {
        case Disk2EventType::FileChanged:
        case Disk2EventType::DiskInserted:
        case Disk2EventType::DiskEjected:
            return true;

        case Disk2EventType::BlockDrive:
            return event.payload.block.op == BlockDeviceOp::Attach || event.payload.block.op == BlockDeviceOp::Eject;

        case Disk2EventType::Floppy35:
            return event.payload.floppy35.op == Floppy35Op::Insert || event.payload.floppy35.op == Floppy35Op::Eject;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetFileDetail
//
//  "Work.dsk, saved 12/29/2026 10:42:07.123 AM. Casso loaded the new version."
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::GetFileDetail (const Disk2Event::FilePayload & event, const std::vector<Byte> * bytes)
{
    std::wstring  text    = std::filesystem::path (GetFilePath (bytes)).filename().wstring();
    std::wstring  time    = EventLogText::FormatTime (event.modified);
    FILETIME      utc     = { (DWORD) event.modified, (DWORD) (event.modified >> 32) };
    FILETIME      local   = {};
    SYSTEMTIME    date    = {};
    wchar_t       day[40] = {};



    if (!time.empty() && FileTimeToLocalFileTime (&utc, &local) && FileTimeToSystemTime (&local, &date) &&
        GetDateFormatEx (LOCALE_NAME_USER_DEFAULT, DATE_SHORTDATE, &date, nullptr, day, (int) std::size (day), nullptr) > 0)
    {
        text += std::format (L", saved {} {}", day, time);
    }

    return text + L". " + GetFileAction ((ChangeAction) event.action);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetFileAction
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DiskLogText::GetFileAction (ChangeAction action)
{
    switch (action)
    {
        case ChangeAction::ReloadInPlace: return L"Casso loaded the new version.";
        case ChangeAction::Restart:       return L"Casso loaded the new version and restarted the machine.";
        case ChangeAction::Ask:           return L"Casso asked which version to use.";
        case ChangeAction::Conflict:      return L"Casso couldn't save its version to another file, so it asked where to save it.";
        case ChangeAction::Unusable:      return L"The changed file isn't a disk image this drive can use.";
        case ChangeAction::Deleted:       return L"The file is gone.";
        case ChangeAction::KeepHeld:      return L"Casso kept its version.";
        case ChangeAction::PreserveCopy:  return L"Casso saved its version to another file.";
        case ChangeAction::Discard:       return L"Casso discarded its version.";
        case ChangeAction::Ignore:        break;
    }

    return L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetBlockDetail
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::GetBlockDetail (const Disk2Event::BlockPayload & event, const std::vector<Byte> * bytes)
{
    if (event.result != 0)
    {
        return std::format (L"error ${:02X}", event.result);
    }

    return (bytes != nullptr) ? FormatBytes (bytes->size(), bytes) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetFloppyDetail
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::GetFloppyDetail (const Disk2Event::Floppy35Payload & event, const std::vector<Byte> * bytes)
{
    std::wstring  place = std::format (L"track {}, side {}, sector {}", event.track, event.side, event.sector);



    if (event.op != Floppy35Op::DataRead && event.op != Floppy35Op::DataWrite)
    {
        return (event.op == Floppy35Op::AddressMark) ? place : std::wstring();
    }

    return (bytes != nullptr) ? place + L", " + FormatBytes (bytes->size(), bytes) : place;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::FormatBytes
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::FormatBytes (size_t count, const std::vector<Byte> * bytes)
{
    std::wstring  text = DebuggerStatusText::FormatCount (count) + L" bytes";



    for (size_t i = 0; bytes != nullptr && i < bytes->size() && i < kDetailBytes; i++)
    {
        text += std::format (L" {:02X}", (*bytes)[i]);
    }

    return (bytes != nullptr && bytes->size() > kDetailBytes) ? text + L" ..." : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::FormatPlace
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::FormatPlace (int track, int sector)
{
    if (track < 0)
    {
        return (sector < 0) ? std::wstring() : std::format (L"Sector {}, track unknown", sector);
    }

    return (sector < 0) ? std::format (L"Track {}, sector unknown", track) : std::format (L"Track {}, sector {}", track, sector);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::FormatTrack
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::FormatTrack (int quarterTrack)
{
    return L"Track " + TextEncoding::NarrowToWide (DiskImage::FormatQuarterTrack (quarterTrack));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::FormatBlocks
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::FormatBlocks (uint32_t first, uint32_t last)
{
    return (first == last) ? std::format (L"Block {}", first) : std::format (L"Blocks {}-{}", first, last);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogText::GetHexDump
//
//  kDumpBytes to a line: the offset, the bytes, then the bytes as Apple II
//  text with the high bit dropped, "." for a control character. Each row on
//  screen has one in its tip each time the list paints, so its digits are
//  from a table, not from std::format.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogText::GetHexDump (const std::vector<Byte> & bytes)
{
    constexpr size_t  kSectorBytes = 256;
    constexpr Byte    kHighBit     = 0x80;
    constexpr Byte    kFirstPrint  = 0x20;
    constexpr Byte    kDelete      = 0x7F;
    constexpr size_t  kLineChars   = 2 * sizeof ("000: ") + 4 * kDumpBytes;
    constexpr wchar_t kDigits[]    = L"0123456789ABCDEF";
    std::wstring      dump;
    std::wstring      text;
    size_t            line         = 0;
    size_t            i            = 0;
    int               digits       = (bytes.size() > kSectorBytes) ? 3 : 2;
    Byte              ch           = 0;



    dump.reserve ((bytes.size() / kDumpBytes + 1) * kLineChars);

    for (line = 0; line < bytes.size(); line += kDumpBytes)
    {
        dump += std::format (L"{}{:0{}X}: ", dump.empty() ? L"" : L"\n", line, digits);
        text.clear();

        for (i = line; i < line + kDumpBytes; i++)
        {
            if (i >= bytes.size())
            {
                dump += L"   ";
                continue;
            }

            ch    = (Byte) (bytes[i] & ~kHighBit);
            dump += kDigits[bytes[i] >> 4];
            dump += kDigits[bytes[i] & 0x0F];
            dump += L' ';
            text += (ch >= kFirstPrint && ch < kDelete) ? (wchar_t) ch : L'.';
        }

        dump += text;
    }

    return dump;
}
