#include "Pch.h"

#include "Debugger/Project/DebugProject.h"

#include "Core/JsonParser.h"
#include "Core/JsonValue.h"
#include "Core/JsonWriter.h"
#include "Core/TextEncoding.h"
#include "Debugger/AppleWinText.h"
#include "Debugger/CommandModeNames.h"
#include "Debugger/DebugSession.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/Handlers/BreakpointGroupHandlers.h"
#include "Debugger/Handlers/BrkHandlers.h"
#include "Debugger/Handlers/ExecutionHandlers.h"
#include "Debugger/Handlers/SymbolHandlers.h"
#include "Debugger/Handlers/WatchHandlers.h"
#include "Debugger/Pascal/PascalDebugger.h"
#include "Debugger/Pascal/PascalLabelJson.h"
#include "Debugger/ReplyJson.h"

using Members = std::vector<std::pair<std::string, JsonValue>>;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::CaptureItems
//
//  A symbol file that could not be loaded stays in the list until its table
//  has another at this level.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::CaptureItems (DebugSession & session)
{
    ProjectLevel             level   = GetLevel();
    std::vector<SymbolFile>  missing;
    BreakpointListData       list;



    std::ranges::copy_if (symbolFiles, std::back_inserter (missing), [] (const SymbolFile & file) { return file.isMissing; });
    symbolFiles.clear();
    symbols.clear();
    breakpoints.clear();
    stepFilters.clear();
    dataBlocks.clear();

    for (DebugProcessor processor : { DebugProcessor::M6502, DebugProcessor::Z80 })
    {
        for (const DebugSession::SymbolLoad & load : session.GetFiles (processor).GetSymbolLoads())
        {
            if (load.level == level && !load.isCompanion)
            {
                symbolFiles.push_back ({ load.table, load.path, load.offset, load.bank, false, processor });
            }
        }

        for (const DebugSession::AddedSymbol & added : session.GetFiles (processor).GetAddedSymbols())
        {
            if (added.level == level)
            {
                symbols.push_back ({ added.table, added.name, added.address, added.space, processor });
            }
        }
    }

    for (const SymbolFile & file : missing)
    {
        if (std::ranges::none_of (symbolFiles, [&file] (const SymbolFile & each) { return each.table == file.table && each.processor == file.processor; }))
        {
            symbolFiles.push_back (file);
        }
    }

    std::erase_if (pascalListings, [] (const PascalListingFile & file) { return !file.isMissing; });

    for (const DebugProgramFiles::PascalListingLoad & load : session.GetFiles().GetPascalListings())
    {
        if (load.level == level)
        {
            std::erase_if (pascalListings, [&load] (const PascalListingFile & each) { return each.path == load.path; });
            pascalListings.push_back ({ load.path });
        }
    }

    pascalLabels = (level == ProjectLevel::Disk) ? session.GetPascal().GetLabels().GetAll() : PascalUserLabels::Map();

    BreakpointHandlers::ListAll (session, list);

    for (const BreakpointInfo & info : list.breakpoints)
    {
        if (info.level == level)
        {
            breakpoints.push_back ({ info.id, BreakpointHandlers::MakeDefinition (info), info.enabled, info.temporary, info.stops, info.name, info.log, info.group });
        }
    }

    CaptureWatches (session.GetWatches(),   (int) WatchListKind::Watch,    level, watches);
    CaptureWatches (session.GetZeroPage(),  (int) WatchListKind::ZeroPage, level, pointers);
    CaptureWatches (session.GetBookmarks(), (int) WatchListKind::Bookmark, level, bookmarks);

    for (const StepFilterEntry & entry : session.GetStepFilter().GetEntries())
    {
        if (entry.level == level)
        {
            stepFilters.push_back (MakeSkipLine (entry));
        }
    }

    for (const DataBlockEntry & entry : session.GetDataBlocks().GetAllAt (level))
    {
        dataBlocks.push_back (MakeDataLine (entry));
    }

    nextBreakpointId = session.GetNextId();
    nextWatchId      = session.GetWatches().GetNextId();
    nextBookmarkId   = session.GetBookmarks().GetNextId();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::CaptureWatches
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::CaptureWatches (const WatchTable & table, int kind, ProjectLevel level, std::vector<Item> & items)
{
    items.clear();

    for (const WatchItem & item : table.GetAll())
    {
        if (item.level.value_or (ProjectLevel::Machine) == level)
        {
            items.push_back ({ item.id, WatchHandlers::MakeDefinition ((WatchListKind) kind, item), item.enabled });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::CaptureSettings
//
//  The command mode is last, since a line after MODE would be read in the new
//  mode.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::CaptureSettings (DebugSession & session, const ExecutionHandlers * execution)
{
    settings.clear();

    for (DebugProcessor processor : { DebugProcessor::M6502, DebugProcessor::Z80 })
    {
        for (int table = 0; table < SymbolTable::kTableCount && (processor == DebugProcessor::M6502 || session.GetTarget().HasZ80()); table++)
        {
            settings.push_back (std::format ("{}SYM{} {}", DebugProcessorText::GetPrefix (processor), SymbolTable::ToUpper (ReplyJson::GetSymbolTableName ((SymbolTableId) table)),
                                             session.GetSymbols (processor).IsEnabled ((SymbolTableId) table) ? "ON" : "OFF"));
        }
    }

    if (!session.GetHostFiles().GetCurrentDirectory().empty())
    {
        settings.push_back (std::format ("CD \"{}\"", TextEncoding::WideToNarrow (session.GetHostFiles().GetCurrentDirectory())));
    }

    settings.push_back (session.GetTarget().IsTraceOn() ? "HISTORY ON" : "HISTORY OFF");

    if (execution != nullptr)
    {
        std::ranges::copy (execution->MakeScript(), std::back_inserter (settings));
    }

    settings.push_back (session.GetStops().HasUnwrittenBreak() ? "BRKUNINIT ON"   : "BRKUNINIT OFF");
    settings.push_back (session.GetStops().HasUnstableBreak()  ? "BRKUNSTABLE ON" : "BRKUNSTABLE OFF");
    settings.push_back (std::format ("MODE {}", SymbolTable::ToUpper (CommandModeNames::GetName (session.GetMode()))));

    cycleMarker = session.GetCycleMarker();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ApplySettings
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::ApplySettings (DebugSession & session, std::vector<std::string> & failures) const
{
    for (const std::string & line : settings)
    {
        bool  isOtherMachines = line.starts_with (DebugProcessorText::GetPrefix (DebugProcessor::Z80)) && !session.GetTarget().HasZ80();



        if (!isOtherMachines && !BrkHandlers::IsUnavailable (session, line))
        {
            (void) TryRun (session, line, failures);
        }
    }

    session.SetCycleMarker (cycleMarker);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::TryRun
//
//  A second breakpoint like one the level has is dropped with no failure. A
//  line with no processor's prefix is the 6502's.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugProject::TryRun (DebugSession & session, const std::string & line, std::vector<std::string> & failures)
{
    std::optional<DebugProcessor>  outer = session.SetScriptProcessor (DebugProcessor::M6502);
    Reply                          reply = session.ExecuteLine (line, CommandMode::AppleWin);



    session.SetScriptProcessor (outer);

    if (reply.status != CommandStatus::Ok && reply.error.label != "breakpoint already set")
    {
        failures.push_back (std::format ("{}: {}", line, reply.error.detail.empty() ? reply.error.label : reply.error.detail));
    }

    return reply.status == CommandStatus::Ok;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ApplyItems
//
//  The symbol files and symbols first, so a breakpoint or watch set by a
//  symbol's name resolves.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::ApplyItems (DebugSession & session, std::vector<std::string> & failures)
{
    int  highest = 0;



    session.GetLevels().BeginRestore (GetLevel());

    for (SymbolFile & file : symbolFiles)
    {
        ApplySymbolFile (session, file, failures);
    }

    for (PascalListingFile & file : pascalListings)
    {
        file.isMissing = !TryRun (session, std::format ("PASCAL LISTING \"{}\"", TextEncoding::WideToNarrow (file.path)), failures);
    }

    if (GetLevel() == ProjectLevel::Disk)
    {
        session.GetPascal().SetLabels (pascalLabels);
    }

    for (const Symbol & symbol : symbols)
    {
        (void) TryRun (session, std::format ("{}SYM{} {} = {}{}", DebugProcessorText::GetPrefix (symbol.processor), SymbolTable::ToUpper (ReplyJson::GetSymbolTableName (symbol.table)), symbol.name,
                                             symbol.space.FormatPrefix (DebugAddress::kColon), AppleWinText::FormatAddress (symbol.address)), failures);
    }

    //  An entry made way for takes a number past every saved one.
    session.SetNextId                (std::max ({ session.GetNextId(),                nextBreakpointId, GetHighestId (breakpoints) + 1 }));
    session.GetWatches().SetNextId   (std::max ({ session.GetWatches().GetNextId(),   nextWatchId,      GetHighestId (watches)     + 1 }));
    session.GetBookmarks().SetNextId (std::max ({ session.GetBookmarks().GetNextId(), nextBookmarkId,   GetHighestId (bookmarks)   + 1 }));

    for (const Item & item : breakpoints)
    {
        ApplyBreakpoint (session, item, true, failures);
    }

    for (const Item & item : watches)
    {
        ApplyWatch (session, session.GetWatches(), item, true, failures);
    }

    for (const Item & item : bookmarks)
    {
        ApplyWatch (session, session.GetBookmarks(), item, true, failures);
    }

    for (const Item & item : pointers)
    {
        ApplyPointer (session, item, true, failures);
    }

    for (const std::vector<std::string> * lines : { &stepFilters, &dataBlocks })
    {
        for (const std::string & line : *lines)
        {
            (void) TryRun (session, line, failures);
        }
    }

    //  The numbers the additions used on the way are free again.
    for (int id : BreakpointHandlers::GetIds (session))
    {
        highest = std::max (highest, id + 1);
    }

    session.SetNextId (std::max (highest, nextBreakpointId));

    for (const auto & [table, next] : { std::pair { &session.GetWatches(), nextWatchId }, std::pair { &session.GetBookmarks(), nextBookmarkId } })
    {
        highest = 0;

        for (const WatchItem & item : table->GetAll())
        {
            highest = std::max (highest, item.id + 1);
        }

        table->SetNextId (std::max (highest, next));
    }

    session.GetLevels().EndRestore();
    session.OnStopConditionsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::GetHighestId
//
////////////////////////////////////////////////////////////////////////////////

int DebugProject::GetHighestId (const std::vector<Item> & items)
{
    int  highest = -1;



    for (const Item & item : items)
    {
        highest = std::max (highest, item.id);
    }

    return highest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ApplySymbolFile
//
//  A file its table has already is not loaded again, so the one loaded with a
//  program stays as it was loaded. A BASIC program an earlier Casso loaded as
//  symbols is passed over.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::ApplySymbolFile (DebugSession & session, SymbolFile & file, std::vector<std::string> & failures)
{
    DebugProgramFiles                        & files = session.GetFiles (file.processor);
    std::optional<DebugSession::SymbolLoad>    now   = files.GetTableLoad (file.table);
    std::string                                path  = TextEncoding::WideToNarrow (file.path);



    if (now.has_value() && now->path == file.path && now->offset == file.offset && now->bank.IsSameSpace (file.bank))
    {
        //  The same file at two levels.
        files.NoteSymbolLoad (file.table, file.path, file.offset, file.bank, session.GetLevels().GetSymbolLevel());
        file.isMissing = false;
        return;
    }

    if (!SymbolHandlers::IsBasicListing (path, std::string()))
    {
        file.isMissing = !TryRun (session, std::format ("{}SYM{} LOAD \"{}\",{}{:04X}", DebugProcessorText::GetPrefix (file.processor), SymbolTable::ToUpper (ReplyJson::GetSymbolTableName (file.table)), path,
                                                        file.bank.FormatPrefix (DebugAddress::kColon), file.offset), failures);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ApplyBreakpoint
//
//  With `isKeepingId` it takes its saved number, and an entry that has the
//  number takes the one just made.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::ApplyBreakpoint (DebugSession & session, const Item & item, bool isKeepingId, std::vector<std::string> & failures)
{
    std::vector<int>  before = BreakpointHandlers::GetIds (session);
    int               id     = -1;
    int               spare  = 0;
    auto              change = [&session] (int from, int to)
    {
        return session.GetBreakpoints().TryChangeId (from, to) || session.GetWatchpoints().TryChangeId (from, to);
    };



    if (!TryRun (session, item.line, failures))
    {
        return;
    }

    id    = BreakpointHandlers::GetFirstAdded (before, BreakpointHandlers::GetIds (session));
    spare = session.GetNextId();

    if (id < 0)
    {
        return;
    }

    if (isKeepingId && id != item.id)
    {
        bool  isTaken = std::ranges::find (before, item.id) != before.end() && change (item.id, spare);



        if (change (id, item.id))
        {
            (void) (isTaken && change (spare, id));
            id = item.id;
        }
    }

    if (!session.GetBreakpoints().TrySetName (id, item.name))
    {
        (void) session.GetWatchpoints().TrySetName (id, item.name);
    }

    if (!session.GetBreakpoints().TrySetLog (id, item.log))
    {
        (void) session.GetWatchpoints().TrySetLog (id, item.log);
    }

    if (!session.GetBreakpoints().TrySetFlags (id, item.temporary, item.stops))
    {
        (void) session.GetWatchpoints().TrySetFlags (id, item.temporary, item.stops);
    }

    if (!session.GetBreakpoints().TrySetEnabled (id, item.enabled))
    {
        (void) session.GetWatchpoints().TrySetEnabled (id, item.enabled);
    }

    if (!item.group.empty())
    {
        (void) BreakpointGroupHandlers::SetGroup (session, id, item.group);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ApplyWatch
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::ApplyWatch (DebugSession & session, WatchTable & table, const Item & item, bool isKeepingId, std::vector<std::string> & failures)
{
    int        id = table.GetNextId();
    WatchItem  existing;



    if (!TryRun (session, item.line, failures) || !table.TryFind (id, existing))
    {
        return;
    }

    if (isKeepingId && id != item.id)
    {
        int   spare   = table.GetNextId();
        bool  isTaken = table.TryChangeId (item.id, spare);



        if (table.TryChangeId (id, item.id))
        {
            (void) (isTaken && table.TryChangeId (spare, id));
            id = item.id;
        }
    }

    (void) table.TrySetEnabled (id, item.enabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ApplyPointer
//
//  An outer level's pointer in the slot moves to a free one, and so
//  does this one when the slot is taken.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::ApplyPointer (DebugSession & session, const Item & item, bool isKeepingSlot, std::vector<std::string> & failures)
{
    WatchTable   & table = session.GetZeroPage();
    WatchItem      existing;
    std::string    line  = item.line;
    int            slot  = item.id;
    int            free  = 0;



    if (table.TryFind (slot, existing))
    {
        if (!WatchHandlers::TryGetFreeSlot (table, free))
        {
            free = table.GetNextId();
        }

        if (isKeepingSlot)
        {
            (void) table.TryChangeId (slot, free);
        }
        else
        {
            line = std::format ("ZP{}{}", free, line.substr (std::min (line.size(), line.find (' '))));
            slot = free;
        }
    }

    if (TryRun (session, line, failures))
    {
        (void) table.TrySetEnabled (slot, item.enabled);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::AddMissingItems
//
////////////////////////////////////////////////////////////////////////////////

int DebugProject::AddMissingItems (DebugSession & session, ProjectLevel level, std::vector<std::string> & failures) const
{
    std::set<std::string>  existing;
    BreakpointListData     list;
    PascalUserLabels       merged   = session.GetPascal().GetLabels();
    int                    added    = 0;



    BreakpointHandlers::ListAll (session, list);

    for (const BreakpointInfo & info : list.breakpoints)
    {
        existing.insert (BreakpointHandlers::MakeDefinition (info));
    }

    for (const WatchItem & item : session.GetWatches().GetAll())
    {
        existing.insert (WatchHandlers::MakeDefinition (WatchListKind::Watch, item));
    }

    for (const WatchItem & item : session.GetBookmarks().GetAll())
    {
        existing.insert (WatchHandlers::MakeDefinition (WatchListKind::Bookmark, item));
    }

    //  A pointer in any slot is the same one.
    for (const WatchItem & item : session.GetZeroPage().GetAll())
    {
        existing.insert ("ZP " + AppleWinText::FormatAddress (item.address));
    }

    for (const StepFilterEntry & entry : session.GetStepFilter().GetEntries())
    {
        existing.insert (MakeSkipLine (entry));
    }

    for (const auto & [hash, labels] : pascalLabels)
    {
        for (const UserLabel & label : labels)
        {
            if (session.GetPascal().GetLabels().Find (hash, label) == nullptr)
            {
                merged.Set (hash, label);
                added++;
            }
        }
    }

    session.GetPascal().SetLabels (merged.GetAll());
    session.GetLevels().BeginRestore (level);

    for (const Item & item : breakpoints)
    {
        if (existing.insert (item.line).second)
        {
            ApplyBreakpoint (session, item, false, failures);
            added++;
        }
    }

    for (const auto & [items, table] : { std::pair { &watches, &session.GetWatches() }, std::pair { &bookmarks, &session.GetBookmarks() } })
    {
        for (const Item & item : *items)
        {
            if (existing.insert (item.line).second)
            {
                ApplyWatch (session, *table, item, false, failures);
                added++;
            }
        }
    }

    for (const Item & item : pointers)
    {
        if (existing.insert ("ZP" + item.line.substr (std::min (item.line.size(), item.line.find (' ')))).second)
        {
            ApplyPointer (session, item, false, failures);
            added++;
        }
    }

    for (const std::string & line : stepFilters)
    {
        if (existing.insert (line).second)
        {
            (void) TryRun (session, line, failures);
            added++;
        }
    }

    session.GetLevels().EndRestore();
    session.OnStopConditionsChanged();
    return added;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::RemoveItems
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::RemoveItems (DebugSession & session, ProjectLevel level, std::vector<std::string> & failures)
{
    std::vector<int>  ids;



    if (level == ProjectLevel::Disk)
    {
        session.GetPascal().SetLabels ({});
    }

    for (const Breakpoint & entry : session.GetBreakpoints().GetAll())
    {
        if (entry.level.value_or (ProjectLevel::Machine) == level)
        {
            ids.push_back (entry.id);
        }
    }

    for (const Watchpoint & entry : session.GetWatchpoints().GetAll())
    {
        if (entry.level.value_or (ProjectLevel::Machine) == level)
        {
            ids.push_back (entry.id);
        }
    }

    for (int id : ids)
    {
        (void) (session.GetBreakpoints().TryClear (id) || session.GetWatchpoints().TryClear (id));
    }

    for (WatchTable * table : { &session.GetWatches(), &session.GetZeroPage(), &session.GetBookmarks() })
    {
        ids.clear();

        for (const WatchItem & item : table->GetAll())
        {
            if (item.level.value_or (ProjectLevel::Machine) == level)
            {
                ids.push_back (item.id);
            }
        }

        for (int id : ids)
        {
            (void) table->TryClear (id);
        }
    }

    session.GetStepFilter().ClearLevel (level);
    session.GetDataBlocks().ClearLevel (level);
    RemoveSymbols (session, DebugProcessor::M6502, level, failures);
    RemoveSymbols (session, DebugProcessor::Z80,   level, failures);
    RemoveListings (session, level);
    session.OnStopConditionsChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::RemoveSymbols
//
//  A table with this level's file is cleared, and has the outer level's file
//  and added symbols again. One with the file loaded with the next program
//  stays as it is.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::RemoveSymbols (DebugSession & session, DebugProcessor processor, ProjectLevel level, std::vector<std::string> & failures)
{
    DebugProgramFiles                       & files   = session.GetFiles (processor);
    SymbolTable                             & symbols = session.GetSymbols (processor);
    std::vector<DebugSession::AddedSymbol>    added   = files.GetAddedSymbols();
    std::vector<DebugSession::SymbolLoad>     loads   = files.GetSymbolLoads();



    for (const DebugSession::AddedSymbol & symbol : added)
    {
        std::optional<DebugSession::SymbolLoad>  now = files.GetTableLoad (symbol.table);



        if (symbol.level == level)
        {
            if (!now.has_value() || !now->isCompanion)
            {
                (void) symbols.TryRemove (symbol.table, symbol.name);
            }

            files.ForgetAddedSymbol (symbol.table, symbol.name);
        }
    }

    for (const DebugSession::SymbolLoad & load : loads)
    {
        std::optional<DebugSession::SymbolLoad>  now     = files.GetTableLoad (load.table);
        bool                                     isShown = now.has_value() && now->level == level && !now->isCompanion;



        if (load.level != level || load.isCompanion)
        {
            continue;
        }

        files.ForgetSymbolLoad (load);

        if (!isShown)
        {
            continue;
        }

        symbols.Clear (load.table);

        if (files.GetDebugFileTable() == load.table)
        {
            files.ClearDebugFile();
        }

        now = files.GetTableLoad (load.table);

        if (now.has_value())
        {
            SymbolFile  outer { now->table, now->path, now->offset, now->bank, false, processor };

            files.ForgetSymbolLoad (*now);
            session.GetLevels().BeginRestore (now->level);
            ApplySymbolFile (session, outer, failures);
            session.GetLevels().EndRestore();
        }

        for (const DebugSession::AddedSymbol & symbol : added)
        {
            if (symbol.level != level && symbol.table == load.table)
            {
                symbols.Add (symbol.table, symbol.name, DebugAddress::MakeInSpace (symbol.space, symbol.address));
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::RemoveListings
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::RemoveListings (DebugSession & session, ProjectLevel level)
{
    std::vector<DebugProgramFiles::PascalListingLoad>  loads = session.GetFiles().GetPascalListings();



    for (const DebugProgramFiles::PascalListingLoad & load : loads)
    {
        if (load.level == level)
        {
            session.GetPascal().UnloadListing (TextEncoding::WideToUtf8 (load.path));
            session.GetFiles().ForgetPascalListing (load.path);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::CountItems
//
////////////////////////////////////////////////////////////////////////////////

size_t DebugProject::CountItems (DebugSession & session, ProjectLevel level)
{
    DebugProject  counted;
    size_t        count   = 0;



    counted.scope.kind = (level == ProjectLevel::Machine) ? ProjectScopeKind::Machine : (level == ProjectLevel::Disk) ? ProjectScopeKind::Disk : ProjectScopeKind::HostFile;
    counted.CaptureItems (session);

    for (const auto & [hash, labels] : counted.pascalLabels)
    {
        count += labels.size();
    }

    return count + counted.pascalListings.size() + counted.symbolFiles.size() + counted.symbols.size()   + counted.breakpoints.size() + counted.watches.size() +
           counted.pointers.size()    + counted.bookmarks.size() + counted.stepFilters.size() + counted.dataBlocks.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::IsLayoutString
//
//  The keys of the layout strings in an older project's file.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugProject::IsLayoutString (const std::string & name)
{
    static constexpr std::string_view  kLayoutNames[] = { "layout", "openViews", "closedPanes", "focusedPane", "commandBarDock", "timelineDock" };



    return std::ranges::find (kLayoutNames, name) != std::end (kLayoutNames);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ItemsToJson
//
//  A member with its usual value is left out.
//
////////////////////////////////////////////////////////////////////////////////

JsonValue DebugProject::ItemsToJson (const std::vector<Item> & items)
{
    std::vector<JsonValue>  array;



    for (const Item & item : items)
    {
        Members  members = { { "id", JsonValue ((double) item.id) }, { "line", JsonValue (item.line) } };



        for (const auto & [name, value, usual] : { std::tuple { "enabled", item.enabled, true }, std::tuple { "temporary", item.temporary, false }, std::tuple { "stops", item.stops, true } })
        {
            if (value != usual)
            {
                members.emplace_back (name, JsonValue (value));
            }
        }

        for (const auto & [name, text] : { std::pair { "name", &item.name }, std::pair { "log", &item.log }, std::pair { "group", &item.group } })
        {
            if (!text->empty())
            {
                members.emplace_back (name, JsonValue (*text));
            }
        }

        array.push_back (JsonValue (std::move (members)));
    }

    return JsonValue (std::move (array));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ItemsFromJson
//
//  An item without a command, or with a number below zero, is left out.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::ItemsFromJson (const JsonValue & object, const char * name, std::vector<Item> & items)
{
    const JsonValue  * array = nullptr;



    if (!object.HasArray (name, array))
    {
        return;
    }

    for (size_t i = 0; i < array->GetArraySize(); i++)
    {
        const JsonValue  & entry = array->GetArrayElement (i);
        Item               item;



        if (!entry.HasInt ("id", item.id) || !entry.HasString ("line", item.line) || item.id < 0 || item.line.empty())
        {
            continue;
        }

        entry.HasBool   ("enabled",   item.enabled);
        entry.HasBool   ("temporary", item.temporary);
        entry.HasBool   ("stops",     item.stops);
        entry.HasString ("name",      item.name);
        entry.HasString ("log",       item.log);
        entry.HasString ("group",     item.group);
        items.push_back (item);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::LinesToJson
//
////////////////////////////////////////////////////////////////////////////////

JsonValue DebugProject::LinesToJson (const std::vector<std::string> & lines)
{
    std::vector<JsonValue>  array;



    for (const std::string & line : lines)
    {
        array.push_back (JsonValue (line));
    }

    return JsonValue (std::move (array));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::AddProcessor
//
//  An entry with no processor is the 6502's.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::AddProcessor (Members & entry, DebugProcessor processor)
{
    if (processor == DebugProcessor::Z80)
    {
        entry.emplace_back ("cpu", JsonValue (std::string (ReplyJson::kpszZ80Cpu)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ReadProcessor
//
////////////////////////////////////////////////////////////////////////////////

DebugProcessor DebugProject::ReadProcessor (const JsonValue & entry)
{
    std::string  cpu;



    return (entry.HasString ("cpu", cpu) && cpu == ReplyJson::kpszZ80Cpu) ? DebugProcessor::Z80 : DebugProcessor::M6502;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::LinesFromJson
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::LinesFromJson (const JsonValue & object, const char * name, std::vector<std::string> & lines)
{
    const JsonValue  * array = nullptr;



    if (!object.HasArray (name, array))
    {
        return;
    }

    for (size_t i = 0; i < array->GetArraySize(); i++)
    {
        if (array->GetArrayElement (i).GetType() == JsonType::String)
        {
            lines.push_back (array->GetArrayElement (i).GetString());
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::AddBank
//
//  An address in the current view has no bank member, so a project from a
//  machine without banks has none.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::AddBank (Members & entry, const DebugAddress & bank)
{
    if (!bank.IsCurrentView())
    {
        entry.emplace_back ("bank", JsonValue (bank.Format (DebugAddress::kColon)));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ReadBank
//
//  The current view for a member that is missing or can't be parsed.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::ReadBank (const JsonValue & entry, DebugAddress & bank)
{
    std::string  text;
    bool         hasBank = entry.HasString ("bank", text);
    HRESULT      hr      = hasBank ? DebugAddress::Parse (text, DebugAddress::kColon, bank) : S_OK;



    if (FAILED (hr) || !hasBank)
    {
        bank = DebugAddress();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ToJson
//
////////////////////////////////////////////////////////////////////////////////

std::string DebugProject::ToJson (const std::wstring & directory) const
{
    std::vector<JsonValue>  files;
    std::vector<JsonValue>  added;
    std::vector<JsonValue>  listings;
    std::vector<JsonValue>  startup;
    Members                 items;
    Members                 window;
    Members                 single;
    Members                 root;



    for (const SymbolFile & file : symbolFiles)
    {
        Members  entry = { { "table",  JsonValue (std::string (ReplyJson::GetSymbolTableName (file.table))) },
                           { "path",   JsonValue (TextEncoding::WideToNarrow (MakeRelative (file.path, directory))) },
                           { "offset", JsonValue ((double) file.offset) } };



        AddBank      (entry, file.bank);
        AddProcessor (entry, file.processor);
        files.push_back (JsonValue (std::move (entry)));
    }

    for (const PascalListingFile & file : pascalListings)
    {
        listings.push_back (JsonValue (TextEncoding::WideToNarrow (MakeRelative (file.path, directory))));
    }

    for (const Symbol & symbol : symbols)
    {
        Members  entry = { { "table",   JsonValue (std::string (ReplyJson::GetSymbolTableName (symbol.table))) },
                           { "name",    JsonValue (symbol.name) },
                           { "address", JsonValue ((double) symbol.address) } };



        AddBank      (entry, symbol.space);
        AddProcessor (entry, symbol.processor);
        added.push_back (JsonValue (std::move (entry)));
    }

    for (const StartupCommand & command : startupCommands)
    {
        startup.push_back (JsonValue (Members { { "mode", JsonValue (std::string (CommandModeNames::GetName (command.mode))) },
                                                { "text", JsonValue (command.text) } }));
    }

    items.emplace_back ("symbolFiles", JsonValue (std::move (files)));

    if (!listings.empty())
    {
        items.emplace_back ("pascalListings", JsonValue (std::move (listings)));
    }

    if (!pascalLabels.empty())
    {
        items.emplace_back ("pascalLabels", PascalLabelJson::Make (pascalLabels));
    }

    items.emplace_back ("symbols",     JsonValue (std::move (added)));
    items.emplace_back ("breakpoints", ItemsToJson (breakpoints));
    items.emplace_back ("watches",     ItemsToJson (watches));
    items.emplace_back ("pointers",    ItemsToJson (pointers));
    items.emplace_back ("bookmarks",   ItemsToJson (bookmarks));
    items.emplace_back ("stepFilters", LinesToJson (stepFilters));
    items.emplace_back ("dataBlocks",  LinesToJson (dataBlocks));
    items.emplace_back ("nextIds",     JsonValue (Members { { "breakpoints", JsonValue ((double) nextBreakpointId) },
                                                            { "watches",     JsonValue ((double) nextWatchId) },
                                                            { "bookmarks",   JsonValue ((double) nextBookmarkId) } }));

    window.emplace_back ("rangeSets",          JsonValue (rangeSets));
    window.emplace_back ("disassemblyOptions", JsonValue (disassemblyOptions));

    for (const auto & [name, text] : windowStrings)
    {
        if (!IsLayoutString (name))
        {
            window.emplace_back (name, JsonValue (text));
        }
    }

    single.emplace_back ("commands",       LinesToJson (settings));
    single.emplace_back ("cycleMarker",    JsonValue ((double) cycleMarker));
    single.emplace_back ("breakpointUndo", JsonValue (breakpointUndo));
    single.emplace_back ("window",         JsonValue (std::move (window)));

    root.emplace_back ("format",  JsonValue (std::string (kpszFormat)));
    root.emplace_back ("version", JsonValue ((double) kVersion));
    root.emplace_back ("scope",   JsonValue (Members { { "kind",  JsonValue (std::string (ProjectScope::GetKindName (scope.kind))) },
                                                       { "key",   JsonValue (scope.key) },
                                                       { "label", JsonValue (scope.label) },
                                                       { "path",  JsonValue (scope.path) } }));
    root.emplace_back ("items",           JsonValue (std::move (items)));
    root.emplace_back ("settings",        JsonValue (std::move (single)));
    root.emplace_back ("startupCommands", JsonValue (std::move (startup)));

    return JsonWriter::Write (JsonValue (std::move (root)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::TryCheckMembers
//
//  False for a known member of the wrong type: the file is damaged, and
//  reading the rest would save a project without it over the file.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugProject::TryCheckMembers (const JsonValue & object, std::string & error)
{
    static constexpr std::pair<const char *, JsonType>  s_kTypes[] =
    {
        { "scope",       JsonType::Object }, { "items",       JsonType::Object }, { "settings",        JsonType::Object }, { "window",      JsonType::Object },
        { "symbolFiles", JsonType::Array  }, { "symbols",     JsonType::Array  }, { "breakpoints",     JsonType::Array  }, { "watches",     JsonType::Array  },
        { "pointers",    JsonType::Array  }, { "bookmarks",   JsonType::Array  }, { "stepFilters",     JsonType::Array  }, { "dataBlocks",  JsonType::Array  },
        { "commands",    JsonType::Array  }, { "nextIds",     JsonType::Object }, { "startupCommands", JsonType::Array  },
        { "pascalListings", JsonType::Array }, { "pascalLabels", JsonType::Array },
    };



    for (const auto & [key, member] : object.GetObjectEntries())
    {
        for (const auto & [name, type] : s_kTypes)
        {
            if (key == name && member.GetType() != type)
            {
                error = std::format ("The project's \"{}\" member is damaged.", name);
                return false;
            }
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::TryParse
//
//  A member unknown to this version is passed over; a known one with
//  the wrong type makes the text no project. A project an earlier version
//  saved is not read.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugProject::TryParse (const std::string & text, const std::wstring & directory, DebugProject & project, std::string & error)
{
    JsonValue          root;
    JsonParseError     parseError;
    std::string        format;
    std::string        kind;
    int                version  = 0;
    const JsonValue  * scope    = nullptr;
    const JsonValue  * items    = nullptr;
    const JsonValue  * settings = nullptr;
    HRESULT            hr       = JsonParser::Parse (text, root, parseError);



    project = DebugProject();

    if (FAILED (hr) || root.GetType() != JsonType::Object || !root.HasString ("format", format) || format != kpszFormat)
    {
        error = "The file is not a Casso debug project.";
        return false;
    }

    if (root.HasInt ("version", version) && version < kVersion)
    {
        error = "An earlier version of Casso saved the project, and this one can't read it.";
        return false;
    }

    (void) root.HasObject ("items",    items);
    (void) root.HasObject ("settings", settings);

    if (!TryCheckMembers (root, error) || (items != nullptr && !TryCheckMembers (*items, error)) || (settings != nullptr && !TryCheckMembers (*settings, error)))
    {
        return false;
    }

    if (root.HasObject ("scope", scope))
    {
        scope->HasString ("key",   project.scope.key);
        scope->HasString ("label", project.scope.label);
        scope->HasString ("path",  project.scope.path);

        if (!scope->HasString ("kind", kind) || !ProjectScope::TryParseKind (kind, project.scope.kind))
        {
            error = "The project's scope is of a kind added in a later version of Casso.";
            return false;
        }
    }

    if (items != nullptr)
    {
        project.ReadItems (*items, directory);
    }

    if (settings != nullptr)
    {
        project.ReadSettings (*settings);
    }

    project.ReadStartup (root);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ReadItems
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::ReadItems (const JsonValue & object, const std::wstring & directory)
{
    const JsonValue  * member = nullptr;



    if (object.HasArray ("symbolFiles", member))
    {
        for (size_t i = 0; i < member->GetArraySize(); i++)
        {
            const JsonValue  & entry = member->GetArrayElement (i);
            std::string        table;
            std::string        path;
            SymbolFile         file;



            entry.HasString ("table",  table);
            entry.HasString ("path",   path);
            entry.HasInt    ("offset", file.offset);
            ReadBank        (entry, file.bank);
            file.processor = ReadProcessor (entry);

            if (SymbolTable::TryGetTableId (table, file.table) && !path.empty())
            {
                file.path = MakeAbsolute (TextEncoding::NarrowToWide (path), directory);
                symbolFiles.push_back (file);
            }
        }
    }

    if (object.HasArray ("pascalListings", member))
    {
        for (size_t i = 0; i < member->GetArraySize(); i++)
        {
            const JsonValue  & entry = member->GetArrayElement (i);



            if (entry.GetType() == JsonType::String && !entry.GetString().empty())
            {
                pascalListings.push_back ({ MakeAbsolute (TextEncoding::NarrowToWide (entry.GetString()), directory) });
            }
        }
    }

    if (object.HasArray ("pascalLabels", member))
    {
        pascalLabels = PascalLabelJson::Read (*member);
    }

    if (object.HasArray ("symbols", member))
    {
        for (size_t i = 0; i < member->GetArraySize(); i++)
        {
            const JsonValue  & entry   = member->GetArrayElement (i);
            std::string        table;
            Symbol             symbol;
            int                address = 0;



            entry.HasString ("table", table);
            entry.HasString ("name",  symbol.name);
            ReadBank        (entry, symbol.space);
            symbol.processor = ReadProcessor (entry);

            if (SymbolTable::TryGetTableId (table, symbol.table) && !symbol.name.empty() && entry.HasInt ("address", address) && address >= 0 && address <= 0xFFFF)
            {
                symbol.address = (Word) address;
                symbols.push_back (symbol);
            }
        }
    }

    ItemsFromJson (object, "breakpoints", breakpoints);
    ItemsFromJson (object, "watches",     watches);
    ItemsFromJson (object, "pointers",    pointers);
    ItemsFromJson (object, "bookmarks",   bookmarks);
    LinesFromJson (object, "stepFilters", stepFilters);
    LinesFromJson (object, "dataBlocks",  dataBlocks);

    if (object.HasObject ("nextIds", member))
    {
        member->HasInt ("breakpoints", nextBreakpointId);
        member->HasInt ("watches",     nextWatchId);
        member->HasInt ("bookmarks",   nextBookmarkId);
    }

    nextBreakpointId = std::max (nextBreakpointId, 0);
    nextWatchId      = std::max (nextWatchId,      0);
    nextBookmarkId   = std::max (nextBookmarkId,   0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ReadSettings
//
//  Every string of the window's other than the two is one of its states, by
//  name, apart from the layout.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::ReadSettings (const JsonValue & object)
{
    const JsonValue  * window = nullptr;
    double             marker = 0;



    LinesFromJson (object, "commands", settings);
    object.HasString ("breakpointUndo", breakpointUndo);

    if (object.HasNumber ("cycleMarker", marker) && marker >= 0)
    {
        cycleMarker = (uint64_t) marker;
    }

    if (!object.HasObject ("window", window))
    {
        return;
    }

    window->HasString ("rangeSets",          rangeSets);
    window->HasString ("disassemblyOptions", disassemblyOptions);

    for (const auto & [name, value] : window->GetObjectEntries())
    {
        if (value.GetType() == JsonType::String && name != "rangeSets" && name != "disassemblyOptions" && !IsLayoutString (name))
        {
            windowStrings[name] = value.GetString();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::ReadStartup
//
////////////////////////////////////////////////////////////////////////////////

void DebugProject::ReadStartup (const JsonValue & root)
{
    const JsonValue  * array = nullptr;



    if (!root.HasArray ("startupCommands", array))
    {
        return;
    }

    for (size_t i = 0; i < array->GetArraySize(); i++)
    {
        std::string     mode;
        StartupCommand  command;



        array->GetArrayElement (i).HasString ("mode", mode);
        array->GetArrayElement (i).HasString ("text", command.text);

        if (!CommandModeNames::TryParse (mode, command.mode))
        {
            command.mode = CommandMode::AppleWin;
        }

        startupCommands.push_back (command);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::MakeSkipLine
//
//  A routine by its name where it was added by one.
//
////////////////////////////////////////////////////////////////////////////////

std::string DebugProject::MakeSkipLine (const StepFilterEntry & entry)
{
    return entry.name.empty() ? std::format ("SKIP {}.{}", AppleWinText::FormatAddress (entry.first), AppleWinText::FormatAddress (entry.last)) : "SKIP " + entry.name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::MakeDataLine
//
//  The directive that marks the block again: DB, DW (DW2 or DW4 for two or
//  four words a line), DA, ASC or DF, by name where it has one.
//
////////////////////////////////////////////////////////////////////////////////

std::string DebugProject::MakeDataLine (const DataBlockEntry & entry)
{
    std::string  verb  = (entry.kind == DataBlockKind::Words)   ? ((entry.perLine == 2) ? "DW2" : (entry.perLine == 4) ? "DW4" : "DW")
                       : (entry.kind == DataBlockKind::Address) ? "DA"
                       : (entry.kind == DataBlockKind::Text)    ? "ASC"
                       : (entry.kind == DataBlockKind::Float)   ? "DF"
                       :                                          "DB";
    std::string  range = std::format ("{}{}:{}", entry.space.FormatPrefix (DebugAddress::kColon), AppleWinText::FormatAddress (entry.first), AppleWinText::FormatAddress (entry.last));



    return entry.name.empty() ? std::format ("{} {}", verb, range) : std::format ("{} {} = {}", verb, entry.name, range);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::MakeRelative
//
//  Relative only for a path inside the directory; one elsewhere, on another
//  drive or above it, is written whole.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebugProject::MakeRelative (const std::wstring & path, const std::wstring & directory)
{
    fs::path  relative;



    if (directory.empty())
    {
        return path;
    }

    relative = fs::path (path).lexically_relative (fs::path (directory));

    return (relative.empty() || relative.native().starts_with (L"..")) ? path : relative.native();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject::MakeAbsolute
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DebugProject::MakeAbsolute (const std::wstring & path, const std::wstring & directory)
{
    fs::path  given (path);



    return (given.is_absolute() || directory.empty()) ? path : (fs::path (directory) / given).lexically_normal().native();
}
