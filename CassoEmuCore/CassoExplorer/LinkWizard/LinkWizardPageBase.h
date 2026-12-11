#pragma once

#include "Pch.h"

class CassoLinkWizard;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkWizardPageBase
//
//  A page of the CassoLink wizard: rows of controls stacked down the page,
//  each at its height or, for text, the height its words wrap to, and a row
//  laid out beside the one before it when asked. The status line is a
//  progress bar with its text beside it.
//
////////////////////////////////////////////////////////////////////////////////

class LinkWizardPageBase : public DxuiWizardPage
{
public:
    LinkWizardPageBase (std::wstring title, CassoLinkWizard & wizard);
    ~LinkWizardPageBase() override = default;

    //  Each tick while the page is the current page.
    virtual void  Poll (int64_t nowMs) { UNREFERENCED_PARAMETER (nowMs); }

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;

    //  The status line as last set.
    std::wstring            GetStatusText  () const;
    DxuiProgressBar::State  GetStatusState () const;

    static constexpr int  kGapDip            = 8;
    static constexpr int  kRowHeightDip      = 30;
    static constexpr int  kIndentDip         = 22;
    static constexpr int  kBarWidthDip       = 200;
    static constexpr int  kBarInsetDip       = 11;
    static constexpr int  kButtonWidthDip    = 120;
    static constexpr int  kHeadingSizeDip    = 16;
    static constexpr int  kSectionSpaceDip   = 18;      // with kGapDip, about a line and a half of body text

    static constexpr const wchar_t *  kpszWaiting = L"Waiting for the Apple...";
    static constexpr const wchar_t *  kpszDone    = L"Done";
    static constexpr const wchar_t *  kpszFailed  = L"Failed: ";
    static constexpr const wchar_t *  kpszTryAgain = L"Try again";
    static constexpr const wchar_t *  kpszPortBusy = L"The connection couldn't be opened. Close any other program that uses the COM port, then choose Try again.";


protected:
    struct Row
    {
        IDxuiControl                                       * control   = nullptr;
        DxuiLabel                                          * text      = nullptr;   // wraps; its height is measured
        int                                                  heightDip = kRowHeightDip;
        int                                                  indentDip = 0;
        int                                                  widthDip  = 0;         // 0 for the rest of the page's width
        int                                                  insetDip  = 0;         // above and below the control
        int                                                  spaceDip  = 0;         // added below the row, past the gap
        bool                                                 isBeside  = false;     // right of the row before it
        std::function<int (int widthPx, const DxuiDpiScaler &)>  measure;           // the height in pixels, for a control that wraps
    };

    DxuiLabel   * AddHeading    (const std::wstring & text);
    DxuiLabel   * AddText       (const std::wstring & text, int indentDip = 0);
    DxuiButton  * AddButton     (const std::wstring & label, std::function<void()> onClick, int indentDip = 0, bool isBeside = false);
    DxuiButton  * AddLink       (const std::wstring & label, std::function<void()> onClick, int indentDip = 0, int widthDip = 0);
    void          AddRow        (const Row & row) { m_rows.push_back (row); }
    void          AddStatusLine ();

    //  The bar's state and the text beside it. Running shows the percentage
    //  when the text is empty.
    void  SetStatus (DxuiProgressBar::State state, const std::wstring & text, float progress = 0.0f);

    //  Lays the page out again in the rect it last had, after rows are shown,
    //  hidden, or changed.
    void  Relayout ();

    CassoLinkWizard  & m_wizard;


private:
    int  MeasureRowPx (const Row & row, int widthPx, const DxuiDpiScaler & scaler) const;

    std::vector<Row>    m_rows;
    DxuiLabel         * m_statusText   = nullptr;
    DxuiLabel         * m_statusDetail = nullptr;
    DxuiProgressBar   * m_statusBar    = nullptr;
    RECT                m_boundsPx   = {};
    DxuiDpiScaler       m_scaler;
    bool                m_hasLayout  = false;
};
