#include "Pch.h"

#include "Ui/Debugger/Panes/CodeEditCommands.h"
#include "Ui/Debugger/MemoryActions.h"
#include "Ui/Debugger/Panes/PaneMenuRows.h"
#include "Ui/Debugger/RunActions.h"
#include "Ui/Debugger/SymbolActions.h"
#include "Ui/Debugger/WatchActions.h"

#include "Core/TextEncoding.h"
#include "Debugger/LineAssembler.h"
#include "Ui/Debugger/HeatStrip.h"
#include "OpcodeTable.h"
#include "Ui/Debugger/Panes/AddSymbolDialog.h"
#include "Ui/Debugger/TextDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CodeEditCommands::CodeEditCommands
//
////////////////////////////////////////////////////////////////////////////////

CodeEditCommands::CodeEditCommands (const DebuggerPaneParts & parts, const ICodeViews & views) :
    m_paneReplies (parts.replies),
    m_paneDialogs (parts.dialogs),
    m_paneRouting (parts.routing),
    m_paneCommands (parts.commands),
    m_latest (parts.latest),
    m_views (views)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeEditCommands::GetSelection
//
////////////////////////////////////////////////////////////////////////////////

std::optional<std::pair<Word, Word>> CodeEditCommands::GetSelection (int view, int row, bool isData) const
{
    const std::vector<DebuggerViewSnapshot::CodeLine>  & lines    = m_views.GetCodeLines (view);
    const std::vector<int>                             & selected = m_views.GetCodeList (view)->GetSelectedRows();
    std::vector<int>                                     rows     = std::ranges::find (selected, row) != selected.end() ? selected : std::vector<int> { row };
    std::optional<Word>                                  first;
    Word                                                 last     = 0;
    int                                                  textTop  = -1;
    int                                                  textEnd  = -1;



    //  Text dragged across rows selects those rows, when the click is on one.
    if (m_views.GetCodeList (view)->GetTextSelectionRows (textTop, textEnd) && row >= textTop && row <= textEnd)
    {
        rows.clear();

        for (int each = textTop; each <= textEnd; each++)
        {
            rows.push_back (each);
        }
    }

    for (int each : rows)
    {
        int  index = m_views.GetCodeLineOfRow (view, each);



        if (index < 0)
        {
            continue;
        }

        const DebuggerViewSnapshot::CodeLine  & line  = lines[(size_t) index];
        Word                                    count = (Word) std::max<size_t> (1, (line.bytes.size() + 1) / 3);
        Word                                    end   = (Word) (line.address + count - 1);



        if (isData)
        {
            end = GetDataEnd (*m_latest.Get(), line.address, end);
        }

        first = first.has_value() ? std::min (*first, line.address) : line.address;
        last  = std::max (last, end);
    }

    if (!first.has_value())
    {
        return std::nullopt;
    }

    return std::pair<Word, Word> { *first, std::max (last, *first) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeEditCommands::GetDataEnd
//
////////////////////////////////////////////////////////////////////////////////

Word CodeEditCommands::GetDataEnd (const DebuggerViewSnapshot & snapshot, Word at, Word last)
{
    Word  end = last;



    if (snapshot.symbols == nullptr)
    {
        return last;
    }

    for (const SymbolInfo & symbol : snapshot.symbols->symbols)
    {
        if (!symbol.isConstant && symbol.address > at && symbol.address <= end)
        {
            end = (Word) (symbol.address - 1);
        }
    }

    return end;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeEditCommands::AddItems
//
//  A symbol, a skipped routine, the stopwatch, and marked data are for 6502
//  addresses, and the line assembler is for 6502 instructions, so a Z80 line
//  has only a bookmark and the edits of its bytes.
//
////////////////////////////////////////////////////////////////////////////////

void CodeEditCommands::AddItems (int view, const DebuggerViewSnapshot::CodeLine & line, int row, PaneMenuItems & items)
{
    Word                   last  = (Word) (line.address + std::max<size_t> (1, (line.bytes.size() + 1) / 3) - 1);
    std::pair<Word, Word>  range = GetSelection (view, row).value_or (std::pair<Word, Word> { line.address, last });



    if (m_latest.GetProcessor() == DebugProcessor::M6502)
    {
        Add6502Items (view, line, row, items);
    }
    else
    {
        items.push_back ({ L"Add symbol here...", [this, at = line.address] { AddSymbolDialog::Run (m_paneDialogs, m_paneCommands, m_latest.GetMode(), at, std::string(), DebugProcessor::Z80); } });
        PaneMenuRows::AddBookmark (m_latest, m_paneCommands, line.address, items, std::string(), DebugProcessor::Z80);
    }

    if (m_latest.Get()->isPaused)
    {
        items.push_back ({ L"Replace with NOPs", [this, view, range, space = line.commandSpace] { ReplaceWithNops (view, range, space); } });
    }

    if (!m_undo.empty())
    {
        items.push_back ({ L"Undo " + m_undo.back().text, [this] { Undo (false); } });
    }

    if (!m_redo.empty())
    {
        items.push_back ({ L"Redo " + m_redo.back().text, [this] { Undo (true); } });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeEditCommands::Add6502Items
//
//  The items of a line of 6502 code ahead of the edits of its bytes.
//
////////////////////////////////////////////////////////////////////////////////

void CodeEditCommands::Add6502Items (int view, const DebuggerViewSnapshot::CodeLine & line, int row, PaneMenuItems & items)
{
    static constexpr std::pair<const wchar_t *, const char *>  kMarks[] =
    {
        { L"Bytes", "DB" }, { L"Words", "DW" }, { L"Addresses", "DA" }, { L"Text", "ASC" }, { L"Floats", "DF" },
    };
    const DebuggerViewSnapshot  & snapshot  = *m_latest.Get();
    Word                          at        = line.address;
    Word                          count     = (Word) std::max<size_t> (1, (line.bytes.size() + 1) / 3);
    std::pair<Word, Word>         range     = GetSelection (view, row).value_or (std::pair<Word, Word> { at, (Word) (at + count - 1) });
    std::pair<Word, Word>         data      = GetSelection (view, row, true).value_or (std::pair<Word, Word> { at, GetDataEnd (snapshot, at, (Word) (at + count - 1)) });
    bool                          isCall    = line.instruction.starts_with ("JSR") && line.target.has_value();
    Word                          routine   = isCall ? *line.target : at;
    std::string                   name      = isCall ? line.shownOperand : line.label;
    std::string                   space     = line.commandSpace;
    Word                          dataFirst = 0;
    Word                          dataLast  = 0;



    //  The routine is skipped by its symbol, not by an address written in hex.
    if (name.starts_with ('$') || name.empty() || !std::isalpha ((unsigned char) name[0]))
    {
        name.clear();
    }

    //  What is added at the line: a symbol, a bookmark, a step filter entry
    //  and the stopwatch's ends.
    items.push_back ({ L"Add symbol here...", [this, at, space] { AddSymbolDialog::Run (m_paneDialogs, m_paneCommands, m_latest.GetMode(), at, space); } });

    PaneMenuRows::AddBookmark (m_latest, m_paneCommands, at, items, space);

    //  The step filter and the stopwatch are by the PC's address, so a line
    //  in a bank that isn't mapped has neither.
    if (line.isMapped)
    {
        m_paneReplies.AddSkipItem (name, routine, items);
        items.push_back ({ L"Start stopwatch here", [this, at] { m_stopwatchStart = at; } });
    }

    if (line.isMapped && m_stopwatchStart.has_value())
    {
        items.push_back ({ L"Stop stopwatch here", [this, at]
        {
            m_paneCommands.RunAction (RunActions::GetStopwatch (*m_stopwatchStart, at, m_latest.GetMode()));
            m_stopwatchStart.reset();
        } });
    }

    //  How the bytes are read: as code, or as data of a kind.
    items.push_back (PaneMenu::MakeSeparator());

    for (const auto & [label, directive] : kMarks)
    {
        items.push_back ({ PaneMenu::MakeInSubmenu (L"Mark as data", label), [this, data, directive, space]
        {
            m_paneCommands.RunAction (DebuggerActions::InSpace (SymbolActions::GetMarkData (directive, data.first, data.second, m_latest.GetMode()), space, m_latest.GetMode()));
        } });
    }

    if (line.isMapped && snapshot.GetCodeHeat() != nullptr && HeatStrip::TryGetDataRange (*snapshot.GetCodeHeat(), at, dataFirst, dataLast))
    {
        items.push_back ({ std::format (L"Mark ${:04X}-${:04X} as data (read or written, never run)", dataFirst, dataLast), [this, dataFirst, dataLast]
        {
            m_paneCommands.RunAction (SymbolActions::GetMarkData ("DB", dataFirst, dataLast, m_latest.GetMode()));
        } });
    }

    items.push_back ({ L"Clear data marking", [this, range, space] { m_paneCommands.RunAction (DebuggerActions::InSpace (SymbolActions::GetClearData (range.first, range.second, m_latest.GetMode()), space, m_latest.GetMode())); } });

    //  Changes to the machine at the line.
    items.push_back (PaneMenu::MakeSeparator());

    if (snapshot.isPaused && line.isMapped)
    {
        items.push_back ({ L"Call subroutine here", [this, at] { m_paneCommands.RunAction (RunActions::GetCallSubroutine (at, m_latest.GetMode())); } });
    }

    if (snapshot.isPaused)
    {
        items.push_back ({ L"Edit instruction...",  [this, view, line] { EditInstruction (view, line); } });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeEditCommands::TryGetBytes
//
////////////////////////////////////////////////////////////////////////////////

bool CodeEditCommands::TryGetBytes (int view, Word first, Word last, std::vector<Byte> & bytes) const
{
    uint32_t  next = first;



    bytes.clear();

    for (const DebuggerViewSnapshot::CodeLine & line : m_views.GetCodeLines (view))
    {
        std::vector<Byte>  lineBytes;



        if (line.address != next || next > last || !TextDialog::TryParseBytes (TextEncoding::NarrowToWide (line.bytes), lineBytes))
        {
            continue;
        }

        bytes.insert (bytes.end(), lineBytes.begin(), lineBytes.end());
        next += (uint32_t) lineBytes.size();
    }

    if (next <= last)
    {
        return false;
    }

    bytes.resize ((size_t) (last - first + 1));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeEditCommands::EditInstruction
//
//  A shorter instruction is padded with NOP to the line's end (FR-185), and
//  a longer one written only after Yes to a question listing the
//  instructions it covers, padded to the last one's end. ROM is not changed.
//  The write requires the bytes that were there, and the edit can be undone.
//
////////////////////////////////////////////////////////////////////////////////

void CodeEditCommands::EditInstruction (int view, const DebuggerViewSnapshot::CodeLine & line)
{
    static constexpr Byte          kNop     = 0xEA;
    const DebuggerViewSnapshot   * snapshot = m_latest.Get();
    std::optional<std::wstring>    typed;
    std::vector<Byte>              bytes;
    std::vector<Byte>              before;
    std::vector<std::string>       covered;
    std::string                    error;
    uint32_t                       end      = 0;



    if (line.isRom)
    {
        m_paneDialogs.ShowMessageBox (m_paneRouting.GetOwnerHwnd(), std::format (L"${:04X} is in ROM, which an instruction edit does not change.", line.address),
                               L"Edit instruction", MB_OK | MB_ICONINFORMATION);
        return;
    }

    if (snapshot == nullptr || snapshot->instructionSet == nullptr)
    {
        return;
    }

    OpcodeTable    opcodes   (snapshot->instructionSet);
    LineAssembler  assembler (opcodes);



    typed = m_paneDialogs.RunTextDialog (L"Edit instruction", L"Instruction", TextEncoding::NarrowToWide (line.instruction), [&assembler, &line] (const std::wstring & text, std::wstring & message)
    {
        std::vector<Byte>  trial;
        std::string        problem;
        bool               isOk    = assembler.TryAssemble (line.address, TextEncoding::WideToNarrow (text), trial, problem) == LineAssemblyStatus::Ok;



        message = TextEncoding::NarrowToWide (problem);
        return isOk;
    });

    if (!typed.has_value() || assembler.TryAssemble (line.address, TextEncoding::WideToNarrow (*typed), bytes, error) != LineAssemblyStatus::Ok)
    {
        return;
    }

    //  The lines the new instruction covers, its own first.
    end = line.address;

    for (const DebuggerViewSnapshot::CodeLine & each : m_views.GetCodeLines (view))
    {
        std::vector<Byte>  lineBytes;



        if (each.address != end || end >= (uint32_t) line.address + std::max<size_t> (bytes.size(), 1) || !TextDialog::TryParseBytes (TextEncoding::NarrowToWide (each.bytes), lineBytes))
        {
            continue;
        }

        if (each.address != line.address)
        {
            covered.push_back (each.instruction);
        }

        end += (uint32_t) lineBytes.size();
    }

    if (end > 0x10000 || end < (uint32_t) line.address + bytes.size())
    {
        return;
    }

    if (!covered.empty())
    {
        std::wstring  list;



        for (size_t i = 0; i < covered.size(); i++)
        {
            list += std::format (L"{}{}", (i == 0) ? L"" : (i + 1 == covered.size()) ? L" and " : L", ", TextEncoding::NarrowToWide (covered[i]));
        }

        if (m_paneDialogs.ShowMessageBox (m_paneRouting.GetOwnerHwnd(), std::format (L"{} is longer than {}, and also overwrites {}. Write it?", *typed, TextEncoding::NarrowToWide (line.instruction), list),
                                   L"Edit instruction", MB_YESNO | MB_ICONQUESTION) != IDYES)
        {
            return;
        }
    }

    bytes.resize ((size_t) (end - line.address), kNop);

    if (!TryGetBytes (view, line.address, (Word) (end - 1), before))
    {
        return;
    }

    m_undo.push_back ({ line.commandSpace, DebugProcessor::M6502, line.address, before, bytes, std::format (L"edit at ${:04X}", line.address) });
    m_redo.clear();
    m_paneCommands.RunAction (DebuggerActions::InSpace (MemoryActions::GetPatch (line.address, bytes, m_latest.GetMode(), before), line.commandSpace, m_latest.GetMode()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeEditCommands::ReplaceWithNops
//
//  Every byte of the selected lines (FR-186), undoably; nothing in ROM.
//
////////////////////////////////////////////////////////////////////////////////

void CodeEditCommands::ReplaceWithNops (int view, std::pair<Word, Word> range, const std::string & space)
{
    static constexpr Byte  k6502Nop  = 0xEA;
    static constexpr Byte  kZ80Nop   = 0x00;
    DebugProcessor         processor = m_latest.GetProcessor();
    std::vector<Byte>      before;
    std::vector<Byte>      after;
    bool                   isRom     = false;



    for (const DebuggerViewSnapshot::CodeLine & line : m_views.GetCodeLines (view))
    {
        isRom = isRom || (line.isRom && line.address >= range.first && line.address <= range.second);
    }

    if (isRom)
    {
        m_paneDialogs.ShowMessageBox (m_paneRouting.GetOwnerHwnd(), L"The selection is in ROM, which Replace with NOPs does not change.", L"Replace with NOPs", MB_OK | MB_ICONINFORMATION);
        return;
    }

    if (!TryGetBytes (view, range.first, range.second, before))
    {
        return;
    }

    after.assign (before.size(), (processor == DebugProcessor::Z80) ? kZ80Nop : k6502Nop);
    m_undo.push_back ({ space, processor, range.first, before, after, std::format (L"NOPs at {}${:04X}", TextEncoding::NarrowToWide (DebugProcessorText::GetPrefix (processor)), range.first) });
    m_redo.clear();
    m_paneCommands.RunAction (GetWrite (m_undo.back(), after, before));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeEditCommands::GetWrite
//
//  `bytes` at the edit's address, over `required` alone.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerAction CodeEditCommands::GetWrite (const Edit & edit, const std::vector<Byte> & bytes, const std::vector<Byte> & required) const
{
    if (edit.processor == DebugProcessor::Z80)
    {
        return MemoryActions::GetEnterZ80Bytes (edit.address, bytes, m_latest.GetMode(), required);
    }

    return DebuggerActions::InSpace (MemoryActions::GetPatch (edit.address, bytes, m_latest.GetMode(), required), edit.space, m_latest.GetMode());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CodeEditCommands::Undo
//
//  The bytes put back, or written again, only over the bytes the step
//  wrote.
//
////////////////////////////////////////////////////////////////////////////////

void CodeEditCommands::Undo (bool redo)
{
    std::vector<Edit>  & from = redo ? m_redo : m_undo;
    std::vector<Edit>  & to   = redo ? m_undo : m_redo;



    if (from.empty())
    {
        return;
    }

    Edit  edit = from.back();



    from.pop_back();
    m_paneCommands.RunAction (redo ? GetWrite (edit, edit.after, edit.before) : GetWrite (edit, edit.before, edit.after));
    to.push_back (std::move (edit));
}
