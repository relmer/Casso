#pragma once

#include "Debugger/DebugMemoryImage.h"
#include "I6502DebugInfo.h"

class IDebugTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  ConsoleUndo
//
//  UNDO and REDO for the console. Each console line that changes the
//  registers or memory while the machine is paused is one step: the line,
//  the registers before and after it, and each byte it changed. A pane's
//  edits are undone in that pane, not here.
//
//  A step applies to the stop it was made at. Once the machine runs, the
//  values in the steps are out of date, so the whole list is cleared.
//
////////////////////////////////////////////////////////////////////////////////

class ConsoleUndo
{
public:
    //  Whether `line` is UNDO or REDO, in either case, with an optional count
    //  and a mode's prefix (/ or !); and the count, 1 when none is typed.
    static bool  TryParse (const std::string & line, bool & redo, int & count);

    //  Around a console line: the machine before it, and after it the step
    //  for what it changed. A line run with the machine not paused, or that
    //  ran it, is no step.
    void  Begin (const IDebugTarget & target, bool isPaused);
    void  End   (const IDebugTarget & target, bool isPaused, const std::string & line);

    //  Takes back, or puts back, the newest `count` steps, and returns the
    //  console lines that report it.
    std::vector<std::string>  Undo (IDebugTarget & target, bool isPaused, bool redo, int count);

    bool  CanUndo () const { return !m_undo.empty(); }
    bool  CanRedo () const { return !m_redo.empty(); }
    void  Clear   ();

private:
    struct ByteChange
    {
        Word  address = 0;
        Byte  before  = 0;
        Byte  after   = 0;
    };

    struct Step
    {
        std::string              line;
        Cpu6502Registers         before = {};
        Cpu6502Registers         after  = {};
        std::vector<ByteChange>  bytes;
    };

    static bool  IsSameRegisters (const Cpu6502Registers & a, const Cpu6502Registers & b);
    static void  Apply           (IDebugTarget & target, const Step & step, bool redo);

    std::unique_ptr<DebugMemoryImage>  m_image;
    Cpu6502Registers                   m_registers  = {};
    uint64_t                           m_cycles     = 0;
    bool                               m_isBegun    = false;
    std::vector<Step>                  m_undo;
    std::vector<Step>                  m_redo;
    uint64_t                           m_stepCycles = 0;   // the CPU's cycles at the stop the steps were made at
};
