#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/InterruptTimeline.h"
#include "Ui/Debugger/Panes/LogGrouper.h"





////////////////////////////////////////////////////////////////////////////////
//
//  InterruptLogGrouper
//
//  An interrupt's request, the CPU's part of it, and the end of the request as
//  one row, with the cycles between them, and how often the device requests one.
//
//  An IRQ is for each request that hasn't been serviced, and its row is under
//  the oldest of them.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class InterruptLogGrouper : public LogGrouper<IoEvent>
{
public:
    using SymbolFn = std::function<std::wstring (Word address)>;

    explicit InterruptLogGrouper (SymbolFn symbol) : m_symbol (std::move (symbol)) {}

    const InterruptTimeline  & GetTimeline () const { return m_timeline; }

    void  AddRowCells   (const Rows & rows, size_t index, Cells & out) const override;
    void  AddGroupCells (const Rows & rows, size_t first, Cells & out) const override;

    //  The number a row sorts by in a column of cycles or hertz, or none.
    std::optional<uint64_t>  GetSortNumber (size_t index, size_t column) const;

protected:
    void    Restart   () override { m_timeline.Clear(); }
    void    EndGroups (bool isUnknown) override { (void) isUnknown; m_timeline.Break(); }
    size_t  FindGroup (const Rows & rows, size_t index) override;

private:
    void  SetServiceCells (const InterruptService & service, Cells & out) const;
    void  SetRequestCells (const InterruptRequest & request, Cells & out) const;
    void  SetCycles       (std::optional<uint64_t> cycles, DxuiListView::Cell & out) const;

    std::wstring  GetLatencyTip (const InterruptRequest & request, const InterruptService & service) const;

    SymbolFn           m_symbol;
    InterruptTimeline  m_timeline;
};
