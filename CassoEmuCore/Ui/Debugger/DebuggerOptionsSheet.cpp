#include "Pch.h"

#include "Ui/Debugger/DebuggerOptionsSheet.h"
#include "Ui/Debugger/CDebuggingOptionsPage.h"
#include "Ui/Debugger/DisassemblyOptionsPage.h"
#include "Ui/Debugger/HistoryOptionsPage.h"
#include "Ui/Debugger/WalkthroughOptionsPage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerOptionsSheet::OnBuildPages
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerOptionsSheet::OnBuildPages()
{
    m_general     = CreatePage<WalkthroughOptionsPage> (L"General");
    m_history     = CreatePage<HistoryOptionsPage>     (L"History");
    m_disassembly = CreatePage<DisassemblyOptionsPage> (L"Disassembly");
    m_cDebugging  = CreatePage<CDebuggingOptionsPage>  (L"C debugging");

    m_history->SetOptions     (m_current.reverse, m_range, m_historyStatus);
    m_disassembly->SetOptions (m_current.disassembly);

    m_cDebugging->SetNoticeShown (m_current.isCc65NoticeShown);
    m_general->SetAutoWalkthroughs (m_current.autoWalkthroughs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerOptionsSheet::BuildForTest
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerOptionsSheet::BuildForTest (const DebuggerOptions & current, const ReverseBudgetRange & range, const HistoryStatus & history)
{
    m_current       = current;
    m_range         = range;
    m_historyStatus = history;

    OnBuildPages();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerOptionsSheet::GetOptions
//
////////////////////////////////////////////////////////////////////////////////

DebuggerOptions DebuggerOptionsSheet::GetOptions() const
{
    DebuggerOptions  options = m_current;



    if (m_history != nullptr)
    {
        options.reverse = m_history->GetOptions();
    }

    if (m_disassembly != nullptr)
    {
        options.disassembly = m_disassembly->GetOptions();
    }

    if (m_cDebugging != nullptr)
    {
        options.isCc65NoticeShown = m_cDebugging->IsNoticeShown();
    }

    if (m_general != nullptr)
    {
        options.autoWalkthroughs  = m_general->IsAutoWalkthroughs();
        options.resetWalkthroughs = m_general->IsResetChosen();
    }

    return options;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerOptionsSheet::OnOk
//
//  Every page's settings are valid by construction, so OK only collects
//  them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DebuggerOptionsSheet::OnOk()
{
    m_chosen = GetOptions();

    return S_OK;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerOptionsSheet::Ask
//
//  The memory available is read as the sheet opens, which sets the History
//  slider's range.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebuggerOptions> DebuggerOptionsSheet::Ask (HWND owner, const IDxuiTheme * theme, const DebuggerOptions & current, const HistoryStatus & history)
{
    HRESULT                   hr     = S_OK;
    DebuggerOptionsSheet      sheet;
    DxuiWindow::CreateParams  params;



    sheet.m_current       = current;
    sheet.m_range         = ReverseBudget::GetRange (ReverseBudget::GetAvailableBytes());
    sheet.m_historyStatus = history;

    sheet.SetApplyVisible   (false);
    sheet.SetDesignWidthDip (kSheetWidthDip);

    params.title                    = L"Options";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { kSheetWidthDip, kSheetHeightDip };
    params.minSizeDip               = { kSheetWidthDip, kSheetMinHeightDip };
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = sheet.Create (params);
    CHR (hr);

    //  As large as the tallest and widest page, within the work area of the
    //  monitor it opens on; a page scrolls only when that is too small.
    sheet.GetSizer().ResizeToMaxSize (DxuiWindow::MaxSizeMode::Fit);
    sheet.SetTheme (theme);
    sheet.ShowModalDialog (IDOK);

Error:
    return sheet.m_chosen;
}





