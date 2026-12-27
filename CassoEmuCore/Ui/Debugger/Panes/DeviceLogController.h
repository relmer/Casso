#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/EventLogControllers.h"

class DeviceLogPane;





////////////////////////////////////////////////////////////////////////////////
//
//  DeviceLogController
//
//  The drive, DOS, memory, interrupt or device log. Its bar has Find; its
//  columns' chevrons filter its rows.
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

protected:
    std::wstring       GetModelText     (bool isSelectedOnly) const override;
    std::string        GetOptionsText   () const override;
    void               SetOptionsText   (const std::string & text) override;
    void               SetModelShown    (bool isShown) override;
    size_t             GetTextColumn    () const override;
    void               SetMenus         () override {}
    IEventLogFilter  * GetColumnFilters () const override;

private:
    static const wchar_t *  GetPaneId    (DebugLogKind kind);
    static const wchar_t *  GetPaneTitle (DebugLogKind kind);

    IPaneBars                       & m_paneBars;
    IPanePlaces                     & m_panePlaces;
    std::unique_ptr<DeviceLogPane>    m_model;
};
