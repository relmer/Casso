#pragma once

#include "Debugger/Pascal/PascalLineReferences.h"
#include "Debugger/Pascal/PCodeTouches.h"
#include "Ui/Debugger/DebuggerViewSnapshot.h"

class  DebugSession;
class  PascalWatchContext;
struct PascalView;
struct PascalSource;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalAutoWatches
//
//  The automatic watches of a stopped Pascal program, for the selected procedure:
//  the variables its source line reads or writes, and what its p-code instruction
//  touches. Each is followed by what the line or the instruction before it
//  assigned.
//
////////////////////////////////////////////////////////////////////////////////

class PascalAutoWatches
{
public:
    void  Build (DebugSession & session, DebuggerViewSnapshot & snapshot);

private:
    using Autos = std::vector<DebuggerViewSnapshot::CAutoWatch>;

    //  The running procedure at the last stop, by its frame and the cycle count,
    //  its line, and what the line assigned, with the values its indexes had then.
    //  `previous` is the same for the stop before.
    struct LastLine
    {
        uint64_t                      cycles    = 0;
        Word                          mp        = 0;
        PascalPosition                position;
        int                           line      = 0;
        bool                          isValid   = false;
        bool                          hasBefore = false;
        std::vector<PascalReference>  assigned;
        std::vector<PascalReference>  previous;
    };

    struct LastInstruction
    {
        uint64_t                             cycles  = 0;
        Word                                 mp      = 0;
        PascalPosition                       position;
        bool                                 isValid = false;
        PCodeTouches::Result                 here;
        std::optional<PCodeTouches::Result>  before;
        std::optional<int>                   jumpedFrom;
    };

    void  BuildLine        (const PascalWatchContext & context, uint64_t cycles, const PascalSourceList & sources, DebuggerViewSnapshot & snapshot);
    void  BuildInstruction (const PascalWatchContext & context, uint64_t cycles, DebuggerViewSnapshot & snapshot);

    static bool                          IsJumpTo            (const PCodeTouches::Result & from, int offset);
    static std::string                   GetLine             (const PascalSource & source, int line);
    static std::vector<PascalReference>  GetAssigned         (const PascalWatchContext & context, const std::string & text);
    static std::vector<PascalReference>  GetAssignedAbove    (const PascalWatchContext & context, const PascalSource & source, const PascalPosition & position, int line);
    static bool                          IsVariable          (const PascalWatchContext & context, const std::string & identifier);
    static void                          AddReference        (const PascalWatchContext & context, const std::string & text, bool isPart, const std::string & assigned, Autos & ioAutos);
    static void                          MarkAssigned        (const std::string & assigned, DebuggerViewSnapshot::CAutoWatch & ioWatch);
    static void                          AddTouched          (const PascalWatchContext & context, const PascalView & view, size_t frame, const PCodeTouches::Item & item, bool isPrevious, Autos & ioAutos);
    static CWatchRow                     MakeWordRow         (const PascalWatchContext & context, const PascalView & view, size_t frame, const PCodeTouches::Item & item);

    LastLine         m_lastLine;
    LastInstruction  m_lastInstruction;
};
