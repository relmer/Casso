#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Ui/Debugger/Panes/DiskLogGrouper.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"
#include "Ui/Debugger/Panes/DiskLogText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLogPane::DiskLogPane
//
////////////////////////////////////////////////////////////////////////////////

DiskLogPane::DiskLogPane (DxuiListView * list, RequestFn request) :
    EventLogPane (list, std::move (request))
{
    SetGrouper (std::make_unique<DiskLogGrouper>());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetKindShown
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::SetKindShown (Kind kind, bool isShown)
{
    m_kinds[kind] = isShown;
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSeverityShown
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::SetSeverityShown (Severity severity, bool isShown)
{
    m_severities[severity] = isShown;
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSeverityFills
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::SetSeverityFills (uint32_t warningArgb, uint32_t errorArgb)
{
    if (warningArgb != m_warningArgb || errorArgb != m_errorArgb)
    {
        m_warningArgb = warningArgb;
        m_errorArgb   = errorArgb;
        MarkDirty();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetDrive
//
//  0 for every drive, else drive 1 to 4 (an Apple /// has four).
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::SetDrive (int drive)
{
    m_drive = std::clamp (drive, 0, kMaxDrive);
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetTrackText
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::SetTrackText (const std::wstring & text)
{
    m_trackText = text;
    ParseTrack();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetSectorText
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::SetSectorText (const std::wstring & text)
{
    m_sectorText = text;
    m_sector     = TrackSectorPredicate::Parse (text, TrackSectorPredicate::Mode::Sector);
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ParseTrack
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::ParseTrack()
{
    m_track = TrackSectorPredicate::Parse (m_trackText, TrackSectorPredicate::Mode::Track);
    MarkDirty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetInvalidText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogPane::GetInvalidText() const
{
    std::wstring  track  = ListRejected (m_trackText,  m_track);
    std::wstring  sector = ListRejected (m_sectorText, m_sector);
    std::wstring  text;



    if (!track.empty())
    {
        text = L"Invalid track: " + track;
    }

    if (!sector.empty())
    {
        text += std::format (L"{}Invalid sector: {}", text.empty() ? L"" : L"    ", sector);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ListRejected
//
//  The tokens the list did not take, as typed, a comma between each.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogPane::ListRejected (
    const std::wstring          & text,
    const TrackSectorPredicate  & predicate)
{
    std::wstring  list;



    for (const TrackSectorPredicate::RejectedSpan & span : predicate.GetRejectedSpans())
    {
        list += std::format (L"{}{}", list.empty() ? L"" : L", ", text.substr ((size_t) span.beginUtf16, (size_t) (span.endUtf16 - span.beginUtf16)));
    }

    return list;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetOptionsText
//
//  kinds=11111111;severity=111;drive=0;track=...;sector=...;headings=7;columnLayout=111111111 0,0,0,0,0,0,0,0,0
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskLogPane::GetOptionsText() const
{
    std::string  kinds;
    std::string  severities;



    for (bool isShown : m_kinds)
    {
        kinds += isShown ? '1' : '0';
    }

    for (bool isShown : m_severities)
    {
        severities += isShown ? '1' : '0';
    }

    return std::format ("kinds={};severity={};drive={};track={};sector={};headings={};columnLayout={}", kinds, severities, m_drive,
                        TextEncoding::WideToUtf8 (CleanForOptions (m_trackText)), TextEncoding::WideToUtf8 (CleanForOptions (m_sectorText)), kHeadingsVersion,
                        GetColumnsText());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetOptionsText
//
//  Fields missing or not understood are left as they were.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::SetOptionsText (const std::string & text)
{
    int          headings = EventLogText::GetHeadings (text, 1);
    size_t       start    = 0;
    size_t       end      = 0;
    size_t       equal    = 0;
    size_t       i        = 0;
    std::string  field;
    std::string  key;
    std::string  value;
    std::string  layout;



    while (start < text.size())
    {
        end   = text.find (';', start);
        end   = (end == std::string::npos) ? text.size() : end;
        field = text.substr (start, end - start);
        equal = field.find ('=');
        key   = field.substr (0, equal);
        value = (equal == std::string::npos) ? std::string() : field.substr (equal + 1);

        if (key == "kinds")
        {
            for (i = 0; i < value.size() && i < kKindCount; i++)
            {
                m_kinds[i] = value[i] == '1';
            }
        }
        else if (key == "severity")
        {
            for (i = 0; i < value.size() && i < kSeverityCount; i++)
            {
                m_severities[i] = value[i] == '1';
            }
        }
        else if (key == "drive" && value.size() == 1 && value[0] >= '0' && value[0] <= '0' + kMaxDrive)
        {
            m_drive = value[0] - '0';
        }
        else if (key == "track")
        {
            m_trackText = TextEncoding::Utf8ToWide (value);
        }
        else if (key == "sector")
        {
            m_sectorText = TextEncoding::Utf8ToWide (value);
        }
        else if (key == "columnLayout")
        {
            layout = value;
        }

        start = end + 1;
    }

    //  A layout saved with other headings is for other columns.
    if (!layout.empty() && headings == kHeadingsVersion)
    {
        SetColumnsText (layout);
    }

    m_sector = TrackSectorPredicate::Parse (m_sectorText, TrackSectorPredicate::Mode::Sector);
    ParseTrack();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFilterText
//
//  Text without a headings field has the current columns. Filters saved with
//  other headings are for other columns, and are dropped.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::SetFilterText (const std::string & options)
{
    bool  isCurrent = EventLogText::GetHeadings (options, kHeadingsVersion) == kHeadingsVersion;



    EventLogPane::SetFilterText (isCurrent ? options : std::string());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CleanForOptions
//
//  The options text separates its fields with ';' and '='; a list has no use
//  for either.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogPane::CleanForOptions (const std::wstring & text)
{
    std::wstring  clean = text;



    std::erase_if (clean, [] (wchar_t ch) { return ch == L';' || ch == L'='; });

    return clean;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetKindLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DiskLogPane::GetKindLabel (Kind kind)
{
    static constexpr const wchar_t * kLabels[kKindCount] =
    {
        L"Motor", L"Head step", L"Head bump", L"Address mark", L"Read", L"Write", L"Disk in and out", L"Drive select",
    };



    return (kind < kKindCount) ? kLabels[kind] : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetKindTip
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DiskLogPane::GetKindTip (Kind kind)
{
    static constexpr const wchar_t * kTips[kKindCount] =
    {
        L"Motor on and off commands, and spin-up and spin-down",
        L"Stepper head moves between tracks",
        L"Head bumps against a track stop",
        L"Address-field reads (track, sector, volume)",
        L"Data-field sector reads",
        L"Data-field sector writes",
        L"Disk inserts, ejects, and file changes",
        L"Soft-switch drive selection (drive 1 to 4)",
    };



    return (kind < kKindCount) ? kTips[kind] : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetKindOf
//
//  The kind whose check lists an event; a read stall has none.
//
////////////////////////////////////////////////////////////////////////////////

DiskLogPane::Kind DiskLogPane::GetKindOf (const Disk2Event & event)
{
    Kind  kind = kNoKind;



    switch (event.type)
    {
        case Disk2EventType::MotorCommandOn:
        case Disk2EventType::MotorEngaged:
        case Disk2EventType::MotorCommandOff:
        case Disk2EventType::MotorDisengaged:   kind = kMotor;       break;
        case Disk2EventType::HeadStep:          kind = kHeadStep;    break;
        case Disk2EventType::HeadBump:          kind = kHeadBump;    break;
        case Disk2EventType::AddrMark:
        case Disk2EventType::AddrChecksumError: kind = kAddrMark;    break;
        case Disk2EventType::DataRead:
        case Disk2EventType::DataChecksumError:
        case Disk2EventType::DataCutOff:
        case Disk2EventType::DataNoAddress:     kind = kRead;        break;
        case Disk2EventType::DataWrite:
        case Disk2EventType::WriteProtected:    kind = kWrite;       break;
        case Disk2EventType::DiskInserted:
        case Disk2EventType::DiskEjected:
        case Disk2EventType::FileChanged:       kind = kDoor;        break;
        case Disk2EventType::DriveSelect:       kind = kDriveSelect; break;
        case Disk2EventType::BlockDrive:        kind = GetBlockKind  (event.payload.block.op);    break;
        case Disk2EventType::Floppy35:          kind = GetFloppyKind (event.payload.floppy35.op); break;
        default:                                                     break;
    }

    return kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBlockKind
//
////////////////////////////////////////////////////////////////////////////////

DiskLogPane::Kind DiskLogPane::GetBlockKind (BlockDeviceOp op)
{
    switch (op)
    {
        case BlockDeviceOp::Read:   return kRead;
        case BlockDeviceOp::Write:  return kWrite;
        case BlockDeviceOp::Attach:
        case BlockDeviceOp::Eject:  return kDoor;
        default:                    return kNoKind;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFloppyKind
//
////////////////////////////////////////////////////////////////////////////////

DiskLogPane::Kind DiskLogPane::GetFloppyKind (Floppy35Op op)
{
    switch (op)
    {
        case Floppy35Op::MotorOn:
        case Floppy35Op::MotorOff:    return kMotor;
        case Floppy35Op::Step:        return kHeadStep;
        case Floppy35Op::Eject:
        case Floppy35Op::Insert:      return kDoor;
        case Floppy35Op::AddressMark: return kAddrMark;
        case Floppy35Op::DataRead:    return kRead;
        case Floppy35Op::DataWrite:   return kWrite;
        default:                      return kNoKind;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetColumnSpecs
//
////////////////////////////////////////////////////////////////////////////////

DiskLogPane::ColumnSpecs DiskLogPane::GetColumnSpecs() const
{
    return { { L"Time",      DxuiTextHAlign::Left,  kFit, true  },
             { L"Cycle",     DxuiTextHAlign::Right, kFit, true  },
             { L"Severity",  DxuiTextHAlign::Left,  kFit, true  },
             { L"Event",     DxuiTextHAlign::Left,  kFit, true  },
             { L"Slot",      DxuiTextHAlign::Right, kFit, true  },
             { L"Drive",     DxuiTextHAlign::Left,  kFit, true  },
             { L"Location",  DxuiTextHAlign::Left,  kFit, true, L"The track and sector, or the block" },
             { L"File",      DxuiTextHAlign::Left,  kFit, true, L"The file that contains the sector or block. Blank until the program reads the catalog or directory." },
             { L"Detail",    DxuiTextHAlign::Left,  0,    true  } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  NoteFitTexts
//
//  Every severity and every event label, so the two columns have their
//  width before the first row arrives.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::NoteFitTexts()
{
    for (size_t i = 0; i < kSeverityCount; i++)
    {
        GetList()->NoteFitText (kSeverity, GetSeverityLabel ((Severity) i));
    }

    for (const wchar_t * label : DiskLogText::GetEventLabels())
    {
        GetList()->NoteFitText (kEvent, label);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Matches
//
////////////////////////////////////////////////////////////////////////////////

bool DiskLogPane::Matches (
    const Row  & row,
    size_t       index) const
{
    const Disk2Event  & event   = row.event;
    Kind                kind    = GetKindOf (event);
    bool                isShown = ((kind == kNoKind) || m_kinds[kind]) && m_severities[GetSeverityOf (event)];
    int                 track   = -1;
    int                 sector  = -1;



    UNREFERENCED_PARAMETER (index);

    if (isShown && m_drive != 0)
    {
        isShown = event.drive == m_drive - 1;
    }

    switch (event.type)
    {
        case Disk2EventType::AddrMark:
        case Disk2EventType::AddrChecksumError:
        case Disk2EventType::DataCutOff:
            track  = event.payload.addrMark.track;
            sector = event.payload.addrMark.sector;
            break;

        case Disk2EventType::DataRead:
        case Disk2EventType::DataWrite:
        case Disk2EventType::DataChecksumError:
        case Disk2EventType::DataNoAddress:
            track  = event.payload.dataMark.track;
            sector = event.payload.dataMark.sector;
            break;

        case Disk2EventType::HeadStep:
            isShown = isShown && m_track.MatchesQuarterTrack (event.payload.step.newQt);
            break;

        case Disk2EventType::HeadBump:
        case Disk2EventType::ReadStall:
            isShown = isShown && m_track.MatchesQuarterTrack (event.payload.bump.atQt);
            break;

        default:
            break;
    }

    if (isShown && track >= 0)
    {
        isShown = m_track.Matches (track);
    }

    if (isShown && sector >= 0)
    {
        isShown = m_sector.Matches (sector);
    }

    return isShown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MakeCells
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::MakeCells (
    const Row  & row,
    Cells      & out) const
{
    Severity  severity = GetSeverityOf (row.event);
    uint32_t  fill     = (severity == kWarning) ? m_warningArgb : (severity == kError) ? m_errorArgb : 0u;



    out[kSlot].text     = (row.event.slot > 0) ? std::format (L"{}", row.event.slot) : std::wstring();
    out[kDrive].text    = DiskLogText::GetDrive (row.event);

    out[kLocation].text = DiskLogText::GetLocation (row.event);

    out[kSeverity].text = GetSeverityLabel (severity);
    out[kEvent].text    = DiskLogText::GetEventLabel (row.event);
    out[kDetail].text   = DiskLogText::GetDetail (row.event, row.data.get());
    out[kDetail].tip    = (row.data != nullptr && row.data->size() <= kMaxDumpBytes) ? DiskLogText::GetHexDump (*row.data) : std::wstring();

    if (DiskLogText::HasFilePath (row.event))
    {
        out[kDetail].tip = DiskLogText::GetFilePath (row.data.get());
    }

    //  A path alone is cut from its start, so the file's name is visible.
    if (DiskLogText::HasFilePath (row.event) && row.event.type != Disk2EventType::FileChanged)
    {
        out[kDetail].elide = DxuiElide::PathHead;
    }

    for (DxuiListView::Cell & cell : out)
    {
        cell.background = fill;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSeverityOf
//
////////////////////////////////////////////////////////////////////////////////

DiskLogPane::Severity DiskLogPane::GetSeverityOf (const Disk2Event & event)
{
    Severity  severity = kInfo;



    switch (event.type)
    {
        case Disk2EventType::AddrChecksumError:
        case Disk2EventType::DataChecksumError:  severity = kError;   break;
        case Disk2EventType::DataCutOff:
        case Disk2EventType::DataNoAddress:
        case Disk2EventType::WriteProtected:
        case Disk2EventType::ReadStall:          severity = kWarning; break;
        case Disk2EventType::FileChanged:        severity = IsFileInDoubt (event.payload.file) ? kWarning : kInfo; break;
        case Disk2EventType::BlockDrive:         severity = (event.payload.block.result != 0) ? kError : kInfo; break;
        default:                                                      break;
    }

    return severity;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSeverityLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DiskLogPane::GetSeverityLabel (Severity severity)
{
    static constexpr const wchar_t * kLabels[kSeverityCount] = { L"Info", L"Warning", L"Error" };



    return (severity < kSeverityCount) ? kLabels[severity] : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFilterKey
//
//  The severity comes from the type and a device's result, and the event from
//  the type and the operation.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> DiskLogPane::GetFilterKey (const Row & row, size_t column) const
{
    constexpr int       kTypeShift = 32;
    constexpr int       kKindShift = 8;
    const Disk2Event  & event      = row.event;
    uint64_t            type       = (uint64_t) event.type << kTypeShift;
    bool                isBlock    = event.type == Disk2EventType::BlockDrive;
    bool                isFloppy   = event.type == Disk2EventType::Floppy35;
    DiskLogText::Drive  drive      = DiskLogText::FindDrive (event);



    switch (column)
    {
        case kSeverity: return GetSeverityOf (event);
        case kEvent:    return type | (isBlock ? (uint64_t) event.payload.block.op : isFloppy ? (uint64_t) event.payload.floppy35.op : 0u);
        case kSlot:     return event.slot;
        case kDrive:    return ((uint64_t) drive.type << kTypeShift) | ((uint64_t) drive.kind << kKindShift) | (uint8_t) drive.unit;
        case kFile:     return std::hash<std::string>() (static_cast<const DiskLogGrouper *> (GetGrouper())->GetFile ((size_t) (&row - GetRows().GetRows().data())));
        default:        return std::nullopt;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetSortNumber
//
//  Locations sort by track and sector, then by block.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> DiskLogPane::GetSortNumber (const Row & row, size_t index, size_t column) const
{
    (void) index;

    return (column == kLocation && row.kind == DebugLogRowKind::Event) ? std::optional<uint64_t> (DiskLogText::GetPlaceOrder (row.event)) : std::nullopt;
}
