#include "Pch.h"

#include "Ui/Debugger/Panes/SoftStackPane.h"

#include "Core/TextEncoding.h"
#include "Ui/Debugger/DebuggerLayout.h"
#include "Ui/Debugger/Panes/DebuggerPaneFrame.h"
#include "Ui/Debugger/Panes/MemoryPane.h"
#include "Ui/Debugger/Panes/MemoryWindows.h"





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
    m_list = m_paneWindow.CreateChild<DxuiListView>();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::Configure
//
////////////////////////////////////////////////////////////////////////////////

void SoftStackPane::Configure()
{
    m_list->SetActivateOnDoubleClick (true);
    m_list->SetOnActivateRow ([this] (int row) { ActivateRow (row); });
    m_list->SetColumns ({ { L"Address",  0, false, DxuiTextHAlign::Left },
                          { L"Bytes",    0, false, DxuiTextHAlign::Left },
                          { L"Variable", 0, false, DxuiTextHAlign::Left } });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::AddToDock
//
////////////////////////////////////////////////////////////////////////////////

void SoftStackPane::AddToDock (DxuiDockSite & dock)
{
    m_frame = std::make_unique<DebuggerPaneFrame> (GetTitle());
    m_frame->AddPart (m_list);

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
    if (row < 0 || row >= (int) m_rowAddresses.size() || !m_rowAddresses[(size_t) row].has_value())
    {
        return;
    }

    m_memory.GetActive()->GetModel().GoTo (*m_rowAddresses[(size_t) row]);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SoftStackPane::Apply
//
//  A heading runs across the pane. A row has the address, the bytes, and the
//  variable that has them. The pane's visibility follows the snapshot's C
//  debug info, and the dock lays out again when it changes.
//
////////////////////////////////////////////////////////////////////////////////

void SoftStackPane::Apply (const DebuggerViewSnapshot & snapshot)
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    bool                                          isChanged = m_visibility.Apply (snapshot);



    m_rowAddresses.clear();

    for (const CSoftStackLine & line : snapshot.softStack)
    {
        DxuiListView::Cell  heading = { TextEncoding::NarrowToWide (line.heading) };



        if (line.isHeading)
        {
            heading.spansRow = true;
            rows.push_back ({ heading });
            m_rowAddresses.push_back (std::nullopt);
            continue;
        }

        rows.push_back ({ { std::format (L"${:04X}", line.address) },
                          { TextEncoding::NarrowToWide (line.bytes) },
                          { TextEncoding::NarrowToWide (line.variable) } });
        m_rowAddresses.push_back (line.address);
    }

    m_list->SetRows (std::move (rows));

    if (isChanged)
    {
        m_paneLayout.RelayoutDock();
        m_paneLayout.UpdateWindowMenus();
    }
}
