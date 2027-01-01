#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/LinkBootstrapChoices.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCommandBox
//
//  A command to type on the Apple, in the monospace face on a filled,
//  outlined box.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkCommandBox : public DxuiPanel
{
public:
    CassoLinkCommandBox();

    void                  SetCommand (const std::wstring & command) { m_text.SetText (command); }
    const std::wstring  & GetCommand () const { return m_text.GetText(); }

    //  The box's height for the command wrapped at `widthPx`.
    int   MeasureHeightPx (int widthPx, const DxuiDpiScaler & scaler) const;

    void  Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    static constexpr int    kPadXDip   = 10;
    static constexpr int    kPadYDip   = 6;
    static constexpr float  kRadiusDip = 4.0f;

    DxuiLabel      m_text;
    DxuiDpiScaler  m_scaler;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapPanel
//
//  The three questions, each a label to the left of its dropdown, over the
//  numbered steps, each with its command box under it.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkBootstrapPanel : public DxuiPanel, public IDxuiMeasuredContent
{
public:
    static constexpr size_t  kMaxSteps = 4;

    struct Parts
    {
        DxuiLabel            * connectedLabel   = nullptr;
        DxuiComboBox         * connected        = nullptr;
        DxuiLabel            * detailLabel      = nullptr;
        DxuiComboBox         * detail           = nullptr;
        DxuiLabel            * osLabel          = nullptr;
        DxuiComboBox         * os               = nullptr;
        DxuiLabel            * steps[kMaxSteps] = {};
        CassoLinkCommandBox  * boxes[kMaxSteps] = {};
    };

    void  Init (const Parts & parts);

    void  Layout             (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    bool  OnMouse            (const DxuiMouseEvent & ev) override;
    bool  TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx) override;

    int   GetRequiredHeightPx (int widthPx) { return Arrange (RECT { 0, 0, widthPx, 0 }, m_scaler, false); }

private:
    static constexpr int  kSectionGapDip = 14;
    static constexpr int  kBoxGapDip     = 4;

    static int  GetLabelHeightPx (const DxuiLabel & label, int widthPx, const DxuiDpiScaler & scaler);

    int  Arrange (const RECT & bounds, const DxuiDpiScaler & scaler, bool place);

    Parts          m_parts;
    DxuiDpiScaler  m_scaler;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkBootstrapDialog
//
//  Bootstrap the computer: how the Apple is connected, a Super Serial Card's
//  slot or the //c serial port, and on //c port 1 the operating system
//  booted. Only the steps for those choices are shown. A cassette link
//  offers the cassette input alone. Bootstrap ends the dialog with the
//  choices.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkBootstrapDialog : public DxuiDialogWindow
{
public:
    //  False when canceled or the dialog could not open; otherwise
    //  `ioChoices` has the choices made.
    static bool  Ask (HWND owner, const IDxuiTheme * theme, const LinkBootstrapSteps::Cassette & cassette, LinkBootstrapChoices & ioChoices);

protected:
    void  OnCreate      () override;
    void  OnDialogTick  () override;

private:
    void  ChooseConnected (int index);
    void  ChooseDetail    (int index);
    void  ShowChoices     ();
    void  FitToContent    ();

    std::vector<LinkBootstrapChoices::Port>  GetPorts () const;

    LinkBootstrapSteps::Cassette  m_cassette;
    LinkBootstrapChoices          m_choices;
    bool                          m_confirmed = false;
    bool                          m_fitted    = false;
    DxuiLabel                     m_connectedLabel;
    DxuiComboBox                  m_connected;
    DxuiLabel                     m_detailLabel;
    DxuiComboBox                  m_detail;
    DxuiLabel                     m_osLabel;
    DxuiComboBox                  m_os;
    DxuiLabel                     m_steps[CassoLinkBootstrapPanel::kMaxSteps];
    CassoLinkCommandBox           m_boxes[CassoLinkBootstrapPanel::kMaxSteps];
    CassoLinkBootstrapPanel     * m_body      = nullptr;
};
