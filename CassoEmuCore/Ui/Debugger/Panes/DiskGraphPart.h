#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/DiskLanes.h"
#include "Ui/Debugger/Panes/LogGraphPart.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskGraphPart
//
//  The disk log's graph, with DiskLanes' lanes over the list and the hex view.
//
//  LogGraphPart's timeline is of I/O log rows, so each disk row has one here
//  with its position, its cycles, and its time.
//
//  UI thread only.
//
////////////////////////////////////////////////////////////////////////////////

class DiskGraphPart : public LogGraphPart
{
public:
    explicit DiskGraphPart (const DebuggerPaneParts & parts) : LogGraphPart (parts, IoLogKind::Device, L"Disk graph") {}

    //  The log's rows, which the lanes are built from.
    void  SetRows     (const DiskLanes::Rows & rows) { m_diskRows = &rows; }

    void  UpdateDisk  (std::optional<size_t> selected, uint64_t before, bool isAtBottom);

    //  The lanes for another log's graph.
    void  BuildLanes  (uint64_t before, uint64_t first, uint64_t last, std::vector<CommLane> & outLanes) { LogGraphPart::BuildLanes (m_timeline, before, first, last, outLanes); }

protected:
    void  AddLanes    (const Rows & rows, uint64_t before, uint64_t first, uint64_t last,
                       std::vector<CommLane> & outLanes, std::vector<bool> & outShown) override;

private:
    //  Any event of the device log: only the row's place on the timeline is used.
    static constexpr IoEventKind  kEntry = IoEventKind::ClockRead;

    static bool  IsSame (const DiskLogRow & row, const IoLogRow & entry) { return row.kind == entry.kind && row.position == entry.position && row.event.cycle == entry.event.cycle; }

    const DiskLanes::Rows  * m_diskRows = nullptr;
    Rows                     m_timeline;
};
