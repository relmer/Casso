#include "Pch.h"

#include "Ui/Debugger/PascalHistory.h"

#include "Ui/Debugger/SessionActions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHistory::Record
//
////////////////////////////////////////////////////////////////////////////////

void PascalHistory::Record (const std::string & target, const std::wstring & label, Word before, Word after, uint64_t cycles)
{
    if (before == after)
    {
        return;
    }

    if (cycles != m_cycles)
    {
        Clear();
    }

    m_cycles = cycles;
    m_undo.push_back ({ target, label, before, after });
    m_redo.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHistory::OnSnapshot
//
////////////////////////////////////////////////////////////////////////////////

void PascalHistory::OnSnapshot (bool isPaused, uint64_t cycles)
{
    if (!isPaused || cycles != m_cycles)
    {
        Clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHistory::TryUndo
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebuggerAction> PascalHistory::TryUndo (CommandMode mode)
{
    Step  step;



    if (m_undo.empty())
    {
        return std::nullopt;
    }

    step = m_undo.back();
    m_undo.pop_back();
    m_redo.push_back (step);

    return SessionActions::GetPascalWrite (step.target, step.before, mode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHistory::TryRedo
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebuggerAction> PascalHistory::TryRedo (CommandMode mode)
{
    Step  step;



    if (m_redo.empty())
    {
        return std::nullopt;
    }

    step = m_redo.back();
    m_redo.pop_back();
    m_undo.push_back (step);

    return SessionActions::GetPascalWrite (step.target, step.after, mode);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHistory::GetText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PascalHistory::GetText (bool redo) const
{
    const std::vector<Step>  & steps = redo ? m_redo : m_undo;



    return steps.empty() ? std::wstring() : std::format (L"change {} to ${:04X}", steps.back().label, steps.back().after);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalHistory::Clear
//
////////////////////////////////////////////////////////////////////////////////

void PascalHistory::Clear()
{
    m_undo.clear();
    m_redo.clear();
}
