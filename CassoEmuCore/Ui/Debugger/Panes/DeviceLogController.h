#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/EventLogControllers.h"

class DeviceLogPane;
class InterruptGraphPart;
class LogHexPart;





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController
//
//  The DOS, memory, interrupt or device log. Its bar has Find; its
//  columns' chevrons filter its rows. The DOS and device logs also have
//  a hex view of the bytes their selected rows read, wrote or printed, and the
//  memory and interrupt logs have a graph.
//
////////////////////////////////////////////////////////////////////////////////

class DeviceLogController : public EventLogController
{
public:
    DeviceLogController (const DebuggerPaneParts & parts, DebugLogKind kind);
    ~DeviceLogController() override;

    DeviceLogPane               & GetModel       () const { return *m_model; }

    void                          CreateControls () override;
    void                          Configure      () override;
    void                          AddToDock      (DxuiDockSite & dock) override;
    std::vector<IDxuiControl *>   GetControls    () const override;
    void                          ApplyLogDeltas (const DebugLogDeltas & deltas, bool isWindowVisible) override;

    //  Null in a log without a hex view.
    LogHexPart                  * GetHexPart     () const { return m_hex.get(); }

    void                          SetTextZoom         (float zoom) override;
    bool                          Tick                (int64_t nowMs) override;
    bool                          RouteContentMouse   (const DxuiMouseEvent & ev) override;
    void                          AddContentMenuItems (POINT clientPx, PaneMenuItems & items) override;
    void                          BuildLanes          (uint64_t first, uint64_t last, std::vector<CommLane> & outLanes) override;

protected:
    std::wstring       GetModelText     (bool isSelectedOnly) const override;
    std::string        GetOptionsText   () const override;
    void               SetOptionsText   (const std::string & text) override;
    int                GetMinimumDip    () const override;
    void               SetModelShown    (bool isShown) override;
    size_t             GetTextColumn    () const override;
    void               SetMenus         () override {}
    IEventLogFilter  * GetColumnFilters () const override;
    ILogCycles       * GetCycles        () const override;

private:
    static const wchar_t *  GetPaneId    (DebugLogKind kind);
    static const wchar_t *  GetPaneTitle (DebugLogKind kind);

    void                   OnHexChanged ();
    std::optional<size_t>  GetRowIndex  (int row) const;

    IPaneBars                       & m_paneBars;
    IPanePlaces                     & m_panePlaces;
    std::unique_ptr<DeviceLogPane>    m_model;
    std::unique_ptr<LogHexPart>       m_hex;
    InterruptGraphPart              * m_interruptGraph = nullptr;     // m_laneGraph, in the interrupt log
};
