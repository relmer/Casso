#pragma once

#include "Ui/Debugger/PascalHistory.h"
#include "Ui/Debugger/Panes/PascalPaneVisibility.h"
#include "Ui/Debugger/Panes/UndoListPanes.h"

struct PascalView;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValuePane
//
//  A pane of the p-machine's words, each edited in place: the Pascal registers
//  and the evaluation stack. A word that changed since the last stop is in the
//  changed color. The pane is visible while a Pascal program is in memory.
//
////////////////////////////////////////////////////////////////////////////////

class PascalValuePane : public ValueEditPane
{
public:
    //  A row: its label, and its word with the PASCAL command that writes it,
    //  or text alone for a row that is not edited.
    struct Row
    {
        std::wstring         label;
        std::optional<Word>  value;
        std::wstring         text;
        std::wstring         note;       // the third column, if the pane has one
        std::string          target;     // `SET MP` or `STACK 1`
        std::string          key;        // in StopChanges
    };

    PascalValuePane (const DebuggerPaneParts & parts, std::wstring id, std::wstring title);
    ~PascalValuePane() override;

    PascalHistory           & GetHistory () { return m_history; }
    const std::vector<Row>  & GetRows    () const { return m_rows; }

    std::optional<int>       GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const override;
    void                     Configure       () override;
    bool                     TryGetOpened    (bool & isOpened) const override { isOpened = m_visibility.IsShown(); return true; }
    void                     Open            () override { m_visibility.Open(); }
    bool                     RequestClose    () override;
    bool                     IsFixed         () const override { return false; }
    void                     Apply           (const DebuggerViewSnapshot & snapshot) override;
    bool                     AddMenuItems    (DxuiListView * list, int row, PaneMenuItems & items) override;
    bool                     CanUndo         (bool redo) const override { return redo ? m_history.CanRedo() : m_history.CanUndo(); }
    std::wstring             GetUndoText     (bool redo) const override { return m_history.GetText (redo); }
    void                     Undo            (bool redo) override;

protected:
    virtual std::vector<DxuiListView::Column>  GetColumns () const = 0;
    virtual std::vector<Row>                   MakeRows   (const PascalView & view) const = 0;

    std::optional<Byte>      GetEditValue    (int row) const override { (void) row; return std::nullopt; }
    void                     CommitEdit      (int row, Byte typed) override { CommitWord (row, typed); }
    std::optional<Word>      GetEditWord     (int row) const override;
    void                     CommitWord      (int row, Word typed) override;
    bool                     RouteListKey    (const DxuiKeyEvent & ev) override;

private:
    IPaneLayout             & m_paneLayout;
    IPaneRouting            & m_paneRouting;
    IPaneCommands           & m_paneCommands;
    const LatestSnapshot    & m_latest;
    const DebuggerPaneLook  & m_look;
    PascalPaneVisibility      m_visibility;
    PascalHistory             m_history;
    std::vector<Row>          m_rows;
    std::wstring              m_fittedText;
};
