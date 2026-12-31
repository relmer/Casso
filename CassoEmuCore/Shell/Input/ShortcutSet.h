#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ShortcutSet
//
//  The shortcuts in effect: a list of strokes for each command, in the order
//  they were added. A stroke is on at most one command.
//
////////////////////////////////////////////////////////////////////////////////

class ShortcutSet
{
public:
    //  Command name to saved stroke text, for the commands that differ from the
    //  defaults. An empty list is a command whose shortcuts were removed.
    using Overrides = std::map<std::string, std::vector<std::string>>;

    //  Every command has its defaults.
    ShortcutSet ();

    void       ApplyOverrides (const Overrides & overrides);
    Overrides  GetOverrides   () const;

    const std::vector<DxuiKeyStroke>  & GetStrokes  (WORD commandId)              const;
    std::optional<WORD>                 FindCommand (const DxuiKeyStroke & stroke) const;

    //  Assign removes the stroke from the command that had it.
    void  Assign (WORD commandId, const DxuiKeyStroke & stroke);
    void  Remove (WORD commandId, const DxuiKeyStroke & stroke);

    //  The command's defaults that another command has now, which
    //  ResetCommand takes back.
    std::vector<DxuiKeyStroke>  GetResetConflicts (WORD commandId) const;
    void                        ResetCommand      (WORD commandId);
    void                        ResetAll          ();

    bool  IsChanged  (WORD commandId) const;
    bool  HasChanges () const;

    bool  operator== (const ShortcutSet &) const = default;

private:
    void  RemoveFromAll (const DxuiKeyStroke & stroke);

    std::map<WORD, std::vector<DxuiKeyStroke>>  m_strokes;
};
