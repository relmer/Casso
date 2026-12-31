#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/ILogLaneSource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SharedLogLanes
//
//  The lanes a log's graph has from other logs, after the lanes of its log. The
//  user adds a log's lanes in the Lanes menu, and each can then be hidden as the
//  graph's others can.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class SharedLogLanes
{
public:
    //  The options text's field for the lanes the user has hidden.
    static constexpr std::string_view  kHiddenKey = "hiddenLanes";

    void  SetSources     (std::vector<ILogLaneSource *> sources) { m_sources = std::move (sources); }

    const std::vector<ILogLaneSource *>  & GetSources () const { return m_sources; }

    bool  IsAdded        (const ILogLaneSource & source) const { return m_added.contains (source.GetLaneLogName()); }
    bool  HasAdded       () const { return !m_added.empty(); }
    void  Add            (const ILogLaneSource & source, bool isAdded);

    //  Whether the graph is on the screen, each frame. The logs it has lanes from
    //  are in use while it is.
    void  SetInUse       (bool isInUse);

    //  Whether the rows of an added log changed since the last AddLanes.
    bool  IsChanged      () const { return m_revisions != GetRevisions(); }

    //  The lanes over [first, last), at the end of `lanes`. Each has its log's
    //  name in its name, since two logs can have lanes with one name.
    void  AddLanes       (uint64_t first, uint64_t last, std::vector<CommLane> & lanes);

    //  ";addedLanes=videolog,soundlog", or an empty string with none, and back
    //  from a text with it.
    std::string  GetOptionsText () const;
    void         SetOptionsText (const std::string & text);

    //  ";key=one,two" for a set of names, or an empty string with none, and the
    //  names back from a text with it.
    static std::string            FormatNames (std::string_view key, const std::set<std::string> & names);
    static std::set<std::string>  ParseNames  (std::string_view key, const std::string & text);

private:
    using Revisions = std::vector<std::optional<uint64_t>>;

    Revisions    GetRevisions () const;
    static void  MarkMissing  (uint64_t first, uint64_t from, CommLane & lane);

    std::vector<ILogLaneSource *>  m_sources;
    std::set<std::string>          m_added;
    Revisions                      m_revisions;
};
