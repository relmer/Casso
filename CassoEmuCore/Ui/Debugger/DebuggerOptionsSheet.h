#pragma once

#include "Pch.h"

#include "Ui/Debugger/DisassemblyOptions.h"
#include "Ui/Debugger/ReverseBudget.h"

class HistoryOptionsPage;
class DisassemblyOptionsPage;
class CDebuggingOptionsPage;
class WalkthroughOptionsPage;





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerOptions
//
//  What the debugger's Options sheet sets: reverse execution's settings and
//  the disassembly views' options.
//
////////////////////////////////////////////////////////////////////////////////

struct DebuggerOptions
{
    ReverseOptions      reverse;
    DisassemblyOptions  disassembly;
    bool                isCc65NoticeShown = true;
    bool                autoWalkthroughs  = true;
    bool                resetWalkthroughs = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerOptionsSheet
//
//  Tools > Options in the debugger: tabs, as Casso's Settings sheet has,
//  with a General page, a History page, a Disassembly page and a C
//  debugging page. OK returns both pages'
//  settings and the host applies them; Cancel and the close box change
//  nothing.
//
////////////////////////////////////////////////////////////////////////////////

class DebuggerOptionsSheet : public DxuiPropertySheet
{
public:
    //  Runs the sheet modally over `owner`; the new options when OK.
    //  history is the recording's current status, for the History page's
    //  estimate.
    static std::optional<DebuggerOptions>  Ask (HWND owner, const IDxuiTheme * theme, const DebuggerOptions & current, const HistoryStatus & history);

    //  Builds the pages without a window, for tests.
    void  BuildForTest (const DebuggerOptions & current, const ReverseBudgetRange & range, const HistoryStatus & history = {});

    HistoryOptionsPage      * GetHistoryPage     () const { return m_history;     }
    DisassemblyOptionsPage  * GetDisassemblyPage () const { return m_disassembly; }
    CDebuggingOptionsPage   * GetCDebuggingPage  () const { return m_cDebugging;  }
    WalkthroughOptionsPage  * GetGeneralPage     () const { return m_general;     }
    DebuggerOptions           GetOptions         () const;

protected:
    void     OnBuildPages () override;
    HRESULT  OnOk         () override;

private:
    static constexpr int  kSheetWidthDip     = 560;
    static constexpr int  kSheetHeightDip    = 420;
    static constexpr int  kSheetMinHeightDip = 300;

    DebuggerOptions                 m_current;
    ReverseBudgetRange              m_range;
    HistoryStatus                   m_historyStatus;
    std::optional<DebuggerOptions>  m_chosen;
    HistoryOptionsPage            * m_history     = nullptr;
    DisassemblyOptionsPage        * m_disassembly = nullptr;
    CDebuggingOptionsPage         * m_cDebugging  = nullptr;
    WalkthroughOptionsPage        * m_general     = nullptr;
};
