#include "Pch.h"

#include "Debugger/CSoftStackRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftStackRows::GetSlots
//
//  A row has a slot when every byte of its value has a memory target and the
//  addresses are consecutive. Values in registers, and aggregates, which have
//  no targets, have none; their members are rows.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CSoftStackSlot> CSoftStackRows::GetSlots (const std::vector<CWatchRow> & rows)
{
    std::vector<CSoftStackSlot>  slots;



    for (const CWatchRow & row : rows)
    {
        bool  isMemory = !row.targets.empty() && std::ranges::none_of (row.targets, [] (const CByteTarget & target) { return target.isRegister; });
        bool  isRun    = isMemory;

        for (size_t i = 1; i < row.targets.size() && isRun; i++)
        {
            isRun = row.targets[i].address == (Word) (row.targets[i - 1].address + 1);
        }

        if (isRun)
        {
            slots.push_back ({ row.path, row.targets[0].address, (uint32_t) row.targets.size() });
        }
    }

    return slots;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftStackRows::Build
//
//  Frames are grouped by function: the inlined calls above a function share
//  its bytes, so their variables join the function's. A function's bytes end
//  where the next function out begins. When that function's RS0 is not known,
//  the end is not known and the function has no rows. A frame in no function
//  has no rows.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CSoftStackLine> CSoftStackRows::Build (
    const std::vector<CFrame>                       & frames,
    const std::vector<std::vector<CSoftStackSlot>>  & slots,
    std::optional<Word>                               top,
    const ReadFn                                    & read)
{
    std::vector<CSoftStackLine>  lines;
    std::vector<CSoftStackSlot>  group;



    for (size_t i = 0; i < frames.size(); i++)
    {
        const CFrame  & frame = frames[i];
        size_t          next  = i + 1;



        if (frame.function < 0)
        {
            continue;
        }

        for (CSoftStackSlot slot : slots[i])
        {
            slot.function = frame.isInlined ? frame.name + kpszInlined : std::string();
            group.push_back (std::move (slot));
        }

        if (frame.isInlined)
        {
            continue;
        }

        while (next < frames.size() && (frames[next].isInlined || frames[next].function < 0))
        {
            next++;
        }

        AddRows (frame, (next < frames.size()) ? frames[next].softStackPointer : top, group, read, lines);
        group.clear();
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftStackRows::AddRows
//
//  The rows of one function: from its RS0 to `end`, at most kMaxFrameBytes of
//  them. A slot starts a row of its bytes; bytes between slots are rows of up
//  to kBytesPerRow, with no variable. A slot that begins inside the one before
//  it is dropped. A row has the function of its frame, or the inlined call
//  whose variable it has.
//
////////////////////////////////////////////////////////////////////////////////

void CSoftStackRows::AddRows (
    const CFrame                       & frame,
    std::optional<Word>                  end,
    std::vector<CSoftStackSlot>        & group,
    const ReadFn                       & read,
    std::vector<CSoftStackLine>        & lines)
{
    size_t  at     = 0;
    size_t  limit  = 0;
    size_t  stop   = 0;
    size_t  first  = 0;
    size_t  slot   = 0;
    size_t  before = lines.size();
    bool    hasEnd = end.has_value() && frame.softStackPointer.has_value() && *frame.softStackPointer != 0;



    if (!hasEnd || *end <= *frame.softStackPointer)
    {
        return;
    }

    std::ranges::stable_sort (group, [] (const CSoftStackSlot & left, const CSoftStackSlot & right) { return left.address < right.address; });

    first = *frame.softStackPointer;
    at    = first;
    stop  = *end;
    limit = (std::min) (stop, first + kMaxFrameBytes);

    while (at < limit)
    {
        size_t       count    = 0;
        bool         isFirst  = lines.size() == before;
        std::string  previous = isFirst ? std::string() : lines.back().function;



        while (slot < group.size() && (group[slot].address < at || group[slot].size == 0))
        {
            slot++;
        }

        if (slot < group.size() && group[slot].address == at)
        {
            count = (std::min) ((size_t) group[slot].size, limit - at);
            lines.push_back (MakeLine (group[slot].function.empty() ? frame.name : group[slot].function, (Word) at, count, group[slot].name, read));
            slot++;
        }
        else
        {
            count = (std::min) (kBytesPerRow, limit - at);

            if (slot < group.size() && group[slot].address < at + count)
            {
                count = group[slot].address - at;
            }

            lines.push_back (MakeLine (frame.name, (Word) at, count, std::string(), read));
        }

        lines.back().isRepeat = !isFirst && lines.back().function == previous;

        at += count;
    }

    if (limit < stop)
    {
        lines.push_back ({ .function = frame.name, .isRepeat = true, .address = (Word) limit, .bytes = kpszCut });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftStackRows::MakeLine
//
////////////////////////////////////////////////////////////////////////////////

CSoftStackLine CSoftStackRows::MakeLine (const std::string & function, Word address, size_t count, const std::string & variable, const ReadFn & read)
{
    CSoftStackLine  line;



    line.function = function;
    line.address  = address;
    line.variable = variable;

    for (size_t i = 0; i < count; i++)
    {
        Byte  value  = 0;
        bool  isRead = read ((Word) (address + i), value);



        line.bytes += (i == 0 ? "" : " ") + (isRead ? std::format ("{:02X}", value) : std::string ("??"));
    }

    return line;
}
