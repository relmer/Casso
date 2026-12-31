#include "Pch.h"

#include "JamLog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  JamLog::AddStep
//
//  At the end of the newest span while the machine runs on. After a seek the
//  position can be in a span already, or after an older one.
//
////////////////////////////////////////////////////////////////////////////////

void JamLog::AddStep()
{
    uint64_t  position = *m_position;
    auto      next     = m_jams.end();



    if (!m_jams.empty() && m_jams.back().to == position)
    {
        m_jams.back().to++;
        return;
    }

    next = std::ranges::find_if (m_jams, [position] (const Span & span) { return span.to >= position; });

    if (next == m_jams.end() || next->from > position + 1)
    {
        m_jams.insert (next, { position, position + 1 });
        return;
    }

    next->from = std::min (next->from, position);
    next->to   = std::max (next->to,   position + 1);

    if (next + 1 != m_jams.end() && (next + 1)->from <= next->to)
    {
        next->to = (next + 1)->to;
        m_jams.erase (next + 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  JamLog::DropFrom
//
////////////////////////////////////////////////////////////////////////////////

void JamLog::DropFrom (uint64_t position)
{
    while (!m_jams.empty() && m_jams.back().from >= position)
    {
        m_jams.pop_back();
    }

    if (!m_jams.empty())
    {
        m_jams.back().to = std::min (m_jams.back().to, position);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  JamLog::CountIn
//
////////////////////////////////////////////////////////////////////////////////

uint64_t JamLog::CountIn (uint64_t from, uint64_t to) const
{
    uint64_t  count = 0;



    for (const Span & jam : m_jams)
    {
        uint64_t  first = std::max (jam.from, from);
        uint64_t  last  = std::min (jam.to, to);



        count += (first < last) ? last - first : 0;
    }

    return count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  JamLog::AddInstructions
//
////////////////////////////////////////////////////////////////////////////////

void JamLog::AddInstructions (const Span & span, std::vector<Span> & outSpans) const
{
    uint64_t  from = span.from;



    for (const Span & jam : m_jams)
    {
        if (jam.to <= from || jam.from >= span.to)
        {
            continue;
        }

        if (jam.from > from)
        {
            outSpans.push_back ({ from, jam.from });
        }

        from = jam.to;
    }

    if (from < span.to)
    {
        outSpans.push_back ({ from, span.to });
    }
}
