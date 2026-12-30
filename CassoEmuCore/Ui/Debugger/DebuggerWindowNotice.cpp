#include "Pch.h"

#include "Ui/Debugger/DebuggerWindow.h"
#include "Ui/Debugger/Cc65NoticeInfobar.h"
#include "Ui/Debugger/PascalNoticeInfobar.h"
#include "Ui/Debugger/TraceSavedInfobar.h"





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
        OnInfobarChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::ApplyPascalNotice
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::ApplyPascalNotice()
{
    const DebuggerViewSnapshot  * snapshot = m_latest.Get();



    if (snapshot != nullptr && m_pascalNotice->Apply (snapshot->pascalNotice))
    {
        OnInfobarChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebuggerWindow::OnInfobarChanged
//
//  An infobar appeared or went away, so everything under it moves. Keys that
//  were on one of its buttons go back to the command line.
//
////////////////////////////////////////////////////////////////////////////////

void DebuggerWindow::OnInfobarChanged()
{
    if ((!m_cc65Notice->IsShown()   && m_cc65Notice->OwnsControl   (GetFocused())) ||
        (!m_pascalNotice->IsShown() && m_pascalNotice->OwnsControl (GetFocused())) ||
        (!m_traceSaved->IsShown()   && m_traceSaved->OwnsControl   (GetFocused())))
    {
        FocusDefault();
    }

    LayoutWidgets();
    m_focusMgr.Rebuild();
    Invalidate();
}
