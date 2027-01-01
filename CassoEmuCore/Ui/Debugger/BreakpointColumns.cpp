#include "Pch.h"

#include "Ui/Debugger/BreakpointColumns.h"

#include "Ui/Debugger/BankColumnText.h"
#include "Debugger/DiskBreakSpecText.h"
#include "Debugger/RegisterChangeSpecText.h"
#include "Core/TextEncoding.h"
#include "Ui/Debugger/DebuggerStatusText.h"
#include "Ui/Debugger/ProjectLevelText.h"
#include "Z80/Z80Opcode.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetHeading
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BreakpointColumns::GetHeading (Column column)
{
    static constexpr LPCWSTR  kHeadings[] = { L"Name", L"Condition", L"Hit count", L"Kind", L"Trigger", L"Symbol", L"When hit", L"Function", L"File", L"Address", L"Data", ProjectLevelText::s_kpszKeepFor, L"Bank", L"CPU" };



    return (column >= Column::Name && column < Column::Count) ? kHeadings[(size_t) column] : L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetCells
//
//  A register breakpoint's condition is what it is, so it is the name and
//  its Condition column stays empty.
//
////////////////////////////////////////////////////////////////////////////////

BreakpointColumns::Cells BreakpointColumns::GetCells (const DebuggerViewSnapshot & snapshot, const DebuggerViewSnapshot::BreakpointLine & bp)
{
    const BreakpointInfo  & info           = bp.info;
    Cells                   cells;
    std::string             file;
    int                     line           = 0;
    bool                    isOnSourceLine = false;
    std::string             sourceLine;



    isOnSourceLine = TryGetSourceLine (snapshot, bp.id, file, line);

    if (isOnSourceLine)
    {
        sourceLine = std::format ("{}, line {}", file, line);
        cells[(size_t) Column::File] = sourceLine;
    }

    cells[(size_t) Column::Name]      = info.name.empty() ? GetName (bp, sourceLine) : info.name;
    cells[(size_t) Column::Condition] = (info.kind == BreakpointKind::Register) ? std::string() : info.condition;
    cells[(size_t) Column::HitCount]  = TextEncoding::WideToNarrow (DebuggerStatusText::FormatCount (info.hits)) + (info.stops ? "" : " (don't break)");
    cells[(size_t) Column::Kind]      = GetKindText    (GetRowKind (info));
    cells[(size_t) Column::Trigger]   = GetTriggerText (GetRowKind (info));
    cells[(size_t) Column::Symbol]    = HasRoutine (info) ? bp.label : !HasAddress (info) ? std::string() : (info.symbol.empty() ? bp.label : info.symbol);
    cells[(size_t) Column::WhenHit]   = GetWhenHit (info);
    cells[(size_t) Column::Function]  = (info.kind == BreakpointKind::Address || HasRoutine (info)) ? bp.label : std::string();
    cells[(size_t) Column::Address]   = HasAddress (info) ? GetRange (info) : GetDiskAddress (info);
    cells[(size_t) Column::Data]      = (info.kind == BreakpointKind::Disk) ? GetDiskData (snapshot, info) : GetData (info);
    cells[(size_t) Column::KeptFor]   = TextEncoding::WideToNarrow (ProjectLevelText::GetColumnText (info.level));
    cells[(size_t) Column::Bank]      = HasAddress (info) ? BankColumnText::Format (info.space, info.address, std::max (info.address, info.last)) : std::string();
    cells[(size_t) Column::Cpu]       = HasProcessor (info) ? snapshot.GetProcessorName (info.processor) : std::string();

    return cells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetRowKind
//
//  A data breakpoint's kind is its access. An execution breakpoint set by
//  a symbol's name is Function, as Visual Studio's breakpoint set on a
//  function's name is, and follows the symbol when it moves; any other is
//  Execution, a symbol at its address included, since that symbol may
//  label a loop or data as well as a routine. A disk breakpoint's kind is
//  its event, the three write events one.
//
////////////////////////////////////////////////////////////////////////////////

BreakpointColumns::RowKind BreakpointColumns::GetRowKind (const BreakpointInfo & info)
{
    static constexpr RowKind  kDataKinds[]     = { RowKind::DataRead, RowKind::DataWrite, RowKind::DataReadOrWrite };
    static constexpr RowKind  kRegisterKinds[] = { RowKind::EnvironmentChange, RowKind::BankChange, RowKind::ZeroPageChange };
    static constexpr RowKind  kDiskKinds[]     =
    {
        RowKind::DiskSectorRead, RowKind::DiskAddressField, RowKind::DiskHead,      RowKind::DiskWrite,  RowKind::DiskWrite,
        RowKind::DiskWrite,      RowKind::DiskDosSector,    RowKind::DiskBlock,     RowKind::DiskRwts,   RowKind::DiskDriver,
        RowKind::DiskMotor,      RowKind::DiskSelect,       RowKind::DiskInsert,    RowKind::DiskEject,
    };



    switch (info.kind)
    {
    case BreakpointKind::Opcode:         return RowKind::Opcode;
    case BreakpointKind::Register:       return RowKind::Register;
    case BreakpointKind::Memory:         return kDataKinds[(size_t) info.access];
    case BreakpointKind::Brk:            return RowKind::Brk;
    case BreakpointKind::Interrupt:      return RowKind::Interrupt;
    case BreakpointKind::MemoryValue:    return RowKind::DataValue;
    case BreakpointKind::Disk:           return kDiskKinds[(size_t) info.disk.value_or (DiskBreakSpec {}).event];
    case BreakpointKind::BasicLine:      return RowKind::BasicLine;
    case BreakpointKind::BasicVariable:  return RowKind::BasicVariable;
    case BreakpointKind::BasicError:     return RowKind::BasicError;
    case BreakpointKind::PascalCode:     return RowKind::PascalCode;
    case BreakpointKind::PascalLine:     return RowKind::PascalLine;
    case BreakpointKind::PascalChange:   return RowKind::PascalChange;
    case BreakpointKind::PascalError:    return RowKind::PascalError;
    case BreakpointKind::UnwrittenRead:  return RowKind::UnwrittenRead;
    case BreakpointKind::VideoLine:      return RowKind::VideoLine;
    case BreakpointKind::Beam:           return RowKind::Beam;
    case BreakpointKind::RegisterChange: return kRegisterKinds[(size_t) info.registerChange.value_or (RegisterChangeSpec {}).reg];
    case BreakpointKind::UnstableOpcode: return RowKind::UnstableOpcode;
    case BreakpointKind::Address:        return info.symbol.empty() ? RowKind::Execution : RowKind::Function;
    }

    return RowKind::Execution;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetKindText
//
//  What the Kind column shows, in sentence case: what the breakpoint
//  watches.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::GetKindText (RowKind kind)
{
    static constexpr const char *  kTexts[] = { "Breakpoint", "Function", "Memory", "Memory", "Memory", "Memory",
                                                "Register", "Opcode", "BRK", "Interrupt",
                                                "Disk", "Disk", "Disk", "Disk", "Disk", "Disk",
                                                "Disk", "Disk", "Disk", "Disk", "Disk", "Disk",
                                                "BASIC", "BASIC", "BASIC",
                                                "Pascal", "Pascal", "Pascal", "Pascal", "Memory", "Video", "Video",
                                                "Register", "Register", "Register", "Opcode" };



    static_assert (std::size (kTexts) == (size_t) RowKind::Count, "one text for each kind");

    return (kind >= RowKind::Execution && kind < RowKind::Count) ? kTexts[(size_t) kind] : "";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetTriggerText
//
//  What the Trigger column shows, in sentence case: what about the watched
//  thing stops the machine. The interrupt breakpoint stops on either an IRQ
//  or an NMI.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::GetTriggerText (RowKind kind)
{
    static constexpr const char *  kTexts[] = { "Execute", "Execute", "Read", "Write", "Read or write", "Value",
                                                "Condition", "Execute", "Execute", "IRQ or NMI",
                                                "Read sector", "Read address", "Move head", "Write disk", "Access sector", "Access block",
                                                "Call RWTS", "Call driver", "Switch motor", "Select drive", "Insert disk", "Eject disk",
                                                "Line", "Variable change", "Error",
                                                "P-code", "Line", "Variable change", "Error", "Uninitialized", "Scanline", "Beam position",
                                                "Environment", "Bank", "Zero page", "Unstable" };



    static_assert (std::size (kTexts) == (size_t) RowKind::Count, "one text for each kind");

    return (kind >= RowKind::Execution && kind < RowKind::Count) ? kTexts[(size_t) kind] : "";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetOrder
//
//  Hit count and Address sort by number, Kind by the order RowKind lists
//  the kinds in, Keep for from the machine inward; the rest by their text, ignoring case. Address puts the
//  rows with no address after the rest, by their text.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> BreakpointColumns::GetOrder (const DebuggerViewSnapshot & snapshot, Column column, bool descending)
{
    std::vector<size_t>       order (snapshot.breakpoints.size());
    std::vector<std::string>  keys  (snapshot.breakpoints.size());
    std::vector<RowKind>      kinds (snapshot.breakpoints.size());



    for (size_t i = 0; i < order.size(); i++)
    {
        order[i] = i;

        if (column == Column::Kind)
        {
            kinds[i] = GetRowKind (snapshot.breakpoints[i].info);
            continue;
        }

        keys[i] = GetCells (snapshot, snapshot.breakpoints[i])[(size_t) column];

        std::transform (keys[i].begin(), keys[i].end(), keys[i].begin(), [] (char ch) { return (char) std::tolower ((unsigned char) ch); });
    }

    std::stable_sort (order.begin(), order.end(), [&] (size_t a, size_t b)
    {
        const BreakpointInfo  & left  = snapshot.breakpoints[descending ? b : a].info;
        const BreakpointInfo  & right = snapshot.breakpoints[descending ? a : b].info;

        if (column == Column::HitCount)
        {
            return left.hits < right.hits;
        }

        if (column == Column::Kind)
        {
            return descending ? kinds[b] < kinds[a] : kinds[a] < kinds[b];
        }

        if (column == Column::KeptFor)
        {
            return left.level < right.level;
        }

        //  Rows with an address go first, by start and then end; the rest
        //  by their text. Comparing number with text between two rows was
        //  no strict weak ordering.
        if (column == Column::Address && HasAddress (left) != HasAddress (right))
        {
            return HasAddress (left);
        }

        if (column == Column::Address && HasAddress (left))
        {
            return std::tie (left.address, left.last) < std::tie (right.address, right.last);
        }

        return descending ? keys[b] < keys[a] : keys[a] < keys[b];
    });

    return order;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetDefaultShown
//
////////////////////////////////////////////////////////////////////////////////

BreakpointColumns::Shown BreakpointColumns::GetDefaultShown()
{
    Shown  shown = {};



    shown[(size_t) Column::Name]      = true;
    shown[(size_t) Column::Condition] = true;
    shown[(size_t) Column::HitCount]  = true;
    shown[(size_t) Column::Kind]      = true;
    shown[(size_t) Column::Trigger]   = true;
    shown[(size_t) Column::KeptFor]   = true;
    shown[(size_t) Column::Cpu]       = true;
    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::FormatShown
//
//  One bit a column, in hex, after a space so it follows the other open
//  views' tokens.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::FormatShown (const Shown & shown)
{
    unsigned  mask = 0;



    if (shown == GetDefaultShown())
    {
        return std::string();
    }

    for (size_t i = 0; i < kCount; i++)
    {
        mask |= shown[i] ? (1u << i) : 0u;
    }

    return std::format (" {}={:X}", kpszToken, mask);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::ParseShown
//
//  A choice saved under an earlier token is read through the columns' order
//  then. The newest token found wins, wherever it sits in the text.
//
////////////////////////////////////////////////////////////////////////////////

BreakpointColumns::Shown BreakpointColumns::ParseShown (const std::string & text)
{
    Shown               shown      = GetDefaultShown();
    std::istringstream  in (text);
    std::string         token;
    unsigned            mask       = 0;
    int                 found      = 0;   // 0 none, 1 "bpcols", 2 "bpcols2", 3 "bpcols3", 4 "bpcols4", 5 "bpcols5"



    while (in >> token)
    {
        if (TryReadMask (token, kpszToken, mask))
        {
            shown = MakeShown (mask);
            found = 5;
        }
        else if (found < 5 && TryReadMask (token, kpszKeptForToken, mask))
        {
            shown                       = MakeShown (mask);
            shown[(size_t) Column::Cpu] = true;
            found                       = 4;
        }
        else if (found < 4 && TryReadMask (token, kpszTriggerToken, mask))
        {
            shown                           = MakeShown (mask);
            shown[(size_t) Column::KeptFor] = true;
            shown[(size_t) Column::Cpu]     = true;
            found                           = 3;
        }
        else if (found < 3 && TryReadMask (token, kpszKindToken, mask))
        {
            shown = MigrateKindShown (mask);
            found = 2;
        }
        else if (found < 2 && TryReadMask (token, kpszOldToken, mask))
        {
            shown = MigrateShown (mask);
            found = 1;
        }
    }

    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::TryReadMask
//
//  The hex mask of a "token=mask" word, when the word is that token's.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointColumns::TryReadMask (
    const std::string  & token,
    const char         * pszToken,
    unsigned           & mask)
{
    std::string  prefix = std::string (pszToken) + "=";
    std::string  value  = token.substr (std::min (prefix.size(), token.size()));
    unsigned     read   = 0;
    bool         isHex  = false;



    if (!token.starts_with (prefix) || value.empty())
    {
        return false;
    }

    isHex = std::from_chars (value.data(), value.data() + value.size(), read, 16).ptr == value.data() + value.size();

    if (!isHex)
    {
        return false;
    }

    mask = read;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::MakeShown
//
//  One bit a column, in the columns' order. Name shows whether or not its
//  bit is set.
//
////////////////////////////////////////////////////////////////////////////////

BreakpointColumns::Shown BreakpointColumns::MakeShown (unsigned mask)
{
    Shown  shown = {};



    for (size_t i = 0; i < kCount; i++)
    {
        shown[i] = (mask & (1u << i)) != 0;
    }

    shown[(size_t) Column::Name] = true;
    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::MigrateShown
//
//  A mask saved under the old token, whose bits followed the columns' order
//  before Kind: Name, Condition, Labels, Hit count, Filter, When hit,
//  Function, File, Address and Data. Labels' bit is Symbol's now, and
//  Filter's is ignored. Kind and Trigger, which that choice could not hide,
//  show, as they do by default.
//
////////////////////////////////////////////////////////////////////////////////

BreakpointColumns::Shown BreakpointColumns::MigrateShown (unsigned mask)
{
    static constexpr Column  kOldOrder[] = { Column::Name, Column::Condition, Column::Symbol, Column::HitCount, Column::Count,
                                             Column::WhenHit, Column::Function, Column::File, Column::Address, Column::Data };
    Shown                    shown       = {};



    for (size_t i = 0; i < std::size (kOldOrder); i++)
    {
        if (kOldOrder[i] == Column::Count)
        {
            continue;
        }

        shown[(size_t) kOldOrder[i]] = (mask & (1u << i)) != 0;
    }

    shown[(size_t) Column::Kind]    = true;
    shown[(size_t) Column::Trigger] = true;
    shown[(size_t) Column::KeptFor] = true;
    shown[(size_t) Column::Cpu]     = true;
    shown[(size_t) Column::Name]    = true;
    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::MigrateKindShown
//
//  A mask saved under "bpcols2", whose bits followed the columns' order
//  before Trigger: Name, Condition, Hit count, Kind, Symbol, When hit,
//  Function, File, Address and Data. Trigger, which that choice could not
//  hide, shows with Kind when Kind shows, since it holds half of what Kind
//  held then.
//
////////////////////////////////////////////////////////////////////////////////

BreakpointColumns::Shown BreakpointColumns::MigrateKindShown (unsigned mask)
{
    static constexpr Column  kKindOrder[] = { Column::Name, Column::Condition, Column::HitCount, Column::Kind, Column::Symbol,
                                              Column::WhenHit, Column::Function, Column::File, Column::Address, Column::Data };
    Shown                    shown        = {};



    for (size_t i = 0; i < std::size (kKindOrder); i++)
    {
        shown[(size_t) kKindOrder[i]] = (mask & (1u << i)) != 0;
    }

    shown[(size_t) Column::Trigger] = shown[(size_t) Column::Kind];
    shown[(size_t) Column::KeptFor] = true;
    shown[(size_t) Column::Cpu]     = true;
    shown[(size_t) Column::Name]    = true;
    return shown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::TryGetSourcePlace
//
//  A breakpoint set from source knows its line. Any other at an address
//  takes the first line that produced code there.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointColumns::TryGetSourcePlace (
    const DebuggerViewSnapshot                  & snapshot,
    const DebuggerViewSnapshot::BreakpointLine  & bp,
    int                                         & fileId,
    int                                         & line)
{
    if (!snapshot.source.has_value())
    {
        return false;
    }

    for (const auto & [file, lineNumber, breakpointId] : snapshot.source->breakpointLines)
    {
        if (breakpointId == bp.id)
        {
            fileId = file;
            line   = lineNumber;
            return true;
        }
    }

    if (bp.info.kind != BreakpointKind::Address || snapshot.source->lineAddresses == nullptr)
    {
        return false;
    }

    for (const auto & [place, address] : *snapshot.source->lineAddresses)
    {
        if (address == bp.info.address)
        {
            fileId = place.first;
            line   = place.second;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetPascalName
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::GetPascalName (const BreakpointInfo & info)
{
    PascalBreakSpec  spec = info.pascalSpec.value_or (PascalBreakSpec());



    if (spec.kind == PascalBreakSpec::Kind::Change)
    {
        return spec.expression;
    }

    if (spec.kind == PascalBreakSpec::Kind::Error)
    {
        return spec.error.has_value() ? std::format ("Pascal error {}", *spec.error) : std::string ("Pascal errors");
    }

    return spec.GetPlace();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetName
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::GetName (const DebuggerViewSnapshot::BreakpointLine & bp, const std::string & sourceLine)
{
    const BreakpointInfo  & info  = bp.info;
    std::string             range = GetRange (info);
    std::string             label = info.symbol.empty() ? bp.label : info.symbol;
    std::string             named = label.empty() ? range : label + " " + range;



    switch (info.kind)
    {
    case BreakpointKind::Address:        return sourceLine.empty() ? named : sourceLine;
    case BreakpointKind::Opcode:         return "Opcode " + Z80Opcode { info.opcodePrefix, info.opcode }.Format ("$");
    case BreakpointKind::Register:       return info.condition;
    case BreakpointKind::Brk:            return "BRK";
    case BreakpointKind::Interrupt:      return "Interrupt";
    case BreakpointKind::MemoryValue:    return std::format ("{} = ${:02X}", named, info.value.value_or (0));
    case BreakpointKind::Memory:         return named;
    case BreakpointKind::Disk:           return GetDiskName (info);
    case BreakpointKind::BasicLine:      return std::format ("Line {}{}", info.address, bp.isAbsent ? " (not in the program)" : "");
    case BreakpointKind::BasicVariable:  return info.basicName;
    case BreakpointKind::BasicError:     return "BASIC errors";
    case BreakpointKind::PascalCode:
    case BreakpointKind::PascalLine:
    case BreakpointKind::PascalChange:
    case BreakpointKind::PascalError:    return GetPascalName (info);
    case BreakpointKind::UnwrittenRead:  return info.isTracking ? "Reading uninitialized memory" : "Reading uninitialized memory, from the next power cycle";
    case BreakpointKind::VideoLine:      return (info.last > info.address) ? std::format ("Scanlines ${:X}-${:X}", info.address, info.last) : std::format ("Scanline ${:X}", info.address);
    case BreakpointKind::Beam:           return std::format ("Scanline ${:X}, cycle ${:X}", info.address, info.last);
    case BreakpointKind::RegisterChange: return GetChangeName (info);
    case BreakpointKind::UnstableOpcode: return "Unstable opcodes";
    }

    return named;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetChangeName
//
//  The description, in sentence case: "Bank change to $02".
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::GetChangeName (const BreakpointInfo & info)
{
    std::string  text = RegisterChangeSpecText::GetDescription (info.registerChange.value_or (RegisterChangeSpec {}));



    text[0] = (char) std::toupper ((unsigned char) text[0]);
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetDiskName
//
//  "Disk" and the description, which for an insert or an eject begins with
//  "disk" already.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::GetDiskName (const BreakpointInfo & info)
{
    std::string  description = DiskBreakSpecText::GetDescription (info.disk.value_or (DiskBreakSpec {}));



    return description.starts_with ("disk ") ? "Disk " + description.substr (5) : "Disk " + description;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetData
//
//  What a data breakpoint watches; any other kind has nothing here.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::GetData (const BreakpointInfo & info)
{
    static constexpr const char *  kAccess[] = { "Read", "Write", "Read or write" };



    switch (info.kind)
    {
    case BreakpointKind::Memory:      return std::format ("{} {}", kAccess[(size_t) info.access], GetRange (info));
    case BreakpointKind::MemoryValue: return std::format ("{} = ${:02X}", GetRange (info), info.value.value_or (0));
    default:                          return std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetDiskData
//
//  The controller's slot and the drive the breakpoint is for. With two Disk
//  II cards, one with no slot or drive is for both.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::GetDiskData (const DebuggerViewSnapshot & snapshot, const BreakpointInfo & info)
{
    DiskBreakSpec       spec  = info.disk.value_or (DiskBreakSpec {});
    DiskDriveFilter     drive = spec.drive;
    std::optional<int>  slot  = spec.slot;



    if (drive == DiskDriveFilter::Either && !slot.has_value() && snapshot.diskSlots.size() > 1)
    {
        return "Any Disk II drive";
    }

    if (!slot.has_value() && !snapshot.diskSlots.empty())
    {
        slot = snapshot.diskSlots.front();
    }

    return (slot.has_value() ? std::format ("Slot {}, ", *slot) : std::string()) +
           ((drive != DiskDriveFilter::Either) ? std::format ("drive {}", DiskBreakSpec::GetDriveNumber (drive)) : std::string ("either drive"));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetDiskAddress
//
//  An RWTS or driver breakpoint's routine, or that its vector has none yet;
//  nothing for the other disk events, which stop anywhere.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::GetDiskAddress (const BreakpointInfo & info)
{
    DiskEvent  event  = info.disk.value_or (DiskBreakSpec {}).event;
    bool       isCall = info.kind == BreakpointKind::Disk && (event == DiskEvent::RwtsCall || event == DiskEvent::DriverCall);



    if (!isCall)
    {
        return std::string();
    }

    return info.resolved.has_value() ? std::format ("${:04X}", *info.resolved) : std::string ("unresolved");
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetRange
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::GetRange (const BreakpointInfo & info)
{
    std::string  prefix = DebugProcessorText::GetPrefix (info.processor);
    std::string  text   = (info.last > info.address) ? std::format ("{}${:04X}-${:04X}", prefix, info.address, info.last)
                                                     : std::format ("{}${:04X}", prefix, info.address);



    for (Word address : info.moreAddresses)
    {
        text += std::format (", {}${:04X}", prefix, address);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::GetWhenHit
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointColumns::GetWhenHit (const BreakpointInfo & info)
{
    //  A logging breakpoint's message, as Visual Studio lists its actions.
    if (!info.log.empty())
    {
        return std::format ("Log \"{}\"{}", info.log, info.stops ? " and break" : std::string());
    }

    if (!info.stops)
    {
        return "Count";
    }

    return info.temporary ? "Break once" : "Break";
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::HasAddress
//
//  An opcode, a register condition, BRK and an interrupt stop anywhere.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointColumns::HasAddress (const BreakpointInfo & info)
{
    return info.kind == BreakpointKind::Address || info.kind == BreakpointKind::Memory ||
           info.kind == BreakpointKind::MemoryValue;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::HasRoutine
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointColumns::HasRoutine (const BreakpointInfo & info)
{
    return info.kind == BreakpointKind::Disk && info.resolved.has_value();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::TryGetSourceLine
//
//  The file and line a breakpoint sits on, from the loaded debug file.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointColumns::TryGetSourceLine (const DebuggerViewSnapshot & snapshot, int id, std::string & file, int & line)
{
    if (!snapshot.source.has_value())
    {
        return false;
    }

    for (const auto & [fileId, lineNumber, breakpointId] : snapshot.source->breakpointLines)
    {
        if (breakpointId != id)
        {
            continue;
        }

        for (const DebugSourceFile & source : snapshot.source->files)
        {
            if (source.id == fileId)
            {
                file = source.name;
                line = lineNumber;
                return true;
            }
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointColumns::HasProcessor
//
//  A disk, a place on the screen, and a BASIC line are the same for either
//  processor.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointColumns::HasProcessor (const BreakpointInfo & info)
{
    switch (info.kind)
    {
    case BreakpointKind::Disk:
    case BreakpointKind::BasicLine:
    case BreakpointKind::BasicVariable:
    case BreakpointKind::BasicError:
    case BreakpointKind::VideoLine:
    case BreakpointKind::Beam:
        return false;
    default:
        return true;
    }
}
