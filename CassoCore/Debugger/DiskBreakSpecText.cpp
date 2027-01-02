#include "Pch.h"

#include "Debugger/DiskBreakSpecText.h"





static constexpr int  kQuartersPerTrack = 4;

static constexpr DiskBreakSpecText::EventWord  s_kEventWords[] =
{
    { "READ",    DiskEvent::SectorRead,   "BPDISK [S<slot>] [D1|D2] READ track sector [PASSED] [ADDR p p p] [DATA p p p] [SECTORS 13|16] [IF expr]" },
    { "ADDRESS", DiskEvent::AddressField, "BPDISK [S<slot>] [D1|D2] ADDRESS [track [sector [volume]]] [BADSUM] [WRONGTRACK] [ADDR p p p] [SECTORS 13|16] [IF expr]" },
    { "HEAD",    DiskEvent::Head,         "BPDISK [S<slot>] [D1|D2] HEAD [QT first[:last]|T first[:last]|HALF] [BUMP] [IF expr]" },
    { "WRITE",   DiskEvent::WriteMode,    "BPDISK [S<slot>] [D1|D2] WRITE [QT first[:last]|T first[:last]|track sector [DATA p p p] [ADDR p p p]|BLOCKED] [IF expr]" },
    { "DOS",     DiskEvent::DosSector,    "BPDISK [S<slot>] [D1|D2] DOS track sector [WRITTEN|EITHER] [PASSED] [IF expr]" },
    { "BLOCK",   DiskEvent::ProDosBlock,  "BPDISK [S<slot>] [D1|D2] BLOCK n [WRITTEN|EITHER] [PASSED] [IF expr]" },
    { "RWTS",    DiskEvent::RwtsCall,     "BPDISK [S<slot>] [D1|D2] RWTS [track [sector]] [READ|WRITE|SEEK|FORMAT] [IF expr]" },
    { "DRIVER",  DiskEvent::DriverCall,   "BPDISK [S<slot>] [D1|D2] DRIVER [BLOCK n] [READ|WRITE|STATUS|FORMAT] [IF expr]" },
    { "MOTOR",   DiskEvent::Motor,        "BPDISK [S<slot>] [D1|D2] MOTOR [ON|OFF|STOPPED] [IF expr]" },
    { "SELECT",  DiskEvent::DriveSelect,  "BPDISK [S<slot>] [D1|D2] SELECT [EVERY] [IF expr]" },
    { "INSERT",  DiskEvent::Inserted,     "BPDISK [S<slot>] [D1|D2] INSERT [IF expr]" },
    { "EJECT",   DiskEvent::Ejected,      "BPDISK [S<slot>] [D1|D2] EJECT [IF expr]" },
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::GetEventWords
//
////////////////////////////////////////////////////////////////////////////////

std::span<const DiskBreakSpecText::EventWord> DiskBreakSpecText::GetEventWords()
{
    return s_kEventWords;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::FormatArguments
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskBreakSpecText::FormatArguments (const DiskBreakSpec & spec)
{
    std::string   text;
    const char  * command = spec.command.has_value() ? GetCommandWord (spec.event, *spec.command) : nullptr;



    text = spec.slot.has_value() ? std::format ("S{} ", *spec.slot) : std::string();

    if (spec.drive != DiskDriveFilter::Either)
    {
        text += std::format ("D{} ", DiskBreakSpec::GetDriveNumber (spec.drive));
    }

    switch (spec.event)
    {
    case DiskEvent::SectorRead:     text += "READ";    AddNumbers ({ spec.track, spec.sector }, text);                          break;
    case DiskEvent::AddressField:   text += "ADDRESS"; AddFields  (spec, text);                                                   break;
    case DiskEvent::Head:           text += "HEAD";    AddRange   (spec, text);                                                   break;
    case DiskEvent::WriteMode:      text += "WRITE";   AddRange   (spec, text);                                                   break;
    case DiskEvent::WritePrologue:  text += "WRITE";   AddNumbers ({ spec.track, spec.sector }, text);                          break;
    case DiskEvent::WriteBlocked:   text += "WRITE BLOCKED";                                                                      break;
    case DiskEvent::DosSector:      text += "DOS";     AddNumbers ({ spec.track, spec.sector }, text);                          break;
    case DiskEvent::ProDosBlock:    text += "BLOCK " + FormatHex (spec.block.value_or (0));                                  break;
    case DiskEvent::RwtsCall:       text += "RWTS";    AddFields  (spec, text);                                                   break;
    case DiskEvent::DriverCall:     text += "DRIVER";  text += spec.block.has_value() ? " BLOCK " + FormatHex (*spec.block) : std::string();  break;
    case DiskEvent::Motor:          text += "MOTOR";                                                                              break;
    case DiskEvent::DriveSelect:    text += "SELECT";                                                                             break;
    case DiskEvent::Inserted:       text += "INSERT";                                                                             break;
    case DiskEvent::Ejected:        text += "EJECT";                                                                              break;
    }

    text += (command != nullptr) ? std::format (" {}", command) : std::string();

    switch (spec.motor)
    {
    case DiskMotorFilter::On:       text += " ON";      break;
    case DiskMotorFilter::Off:      text += " OFF";     break;
    case DiskMotorFilter::Stopped:  text += " STOPPED"; break;
    case DiskMotorFilter::Any:                          break;
    }

    text += (spec.access == DiskSectorAccess::Written) ? " WRITTEN" : (spec.access == DiskSectorAccess::Either) ? " EITHER" : "";
    text += spec.isPassed      ? " PASSED"     : "";
    text += spec.isBadChecksum ? " BADSUM"     : "";
    text += spec.isWrongTrack  ? " WRONGTRACK" : "";
    text += spec.isBump        ? " BUMP"       : "";
    text += spec.isEvery       ? " EVERY"      : "";

    AddMarks (spec, text);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::GetNoControllerText
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskBreakSpecText::GetNoControllerText (std::optional<int> slot)
{
    return slot.has_value() ? std::format ("Slot {} has no Disk II controller.", *slot) : std::string ("This machine has no Disk II controller.");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::FormatHex
//
//  A number in hex that begins with a digit, so the command parser reads it
//  as a number and never as the A register or a symbol.
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskBreakSpecText::FormatHex (uint32_t value)
{
    std::string  text = std::format ("{:X}", value);



    return (text[0] > '9') ? "0" + text : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::AddNumbers
//
//  Each number in hex after a space; a sector read, a written prologue and a
//  DOS sector take both, a star standing for any.
//
////////////////////////////////////////////////////////////////////////////////

void DiskBreakSpecText::AddNumbers (std::initializer_list<std::optional<Byte>> numbers, std::string & text)
{
    for (const std::optional<Byte> & number : numbers)
    {
        text += number.has_value() ? " " + FormatHex (*number) : std::string (" *");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::AddFields
//
//  ADDRESS's and RWTS's track, sector and volume: each that is given, with a
//  star for one left out before a later one.
//
////////////////////////////////////////////////////////////////////////////////

void DiskBreakSpecText::AddFields (const DiskBreakSpec & spec, std::string & text)
{
    std::array<std::optional<Byte>, 3>  fields = { spec.track, spec.sector, spec.volume };
    size_t                              count  = fields.size();



    while (count > 0 && !fields[count - 1].has_value())
    {
        count--;
    }

    for (size_t i = 0; i < count; i++)
    {
        text += fields[i].has_value() ? " " + FormatHex (*fields[i]) : std::string (" *");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::AddRange
//
//  HEAD's and WRITE's position: QT first[:last], T first[:last] for whole
//  tracks, or HALF.
//
////////////////////////////////////////////////////////////////////////////////

void DiskBreakSpecText::AddRange (const DiskBreakSpec & spec, std::string & text)
{
    int  divisor = spec.isWholeTracks ? kQuartersPerTrack : 1;
    int  first   = spec.qtFirst / divisor;
    int  last    = spec.qtLast  / divisor;



    if (spec.head == DiskHeadFilter::Half)
    {
        text += " HALF";
    }
    else if (spec.head == DiskHeadFilter::Range)
    {
        text += std::format (" {} {}", spec.isWholeTracks ? "T" : "QT", FormatHex ((uint32_t) first));
        //  The end of a range is inside the range's word, which begins with
        //  the first number's digit, so it has no leading 0.
        text += (last != first) ? std::format (":{:X}", (uint32_t) last) : std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::AddMarks
//
////////////////////////////////////////////////////////////////////////////////

void DiskBreakSpecText::AddMarks (const DiskBreakSpec & spec, std::string & text)
{
    text += spec.addressMarks.has_value() ? " ADDR " + spec.addressMarks->ToText() : std::string();
    text += spec.dataMarks.has_value()    ? " DATA " + spec.dataMarks->ToText()    : std::string();
    text += (spec.format == DiskFieldKind::Thirteen) ? " SECTORS 13" : "";
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::GetDescription
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskBreakSpecText::GetDescription (const DiskBreakSpec & spec)
{
    auto          number  = [] (const char * label, const std::optional<Byte> & value) { return value.has_value() ? std::format ("{} ${:02X}", label, *value) : std::format ("any {}", label); };
    std::string   text    = GetEventText (spec.event);
    const char  * command = spec.command.has_value() ? GetCommandWord (spec.event, *spec.command) : nullptr;



    switch (spec.event)
    {
    case DiskEvent::SectorRead:
    case DiskEvent::WritePrologue:
    case DiskEvent::DosSector:
        text += ", " + number ("track", spec.track) + " " + number ("sector", spec.sector);
        break;

    case DiskEvent::AddressField:
    case DiskEvent::RwtsCall:
        text += spec.track.has_value()  ? std::format (", track ${:02X}",  *spec.track)  : std::string();
        text += spec.sector.has_value() ? std::format (" sector ${:02X}",  *spec.sector) : std::string();
        text += spec.volume.has_value() ? std::format (" volume ${:02X}",  *spec.volume) : std::string();
        break;

    case DiskEvent::Head:
    case DiskEvent::WriteMode:
        text += FormatRange (spec);
        break;

    case DiskEvent::ProDosBlock:
    case DiskEvent::DriverCall:
        text += spec.block.has_value() ? std::format (", block ${:04X}", *spec.block) : std::string();
        break;

    default:
        break;
    }

    if (command != nullptr)
    {
        text += ", ";

        for (const char * c = command; *c != 0; c++)
        {
            text += (char) tolower ((unsigned char) *c);
        }
    }

    switch (spec.motor)
    {
    case DiskMotorFilter::On:       text += ", on";      break;
    case DiskMotorFilter::Off:      text += ", off";     break;
    case DiskMotorFilter::Stopped:  text += ", stopped"; break;
    case DiskMotorFilter::Any:                           break;
    }

    text += (spec.access == DiskSectorAccess::Written) ? ", written" : (spec.access == DiskSectorAccess::Either) ? ", read or written" : "";
    text += spec.isBadChecksum ? ", bad checksum"        : "";
    text += spec.isWrongTrack  ? ", wrong track"         : "";
    text += spec.isBump        ? ", bump"                : "";
    text += spec.isEvery       ? ", every access"        : "";
    text += spec.slot.has_value() ? std::format (", slot {}", *spec.slot) : std::string();
    text += (spec.drive != DiskDriveFilter::Either) ? std::format (", drive {}", DiskBreakSpec::GetDriveNumber (spec.drive)) : std::string();
    text += spec.isPassed      ? ", fields passed over too" : "";
    text += spec.addressMarks.has_value() ? ", address marks " + spec.addressMarks->ToText() : std::string();
    text += spec.dataMarks.has_value()    ? ", data marks "    + spec.dataMarks->ToText()    : std::string();
    text += (spec.format == DiskFieldKind::Thirteen) ? ", 13-sector" : "";

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::FormatRange
//
////////////////////////////////////////////////////////////////////////////////

std::string DiskBreakSpecText::FormatRange (const DiskBreakSpec & spec)
{
    int          divisor = spec.isWholeTracks ? kQuartersPerTrack : 1;
    int          first   = spec.qtFirst / divisor;
    int          last    = spec.qtLast  / divisor;
    const char * unit    = spec.isWholeTracks ? "track" : "quarter track";
    std::string  text;



    if (spec.head == DiskHeadFilter::Half)
    {
        text = ", half tracks";
    }
    else if (spec.head == DiskHeadFilter::Range)
    {
        text = (last != first) ? std::format (", {}s ${:02X}-${:02X}", unit, first, last) : std::format (", {} ${:02X}", unit, first);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::GetTriggerText
//
//  FR-163's words, in the order they sort after Interrupt.
//
////////////////////////////////////////////////////////////////////////////////

const char * DiskBreakSpecText::GetTriggerText (DiskEvent event)
{
    switch (event)
    {
    case DiskEvent::SectorRead:     return "Read sector";
    case DiskEvent::AddressField:   return "Read address";
    case DiskEvent::Head:           return "Move head";
    case DiskEvent::WriteMode:
    case DiskEvent::WritePrologue:
    case DiskEvent::WriteBlocked:   return "Write disk";
    case DiskEvent::DosSector:      return "Access sector";
    case DiskEvent::ProDosBlock:    return "Access block";
    case DiskEvent::RwtsCall:       return "Call RWTS";
    case DiskEvent::DriverCall:     return "Call driver";
    case DiskEvent::Motor:          return "Switch motor";
    case DiskEvent::DriveSelect:    return "Select drive";
    case DiskEvent::Inserted:       return "Insert disk";
    case DiskEvent::Ejected:        return "Eject disk";
    default:                        return "";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::GetEventText
//
////////////////////////////////////////////////////////////////////////////////

const char * DiskBreakSpecText::GetEventText (DiskEvent event)
{
    switch (event)
    {
    case DiskEvent::SectorRead:     return "sector read";
    case DiskEvent::AddressField:   return "address field";
    case DiskEvent::Head:           return "head";
    case DiskEvent::WriteMode:      return "write mode";
    case DiskEvent::WritePrologue:  return "written data prologue";
    case DiskEvent::WriteBlocked:   return "blocked write";
    case DiskEvent::DosSector:      return "DOS 3.3 sector";
    case DiskEvent::ProDosBlock:    return "ProDOS block";
    case DiskEvent::RwtsCall:       return "RWTS call";
    case DiskEvent::DriverCall:     return "driver call";
    case DiskEvent::Motor:          return "motor";
    case DiskEvent::DriveSelect:    return "drive select";
    case DiskEvent::Inserted:       return "disk inserted";
    case DiskEvent::Ejected:        return "disk ejected";
    default:                        return "";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskBreakSpecText::GetCommandWord
//
//  RWTS's IOB commands: 0 seek, 1 read, 2 write, 4 format. ProDOS's driver
//  commands: 0 status, 1 read, 2 write, 3 format.
//
////////////////////////////////////////////////////////////////////////////////

const char * DiskBreakSpecText::GetCommandWord (DiskEvent event, Byte command)
{
    static constexpr const char * kRwts[]   = { "SEEK",   "READ", "WRITE", nullptr,  "FORMAT" };
    static constexpr const char * kDriver[] = { "STATUS", "READ", "WRITE", "FORMAT" };
    const char                  * word      = nullptr;



    if (event == DiskEvent::RwtsCall && command < std::size (kRwts))
    {
        word = kRwts[command];
    }
    else if (event == DiskEvent::DriverCall && command < std::size (kDriver))
    {
        word = kDriver[command];
    }

    return word;
}
