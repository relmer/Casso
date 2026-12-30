#include "Pch.h"

#include "Ui/Debugger/MemoryWindowViews.h"

#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/MemoryHandlers.h"





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowViews::BuildMemoryPanes
//
//  The memory pane and every memory window open.
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowViews::BuildMemoryPanes (DebugSession & session, DebuggerViewSnapshot & snapshot) const
{
    static constexpr uint32_t  kPaneDumpBytes = 64;
    MemoryData                 memory;



    //  The rows D would show, read without running D, so a bare D typed later
    //  still continues from the user's own last dump.
    memory = MemoryHandlers::MakeRows (session.GetTarget(), m_memoryAddress, (Word) std::min<uint32_t> ((uint32_t) m_memoryAddress + kPaneDumpBytes - 1, 0xFFFF));

    for (const MemoryRow & row : memory.rows)
    {
        DebuggerViewSnapshot::MemoryLine  line;



        line.address = row.address;
        line.region  = GetRegionLabel (row.region);

        for (const std::optional<Byte> & b : row.bytes)
        {
            //  An I/O byte is not read for display, because reading one can
            //  change the machine; it shows as "--" rather than a guess.
            line.bytes      += b.has_value() ? std::format ("{:02X} ", *b) : std::string ("-- ");
            line.characters += (b.has_value() && (*b & 0x7F) >= 0x20 && (*b & 0x7F) < 0x7F) ? (char) (*b & 0x7F) : '.';
        }

        if (!line.bytes.empty())
        {
            line.bytes.pop_back();
        }

        snapshot.memory.push_back (std::move (line));

        if ((int) snapshot.memory.size() >= kMemoryRows)
        {
            break;
        }
    }

    for (int id = 1; id <= kMaxMemoryWindows; id++)
    {
        std::optional<Word>  address = GetMemoryWindowAddress (id);

        if (address.has_value())
        {
            snapshot.memoryWindows.push_back (ReadMemoryWindow (session, id, *address, m_spaces[(size_t) (id - 1)]));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowViews::OpenMemoryWindow
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowViews::OpenMemoryWindow (int id, Word address)
{
    if (id == 1)
    {
        m_memoryAddress = address;
    }
    else if (id >= 2 && id <= kMaxMemoryWindows)
    {
        m_extraWindows[(size_t) (id - 2)] = address;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowViews::CloseMemoryWindow
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowViews::CloseMemoryWindow (int id)
{
    if (id >= 2 && id <= kMaxMemoryWindows)
    {
        m_extraWindows[(size_t) (id - 2)].reset();
        m_spaces[(size_t) (id - 1)].clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowViews::GetMemoryWindowAddress
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> MemoryWindowViews::GetMemoryWindowAddress (int id) const
{
    std::optional<Word>  address;



    if (id == 1)
    {
        address = m_memoryAddress;
    }
    else if (id >= 2 && id <= kMaxMemoryWindows)
    {
        address = m_extraWindows[(size_t) (id - 2)];
    }

    return address;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowViews::SetMemoryWindowSpace
//
////////////////////////////////////////////////////////////////////////////////

void MemoryWindowViews::SetMemoryWindowSpace (int id, const std::string & word)
{
    if (id >= 1 && id <= kMaxMemoryWindows)
    {
        m_spaces[(size_t) (id - 1)] = word;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowViews::GetMemoryWindowSpace
//
////////////////////////////////////////////////////////////////////////////////

std::string MemoryWindowViews::GetMemoryWindowSpace (int id) const
{
    return (id >= 1 && id <= kMaxMemoryWindows) ? m_spaces[(size_t) (id - 1)] : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowViews::HasSpace
//
////////////////////////////////////////////////////////////////////////////////

bool MemoryWindowViews::HasSpace() const
{
    return std::ranges::any_of (m_spaces, [] (const std::string & space) { return !space.empty(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowViews::ReadMemoryWindow
//
//  The rows D would show, read without running D, so the user's bare D still
//  continues from their own last dump, in the window's memory space; each row's region is given to every
//  byte in it, which is exact because rows start on eight-byte boundaries and
//  no region changes inside one.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerViewSnapshot::MemoryWindow MemoryWindowViews::ReadMemoryWindow (
    DebugSession       & session,
    int                  id,
    Word                 address,
    const std::string  & space)
{
    DebuggerViewSnapshot::MemoryWindow  window;
    Word                                first      = (Word) (address & ~(kMemoryRowBytes - 1));
    Word                                last       = (Word) std::min<uint32_t> ((uint32_t) first + kMemoryWindowBytes - 1, 0xFFFF);
    bool                                isSelected = false;
    MemoryData                          data;



    //  A space the machine lacks, such as one set before the machine changed,
    //  reads the current view.
    isSelected = !space.empty() && session.GetTarget().TrySelectMemorySpace (space);
    data       = MemoryHandlers::MakeRows (session.GetTarget(), first, last);

    if (isSelected)
    {
        (void) session.GetTarget().TrySelectMemorySpace (std::string());
        window.image = MakeSpaceImage (session, space);
    }

    window.id    = id;
    window.first = first;
    window.space = isSelected ? space : std::string();

    for (const MemoryRow & row : data.rows)
    {
        window.bytes.insert (window.bytes.end(), row.bytes.begin(), row.bytes.end());
        window.regions.insert (window.regions.end(), row.bytes.size(), row.region);
    }

    return window;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowViews::MakeSpaceImage
//
//  The 64K mapped now with the space's bytes in its ranges, for the window's
//  find.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<const DebugMemoryImage> MemoryWindowViews::MakeSpaceImage (DebugSession & session, const std::string & space)
{
    auto                          image  = std::make_shared<DebugMemoryImage>();
    std::vector<DebugSpaceImage>  spaces;



    session.GetTarget().TakeMemoryImage (*image);
    session.GetTarget().TakeSpaceImages (spaces);

    for (const DebugSpaceImage & each : spaces)
    {
        if (each.space.word != space)
        {
            continue;
        }

        std::ranges::copy (each.bytes, image->bytes.begin() + each.space.first);

        for (uint32_t at = each.space.first; at <= each.space.last; at++)
        {
            image->readable.set (at);
        }
    }

    return image;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryWindowViews::GetRegionLabel
//
////////////////////////////////////////////////////////////////////////////////

std::string MemoryWindowViews::GetRegionLabel (MemoryRegion region)
{
    if (region >= MemoryRegion::Bank0 && region <= MemoryRegion::BankLast)
    {
        return std::format ("BANK{:X}", (int) region - (int) MemoryRegion::Bank0);
    }

    switch (region)
    {
    case MemoryRegion::MainRam: return "RAM";
    case MemoryRegion::AuxRam:  return "AUX";
    case MemoryRegion::LcBank1: return "LC1";
    case MemoryRegion::LcBank2: return "LC2";
    case MemoryRegion::Rom:     return "ROM";
    case MemoryRegion::SlotRom: return "SLOT";
    case MemoryRegion::Io:      return "I/O";
    case MemoryRegion::SystemBank:
        return "SYSTEM";
    default:
        break;
    }

    return "?";
}
