#include "Pch.h"

#include "ShortcutSet.h"

#include "EmulatorShortcuts.h"
#include "ShortcutText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutSet
//
////////////////////////////////////////////////////////////////////////////////

ShortcutSet::ShortcutSet()
{
    ResetAll();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ApplyOverrides
//
//  Starts from the defaults. An override's stroke is removed from a command
//  that has it only by default, so a new default in a later Casso does not take
//  the user's shortcut. A stroke in two overrides goes to the first command in
//  table order. A stroke that can't be parsed, or that is a fixed command's, is
//  ignored, and a command with no other stroke has its defaults.
//
////////////////////////////////////////////////////////////////////////////////

void ShortcutSet::ApplyOverrides (const Overrides & overrides)
{
    std::vector<std::pair<WORD, DxuiKeyStroke>>  wanted;



    ResetAll();

    for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
    {
        auto    saved     = overrides.find (command.name);
        size_t  firstMine = wanted.size();

        if (command.isFixed || saved == overrides.end())
        {
            continue;
        }

        for (const std::string & text : saved->second)
        {
            DxuiKeyStroke  stroke;

            if (ShortcutText::TryParseSaved (text, stroke) && !EmulatorShortcuts::IsFixedStroke (stroke))
            {
                wanted.emplace_back (command.commandId, stroke);
            }
        }

        if (saved->second.empty() || wanted.size() > firstMine)
        {
            m_strokes[command.commandId].clear();
        }
    }

    for (const auto & [commandId, stroke] : wanted)
    {
        RemoveFromAll (stroke);
    }

    for (const auto & [commandId, stroke] : wanted)
    {
        if (!FindCommand (stroke).has_value())
        {
            m_strokes[commandId].push_back (stroke);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetOverrides
//
////////////////////////////////////////////////////////////////////////////////

ShortcutSet::Overrides ShortcutSet::GetOverrides() const
{
    Overrides  overrides;



    for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
    {
        if (IsChanged (command.commandId))
        {
            std::vector<std::string>  & saved = overrides[command.name];

            for (const DxuiKeyStroke & stroke : GetStrokes (command.commandId))
            {
                saved.push_back (ShortcutText::ToSaved (stroke));
            }
        }
    }

    return overrides;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetStrokes
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<DxuiKeyStroke> & ShortcutSet::GetStrokes (WORD commandId) const
{
    static const std::vector<DxuiKeyStroke>  s_none;
    auto                                     it = m_strokes.find (commandId);



    return (it != m_strokes.end()) ? it->second : s_none;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindCommand
//
////////////////////////////////////////////////////////////////////////////////

std::optional<WORD> ShortcutSet::FindCommand (const DxuiKeyStroke & stroke) const
{
    for (const auto & [commandId, strokes] : m_strokes)
    {
        if (std::ranges::find (strokes, stroke) != strokes.end())
        {
            return commandId;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Assign
//
////////////////////////////////////////////////////////////////////////////////

void ShortcutSet::Assign (WORD commandId, const DxuiKeyStroke & stroke)
{
    std::vector<DxuiKeyStroke>  & strokes = m_strokes[commandId];



    if (std::ranges::find (strokes, stroke) == strokes.end())
    {
        RemoveFromAll (stroke);
        strokes.push_back (stroke);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Remove
//
////////////////////////////////////////////////////////////////////////////////

void ShortcutSet::Remove (WORD commandId, const DxuiKeyStroke & stroke)
{
    std::erase (m_strokes[commandId], stroke);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetResetConflicts
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiKeyStroke> ShortcutSet::GetResetConflicts (WORD commandId) const
{
    const ShortcutCommand       * command = EmulatorShortcuts::Find (commandId);
    std::vector<DxuiKeyStroke>    conflicts;



    if (command != nullptr)
    {
        for (const DxuiKeyStroke & stroke : command->defaults)
        {
            if (FindCommand (stroke).value_or (commandId) != commandId)
            {
                conflicts.push_back (stroke);
            }
        }
    }

    return conflicts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResetCommand
//
////////////////////////////////////////////////////////////////////////////////

void ShortcutSet::ResetCommand (WORD commandId)
{
    const ShortcutCommand  * command = EmulatorShortcuts::Find (commandId);



    if (command != nullptr)
    {
        for (const DxuiKeyStroke & stroke : command->defaults)
        {
            RemoveFromAll (stroke);
        }

        m_strokes[commandId] = command->defaults;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ResetAll
//
////////////////////////////////////////////////////////////////////////////////

void ShortcutSet::ResetAll()
{
    m_strokes.clear();

    for (const ShortcutCommand & command : EmulatorShortcuts::GetCommands())
    {
        m_strokes[command.commandId] = command.defaults;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsChanged
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutSet::IsChanged (WORD commandId) const
{
    const ShortcutCommand  * command = EmulatorShortcuts::Find (commandId);



    return command != nullptr && GetStrokes (commandId) != command->defaults;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasChanges
//
////////////////////////////////////////////////////////////////////////////////

bool ShortcutSet::HasChanges() const
{
    return std::ranges::any_of (EmulatorShortcuts::GetCommands(), [this] (const ShortcutCommand & command) { return IsChanged (command.commandId); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  RemoveFromAll
//
////////////////////////////////////////////////////////////////////////////////

void ShortcutSet::RemoveFromAll (const DxuiKeyStroke & stroke)
{
    for (auto & [commandId, strokes] : m_strokes)
    {
        std::erase (strokes, stroke);
    }
}





