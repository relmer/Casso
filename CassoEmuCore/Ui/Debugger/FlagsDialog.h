#pragma once

#include "Debugger/DebugProcessor.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FlagsDialogPanel
//
//  One checkbox a flag, top to bottom, filling the dialog's content area.
//
////////////////////////////////////////////////////////////////////////////////

class FlagsDialogPanel : public DxuiPanel
{
public:
    void  Init   (std::span<DxuiCheckbox> boxes);
    void  Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;

    static constexpr int  kRowDip = 26;

private:
    std::span<DxuiCheckbox>  m_boxes;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FlagsDialog
//
//  Edits the 6502's P register, or the Z80's F, a flag at a time. P's bit 5,
//  which the 6502 doesn't use, doesn't change.
//
////////////////////////////////////////////////////////////////////////////////

class FlagsDialog : public DxuiDialogWindow
{
public:
    struct Flag
    {
        const wchar_t  * letter = nullptr;
        Byte             bit    = 0;
        const wchar_t  * name   = nullptr;
    };

    //  N V B D I Z C, or the Z80's S Z Y H X P/V N C, from bit 7 down, with the
    //  bit each is and what it means.
    static std::span<const Flag>  GetFlags (DebugProcessor processor = DebugProcessor::M6502);

    //  Each flag on its own line, "N  Negative  1", for a tooltip.
    static std::wstring  Describe (Byte p, DebugProcessor processor = DebugProcessor::M6502);

    //  Runs the dialog modally over `owner`. False when it was cancelled.
    static bool  Ask (HWND owner, const IDxuiTheme * theme, Byte p, Byte & outP, DebugProcessor processor = DebugProcessor::M6502);

protected:
    void  OnCreate() override;

private:
    static constexpr size_t  kMostFlags = 8;

    const IDxuiTheme                     * m_theme     = nullptr;
    DebugProcessor                         m_processor = DebugProcessor::M6502;
    Byte                                   m_p         = 0;
    bool                                   m_confirmed = false;
    std::array<DxuiCheckbox, kMostFlags>   m_boxes;
    FlagsDialogPanel                     * m_body      = nullptr;
};
