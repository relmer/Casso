#pragma once

#include "Pch.h"

#include "Ui/Settings/DiskPortPage.h"
#include "Ui/Settings/SerialAttachmentView.h"
#include "Ui/Settings/SettingsDetailGroup.h"
#include "Ui/Settings/SettingsRowPanel.h"
#include "Ui/Settings/SettingsTextRow.h"

class DxuiHwndSource;
class IHostSerialPorts;
class SettingsPanelState;





////////////////////////////////////////////////////////////////////////////////
//
//  PortsPage
//
//  Machine configuration > Ports, on a //c or an Apple ///: the machine's
//  connectors down the left, each with the device on it as text, and the
//  selected connector's device and options in the panel at the right. Port 1
//  is the printer port and port 2 the modem port; both take the same devices.
//  An Apple /// has two rows, its serial port and its disk port. The disk
//  port's row has the drives on the port, and its panel the chain editor, or
//  the number of drives on an Apple ///. Tab goes through the connectors in
//  order, and through the selected one's options right after it. Up and Down
//  move from one connector to the next. Present only while the staged machine
//  has the ports. Edits are staged in SettingsPanelState.
//  A serial device is connected when OK is pressed, without a restart; a
//  change of drives on the port takes a restart.
//
////////////////////////////////////////////////////////////////////////////////

class PortsPage : public DxuiPropertyPage
{
public:
    explicit PortsPage (std::wstring title = L"Ports");

    static constexpr int  kPort1Row       = 0;
    static constexpr int  kPort2Row       = 1;
    static constexpr int  kDiskRow        = 2;
    static constexpr int  kSerialRowCount = 2;
    static constexpr int  kRowCount       = 3;

    void  SetState       (SettingsPanelState * state);
    void  SetPopupHost   (DxuiHwndSource * host);
    void  SetSerialPorts (IHostSerialPorts * ports);
    void  SetAdapters    (const SerialAttachmentView::AdaptersFn & fn);
    void  SetOnBrowse    (SerialAttachmentView::BrowseFn fn);

    // Called when the set of visible controls changes, which changes the tab order.
    void  SetOnLayoutChanged (std::function<void()> fn) { m_onLayoutChanged = std::move (fn); }

    // Called to move the keyboard focus to a control on the page.
    void  SetOnFocusRequest  (std::function<void (IDxuiControl *)> fn) { m_onFocusRequest = std::move (fn); }

    void  Layout  (const RECT & rect, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;
    void  Rebuild ();

    void  SelectRow      (int row);
    void  FocusRow       (int row);
    int   GetSelectedRow () const { return m_selectedRow; }

    // Whether a port's options have an error, so they aren't staged, and a
    // move of the focus to the control to correct.
    bool  HasError       () const { return m_port1.IsErrorShown() || m_port2.IsErrorShown(); }
    void  FocusError     ();

    SerialAttachmentView  & GetPort      (SerialPortId port) { return GetView (GetPortRow (port)); }
    DiskPortPage          & GetDiskPort  ()                  { return m_diskPort; }
    SettingsTextRow       & GetRowValue  (int row)           { return m_rowValues[(size_t) row]; }
    const std::wstring    & GetRowLabel  (int row) const     { return m_rowLabels[(size_t) row].GetText(); }
    const RECT            & GetPanelRect () const           { return m_panelRect; }

    // Whether a row's options are the ones in the panel.
    bool  IsRowDetailVisible (int row) const { return (row == kDiskRow) ? m_diskPort.IsVisible() : m_portPanels[(size_t) row].IsVisible(); }

private:
    static int           GetPortRow       (SerialPortId port) { return (port == SerialPortId::Port2) ? kPort2Row : kPort1Row; }
    int                  GetShownRowCount () const { return m_hasOnePort ? kRowCount - 1 : kRowCount; }

    // A row's place in the list, and the row at a place. With one serial port
    // the disk port's row is right after it, and port 2's row is hidden.
    bool                 IsRowShown       (int row) const   { return !m_hasOnePort || row != kPort2Row; }
    int                  GetRowIndex      (int row) const   { return (m_hasOnePort && row == kDiskRow) ? kPort2Row : row; }
    int                  GetRowAt         (int index) const { return (m_hasOnePort && index == kPort2Row) ? kDiskRow : index; }
    int                  GetShownRow      (int row) const;
    static SerialPortId  GetRowPort       (int row)           { return (row == kPort2Row) ? SerialPortId::Port2 : SerialPortId::Port1; }

    SerialAttachmentView  & GetView (int row) { return (row == kPort2Row) ? m_port2 : m_port1; }

    void  OnChanged              (int row, const SerialAttachmentChoice & choice);
    void  OnViewLayoutChanged    ();
    void  OnDiskPortChanged      ();
    void  Relayout               ();
    void  MeasureColumns         ();
    int   GetDetailLabelColumnPx () const;
    int   GetNoteHeightPx        (const std::wstring & note, int widthPx) const;

    SettingsPanelState                    * m_state       = nullptr;
    std::function<void()>                   m_onLayoutChanged;
    std::function<void (IDxuiControl *)>    m_onFocusRequest;
    SettingsRowPanel                        m_rows;
    std::array<DxuiLabel,       kRowCount>  m_rowLabels;
    std::array<SettingsTextRow, kRowCount>  m_rowValues;
    SerialAttachmentView                    m_port1       { SerialAttachmentView::Kind::BuiltInPort, L"Device:" };
    SerialAttachmentView                    m_port2       { SerialAttachmentView::Kind::BuiltInPort, L"Device:" };

    // Each row's options, of which only the selected row's are visible.
    std::array<DxuiPanel, kSerialRowCount>  m_portPanels;
    DiskPortPage                            m_diskPort;

    // Last, so it is destroyed before the controls it lists.
    SettingsDetailGroup                     m_detailGroup;

    int                                     m_selectedRow = kPort1Row;
    bool                                    m_hasOnePort  = false;       // the Apple ///: no port 2
    bool                                    m_hasLayout   = false;
    RECT                                    m_baseRect    = {};
    RECT                                    m_panelRect   = {};
    DxuiDpiScaler                           m_scaler;
};
