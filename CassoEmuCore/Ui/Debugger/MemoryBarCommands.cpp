#include "Pch.h"

#include "Ui/Debugger/MemoryBarCommands.h"
#include "Ui/Debugger/BankList.h"
#include "Core/UnicodeSymbols.h"
#include "Ui/Debugger/DebuggerIcons.h"





static constexpr const wchar_t *  s_kGlyphRefresh = s_kpszMdl2Refresh;   // circular arrow
static constexpr const wchar_t *  s_kGlyphUndo    = s_kpszMdl2Undo;      // arrow curling back to the left
static constexpr const wchar_t *  s_kGlyphRedo    = s_kpszMdl2Redo;      // arrow curling over to the right





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBarCommands::GetRows
//
//  Undo and Redo first, as on every pane's bar, then where to look, the heat
//  and Refresh. The Columns choices are on the right-click menu.
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<MemoryBarCommands::Row> & MemoryBarCommands::GetRows()
{
    static const std::vector<Row>  rows =
    {
        { kUndo,      L"Undo",              s_kGlyphUndo,       L"Undo the last change made in this window",                                     DxuiToolbar::Kind::Command,  0, true  },
        { kRedo,      L"Redo",              s_kGlyphRedo,       L"Redo the change just undone",                                                  DxuiToolbar::Kind::Command,  0, true  },
        { kAddress,   L"Address",           nullptr,            L"Address: a hex address, a register, a symbol, or an expression such as (3E),Y", DxuiToolbar::Kind::DropDown, 1, false },
        { kBank,      L"Bank",              nullptr,            L"Show the memory mapped now, or one bank",                                      DxuiToolbar::Kind::DropDown, 1, false },
        { kHeat,      L"Heat",              nullptr,            L"Tint each byte by its heat, in the heat map's colors",                         DxuiToolbar::Kind::Toggle,   2, true  },
        { kRefresh,   L"Refresh",           s_kGlyphRefresh,    L"Read this window's bytes again",                                               DxuiToolbar::Kind::Command,  3, true  },
    };



    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBarCommands::MemoryBarCommands
//
////////////////////////////////////////////////////////////////////////////////

MemoryBarCommands::MemoryBarCommands (Handlers handlers)
{
    m_handlers = std::move (handlers);

    for (const Row & row : GetRows())
    {
        std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();
        int                           id      = row.id;

        command->id    = row.id;
        command->label = row.label;
        command->glyph = row.glyph;
        command->tip   = row.tip;

        command->dispatch = [this, id]
        {
            if (m_handlers.dispatch)
            {
                m_handlers.dispatch (id);
            }
        };

        command->isEnabled = [this, id]
        {
            return m_handlers.isEnabled ? m_handlers.isEnabled (id) : true;
        };

        command->labelText = [this, id, label = std::wstring (row.label)]
        {
            std::wstring  text = m_handlers.getLabel ? m_handlers.getLabel (id) : std::wstring();

            return text.empty() ? label : text;
        };

        command->tipText = [this, id, tip = std::wstring (row.tip)]
        {
            std::wstring  text = m_handlers.getTip ? m_handlers.getTip (id) : std::wstring();

            return text.empty() ? tip : text;
        };

        //  The bank list is as wide with any bank chosen.
        if (row.id == kBank)
        {
            command->widestLabelText = [] { return BankList::GetLabel (std::string()); };
        }

        if (row.kind == DxuiToolbar::Kind::Toggle)
        {
            command->isChecked = [this, id] { return m_handlers.isChecked && m_handlers.isChecked (id); };
        }

        m_commands.push_back (std::move (command));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBarCommands::BuildEntries
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiToolbar::Entry> MemoryBarCommands::BuildEntries (IDxuiToolbarCustomEntry * address, bool hasBanks) const
{
    std::vector<DxuiToolbar::Entry>  entries;



    for (const Row & row : GetRows())
    {
        DxuiToolbar::Entry  entry;

        if (row.id == kBank && !hasBanks)
        {
            continue;
        }

        entry.command  = Find (row.id);
        entry.kind     = row.kind;
        entry.group    = row.group;
        entry.iconOnly = row.iconOnly;

        if (row.id == kHeat)
        {
            entry.vectorIcon = &DebuggerIcons::s_kHeat;
        }

        if (row.id == kAddress)
        {
            entry.custom        = address;
            entry.pinned        = true;
        }

        entries.push_back (std::move (entry));
    }

    return entries;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBarCommands::Find
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<DxuiCommand> MemoryBarCommands::Find (int id) const
{
    for (const std::shared_ptr<DxuiCommand> & command : m_commands)
    {
        if (command->id == id)
        {
            return command;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBarCommands::GetColumnChoices
//
////////////////////////////////////////////////////////////////////////////////

const std::vector<int> & MemoryBarCommands::GetColumnChoices()
{
    static const std::vector<int>  choices = { 0, 1, 2, 4, 8, 16 };



    return choices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryBarCommands::GetColumnsLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring MemoryBarCommands::GetColumnsLabel (int columns)
{
    return (columns == 0) ? std::wstring (L"Auto") : std::to_wstring (columns);
}




