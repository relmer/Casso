#include "Pch.h"

#include "Debugger/AppleWinParser.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Ui/Debugger/BreakpointHistory.h"
#include "Ui/Debugger/DebuggerActions.h"
#include "Ui/Debugger/BreakpointActions.h"
#include "Ui/Debugger/UndoText.h"





//  In the history's text, a step's stop settings have this in place of a
//  handle. It isn't a hex digit, so it is never read as one.
static constexpr const char  * s_kpszStopSettingsField = "S";





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::Record
//
//  Every breakpoint the change added, removed or altered is an entry, in id
//  order, so undoing walks them back in the reverse of that order. The step
//  also has the settings BRKUNINIT and BRKUNSTABLE on either side of it.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHistory::Record (DebugSession & session, const Change & change)
{
    std::map<int, BreakpointInfo>  before      = ListById (session);
    std::map<int, Saved>           savedBefore = SaveAll (session);
    std::map<int, BreakpointInfo>  after;
    std::map<int, Saved>           savedAfter;
    Step                           step;



    step.settingsBefore = GetStopSettings (session);
    change();
    step.settingsAfter  = GetStopSettings (session);

    after      = ListById (session);
    savedAfter = SaveAll (session);

    for (const auto & [id, info] : before)
    {
        auto  now = after.find (id);

        if (now == after.end())
        {
            step.entries.push_back ({ GetHandle (id), info, std::nullopt, savedBefore[id], std::nullopt });
        }
        else if (!IsSame (info, now->second))
        {
            step.entries.push_back ({ GetHandle (id), info, now->second, savedBefore[id], savedAfter[id] });
        }
    }

    for (const auto & [id, info] : after)
    {
        if (!before.contains (id))
        {
            step.entries.push_back ({ GetHandle (id), std::nullopt, info, std::nullopt, savedAfter[id] });
        }
    }

    if (step.IsEmpty())
    {
        return;
    }

    m_undo.push_back (std::move (step));
    m_redo.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::TryUndo
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHistory::TryUndo (DebugSession & session, std::vector<std::string> & lines)
{
    Step                  step;
    std::vector<Outcome>  outcomes;



    lines.clear();

    if (m_undo.empty())
    {
        return false;
    }

    step = std::move (m_undo.back());
    m_undo.pop_back();

    for (auto entry = step.entries.rbegin(); entry != step.entries.rend(); ++entry)
    {
        outcomes.push_back (Apply (session, *entry, entry->after, entry->before, entry->savedBefore));
    }

    lines = Describe (outcomes, ApplyStopSettings (session, step.settingsAfter, step.settingsBefore));
    m_redo.push_back (std::move (step));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::TryRedo
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHistory::TryRedo (DebugSession & session, std::vector<std::string> & lines)
{
    Step                  step;
    std::vector<Outcome>  outcomes;



    lines.clear();

    if (m_redo.empty())
    {
        return false;
    }

    step = std::move (m_redo.back());
    m_redo.pop_back();

    for (const Entry & entry : step.entries)
    {
        outcomes.push_back (Apply (session, entry, entry.before, entry.after, entry.savedAfter));
    }

    lines = Describe (outcomes, ApplyStopSettings (session, step.settingsBefore, step.settingsAfter));
    m_undo.push_back (std::move (step));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::GetFlagsAction
//
////////////////////////////////////////////////////////////////////////////////

DebuggerAction BreakpointHistory::GetFlagsAction (int id, const BreakpointInfo & info, CommandMode mode)
{
    return BreakpointActions::GetChangeBreakpoint (id, info.enabled, info.temporary, info.stops, mode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::Describe
//
//  One console line for each breakpoint an undo or redo changed, saying
//  what happened to it, then the lines for the settings it changed, or one
//  line for no change.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> BreakpointHistory::Describe (const std::vector<Outcome> & outcomes, const std::vector<std::string> & settingLines)
{
    std::vector<std::string>  lines;



    for (const Outcome & outcome : outcomes)
    {
        if (outcome.kind == Outcome::Kind::None)
        {
            continue;
        }

        lines.push_back (std::format ("{} breakpoint {} ({})",
                                      outcome.kind == Outcome::Kind::Removed ? "Removed" : "Restored",
                                      outcome.id,
                                      BreakpointHandlers::Describe (outcome.info)));
    }

    lines.insert (lines.end(), settingLines.begin(), settingLines.end());

    if (lines.empty())
    {
        lines.push_back ("No breakpoint changed");
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::DescribeStep
//
//  What the step did, for Undo's and Redo's tips: the breakpoints it
//  deleted, added, enabled, disabled, renamed or changed, one by its number
//  or several by their count.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BreakpointHistory::DescribeStep (const Step & step)
{
    size_t        removed  = 0;
    size_t        added    = 0;
    size_t        enabled  = 0;
    size_t        disabled = 0;
    size_t        renamed  = 0;
    size_t        grouped  = 0;
    size_t        changed  = 0;
    size_t        count    = step.entries.size();
    int           id       = -1;
    auto          what     = [&id] (const wchar_t * verb, size_t matched)
    {
        return (matched == 1) ? std::format (L"{} breakpoint #{}", verb, id) : std::format (L"{} {} breakpoints", verb, matched);
    };



    for (const Entry & entry : step.entries)
    {
        bool  isFlags = entry.before.has_value() && entry.after.has_value() && entry.before->enabled != entry.after->enabled;
        bool  isName  = entry.before.has_value() && entry.after.has_value() && entry.before->name != entry.after->name;
        bool  isGroup = entry.before.has_value() && entry.after.has_value() && entry.before->group != entry.after->group;

        id = entry.after.has_value() ? entry.after->id : entry.before.has_value() ? entry.before->id : id;

        if      (entry.before.has_value() && !entry.after.has_value()) { removed++; }
        else if (!entry.before.has_value() && entry.after.has_value()) { added++; }
        else if (isFlags && entry.after->enabled)                      { enabled++; }
        else if (isFlags)                                              { disabled++; }
        else if (isName)                                               { renamed++; }
        else if (isGroup)                                              { grouped++; }
        else                                                           { changed++; }
    }

    if (count == 0)        { return L"change stop settings"; }
    if (removed == count) { return what (L"delete", removed); }
    if (added == count)   { return what (L"add", added); }
    if (enabled == count) { return what (L"enable", enabled); }
    if (disabled == count) { return what (L"disable", disabled); }
    if (renamed == count) { return what (L"rename", renamed); }
    if (grouped == count) { return what (L"regroup", grouped); }

    return (count == 1) ? what (L"edit", 1) : what (L"change", count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::Apply
//
//  Takes one breakpoint from `from` to `to` straight from the table entry
//  saved with the step, with no command built or run. A breakpoint that
//  should exist and no longer does, or is no longer the one recorded, is
//  left alone, and so is one to add back that is already defined.
//
////////////////////////////////////////////////////////////////////////////////

BreakpointHistory::Outcome BreakpointHistory::Apply (
    DebugSession                         & session,
    const Entry                          & entry,
    const std::optional<BreakpointInfo>  & from,
    const std::optional<BreakpointInfo>  & to,
    const std::optional<Saved>           & saved)
{
    std::optional<int>  id;



    if (!from.has_value())
    {
        if (!saved.has_value() || !to.has_value() || IsDefined (session, *to))
        {
            return {};
        }

        Add (session, entry.handle, *saved);
        return { Outcome::Kind::Restored, m_ids[entry.handle], *to };
    }

    id = GetLiveId (session, entry.handle, *from);

    if (!id.has_value())
    {
        return {};
    }

    if (!to.has_value())
    {
        BreakpointHandlers::Remove (session, *id);
        return { Outcome::Kind::Removed, *id, *from };
    }

    if (BreakpointHandlers::MakeDefinition (*from) != BreakpointHandlers::MakeDefinition (*to) && saved.has_value())
    {
        BreakpointHandlers::Replace (session, *id, *saved);
    }
    else
    {
        BreakpointHandlers::SetState (session, *id, *to);
    }

    return { Outcome::Kind::Restored, *id, *to };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::Add
//
//  The breakpoint handler adds the saved entry back as it was, under a new
//  id that the handle takes.
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHistory::Add (DebugSession & session, int handle, const Saved & saved)
{
    auto  previous = m_ids.find (handle);
    int   id       = BreakpointHandlers::Add (session, saved);
    bool  isFree   = previous != m_ids.end() && !ListById (session).contains (previous->second);



    //  The breakpoint comes back under the id it had, unless another took it:
    //  a breakpoint or a watchpoint, since the two tables share one run of
    //  ids. The next id stays past it, since BPC * starts the ids over at 0
    //  and the next add would otherwise take it too.
    if (isFree && previous->second != id &&
        (session.GetBreakpoints().TryChangeId (id, previous->second) || session.GetWatchpoints().TryChangeId (id, previous->second)))
    {
        id = previous->second;
        session.SetNextId (std::max (session.GetNextId(), id + 1));
    }

    m_ids[handle] = id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::GetHandle
//
////////////////////////////////////////////////////////////////////////////////

int BreakpointHistory::GetHandle (int id)
{
    int  handle = 0;



    for (const auto & [h, mapped] : m_ids)
    {
        if (mapped == id)
        {
            return h;
        }
    }

    handle        = m_nextHandle++;
    m_ids[handle] = id;
    return handle;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::GetLiveId
//
//  The handle's id, while the table still holds a breakpoint there with the
//  definition the step recorded.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> BreakpointHistory::GetLiveId (DebugSession & session, int handle, const BreakpointInfo & expected) const
{
    std::map<int, BreakpointInfo>  now = ListById (session);
    auto                           id  = m_ids.find (handle);
    auto                           at  = now.end();



    if (id == m_ids.end())
    {
        return std::nullopt;
    }

    at = now.find (id->second);

    if (at == now.end() || BreakpointHandlers::MakeDefinition (at->second) != BreakpointHandlers::MakeDefinition (expected))
    {
        return std::nullopt;
    }

    return id->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::IsDefined
//
//  Whether a breakpoint with the definition of `info` is set now.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHistory::IsDefined (DebugSession & session, const BreakpointInfo & info) const
{
    std::string  definition = BreakpointHandlers::MakeDefinition (info);



    for (const auto & [id, each] : ListById (session))
    {
        if (each.level == info.level && BreakpointHandlers::MakeDefinition (each) == definition)
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::ListById
//
////////////////////////////////////////////////////////////////////////////////

std::map<int, BreakpointInfo> BreakpointHistory::ListById (DebugSession & session)
{
    BreakpointListData             list;
    std::map<int, BreakpointInfo>  byId;



    BreakpointHandlers::ListAll (session, list);

    for (const BreakpointInfo & info : list.breakpoints)
    {
        byId[info.id] = info;
    }

    return byId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::SaveAll
//
////////////////////////////////////////////////////////////////////////////////

std::map<int, BreakpointHistory::Saved> BreakpointHistory::SaveAll (DebugSession & session)
{
    std::map<int, Saved>  byId;



    for (const Breakpoint & entry : session.GetBreakpoints().GetAll())
    {
        (void) BreakpointHandlers::TrySave (session, entry.id, byId[entry.id]);
    }

    for (const Watchpoint & entry : session.GetWatchpoints().GetAll())
    {
        (void) BreakpointHandlers::TrySave (session, entry.id, byId[entry.id]);
    }

    return byId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::IsSame
//
//  Hit counts are not a change the pane made.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHistory::IsSame (const BreakpointInfo & left, const BreakpointInfo & right)
{
    return BreakpointHandlers::MakeDefinition (left) == BreakpointHandlers::MakeDefinition (right) && HasSameFlags (left, right);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::HasSameFlags
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHistory::HasSameFlags (const BreakpointInfo & left, const BreakpointInfo & right)
{
    return left.enabled == right.enabled && left.temporary == right.temporary && left.stops == right.stops && left.name == right.name && left.group == right.group && left.level == right.level;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::Clear
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHistory::Clear()
{
    m_undo.clear();
    m_redo.clear();
    m_ids.clear();
    m_nextHandle = 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::ToText
//
//  The next handle, the handles' ids, the steps to undo and the steps to
//  redo, apart at bars. Steps are apart at commas, a step's entries at
//  slashes, and an entry is its handle and its two sides apart at dots. A
//  step that changed the stop settings ends in an entry with a letter where
//  the handle goes.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointHistory::ToText() const
{
    std::string  text  = std::format ("{:X}|", m_nextHandle);
    bool         first = true;



    for (const auto & [handle, id] : m_ids)
    {
        text += std::format ("{}{:X}:{:X}", first ? "" : ",", handle, id);
        first = false;
    }

    for (const std::vector<Step> * steps : { &m_undo, &m_redo })
    {
        text += "|";

        for (size_t i = 0; i < steps->size(); i++)
        {
            text += (i == 0) ? "" : ",";

            for (size_t j = 0; j < (*steps)[i].entries.size(); j++)
            {
                const Entry  & entry = (*steps)[i].entries[j];

                text += std::format ("{}{:X}.{}.{}", (j == 0) ? "" : "/", entry.handle, FormatSide (entry.before), FormatSide (entry.after));
            }

            if ((*steps)[i].HasSettings())
            {
                text += std::format ("{}{}.{}.{}", (*steps)[i].entries.empty() ? "" : "/", s_kpszStopSettingsField,
                                     FormatStopSettings ((*steps)[i].settingsBefore), FormatStopSettings ((*steps)[i].settingsAfter));
            }
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::FormatSide
//
//  Empty where the breakpoint did not exist; else its definition, its
//  enabled, temporary and stops flags as 1 or 0, its name, its group and its
//  debug project level, apart at colons.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointHistory::FormatSide (const std::optional<BreakpointInfo> & info)
{
    if (!info.has_value())
    {
        return std::string();
    }

    return std::format ("{}:{}{}{}:{}:{}:{}", UndoText::FormatText (BreakpointHandlers::MakeDefinition (*info)),
                        info->enabled ? 1 : 0, info->temporary ? 1 : 0, info->stops ? 1 : 0, UndoText::FormatText (info->name),
                        UndoText::FormatText (info->group), ProjectLevelNames::GetName (info->level));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::FromText
//
////////////////////////////////////////////////////////////////////////////////

void BreakpointHistory::FromText (DebugSession & session, const std::string & text)
{
    std::vector<std::string>  parts  = UndoText::Split (text, '|');
    uint32_t                  next   = 0;
    uint32_t                  handle = 0;
    uint32_t                  id     = 0;
    Step                      step;



    Clear();

    if (parts.size() != 4 || !UndoText::TryParseHex (parts[0], next) || next == 0)
    {
        return;
    }

    for (const std::string & pair : UndoText::Split (parts[1], ','))
    {
        std::vector<std::string>  fields = UndoText::Split (pair, ':');

        if (fields.size() != 2 || !UndoText::TryParseHex (fields[0], handle) || !UndoText::TryParseHex (fields[1], id))
        {
            Clear();
            return;
        }

        m_ids[(int) handle] = (int) id;
    }

    for (size_t list = 2; list <= 3; list++)
    {
        for (const std::string & each : UndoText::Split (parts[list], ','))
        {
            if (!TryParseStep (session, each, step))
            {
                Clear();
                return;
            }

            ((list == 2) ? m_undo : m_redo).push_back (std::move (step));
        }
    }

    m_nextHandle = (int) next;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::TryParseStep
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHistory::TryParseStep (DebugSession & session, const std::string & text, Step & step)
{
    uint32_t  handle = 0;



    step = {};

    for (const std::string & each : UndoText::Split (text, '/'))
    {
        std::vector<std::string>  fields = UndoText::Split (each, '.');
        Entry                     entry;

        if (fields.size() == 3 && fields[0] == s_kpszStopSettingsField)
        {
            if (!TryParseStopSettings (fields[1], step.settingsBefore) || !TryParseStopSettings (fields[2], step.settingsAfter))
            {
                return false;
            }

            continue;
        }

        if (fields.size() != 3 || !UndoText::TryParseHex (fields[0], handle) ||
            !TryParseSide (session, fields[1], entry.before, entry.savedBefore) ||
            !TryParseSide (session, fields[2], entry.after,  entry.savedAfter))
        {
            return false;
        }

        entry.handle = (int) handle;
        step.entries.push_back (std::move (entry));
    }

    return !step.IsEmpty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::TryParseSide
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHistory::TryParseSide (DebugSession & session, const std::string & text,
                                      std::optional<BreakpointInfo> & info, std::optional<Saved> & saved)
{
    std::vector<std::string>     fields     = UndoText::Split (text, ':');
    std::optional<ProjectLevel>  level      = (fields.size() == 5) ? ProjectLevelNames::TryParse (fields[4]) : std::nullopt;
    std::string                  definition;
    std::string                  name;
    std::string                  group;
    BreakpointInfo               rebuilt;
    Saved                        entry;



    info.reset();
    saved.reset();

    if (text.empty())
    {
        return true;
    }

    if (fields.size() != 5 || !level.has_value() || fields[1].size() != 3 || !std::ranges::all_of (fields[1], [] (char ch) { return ch == '0' || ch == '1'; }) ||
        !UndoText::TryParseText (fields[0], definition) || !UndoText::TryParseText (fields[2], name) ||
        !UndoText::TryParseText (fields[3], group) ||
        !TryRebuild (session, definition, rebuilt, entry))
    {
        return false;
    }

    rebuilt.enabled   = fields[1][0] == '1';
    rebuilt.temporary = fields[1][1] == '1';
    rebuilt.stops     = fields[1][2] == '1';
    rebuilt.name      = name;
    rebuilt.group     = group;
    rebuilt.level     = *level;

    if (entry.isWatchpoint)
    {
        entry.watchpoint.enabled   = rebuilt.enabled;
        entry.watchpoint.temporary = rebuilt.temporary;
        entry.watchpoint.stops     = rebuilt.stops;
        entry.watchpoint.name      = name;
        entry.watchpoint.group     = group;
        entry.watchpoint.level     = level;
    }
    else
    {
        entry.breakpoint.enabled   = rebuilt.enabled;
        entry.breakpoint.temporary = rebuilt.temporary;
        entry.breakpoint.stops     = rebuilt.stops;
        entry.breakpoint.name      = name;
        entry.breakpoint.group     = group;
        entry.breakpoint.level     = level;
    }

    info  = rebuilt;
    saved = entry;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::TryRebuild
//
//  The table entry a definition makes, from adding it to the session and
//  removing it again. The tables are emptied first, since a BRK, BRKINT,
//  BRKBASIC or BRKOP definition adds to the entry of its kind already set
//  rather than making one; every entry is put back afterward under its own
//  id. A definition that makes other than one entry fails.
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHistory::TryRebuild (DebugSession & session, const std::string & definition, BreakpointInfo & info, Saved & saved)
{
    std::map<int, Saved>           before = SaveAll (session);
    std::map<int, BreakpointInfo>  after;
    int                            nextId = session.GetNextId();
    AppleWinParseResult            parsed = AppleWinParser::Parse (definition, session);
    bool                           isOk   = false;



    if (parsed.status != ParseStatus::Ok)
    {
        return false;
    }

    for (const auto & [id, each] : before)
    {
        session.GetBreakpoints().TryClear (id);
        session.GetWatchpoints().TryClear (id);
    }

    (void) session.Execute (parsed.command);
    after = ListById (session);

    isOk = after.size() == 1 && BreakpointHandlers::TrySave (session, after.begin()->first, saved);

    if (isOk)
    {
        info = after.begin()->second;
    }

    for (const auto & [id, each] : after)
    {
        session.GetBreakpoints().TryClear (id);
        session.GetWatchpoints().TryClear (id);
    }

    for (const auto & [id, each] : before)
    {
        BreakpointHandlers::Replace (session, id, each);
    }

    session.OnStopConditionsChanged();
    session.SetNextId (nextId);
    return isOk;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::GetStopSettings
//
////////////////////////////////////////////////////////////////////////////////

BreakpointHistory::StopSettings BreakpointHistory::GetStopSettings (DebugSession & session)
{
    return { session.GetStops().HasUnwrittenBreak(), session.GetStops().HasUnstableBreak() };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::ApplyStopSettings
//
//  Sets each setting the step changed, and returns a console line for each
//  one, in the words of BRKUNINIT and BRKUNSTABLE. A 65C02 has no unstable
//  opcodes, so BRKUNSTABLE is not turned on there.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> BreakpointHistory::ApplyStopSettings (DebugSession & session, const StopSettings & from, const StopSettings & to)
{
    std::vector<std::string>  lines;
    StopSettings              now   = GetStopSettings (session);



    if (from.isUnwrittenBreak != to.isUnwrittenBreak && now.isUnwrittenBreak != to.isUnwrittenBreak)
    {
        session.SetUnwrittenBreak (to.isUnwrittenBreak);
        lines.push_back (std::string ("Break on read before written: ") + (to.isUnwrittenBreak ? "on" : "off"));
    }

    if (from.isUnstableBreak != to.isUnstableBreak && now.isUnstableBreak != to.isUnstableBreak &&
        (!to.isUnstableBreak || session.GetStops().HasUnstableOpcodes()))
    {
        session.SetUnstableBreak (to.isUnstableBreak);
        lines.push_back (std::string ("Break on unstable opcode: ") + (to.isUnstableBreak ? "on" : "off"));
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::FormatStopSettings
//
//  BRKUNINIT then BRKUNSTABLE, each 1 for on or 0 for off.
//
////////////////////////////////////////////////////////////////////////////////

std::string BreakpointHistory::FormatStopSettings (const StopSettings & settings)
{
    return std::format ("{}{}", settings.isUnwrittenBreak ? 1 : 0, settings.isUnstableBreak ? 1 : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BreakpointHistory::TryParseStopSettings
//
////////////////////////////////////////////////////////////////////////////////

bool BreakpointHistory::TryParseStopSettings (const std::string & text, StopSettings & settings)
{
    if (text.size() != 2 || !std::ranges::all_of (text, [] (char ch) { return ch == '0' || ch == '1'; }))
    {
        return false;
    }

    settings.isUnwrittenBreak = text[0] == '1';
    settings.isUnstableBreak  = text[1] == '1';
    return true;
}





