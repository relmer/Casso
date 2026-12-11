#pragma once

#include "Pch.h"
#include "Window/DxuiPagedWindow.h"
#include "Core/DxuiDpiScaler.h"


class DxuiButton;
class DxuiWizardPage;
class IDxuiTextRenderer;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiWizard
//
//  A paged window that walks through its pages in turn: a list of the steps
//  down the left, the current page to its right, and "< Back", "Next >" and
//  "Cancel" along the bottom. Next goes to the page the current page's
//  GetNextPage gives, and Back returns along the pages visited. On the last
//  page Next reads "Finish" and Cancel is hidden; Finish calls the page's
//  OnNext, then OnFinish, and closes with IDOK. Cancel, Escape and the close
//  box call OnCancel and close with IDCANCEL.
//
//  Subclasses override OnBuildPages to add DxuiWizardPage pages with
//  CreatePage<T>, and call SetSteps for the step list.
//
////////////////////////////////////////////////////////////////////////////////

class DxuiWizard : public DxuiPagedWindow
{
public:
    static constexpr int  kStepListWidthDip = 180;
    static constexpr int  kStepRowHeightDip = 32;
    static constexpr int  kStepBarWidthDip  = 3;
    static constexpr int  kStepTextPadDip   = 16;

    static constexpr wchar_t  kpszBack  [] = L"< Back";
    static constexpr wchar_t  kpszNext  [] = L"Next >";
    static constexpr wchar_t  kpszFinish[] = L"Finish";
    static constexpr wchar_t  kpszCancel[] = L"Cancel";

    DxuiWizard  () = default;
    ~DxuiWizard () override;

    void                               SetSteps   (std::vector<std::wstring> labels);
    const std::vector<std::wstring>  & GetSteps   () const { return m_steps; }
    void                               GoNext     ();
    void                               GoBack     ();
    bool                               CanGoBack  () const { return !m_history.empty(); }
    bool                               IsLastPage () const;
    const std::vector<int>           & GetHistory () const { return m_history; }

    //  The button state the current page gives, as the buttons show it.
    bool                  IsBackEnabled   () const { return m_backEnabled; }
    bool                  IsNextEnabled   () const { return m_nextEnabled; }
    bool                  IsCancelVisible () const { return m_cancelVisible; }
    const std::wstring  & GetNextText     () const { return m_nextText; }

    //  The step list column as last laid out, in pixels.
    RECT                  GetStepListPx   () const { return m_stepListPx; }

    //
    //  Pure layout helpers (exposed for tests). LayoutChrome splits boundsPx
    //  into the step list column, the page area and the button row's rects:
    //  Back and Next side by side, then the standard gap, then Cancel at the
    //  right edge. GetStepRowPx is one step's row in the step list.
    //
    static void  LayoutChrome (const RECT           & boundsPx,
                               const DxuiDpiScaler  & scaler,
                               RECT                 & outStepListPx,
                               RECT                 & outPageAreaPx,
                               RECT                 & outBackPx,
                               RECT                 & outNextPx,
                               RECT                 & outCancelPx);
    static RECT  GetStepRowPx (const RECT           & stepListPx,
                               const DxuiDpiScaler  & scaler,
                               int                    step);


protected:
    //  After the last page's OnNext returns true, before the wizard closes.
    virtual void  OnFinish () {}

    //  Cancel, Escape, or the close box, before the wizard closes.
    virtual void  OnCancel () {}

    void            OnCreate            () override;
    void            Layout              (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void            Paint               (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    void            OnDialogTick        () override;
    SIZE            GetChromeSizePx     (const DxuiDpiScaler & scaler) const override;
    IDxuiControl *  OnActivePageChanged (int index) override;
    void            OnPageRegistered    (DxuiPropertyPage * page) override;


private:
    DxuiWizardPage *  GetWizardPage     (int index) const;
    int               GetNextPageIndex  () const;
    void              ShowPage          (int index);
    void              RefreshButtons    ();
    void              PaintStepList     (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme);

    DxuiButton                 * m_back          = nullptr;
    DxuiButton                 * m_next          = nullptr;
    DxuiButton                 * m_cancel        = nullptr;
    std::vector<std::wstring>    m_steps;
    std::vector<int>             m_history;
    RECT                         m_stepListPx    = {};
    bool                         m_backEnabled   = false;
    bool                         m_nextEnabled   = true;
    bool                         m_cancelVisible = true;
    std::wstring                 m_nextText      = kpszNext;
};
