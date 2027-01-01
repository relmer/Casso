#pragma once

#include "Ui/Debugger/DebuggerViewSnapshot.h"
#include "Ui/Debugger/StopChanges.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LatestSnapshot
//
//  The snapshot the debugger window applied last, none before the first,
//  and the values that changed at the last stop. The window sets both; the
//  panes read them.
//
////////////////////////////////////////////////////////////////////////////////

class LatestSnapshot
{
public:
    void                          Set (std::shared_ptr<const DebuggerViewSnapshot> snapshot) { m_snapshot = std::move (snapshot); }
    const DebuggerViewSnapshot  * Get () const { return m_snapshot.get(); }

    //  A reference that keeps the snapshot alive after a newer one is set.
    std::shared_ptr<const DebuggerViewSnapshot>  GetShared () const { return m_snapshot; }

    //  The session's mode in the snapshot, which an action's echo is written
    //  in; AppleWin's before the first snapshot.
    CommandMode  GetMode () const { return (m_snapshot != nullptr) ? m_snapshot->mode : CommandMode::AppleWin; }

    //  The processor the snapshot is for; the 6502 before the first one.
    DebugProcessor  GetProcessor () const { return (m_snapshot != nullptr) ? m_snapshot->processor : DebugProcessor::M6502; }

    //  Compares the snapshot's registers, watches and stack with the last
    //  stop's; and the result.
    void                 UpdateStopChanges ();
    const StopChanges  & GetStopChanges    () const { return m_stopChanges; }

    //  The keys in the changes of a register and of a stack entry. Both
    //  processors have a PC, and each one's values are compared with its last.
    static std::string  GetRegisterKey (DebugProcessor processor, const std::string & name);
    static std::string  GetStackKey    (DebugProcessor processor, Word address);

private:
    static void  AddPascalValues (const PascalView & view, size_t frame, StopChanges::Values & ioValues);

    std::shared_ptr<const DebuggerViewSnapshot>  m_snapshot;
    StopChanges                                  m_stopChanges;
    std::array<StopChanges::Values, 2>           m_processorValues;     // each processor's registers and stack when it was last current
};
