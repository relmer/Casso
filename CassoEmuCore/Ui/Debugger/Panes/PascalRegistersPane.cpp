#include "Pch.h"

#include "Ui/Debugger/Panes/PascalRegistersPane.h"

#include "Core/TextEncoding.h"
#include "Debugger/Pascal/PascalView.h"
#include "Ui/Debugger/DebuggerLayout.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRegistersPane::PascalRegistersPane
//
////////////////////////////////////////////////////////////////////////////////

PascalRegistersPane::PascalRegistersPane (const DebuggerPaneParts & parts) :
    PascalValuePane (parts, DebuggerLayout::kPascalRegisters, L"Pascal registers")
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRegistersPane::~PascalRegistersPane
//
////////////////////////////////////////////////////////////////////////////////

PascalRegistersPane::~PascalRegistersPane() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRegistersPane::GetColumns
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiListView::Column> PascalRegistersPane::GetColumns() const
{
    return { { L"Register", 0, false, DxuiTextHAlign::Left },
             { L"Value",    0, false, DxuiTextHAlign::Left } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRegistersPane::GetViewRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<PascalValuePane::Row> PascalRegistersPane::GetViewRows (const PascalView & view)
{
    std::vector<Row>  rows;



    for (int i = 0; i < (int) PascalRegister::Count_; i++)
    {
        PascalRegister  which = (PascalRegister) i;
        std::string     name  = PascalMachine::GetName (which);
        Row             row;



        row.label  = TextEncoding::NarrowToWide (name);
        row.value  = view.registers.Get (which);
        row.target = "SET " + name;
        row.key    = "PR:" + name;
        rows.push_back (std::move (row));
    }

    if (!view.frames.empty())
    {
        const PascalFrameView  & frame = view.frames.front();



        rows.push_back ({ .label = L"Segment",   .text = TextEncoding::NarrowToWide (std::format ("{} {}", frame.position.segment, frame.segmentName)) });
        rows.push_back ({ .label = L"Procedure", .text = std::to_wstring (frame.position.procedure) });
        rows.push_back ({ .label = L"Offset",    .text = std::to_wstring (frame.position.offset) });
    }

    return rows;
}
