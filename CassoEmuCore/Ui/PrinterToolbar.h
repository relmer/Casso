#pragma once

#include "Pch.h"

#include "Devices/Printer/PrinterChromeModel.h"

class DxuiHwndSource;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar
//
//  The printer window's command strip: Print, Save and Copy, then Form feed
//  and Discard, each a DxuiCommand with a glyph, a short label and a tip. The
//  window forwards pointer input and keys to it. Whether an entry is enabled
//  comes from PrinterChromeModel for the state set through SetState, which is
//  also the tip of a disabled entry on hover.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterToolbar
{
public:
    using DispatchFn = std::function<void (PrinterCommandId id)>;

    static constexpr int  kBandDip = 42;

    // The strip is a child of `parent`; a click or Enter on an entry calls
    // `dispatch` with its command.
    void  Create (DxuiPanel          & parent,
                  IDxuiTextRenderer  * text,
                  DxuiHwndSource     * popupHost,
                  DispatchFn           dispatch);

    void  SetState (int rowsUsed, bool isPrinting);

    int   GetHeightPx (const DxuiDpiScaler & scaler) const;
    void  Layout      (const RECT & area, const DxuiDpiScaler & scaler);
    void  PaintUnder  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);
    bool  OnMouse     (const DxuiMouseEvent & ev);

    // The tip for the entry under a point, including the reason a disabled
    // entry is unavailable; empty over no entry.
    std::wstring  GetTip (POINT pointPx, RECT & outAnchorPx) const;

    // Keyboard focus: the entries by position, and whether each can take it.
    int   GetEntryCount   () const;
    bool  CanFocusEntry   (int index) const;
    void  SetFocusIndex   (int index);
    void  ActivateFocused ();

    // While an entry's popup is open it takes every key through HandleKey.
    bool  IsPopupOpen () const;
    bool  HandleKey   (WPARAM vk);

private:
    static constexpr int  kTightGroupGapDip = 8;
    static constexpr int  kCommandCount     = 5;

    static constexpr PrinterCommandId  kOrder[kCommandCount] =
    {
        PrinterCommandId::Print,
        PrinterCommandId::SaveAs,
        PrinterCommandId::Copy,
        PrinterCommandId::FormFeed,
        PrinterCommandId::Discard
    };

    bool                          IsEnabled   (PrinterCommandId id) const;
    std::shared_ptr<DxuiCommand>  MakeCommand (PrinterCommandId id, const wchar_t * glyph, DispatchFn dispatch);
    DxuiCommand &                 GetCommand  (PrinterCommandId id) const;

    DxuiToolbar                 * m_tools      = nullptr;
    std::shared_ptr<DxuiCommand>  m_commands[kCommandCount];
    RECT                          m_rowPx      = {};
    int                           m_rowsUsed   = 0;
    bool                          m_isPrinting = false;
};
