#include "Pch.h"

#include "Debugger/LineTable.h"

#include "Debugger/CDebug/CDebugInfo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LineTable::Clear
//
////////////////////////////////////////////////////////////////////////////////

void LineTable::Clear()
{
    m_byAddress.clear();
    m_byLine.clear();
    m_statementsByLine.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LineTable::Build
//
//  A span's first address is its segment's start plus its own. Positions at an
//  address are sorted with a compiler's line first, then by depth, so the
//  invocation comes before the body.
//
////////////////////////////////////////////////////////////////////////////////

void LineTable::Build (const DebugFile & file)
{
    std::map<int, uint32_t>                 segmentStart;
    std::map<int, std::pair<Word, Word>>    spanRange;



    Clear();
    m_byAddress.resize (kAddressSpace);

    for (const DebugSegment & segment : file.segments)
    {
        segmentStart[segment.id] = segment.start;
    }

    for (const DebugSpan & span : file.spans)
    {
        uint32_t  first = segmentStart[span.segment] + span.start;

        if (span.size > 0 && first + span.size - 1 < kAddressSpace)
        {
            spanRange[span.id] = { (Word) first, (Word) (first + span.size - 1) };
        }
    }

    for (const DebugLine & line : file.lines)
    {
        SourcePosition  position = { line.file, line.line, line.type, line.depth, line.isStatement };

        for (int span : line.spans)
        {
            auto  found = spanRange.find (span);

            if (found == spanRange.end())
            {
                continue;
            }

            m_byLine[{ line.file, line.line }].push_back (found->second);

            if (line.isStatement)
            {
                m_statementsByLine[{ line.file, line.line }].push_back (found->second);
            }

            for (uint32_t address = found->second.first; address <= found->second.second; address++)
            {
                m_byAddress[address].push_back (position);
            }
        }
    }

    //  A compiler's line, such as a C line from cc65, comes before the line of
    //  the assembly file the compiler wrote for it, so an address resolves to
    //  the C line.
    for (std::vector<SourcePosition> & positions : m_byAddress)
    {
        std::stable_sort (positions.begin(), positions.end(),
                          [] (const SourcePosition & a, const SourcePosition & b)
                          {
                              bool  isExternalA = a.type == DebugLineType::External;
                              bool  isExternalB = b.type == DebugLineType::External;

                              if (isExternalA != isExternalB)
                              {
                                  return isExternalA;
                              }

                              return a.depth < b.depth;
                          });
    }

    MarkSupportCode (file);

    if (file.cDebugInfo != nullptr)
    {
        FillInlineDepths (*file.cDebugInfo);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LineTable::FillInlineDepths
//
//  A C line's inline depth is the count of inlined calls whose code contains
//  the address: 0 in a function's own body, 1 in a call inlined into it.
//
////////////////////////////////////////////////////////////////////////////////

void LineTable::FillInlineDepths (const CDebugInfo & info)
{
    for (size_t address = 0; address < m_byAddress.size(); address++)
    {
        int  depth = 0;



        if (m_byAddress[address].empty())
        {
            continue;
        }

        depth = (int) info.GetInlineChainAt ((uint32_t) address).size();

        for (SourcePosition & position : m_byAddress[address])
        {
            position.inlineDepth = depth;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LineTable::MarkSupportCode
//
//  In a C program, an assembly file that only library modules include, such
//  as the compiler's runtime, and an assembly file with code at a C line's
//  address, which the compiler generated. In a program with no C lines,
//  nothing is marked, so its library sources are stepped through.
//
////////////////////////////////////////////////////////////////////////////////

void LineTable::MarkSupportCode (const DebugFile & file)
{
    std::set<int>  libraryModules;
    std::set<int>  supportFiles;
    bool           hasC = false;



    for (const std::vector<SourcePosition> & positions : m_byAddress)
    {
        if (positions.empty() || positions.front().type != DebugLineType::External)
        {
            continue;
        }

        hasC = true;

        for (const SourcePosition & position : positions)
        {
            if (position.type == DebugLineType::Asm)
            {
                supportFiles.insert (position.file);
            }
        }
    }

    if (!hasC)
    {
        return;
    }

    for (const DebugModule & each : file.modules)
    {
        if (each.library >= 0)
        {
            libraryModules.insert (each.id);
        }
    }

    for (const DebugSourceFile & source : file.files)
    {
        if (!source.modules.empty() && std::ranges::all_of (source.modules, [&] (int id) { return libraryModules.contains (id); }))
        {
            supportFiles.insert (source.id);
        }
    }

    for (std::vector<SourcePosition> & positions : m_byAddress)
    {
        bool  isSupport = std::ranges::any_of (positions, [&] (const SourcePosition & position) { return supportFiles.contains (position.file); });

        for (SourcePosition & position : positions)
        {
            position.isSupport = isSupport && position.type != DebugLineType::External;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LineTable::GetPositionsAt
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<SourcePosition> & LineTable::GetPositionsAt (Word address) const
{
    static const std::vector<SourcePosition>  s_none;



    return m_byAddress.empty() ? s_none : m_byAddress[address];
}





////////////////////////////////////////////////////////////////////////////////
//
//  LineTable::GetInnermostAt
//
////////////////////////////////////////////////////////////////////////////////

const SourcePosition * LineTable::GetInnermostAt (Word address) const
{
    const std::vector<SourcePosition> & positions = GetPositionsAt (address);



    if (positions.empty())
    {
        return nullptr;
    }

    return (positions.front().type == DebugLineType::External) ? &positions.front() : &positions.back();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LineTable::GetRanges
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<Word, Word>> LineTable::GetRanges (int file, int line) const
{
    auto  found = m_byLine.find ({ file, line });



    return (found != m_byLine.end()) ? found->second : std::vector<std::pair<Word, Word>>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LineTable::GetStatementRanges
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::pair<Word, Word>> LineTable::GetStatementRanges (int file, int line) const
{
    auto                                 found = m_statementsByLine.find ({ file, line });
    std::vector<std::pair<Word, Word>>   ranges;
    std::vector<std::pair<Word, Word>>   merged;



    if (found == m_statementsByLine.end())
    {
        return GetRanges (file, line);
    }

    ranges = found->second;
    std::ranges::sort (ranges);

    for (const std::pair<Word, Word> & range : ranges)
    {
        if (!merged.empty() && range.first <= (uint32_t) merged.back().second + 1)
        {
            merged.back().second = std::max (merged.back().second, range.second);
            continue;
        }

        merged.push_back (range);
    }

    return merged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LineTable::GetNextLineWithCode
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> LineTable::GetNextLineWithCode (int file, int line) const
{
    auto  found = m_byLine.lower_bound ({ file, line });



    if (found == m_byLine.end() || found->first.first != file)
    {
        return std::nullopt;
    }

    return found->first.second;
}
