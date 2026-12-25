#pragma once

#include "Ui/Debugger/Panes/CInfoVisibility.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"

class DebuggerPaneFrame;
class MemoryWindowGroup;
struct CSoftStackLine;





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane
//
//  llvm-mos's soft stack, from the lowest C frame's RS0 up to the stack top,
//  under a line with RS0, the soft stack pointer. A row has the function whose
//  frame has the bytes, with " (inlined)" for an inlined call, the address,
//  the bytes, and the variable that has them, "(no local)" for none. The
//  function is dimmed on a row after the first of its frame, so each frame
//  starts where its name is not dimmed. A frame of more than a limit of bytes
//  is cut with "...", and a byte that cannot be read is "??". Activating a
//  row goes to its address in memory.
//
//  The pane appears while llvm-mos debug info is loaded and goes away
//  otherwise. It stays closed after the user closes it until the next ELF
//  file loads.
//
////////////////////////////////////////////////////////////////////////////////

class SoftStackPane : public IDebuggerPane
{
public:
    static constexpr const wchar_t  * kpszNoLocal      = L"(no local)";
    static constexpr const wchar_t  * kpszLocalHeading = L"Local";

    SoftStackPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory);
    ~SoftStackPane() override;

    DxuiListView  * GetList () const { return m_list; }

    //  A row's address, in the order of the list's rows.
    const std::vector<Word>  & GetRowAddresses () const { return m_rowAddresses; }

    //  The line above the list: RS0 and its value, empty with no RS0.
    DxuiLabel  * GetPointerLabel () const { return m_pointer; }

    //  The cells of a row.
    static std::vector<DxuiListView::Cell>  GetRowCells (const CSoftStackLine & line);

    //  Activating a row, by a double-click or Enter: its address in memory.
    void  ActivateRow (int row);

    const std::wstring         & GetId           () const override { return m_id; }
    std::wstring                 GetTitle        () const override { return L"Soft stack"; }
    std::optional<int>           GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const override;
    void                         CreateControls  () override;
    void                         Configure       () override;
    bool                         TryGetOpened    (bool & isOpened) const override { isOpened = m_visibility.IsShown(); return true; }
    void                         Open            () override { m_visibility.Open(); }
    bool                         RequestClose    () override;
    bool                         IsFixed         () const override { return false; }
    void                         AddToDock       (DxuiDockSite & dock) override;
    IDxuiControl               * GetContent      () const override;
    std::vector<IDxuiControl *>  GetControls     () const override { return { m_pointer, m_list }; }
    std::vector<DxuiListView *>  GetLists        () const override { return { m_list }; }
    IDxuiControl               * GetMainControl  () const override { return m_list; }

    //  The info button's note on when llvm-mos uses the soft stack.
    std::optional<PaneColorKeySpec>  GetColorKey () const override { return PaneColorKeySpec { m_frame.get(), ColorLegend::Pane::SoftStack, nullptr }; }
    void                             Apply       (const DebuggerViewSnapshot & snapshot) override;

private:
    static constexpr int  kPointerDip = 20;

    DxuiWindow                         & m_paneWindow;
    IPaneLayout                        & m_paneLayout;
    MemoryWindowGroup                  & m_memory;
    std::wstring                         m_id;
    CInfoVisibility                      m_visibility;
    DxuiLabel                          * m_pointer = nullptr;
    DxuiListView                       * m_list    = nullptr;
    std::unique_ptr<DebuggerPaneFrame>   m_frame;
    std::vector<Word>                    m_rowAddresses;
    std::wstring                         m_fittedText;
};
