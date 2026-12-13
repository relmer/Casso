#pragma once

#include "Ui/Debugger/Panes/CInfoVisibility.h"
#include "Ui/Debugger/Panes/DebuggerPaneParts.h"
#include "Ui/Debugger/Panes/IDebuggerPane.h"

class DebuggerPaneFrame;
class MemoryWindowGroup;





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane
//
//  llvm-mos's soft stack, from the lowest C frame's RS0 up to the stack top.
//  Each C frame has a heading, the function's name and " (inlined)" for an
//  inlined call, and under it rows in address order: the address, the bytes,
//  and the variable that has them. A frame of more than a limit of bytes is
//  cut with "...", and a byte that cannot be read is "??". Activating a row
//  goes to its address in memory.
//
//  The pane appears while llvm-mos debug info is loaded and goes away
//  otherwise. It stays closed after the user closes it until the next ELF
//  file loads.
//
////////////////////////////////////////////////////////////////////////////////

class SoftStackPane : public IDebuggerPane
{
public:
    SoftStackPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory);
    ~SoftStackPane() override;

    DxuiListView  * GetList () const { return m_list; }

    //  A row's address, none for a heading, in the order of the list's rows.
    const std::vector<std::optional<Word>>  & GetRowAddresses () const { return m_rowAddresses; }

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
    std::vector<IDxuiControl *>  GetControls     () const override { return { m_list }; }
    std::vector<DxuiListView *>  GetLists        () const override { return { m_list }; }
    IDxuiControl               * GetMainControl  () const override { return m_list; }
    void                         Apply           (const DebuggerViewSnapshot & snapshot) override;

private:
    DxuiWindow                         & m_paneWindow;
    IPaneLayout                        & m_paneLayout;
    MemoryWindowGroup                  & m_memory;
    std::wstring                         m_id;
    CInfoVisibility                      m_visibility;
    DxuiListView                       * m_list = nullptr;
    std::unique_ptr<DebuggerPaneFrame>   m_frame;
    std::vector<std::optional<Word>>     m_rowAddresses;
};
