#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskImage.h"
#include "Ui/Debugger/Panes/DiskLogGrouper.h"
#include "Ui/Debugger/Panes/DiskLogPane.h"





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
//  kinds=11111111;severity=111;drive=0;track=...;sector=...;headings=5;columnLayout=1111111111 0,0,0,0,0,0,0,0,0,0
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

    //  A layout saved before the Slot column is for other columns, and one
    //  saved while Cycle was hidden by default has it turned on.
    if (!layout.empty() && headings >= kSlotHeadingsVersion)
    {
        SetColumnsText ((headings < kFileHeadingsVersion) ? EventLogText::AddColumnToLayout (layout, kFile) : layout);

        if (headings < kCycleHeadingsVersion)
        {
            SetColumnShown (kCycle, true);
        }
    }

    m_sector = TrackSectorPredicate::Parse (m_sectorText, TrackSectorPredicate::Mode::Sector);
    ParseTrack();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetFilterText
//
//  Text without a headings field has the current columns.
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::SetFilterText (const std::string & options)
{
    EventLogPane::SetFilterText (options);

    if (EventLogText::GetHeadings (options, kHeadingsVersion) < kSlotHeadingsVersion)
    {
        MoveFiltersForNewColumn (kSlot);
    }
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
        L"Disks inserted and ejected",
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

DiskLogPane::Kind DiskLogPane::GetKindOf (Disk2EventType type)
{
    Kind  kind = kNoKind;



    switch (type)
    {
        case Disk2EventType::MotorCommandOn:
        case Disk2EventType::MotorEngaged:
        case Disk2EventType::MotorCommandOff:
        case Disk2EventType::MotorDisengaged:  kind = kMotor;       break;
        case Disk2EventType::HeadStep:         kind = kHeadStep;    break;
        case Disk2EventType::HeadBump:         kind = kHeadBump;    break;
        case Disk2EventType::AddrMark:
        case Disk2EventType::AddrChecksumError: kind = kAddrMark;   break;
        case Disk2EventType::DataRead:
        case Disk2EventType::DataChecksumError:
        case Disk2EventType::DataCutOff:
        case Disk2EventType::DataNoAddress:    kind = kRead;        break;
        case Disk2EventType::DataWrite:
        case Disk2EventType::WriteProtected:   kind = kWrite;       break;
        case Disk2EventType::DiskInserted:
        case Disk2EventType::DiskEjected:      kind = kDoor;        break;
        case Disk2EventType::DriveSelect:      kind = kDriveSelect; break;
        default:                                                    break;
    }

    return kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetEventLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DiskLogPane::GetEventLabel (Disk2EventType type)
{
    const wchar_t  * label = L"?";



    switch (type)
    {
        case Disk2EventType::MotorCommandOn:   label = L"Motor command on";  break;
        case Disk2EventType::MotorEngaged:     label = L"Motor engaged";     break;
        case Disk2EventType::MotorCommandOff:  label = L"Motor command off"; break;
        case Disk2EventType::MotorDisengaged:  label = L"Motor disengaged";  break;
        case Disk2EventType::HeadStep:         label = L"Head step";         break;
        case Disk2EventType::HeadBump:         label = L"Head bump";         break;
        case Disk2EventType::AddrMark:         label = L"Address mark";      break;
        case Disk2EventType::DataRead:         label = L"Sector read";       break;
        case Disk2EventType::DataWrite:        label = L"Sector write";      break;
        case Disk2EventType::AddrChecksumError: label = L"Address checksum"; break;
        case Disk2EventType::DataChecksumError: label = L"Data checksum";    break;
        case Disk2EventType::DataCutOff:       label = L"Data cut off";      break;
        case Disk2EventType::DataNoAddress:    label = L"No address field";  break;
        case Disk2EventType::WriteProtected:   label = L"Write protected";   break;
        case Disk2EventType::DriveSelect:      label = L"Drive select";      break;
        case Disk2EventType::DiskInserted:     label = L"Disk inserted";     break;
        case Disk2EventType::DiskEjected:      label = L"Disk ejected";      break;
        case Disk2EventType::ReadStall:        label = L"Read stall";        break;
        default:                                                             break;
    }

    return label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetDetail
//
//  What is not in the Track, Sector and Volume columns: where a step came
//  from, a sector's length and first bytes, and what went wrong.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogPane::GetDetail (const Disk2Event & event, const std::vector<Byte> * bytes)
{
    auto          track  = [] (int quarterTrack) { return TextEncoding::NarrowToWide (DiskImage::FormatQuarterTrack (quarterTrack)); };
    std::wstring  detail;
    std::wstring  first;
    size_t        i      = 0;



    for (i = 0; bytes != nullptr && i < bytes->size() && i < kDetailBytes; i++)
    {
        first += std::format (L" {:02X}", (*bytes)[i]);
    }

    if (bytes != nullptr && bytes->size() > kDetailBytes)
    {
        first += L" ...";
    }

    switch (event.type)
    {
        case Disk2EventType::HeadStep:
            detail = std::format (L"from track {}", track (event.payload.step.prevQt));
            break;

        case Disk2EventType::DataRead:
        case Disk2EventType::DataWrite:
        case Disk2EventType::DataNoAddress:
            detail = std::format (L"{} bytes{}", event.payload.dataMark.byteCount, first);
            break;

        case Disk2EventType::DataChecksumError:
            detail = std::format (L"the checksum does not match ({} bytes){}", event.payload.dataMark.byteCount, first);
            break;

        case Disk2EventType::AddrChecksumError:
            detail = L"the checksum does not match";
            break;

        case Disk2EventType::DataCutOff:
            detail = L"no epilogue at either sector length";
            break;

        case Disk2EventType::WriteProtected:
            detail = L"writing turned on with a write-protected disk in the drive";
            break;

        case Disk2EventType::ReadStall:
            detail = L"no address field in two revolutions";
            break;

        default:
            break;
    }

    return detail;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPlace
//
////////////////////////////////////////////////////////////////////////////////

void DiskLogPane::GetPlace (const Disk2Event & event, std::wstring & track, std::wstring & sector, std::wstring & volume)
{
    auto  field = [] (int value) { return (value < 0) ? std::wstring (L"?") : std::format (L"{}", value); };
    auto  qt    = [] (int quarterTrack) { return TextEncoding::NarrowToWide (DiskImage::FormatQuarterTrack (quarterTrack)); };



    track.clear();
    sector.clear();
    volume.clear();

    switch (event.type)
    {
        case Disk2EventType::HeadStep:
            track = qt (event.payload.step.newQt);
            break;

        case Disk2EventType::HeadBump:
        case Disk2EventType::ReadStall:
            track = qt (event.payload.bump.atQt);
            break;

        case Disk2EventType::AddrMark:
        case Disk2EventType::AddrChecksumError:
        case Disk2EventType::DataCutOff:
            track  = field (event.payload.addrMark.track);
            sector = field (event.payload.addrMark.sector);
            volume = field (event.payload.addrMark.volume);
            break;

        case Disk2EventType::DataRead:
        case Disk2EventType::DataWrite:
        case Disk2EventType::DataChecksumError:
        case Disk2EventType::DataNoAddress:
            track  = field (event.payload.dataMark.track);
            sector = field (event.payload.dataMark.sector);
            volume = field (event.payload.dataMark.volume);
            break;

        default:
            break;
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
             { L"Cycle",     DxuiTextHAlign::Right,  110, true  },
             { L"Severity",  DxuiTextHAlign::Left,  kFit, true  },
             { L"Event",     DxuiTextHAlign::Left,  kFit, true  },
             { L"Slot",      DxuiTextHAlign::Right,   48, true  },
             { L"Drive",     DxuiTextHAlign::Right,   48, true  },
             { L"Volume",    DxuiTextHAlign::Right,   60, true  },
             { L"Track",     DxuiTextHAlign::Right,   56, true  },
             { L"Sector",    DxuiTextHAlign::Right,   56, true  },
             { L"File",      DxuiTextHAlign::Left,   160, true, L"The file that contains the sector. Blank until the program reads the catalog or directory." },
             { L"Detail",    DxuiTextHAlign::Left,     0, true  } };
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
    constexpr int  kLastType = static_cast<int> (Disk2EventType::WriteProtected);
    size_t         i         = 0;



    for (i = 0; i < kSeverityCount; i++)
    {
        GetList()->NoteFitText (kSeverity, GetSeverityLabel ((Severity) i));
    }

    for (int type = 0; type <= kLastType; type++)
    {
        GetList()->NoteFitText (kEvent, GetEventLabel ((Disk2EventType) type));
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
    Kind                kind    = GetKindOf (event.type);
    bool                isShown = ((kind == kNoKind) || m_kinds[kind]) && m_severities[GetSeverityOf (event.type)];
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
    Severity  severity = GetSeverityOf (row.event.type);
    uint32_t  fill     = (severity == kWarning) ? m_warningArgb : (severity == kError) ? m_errorArgb : 0u;



    out[kSlot].text     = (row.event.slot > 0) ? std::format (L"{}", row.event.slot) : std::wstring();
    out[kDrive].text    = (row.event.drive >= 0) ? std::format (L"{}", row.event.drive + 1) : std::wstring();

    GetPlace (row.event, out[kTrack].text, out[kSector].text, out[kVolume].text);

    out[kSeverity].text = GetSeverityLabel (severity);
    out[kEvent].text    = GetEventLabel (row.event.type);
    out[kDetail].text   = GetDetail (row.event, row.data.get());
    out[kDetail].tip    = (row.data != nullptr) ? GetHexDump (*row.data) : std::wstring();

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

DiskLogPane::Severity DiskLogPane::GetSeverityOf (Disk2EventType type)
{
    Severity  severity = kInfo;



    switch (type)
    {
        case Disk2EventType::AddrChecksumError:
        case Disk2EventType::DataChecksumError:  severity = kError;   break;
        case Disk2EventType::DataCutOff:
        case Disk2EventType::DataNoAddress:
        case Disk2EventType::WriteProtected:
        case Disk2EventType::ReadStall:          severity = kWarning; break;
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
//  GetHexDump
//
//  kDumpBytes to a line: the offset, the bytes, then the bytes as Apple II
//  text with the high bit dropped, "." for a control character.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskLogPane::GetHexDump (const std::vector<Byte> & bytes)
{
    constexpr Byte  kHighBit    = 0x80;
    constexpr Byte  kFirstPrint = 0x20;
    constexpr Byte  kDelete     = 0x7F;
    std::wstring    dump;
    std::wstring    text;
    size_t          line        = 0;
    size_t          i           = 0;
    Byte            ch          = 0;



    for (line = 0; line < bytes.size(); line += kDumpBytes)
    {
        dump += std::format (L"{}{:02X}: ", dump.empty() ? L"" : L"\n", line);
        text.clear();

        for (i = line; i < line + kDumpBytes; i++)
        {
            if (i >= bytes.size())
            {
                dump += L"   ";
                continue;
            }

            ch    = (Byte) (bytes[i] & ~kHighBit);
            dump += std::format (L"{:02X} ", bytes[i]);
            text += (ch >= kFirstPrint && ch < kDelete) ? (wchar_t) ch : L'.';
        }

        dump += text;
    }

    return dump;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFilterKey
//
//  The severity and the event come from the type alone. The place comes from
//  the type and the field GetPlace formats.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<uint64_t> DiskLogPane::GetFilterKey (const Row & row, size_t column) const
{
    constexpr int       kTypeShift = 32;
    const Disk2Event  & event      = row.event;
    uint64_t            type       = (uint64_t) event.type << kTypeShift;
    int                 track      = 0;
    int                 sector     = 0;
    int                 volume     = 0;



    switch (event.type)
    {
        case Disk2EventType::HeadStep:
            track = event.payload.step.newQt;
            break;

        case Disk2EventType::HeadBump:
        case Disk2EventType::ReadStall:
            track = event.payload.bump.atQt;
            break;

        case Disk2EventType::AddrMark:
        case Disk2EventType::AddrChecksumError:
        case Disk2EventType::DataCutOff:
            track  = event.payload.addrMark.track;
            sector = event.payload.addrMark.sector;
            volume = event.payload.addrMark.volume;
            break;

        case Disk2EventType::DataRead:
        case Disk2EventType::DataWrite:
        case Disk2EventType::DataChecksumError:
        case Disk2EventType::DataNoAddress:
            track  = event.payload.dataMark.track;
            sector = event.payload.dataMark.sector;
            volume = event.payload.dataMark.volume;
            break;

        default:
            break;
    }

    switch (column)
    {
        case kSeverity:
        case kEvent:    return type;
        case kDrive:    return (uint8_t) event.drive;
        case kTrack:    return type | (uint32_t) track;
        case kSector:   return type | (uint32_t) sector;
        case kVolume:   return type | (uint32_t) volume;
        case kFile:     return std::hash<std::string>() (static_cast<const DiskLogGrouper *> (GetGrouper())->GetFile ((size_t) (&row - GetRows().GetRows().data())));
        default:        return std::nullopt;
    }
}
