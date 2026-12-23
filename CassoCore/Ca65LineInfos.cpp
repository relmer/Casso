#include "Pch.h"

#include "Ca65LineInfos.h"
#include "Cc65/Cc65Object.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::Ca65LineInfos
//
//  Before the first line is read, the active line is line zero of the main
//  source.
//
////////////////////////////////////////////////////////////////////////////////

Ca65LineInfos::Ca65LineInfos (const Ca65SourceLines & lines, const Ca65Segments & segments) :
    m_lines    (lines),
    m_segments (segments)
{
    m_fileLine = Start ({}, Cc65Format::kLineAssembler, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::Start
//
////////////////////////////////////////////////////////////////////////////////

int Ca65LineInfos::Start (const Ca65Position & position, uint32_t type, int depth)
{
    Active  active;



    UpdateSizes();

    active.info    = GetOrAdd (position, type | ((uint32_t) depth << Cc65Format::kLineDepthShift));
    active.segment = m_segments.GetActiveIndex();
    active.sizes   = m_sizes;
    m_activeSet    = kNoSet;

    m_active.push_back (std::move (active));

    return m_active.back().info;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::End
//
//  The segment that was active at the start is first, as in ca65.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65LineInfos::End (int info)
{
    std::vector<Active>::iterator  found = std::ranges::find (m_active, info, &Active::info);
    Sizes                          started;
    std::vector<int>               order;
    uint32_t                       start = 0;
    int                            index = 0;



    if (found == m_active.end())
    {
        return;
    }

    UpdateSizes();

    started = found->sizes;

    if (started != m_sizes)
    {
        order.push_back (found->segment);
    }

    for (index = 0; index < (int) m_sizes->size() && started != m_sizes; index++)
    {
        if (index != found->segment)
        {
            order.push_back (index);
        }
    }

    for (int segment : order)
    {
        start = (size_t) segment < started->size() ? started->at ((size_t) segment) : 0;

        if (m_sizes->at ((size_t) segment) > start)
        {
            m_infos[(size_t) info].spans.push_back ({ segment, start, m_sizes->at ((size_t) segment) - start });
        }
    }

    m_active.erase (found);
    m_activeSet = kNoSet;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::EndAll
//
////////////////////////////////////////////////////////////////////////////////

void Ca65LineInfos::EndAll()
{
    while (!m_active.empty())
    {
        End (m_active.back().info);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::SetFileLine
//
////////////////////////////////////////////////////////////////////////////////

void Ca65LineInfos::SetFileLine (const Ca65Position & position)
{
    if (!IsSameLine (m_infos[(size_t) m_fileLine].line, position.line))
    {
        End (m_fileLine);
        m_fileLine = Start (position, Cc65Format::kLineAssembler, 0);
        m_fileSet  = kNoSet;
    }

    m_fileReading = position.line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::GetPosition
//
////////////////////////////////////////////////////////////////////////////////

Ca65Position Ca65LineInfos::GetPosition (int info) const
{
    Ca65Position  position;



    position.line   = info == m_fileLine ? m_fileReading : m_infos[(size_t) info].line;
    position.column = (int) m_infos[(size_t) info].column + 1;

    return position;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::GetFileLineSet
//
////////////////////////////////////////////////////////////////////////////////

int Ca65LineInfos::GetFileLineSet()
{
    if (m_fileSet == kNoSet)
    {
        m_fileSet = GetOrAddSet ({ m_fileLine });
    }

    return m_fileSet;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::GetActiveSet
//
////////////////////////////////////////////////////////////////////////////////

int Ca65LineInfos::GetActiveSet()
{
    std::vector<int>  infos;



    if (m_activeSet == kNoSet)
    {
        for (const Active & active : m_active)
        {
            infos.push_back (active.info);
        }

        m_activeSet = GetOrAddSet (infos);
    }

    return m_activeSet;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::GetOrAddSet
//
////////////////////////////////////////////////////////////////////////////////

int Ca65LineInfos::GetOrAddSet (const std::vector<int> & infos)
{
    std::map<std::vector<int>, int>::const_iterator  found = m_setIndexes.find (infos);
    int                                              index = 0;



    if (found != m_setIndexes.end())
    {
        index = found->second;
    }
    else
    {
        index               = (int) m_sets.size();
        m_setIndexes[infos] = index;
        m_sets.push_back (infos);
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::GetOrAdd
//
//  One entry for each line and type. A file that is included again uses the
//  entries of the first time. The column is the one of the first token.
//
////////////////////////////////////////////////////////////////////////////////

int Ca65LineInfos::GetOrAdd (const Ca65Position & position, uint32_t type)
{
    Key                                 key   = { FindFirst (position.line), type };
    std::map<Key, int>::const_iterator  found = m_indexes.find (key);
    Info                                info;
    int                                 index = 0;



    if (found != m_indexes.end())
    {
        index = found->second;
    }
    else
    {
        index          = (int) m_infos.size();
        info.line      = key.first;
        info.column    = (uint32_t) std::max (position.column - 1, 0);
        info.type      = type;
        m_indexes[key] = index;
        m_infos.push_back (std::move (info));
    }

    return index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::UpdateSizes
//
//  Most lines of an expansion have no bytes. The sizes are copied again only
//  after a line that has some.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65LineInfos::UpdateSizes()
{
    if (m_sizes == nullptr || m_fragmentCount != m_segments.GetFragmentCount())
    {
        m_sizes         = std::make_shared<const std::vector<uint32_t>> (m_segments.GetSizes());
        m_fragmentCount = m_segments.GetFragmentCount();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::FindFirst
//
////////////////////////////////////////////////////////////////////////////////

int Ca65LineInfos::FindFirst (int line)
{
    constexpr int  kNotRead = -1;



    if (line < 0)
    {
        return line;
    }

    if ((size_t) line >= m_firsts.size())
    {
        m_firsts.resize ((size_t) line + 1, kNotRead);
    }

    if (m_firsts[(size_t) line] == kNotRead)
    {
        const Ca65SourceLines::Line  & source = m_lines.Get (line);

        m_firsts[(size_t) line] = m_firstReadings.try_emplace ({ source.file, source.number }, line).first->second;
    }

    return m_firsts[(size_t) line];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65LineInfos::IsSameLine
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65LineInfos::IsSameLine (int left, int right) const
{
    const Ca65SourceLines::Line  & leftLine  = m_lines.Get (left);
    const Ca65SourceLines::Line  & rightLine = m_lines.Get (right);



    return left == right || (left >= 0 && right >= 0 && leftLine.number == rightLine.number && leftLine.file == rightLine.file);
}
