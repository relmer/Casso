#include "Pch.h"

#include "Ui/Debugger/Panes/PascalStackPane.h"

#include "Debugger/Pascal/PascalView.h"
#include "Ui/Debugger/DebuggerLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStackPane::PascalStackPane
//
////////////////////////////////////////////////////////////////////////////////

PascalStackPane::PascalStackPane (const DebuggerPaneParts & parts) :
    PascalValuePane (parts, DebuggerLayout::kPascalStack, L"Pascal stack")
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStackPane::~PascalStackPane
//
////////////////////////////////////////////////////////////////////////////////

PascalStackPane::~PascalStackPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStackPane::GetColumns
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiListView::Column> PascalStackPane::GetColumns() const
{
    return { { L"Word",    0, false, DxuiTextHAlign::Left },
             { L"Value",   0, false, DxuiTextHAlign::Left },
             { L"Address", 0, false, DxuiTextHAlign::Left } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStackPane::GetViewRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<PascalValuePane::Row> PascalStackPane::GetViewRows (const PascalView & view)
{
    std::vector<Row>  rows;



    for (size_t i = 0; i < view.stack.size(); i++)
    {
        const PascalStackWord  & word = view.stack[i];
        Row                      row;



        row.label  = std::to_wstring (i);
        row.value  = word.value;
        row.note   = std::format (L"${:04X}", word.address);
        row.target = std::format ("STACK {}", i);
        row.key    = std::format ("PS:{:04X}", word.address);
        rows.push_back (std::move (row));
    }

    return rows;
}
