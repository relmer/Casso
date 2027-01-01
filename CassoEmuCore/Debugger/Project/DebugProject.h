#pragma once

#include "Pch.h"

#include "Debugger/DataBlockTable.h"
#include "Debugger/DebugCommand.h"
#include "Debugger/Pascal/PascalUserLabels.h"
#include "Debugger/Project/ProjectScope.h"
#include "Debugger/Reply.h"

class DebugSession;
class ExecutionHandlers;
class JsonValue;
class WatchTable;
struct WatchItem;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProject
//
//  What the debugger has for one level of the debug project (FR-490), as one
//  value: the level's items, each a command in AppleWin mode that adds it
//  again with the number and the flags to set after, and the settings with
//  one value, which only the innermost level's are used of. The settings are
//  a script, the breakpoint undo history, and the window's saved strings: the
//  heat map's range sets, the disassembly options and the panes' states. The
//  window's layout is not part of a project. The startup commands run, each
//  in its mode, once the rest is in place.
//
//  On disk it is JSON. A symbol file's path is written relative to the
//  project's file when it lies beside or below it, so the project moves
//  with its program (FR-170).
//
////////////////////////////////////////////////////////////////////////////////

struct DebugProject
{
    struct SymbolFile
    {
        SymbolTableId  table     = SymbolTableId::User;
        std::wstring   path;
        int            offset    = 0;
        DebugAddress   bank;                  // the bank a debug file loaded in; the current view for none

        //  It could not be loaded, so it stays in the list until its table
        //  has another.
        bool            isMissing = false;
        DebugProcessor  processor = DebugProcessor::M6502;

        bool operator== (const SymbolFile &) const = default;
    };

    //  A Pascal compiler's listing. One that could not be read stays in the
    //  list, as a symbol file does.
    struct PascalListingFile
    {
        std::wstring  path;
        bool          isMissing = false;

        bool operator== (const PascalListingFile &) const = default;
    };

    struct Symbol
    {
        SymbolTableId   table     = SymbolTableId::User;
        std::string     name;
        Word            address   = 0;
        DebugAddress    space;                    // the space the address is in
        DebugProcessor  processor = DebugProcessor::M6502;

        bool operator== (const Symbol &) const = default;
    };

    //  A breakpoint, data breakpoint, watch, pointer or bookmark: the command
    //  that adds it, and the rest of its state. Only a breakpoint has the
    //  members after `enabled`.
    struct Item
    {
        int          id        = 0;
        std::string  line;
        bool         enabled   = true;
        bool         temporary = false;
        bool         stops     = true;
        std::string  name;
        std::string  log;
        std::string  group;

        bool operator== (const Item &) const = default;
    };

    struct StartupCommand
    {
        std::string  text;
        CommandMode  mode = CommandMode::AppleWin;

        bool operator== (const StartupCommand &) const = default;
    };

    ProjectScope                 scope;

    std::vector<SymbolFile>         symbolFiles;
    std::vector<PascalListingFile>  pascalListings;
    PascalUserLabels::Map           pascalLabels;        // only the disk level's project has these
    std::vector<Symbol>             symbols;
    std::vector<Item>               breakpoints;
    std::vector<Item>               watches;
    std::vector<Item>               pointers;
    std::vector<Item>               bookmarks;
    std::vector<std::string>        stepFilters;
    std::vector<std::string>        dataBlocks;

    //  The number of each table's next entry.
    int                          nextBreakpointId = 0;
    int                          nextWatchId      = 0;
    int                          nextBookmarkId   = 0;

    std::vector<StartupCommand>  startupCommands;

    //  The settings: each symbol table on or off, the CD directory, the
    //  trace, the trace file, the profiler, the stopwatch, the stop settings
    //  and the command mode.
    std::vector<std::string>     settings;

    //  The cycle count RCC last started the trip count at.
    uint64_t                     cycleMarker = 0;

    //  The Breakpoints pane's undo history, as BreakpointHistory::ToText
    //  formats it.
    std::string                  breakpointUndo;

    std::string                  rangeSets;
    std::string                  disassemblyOptions;

    //  The window's other state by name, each the text its setting has: the
    //  heat map's and the event logs' options, the console history, the find
    //  history and the column widths.
    std::map<std::string, std::string>  windowStrings;

    //  Whether a window string is part of the layout: the panes' places, the
    //  closed panes, the focused pane, the docks and the open views. A project
    //  file that has them loads, and they are ignored.
    static bool  IsLayoutString (const std::string & name);

    //  Where the project is saved, and whether that is its scope's automatic
    //  file rather than one the user chose.
    std::wstring                 filePath;
    bool                         isAutomatic = true;

    //  There was no file to read, so the level is new.
    bool                         isNew = false;

    //  The file is there but could not be read, so the project is empty and
    //  is not saved over it.
    bool                         isUnreadable = false;

    ProjectLevel  GetLevel () const { return scope.GetLevel(); }

    //  The session's items at the project's level.
    void  CaptureItems    (DebugSession & session);

    //  The session's settings, which the innermost level's project has.
    void  CaptureSettings (DebugSession & session, const ExecutionHandlers * execution = nullptr);

    //  Adds the items to the session at the project's level, after
    //  RemoveItems. A line that fails is a line of the result, and the rest go
    //  on. An item of an outer level with a number this level uses takes the
    //  next free one.
    void  ApplyItems      (DebugSession & session, std::vector<std::string> & failures);

    //  Adds the breakpoints, watches, pointers, bookmarks and step filters the
    //  session does not have, under new numbers, at a level; returns how many.
    int   AddMissingItems (DebugSession & session, ProjectLevel level, std::vector<std::string> & failures) const;

    void  ApplySettings   (DebugSession & session, std::vector<std::string> & failures) const;

    //  Removes a level's items from the session. A symbol table is loaded again
    //  from the outer level's file for it.
    static void  RemoveItems (DebugSession & session, ProjectLevel level, std::vector<std::string> & failures);

    //  How many items a level has in the session, of every kind.
    static size_t  CountItems (DebugSession & session, ProjectLevel level);

    //  The project's file text, its paths relative to `directory`
    //  where they lie inside it.
    std::string  ToJson (const std::wstring & directory) const;

    //  A project read from its file's text, relative paths taken from
    //  `directory`; false, with the reason, for text that is not one.
    static bool  TryParse (const std::string & text, const std::wstring & directory, DebugProject & project, std::string & error);

    static constexpr const char  * kpszFormat = "casso-debug-project";
    static constexpr int           kVersion   = 2;

private:
    static bool               TryRun             (DebugSession & session, const std::string & line, std::vector<std::string> & failures);
    static void               ApplySymbolFile    (DebugSession & session, SymbolFile & file, std::vector<std::string> & failures);
    static void               ApplyBreakpoint    (DebugSession & session, const Item & item, bool isKeepingId, std::vector<std::string> & failures);
    static void               ApplyWatch         (DebugSession & session, WatchTable & table, const Item & item, bool isKeepingId, std::vector<std::string> & failures);
    static void               ApplyPointer       (DebugSession & session, const Item & item, bool isKeepingSlot, std::vector<std::string> & failures);
    static void               RemoveListings     (DebugSession & session, ProjectLevel level);
    static void               RemoveSymbols      (DebugSession & session, DebugProcessor processor, ProjectLevel level, std::vector<std::string> & failures);
    static void               CaptureWatches     (const WatchTable & table, int kind, ProjectLevel level, std::vector<Item> & items);
    static int                GetHighestId       (const std::vector<Item> & items);

    static JsonValue          ItemsToJson        (const std::vector<Item> & items);
    static void               ItemsFromJson      (const JsonValue & object, const char * name, std::vector<Item> & items);
    static JsonValue          LinesToJson        (const std::vector<std::string> & lines);
    static void               AddProcessor       (std::vector<std::pair<std::string, JsonValue>> & entry, DebugProcessor processor);
    static DebugProcessor     ReadProcessor      (const JsonValue & entry);
    static void               LinesFromJson      (const JsonValue & object, const char * name, std::vector<std::string> & lines);
    static bool               TryCheckMembers    (const JsonValue & object, std::string & error);
    void                      ReadItems          (const JsonValue & object, const std::wstring & directory);
    void                      ReadSettings       (const JsonValue & object);
    void                      ReadStartup        (const JsonValue & root);

    static void               AddBank            (std::vector<std::pair<std::string, JsonValue>> & entry, const DebugAddress & bank);
    static void               ReadBank           (const JsonValue & entry, DebugAddress & bank);

    static std::string        MakeSkipLine       (const StepFilterEntry & entry);
    static std::string        MakeDataLine       (const DataBlockEntry & entry);
    static std::wstring       MakeRelative       (const std::wstring & path, const std::wstring & directory);
    static std::wstring       MakeAbsolute       (const std::wstring & path, const std::wstring & directory);
};
