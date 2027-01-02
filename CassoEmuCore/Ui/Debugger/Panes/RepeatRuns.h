#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  RepeatRuns
//
//  Rows that are the same as one of the last few different rows, such as a
//  switch a program turns on and off again and again.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

template <typename Key>
class RepeatRuns
{
public:
    void  Restart () { m_recent.clear(); }

    //  The first of the rows the same as this one, or `index`. Another
    //  kMaxDifferent rows between end a run.
    size_t  Add (const Key & key, size_t index)
    {
        auto    found = std::ranges::find (m_recent, key, &std::pair<Key, size_t>::first);
        size_t  first = (found != m_recent.end()) ? found->second : index;



        if (found != m_recent.end())
        {
            m_recent.erase (found);
        }

        m_recent.insert (m_recent.begin(), { key, first });

        if (m_recent.size() > kMaxDifferent)
        {
            m_recent.pop_back();
        }

        return first;
    }

private:
    static constexpr size_t  kMaxDifferent = 4;

    std::vector<std::pair<Key, size_t>>  m_recent;     // the last one first
};
