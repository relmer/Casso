#include "Pch.h"

#include "Ui/Debugger/Panes/SharedLogLanes.h"




static constexpr std::string_view  s_kAddedKey = "addedLanes";





////////////////////////////////////////////////////////////////////////////////
//
//  SharedLogLanes::Add
//
////////////////////////////////////////////////////////////////////////////////

void SharedLogLanes::Add (const ILogLaneSource & source, bool isAdded)
{
    if (isAdded)
    {
        m_added.insert (source.GetLaneLogName());
    }
    else
    {
        m_added.erase (source.GetLaneLogName());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SharedLogLanes::SetInUse
//
////////////////////////////////////////////////////////////////////////////////

void SharedLogLanes::SetInUse (bool isInUse)
{
    for (ILogLaneSource * source : m_sources)
    {
        source->UseLanes (this, isInUse && IsAdded (*source));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SharedLogLanes::GetRevisions
//
////////////////////////////////////////////////////////////////////////////////

SharedLogLanes::Revisions SharedLogLanes::GetRevisions() const
{
    Revisions  revisions;



    for (const ILogLaneSource * source : m_sources)
    {
        revisions.push_back (IsAdded (*source) ? std::optional<uint64_t> (source->GetLaneRevision()) : std::nullopt);
    }

    return revisions;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SharedLogLanes::MarkMissing
//
//  The part of a lane before the log's oldest row has a note that indicates it, in
//  place of the lane's rest level.
//
////////////////////////////////////////////////////////////////////////////////

void SharedLogLanes::MarkMissing (uint64_t first, uint64_t from, CommLane & lane)
{
    std::erase_if (lane.segments, [from] (const CommSegment & segment) { return segment.last <= from; });

    if (!lane.segments.empty())
    {
        lane.segments.front().first = std::max (lane.segments.front().first, from);
    }

    lane.segments.insert (lane.segments.begin(), { .first = first, .last = from, .level = lane.restLevel, .note = L"not loaded" });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SharedLogLanes::AddLanes
//
////////////////////////////////////////////////////////////////////////////////

void SharedLogLanes::AddLanes (uint64_t first, uint64_t last, std::vector<CommLane> & lanes)
{
    m_revisions = GetRevisions();

    for (ILogLaneSource * source : m_sources)
    {
        std::optional<uint64_t>  from  = source->GetFirstLaneCycle();
        std::wstring             title = source->GetLaneLogTitle();
        std::vector<CommLane>    added;

        if (!IsAdded (*source))
        {
            continue;
        }

        source->RequestLanes (first);
        source->BuildLanes   (first, last, added);

        for (CommLane & lane : added)
        {
            lane.label = lane.label.empty() ? lane.name : lane.label;
            lane.name  = std::format (L"{} ({})", lane.name, title);

            if (from.value_or (last) > first)
            {
                MarkMissing (first, std::min (from.value_or (last), last), lane);
            }

            lanes.push_back (std::move (lane));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SharedLogLanes options
//
////////////////////////////////////////////////////////////////////////////////

std::string SharedLogLanes::GetOptionsText() const                     { return FormatNames (s_kAddedKey, m_added); }
void        SharedLogLanes::SetOptionsText (const std::string & text)  { m_added = ParseNames (s_kAddedKey, text); }





////////////////////////////////////////////////////////////////////////////////
//
//  SharedLogLanes::FormatNames
//
////////////////////////////////////////////////////////////////////////////////

std::string SharedLogLanes::FormatNames (std::string_view key, const std::set<std::string> & names)
{
    std::string  text;



    for (const std::string & name : names)
    {
        text += (text.empty() ? std::format (";{}=", key) : ",") + name;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SharedLogLanes::ParseNames
//
////////////////////////////////////////////////////////////////////////////////

std::set<std::string> SharedLogLanes::ParseNames (std::string_view key, const std::string & text)
{
    std::string            field = std::format (";{}=", key);
    size_t                 start = text.find (field);
    std::set<std::string>  parsed;
    std::stringstream      names;
    std::string            name;



    if (start == std::string::npos)
    {
        return parsed;
    }

    start += field.size();
    names.str (text.substr (start, text.find (';', start) - start));

    while (std::getline (names, name, ','))
    {
        parsed.insert (name);
    }

    return parsed;
}
