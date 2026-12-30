#include "Pch.h"

#include "Debugger/Pascal/PascalSourceMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourceMap::Set
//
////////////////////////////////////////////////////////////////////////////////

void PascalSourceMap::Set (std::vector<PascalLineRange> ranges)
{
    auto  getKey = [] (const PascalLineRange & range) { return std::tie (range.first.segmentHash, range.first.segment, range.first.procedure, range.first.offset); };



    m_ranges = std::move (ranges);
    m_starts.clear();
    std::ranges::sort (m_ranges, [getKey] (const PascalLineRange & a, const PascalLineRange & b) { return getKey (a) < getKey (b); });

    for (size_t i = 0; i < m_ranges.size(); i++)
    {
        if (m_ranges[i].isStart)
        {
            m_starts.try_emplace (m_ranges[i].line, i);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourceMap::Find
//
////////////////////////////////////////////////////////////////////////////////

const PascalLineRange * PascalSourceMap::Find (const PascalPosition & position) const
{
    constexpr auto  isBefore = [] (const PascalPosition & at, const PascalLineRange & range)
    {
        const PascalPosition & first = range.first;



        return std::tie (at.segmentHash, at.segment, at.procedure, at.offset) < std::tie (first.segmentHash, first.segment, first.procedure, first.offset);
    };
    auto                     after = std::upper_bound (m_ranges.begin(), m_ranges.end(), position, isBefore);
    const PascalLineRange  * range = (after != m_ranges.begin()) ? &*std::prev (after) : nullptr;



    return (range != nullptr && range->first.segmentHash == position.segmentHash && range->first.segment == position.segment &&
            range->first.procedure == position.procedure && position.offset < range->end) ? range : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourceMap::IsLineStart
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSourceMap::IsLineStart (const PascalPosition & position) const
{
    const PascalLineRange  * range = Find (position);



    return range != nullptr && range->isStart && range->first.offset == position.offset;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourceMap::FindLine
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PascalLineRange> PascalSourceMap::FindLine (int line) const
{
    auto  found = m_starts.lower_bound (line);



    return (found != m_starts.end()) ? std::optional<PascalLineRange> (m_ranges[found->second]) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourceMap::HasCode
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSourceMap::HasCode (int line) const
{
    return m_starts.contains (line);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSourceMap::HasProcedure
//
////////////////////////////////////////////////////////////////////////////////

bool PascalSourceMap::HasProcedure (const PascalPosition & position) const
{
    return std::ranges::any_of (m_ranges, [&position] (const PascalLineRange & range)
    {
        return range.first.segmentHash == position.segmentHash && range.first.segment == position.segment && range.first.procedure == position.procedure;
    });
}
