#pragma once

#include "Ui/Debugger/Panes/ICodeViews.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CodeEditCommands
//
//  The disassembly views' menu entries that change a line: data marking
//  (FR-182), a symbol (FR-183), a routine never stepped into (FR-184), a
//  bookmark (FR-189), the stopwatch and a call (FR-197), and the edits of
//  the code itself (FR-185, FR-186), with their own undo and redo.
//
////////////////////////////////////////////////////////////////////////////////

class CodeEditCommands
{
public:
    CodeEditCommands (const DebuggerPaneParts & parts, const ICodeViews & views);

    CodeEditCommands (const CodeEditCommands &)             = delete;
    CodeEditCommands & operator= (const CodeEditCommands &) = delete;

    //  The first address of the first selected line through the last byte
    //  of the last, or the clicked line's bytes when it is not among the
    //  selected; none when no row is a line.
    //  For data, a line's bytes end before a symbol's address inside its
    //  instruction, since the symbol marks where other data starts.
    std::optional<std::pair<Word, Word>>  GetSelection (int view, int row, bool isData = false) const;

    //  A line's entries, for the row of the line clicked.
    void                 AddItems     (int view, const DebuggerViewSnapshot::CodeLine & line, int row, PaneMenuItems & items);

    //  The typed instruction assembled over the line's; every byte of a
    //  range made a NOP; and the last edit undone or redone.
    void  EditInstruction (int view, const DebuggerViewSnapshot::CodeLine & line);
    void  ReplaceWithNops (int view, std::pair<Word, Word> range, const std::string & space);
    void  Undo            (bool redo);

    //  The bytes from first through last, as the view's lines have them;
    //  false where the lines do not cover the range without a gap.
    bool                 TryGetBytes  (int view, Word first, Word last, std::vector<Byte> & bytes) const;

    //  The last byte of the data from `at` through `last`: the byte before the
    //  first symbol address after `at`, or `last` with none.
    static Word          GetDataEnd   (const DebuggerViewSnapshot & snapshot, Word at, Word last);

private:
    struct Edit
    {
        std::string        space;
        DebugProcessor     processor = DebugProcessor::M6502;
        Word               address   = 0;
        std::vector<Byte>  before;
        std::vector<Byte>  after;
        std::wstring       text;
    };

    void            Add6502Items (int view, const DebuggerViewSnapshot::CodeLine & line, int row, PaneMenuItems & items);
    DebuggerAction  GetWrite     (const Edit & edit, const std::vector<Byte> & bytes, const std::vector<Byte> & required) const;

    IPaneReplies          & m_paneReplies;
    IPaneDialogs          & m_paneDialogs;
    IPaneRouting          & m_paneRouting;
    IPaneCommands         & m_paneCommands;
    const LatestSnapshot  & m_latest;
    const ICodeViews      & m_views;
    std::vector<Edit>       m_undo;
    std::vector<Edit>       m_redo;

    //  Where Start stopwatch here was chosen, until Stop stopwatch here.
    std::optional<Word>    m_stopwatchStart;
};
