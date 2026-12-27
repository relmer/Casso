#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/EventLogPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogPane
//
//  The drive, DOS, memory, interrupt or device log's rows: the cycle, the
//  address of the access or call, the slot, the device it came from, and what
//  happened, as DeviceEventText has them. A column that a log's entries never
//  have a value for is hidden in it.
//
////////////////////////////////////////////////////////////////////////////////

class DeviceLogPane : public EventLogPane<IoEvent>
{
public:
    enum Column : size_t
    {
        kTime,
        kCycle,
        kAddress,
        kSlot,
        kSource,
        kEvent,
        kColumnCount,
    };

    DeviceLogPane (DxuiListView * list, RequestFn request, IoLogKind kind) :
        EventLogPane (list, std::move (request)),
        m_kind       (kind)
    {
    }

    //  The columns as text for the preferences, and back.
    std::string  GetOptionsText () const;
    void         SetOptionsText (const std::string & text);

protected:
    ColumnSpecs              GetColumnSpecs () const override;
    bool                     Matches        (const Row & row, size_t index) const override { (void) row; (void) index; return true; }
    IEventLogFilter::Kind    GetFilterKind  (size_t column) const override { return (column == kSlot || column == kSource) ? IEventLogFilter::Kind::Values : (column == kAddress) ? IEventLogFilter::Kind::Compare : EventLogPane::GetFilterKind (column); }
    void                     MakeCells      (const Row & row, Cells & out) const override;
    size_t                   GetLabelColumn () const override { return kSource; }
    size_t                   GetTextColumn  () const override { return kEvent; }

private:
    IoLogKind  m_kind = IoLogKind::Drive;
};
