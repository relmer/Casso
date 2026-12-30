#pragma once

#include "Ui/Debugger/DebuggerActions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHistory
//
//  Undo and redo for the Pascal registers pane or the Pascal stack pane. Each
//  edit is one step: the register or the stack word in the words of the PASCAL
//  command, and its value before and after.
//
//  An edit applies to its stop only. Once the machine runs, or stops elsewhere
//  or later, the whole history is cleared.
//
////////////////////////////////////////////////////////////////////////////////

class PascalHistory
{
public:
    //  An edit made at the stop after `cycles`. `target` is as `SET MP` or
    //  `STACK 1`, and `label` is for the Undo button's tip, as `MP`.
    void  Record     (const std::string & target, const std::wstring & label, Word before, Word after, uint64_t cycles);

    void  OnSnapshot (bool isPaused, uint64_t cycles);

    //  The action that takes the newest step back or forward, or an empty
    //  optional without one.
    std::optional<DebuggerAction>  TryUndo (CommandMode mode);
    std::optional<DebuggerAction>  TryRedo (CommandMode mode);

    bool  CanUndo () const { return !m_undo.empty(); }
    bool  CanRedo () const { return !m_redo.empty(); }

    //  The step Undo or Redo would act on, as "change MP to $1234", or empty
    //  without one.
    std::wstring  GetText (bool redo) const;

    void  Clear ();

private:
    struct Step
    {
        std::string   target;
        std::wstring  label;
        Word          before = 0;
        Word          after  = 0;
    };

    std::vector<Step>  m_undo;
    std::vector<Step>  m_redo;
    uint64_t           m_cycles = 0;
};
