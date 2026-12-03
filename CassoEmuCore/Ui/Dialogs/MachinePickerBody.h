#pragma once

#include "Pch.h"

class MachinePickerModel;





////////////////////////////////////////////////////////////////////////////////
//
//  MachinePickerBody
//
//  The machine picker's content: a heading, a radio button per saved
//  machine with its warning in a second column, a rule, and the
//  temporary-copy checkbox. Lays out in physical pixels, and the dialog's
//  height fits it.
//
////////////////////////////////////////////////////////////////////////////////

class MachinePickerBody : public DxuiPanel, public IDxuiMeasuredContent
{
public:
    using ChangeFn = std::function<void()>;

    void  Init    (MachinePickerModel & model, const std::wstring & imageName, ChangeFn onChange);
    void  Refresh ();

    void  Layout             (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint              (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx) override;

private:
    static constexpr int    kPadDip         = 12;
    static constexpr int    kHeadingDip     = 28;
    static constexpr int    kLabelLineDip   = 26;
    static constexpr int    kRowGapDip      = 10;
    static constexpr int    kIconColumnDip  = 20;
    static constexpr int    kColumnGapDip   = 24;
    static constexpr int    kNameColumnDip  = 180;
    static constexpr int    kRuleGapDip     = 14;
    static constexpr int    kCheckDip       = 40;
    static constexpr float  kIconDip        = 12.0f;
    static constexpr float  kInfoDropDip    = 1.0f;
    static constexpr float  kWarningFontDip = 13.0f;
    static constexpr float  kWarningLineDip = 18.0f;

    //  Lays out the rows from `top` and returns the bottom of the last.
    int   LayOutRows (int left, int top, int widthPx, const DxuiDpiScaler & scaler);

    //  The text with no line break inside a model name, such as "Apple //e".
    static std::wstring  JoinModelNames (const std::wstring & text);

    MachinePickerModel         * m_model        = nullptr;   // non-owning
    ChangeFn                     m_onChange;
    DxuiDpiScaler                m_scaler;
    std::vector<std::wstring>    m_warnings;
    std::vector<bool>            m_isNote;                   // the row's text is an info note, not a warning
    std::vector<RECT>            m_warningRects;
    int                          m_nameColumnPx = 0;         // from the widest machine name, once measured

    DxuiLabel                    m_heading;
    DxuiRadioGroup               m_machines;
    DxuiCheckbox                 m_copy;
};
