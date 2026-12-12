#include "Pch.h"

#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/Cc65NoticeInfobar.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplyCc65Notice
//
//  The loaded debug file as the latest snapshot has it. A host with no
//  preferences has no infobar.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplyCc65Notice()
{
    const DebuggerViewSnapshot  * snapshot    = m_latest.Get();
    ICc65NoticePrefs            * prefs       = (m_host != nullptr) ? m_host->GetCc65NoticePrefs() : nullptr;
    bool                          hasSource   = snapshot != nullptr && snapshot->source.has_value();
    bool                          isChanged   = false;



    if (snapshot == nullptr)
    {
        return;
    }

    isChanged = m_cc65Notice->Apply (prefs,
                                     hasSource ? snapshot->source->debugFilePath : std::wstring(),
                                     hasSource && snapshot->source->hasCSymbols);

    if (isChanged)
    {
        OnCc65NoticeChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OnCc65NoticeChanged
//
//  The infobar appeared or went away, so everything under it moves. Keys that
//  were on one of its buttons go back to the command line.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OnCc65NoticeChanged()
{
    if (!m_cc65Notice->IsShown() && m_cc65Notice->OwnsControl (GetFocused()))
    {
        FocusDefault();
    }

    LayoutWidgets();
    m_focusMgr.Rebuild();
    Invalidate();
}
