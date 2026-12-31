#include "Pch.h"

#include "Ui/Debugger/Panes/SoftStackPane.h"

#include "Core/TextEncoding.h"
#include "Debugger/CSoftStackRows.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/DensePaneList.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/MemoryPane.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"
#include "Ui/Debugger/SoftRegisterLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::SoftStackPane
//
////////////////////////////////////////////////////////////////////////////////

SoftStackPane::SoftStackPane (const DebuggerPaneParts & parts, MemoryWindowGroup & memory) :
    m_paneWindow (parts.window),
    m_paneLayout (parts.layout),
    m_memory     (memory),
    m_id         (DebuggerLayout::kSoftStack)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::~SoftStackPane
//
////////////////////////////////////////////////////////////////////////////////

SoftStackPane::~SoftStackPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::GetViewMenuRank
//
//  The View menu has a row for the pane while C debug info is loaded.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> SoftStackPane::GetViewMenuRank (const DebuggerViewSnapshot * snapshot) const
{
    bool  hasInfo = snapshot != nullptr ? snapshot->cInfo != nullptr : m_visibility.HasInfo();



    return hasInfo ? DebuggerLayout::GetViewMenuRank (m_id) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::CreateControls
//
////////////////////////////////////////////////////////////////////////////////

void SoftStackPane::CreateControls()
{
    m_pointer = m_paneWindow.CreateChild<DxuiLabel>();
    m_list    = m_paneWindow.CreateChild<DxuiListView>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void SoftStackPane::Configure()
{
    m_pointer->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    m_list->SetActivateOnDoubleClick (true);
    m_list->SetOnActivateRow ([this] (int row) { ActivateRow (row); });
    m_list->SetColumns ({ { L"Function",        0, false, DxuiTextHAlign::Left },
                          { L"Address",         0, false, DxuiTextHAlign::Left },
                          { L"Bytes",           0, false, DxuiTextHAlign::Left },
                          { kpszLocalHeading,   0, false, DxuiTextHAlign::Left } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::AddToDock
//
////////////////////////////////////////////////////////////////////////////////

void SoftStackPane::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (GetTitle());
    m_frame->AddPart (m_pointer, [] (int, const DxuiDpiScaler & scaler) { return scaler.ToPx (kPointerDip); },
                      [this] { return !m_pointer->GetText().empty(); });
    m_frame->AddPart (m_list);
    m_frame->SetPartTextAligned (m_pointer);

    dock.AddPane (m_id, GetTitle(), m_frame.get());
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::GetContent
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * SoftStackPane::GetContent() const
{
    return m_frame.get();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::RequestClose
//
//  A closed pane stays closed until the next ELF file loads.
//
////////////////////////////////////////////////////////////////////////////////

bool SoftStackPane::RequestClose()
{
    m_visibility.Close();

    m_paneLayout.RelayoutDock();
    m_paneLayout.UpdateWindowMenus();
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::ActivateRow
//
////////////////////////////////////////////////////////////////////////////////

void SoftStackPane::ActivateRow (int row)
{
    if (row < 0 || row >= (int) m_rowAddresses.size())
    {
        return;
    }

    m_memory.GetActive()->GetModel().GoTo (m_rowAddresses[(size_t) row]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::GetRowCells
//
//  The function, the address, the bytes and the variable. The function is
//  dimmed when it repeats the row above's, and bytes with no variable have
//  "(no local)" dimmed; the row that ends a cut frame has neither.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiListView::Cell> SoftStackPane::GetRowCells (const CSoftStackLine & line)
{
    bool                 isCut    = line.bytes == CSoftStackRows::kpszCut;
    bool                 hasName  = !line.variable.empty();
    DxuiListView::Cell   function = { TextEncoding::NarrowToWide (line.function), line.isRepeat };
    DxuiListView::Cell   variable = { hasName ? TextEncoding::NarrowToWide (line.variable) : isCut ? std::wstring() : std::wstring (kpszNoLocal), !hasName };



    return { function,
             { std::format (L"${:04X}", line.address) },
             { TextEncoding::NarrowToWide (line.bytes) },
             variable };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::Apply
//
//  The line above the list has RS0, and each row the function, the address,
//  the bytes, and the variable that has them. The pane's visibility follows
//  the snapshot's C debug info, and the dock lays out again when it changes
//  or when the line appears or goes.
//
////////////////////////////////////////////////////////////////////////////////

void SoftStackPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    bool                                          isChanged = m_visibility.Apply (snapshot);
    bool                                          hadLine   = !m_pointer->GetText().empty();
    std::wstring                                  text      = SoftRegisterLayout::GetSoftStackPointerText (snapshot.softRegisters);



    m_pointer->SetText (text);
    m_rowAddresses.clear();

    for (const CSoftStackLine & line : snapshot.softStack)
    {
        rows.push_back (GetRowCells (line));
        m_rowAddresses.push_back (line.address);
    }

    m_list->SetRows (std::move (rows));
    DensePaneList::FitColumnsWhilePaused (m_list, snapshot.isPaused, m_fittedText);

    if (isChanged || hadLine != !text.empty())
    {
        m_paneLayout.RelayoutDock();
        m_paneLayout.UpdateWindowMenus();
    }
}
