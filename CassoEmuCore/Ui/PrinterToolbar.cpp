#include "Pch.h"

#include "Ui/PrinterToolbar.h"

#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::Create
//
//  Print, Save and Copy are one group, and Form feed and Discard the next.
//  As the strip narrows, labels drop in the order Discard, Form feed, Copy,
//  Save, Print, so Print is the last entry to lose its label.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterToolbar::Create (DxuiPanel          & parent,
                             IDxuiTextRenderer  * text,
                             DxuiHwndSource     * popupHost,
                             DispatchFn           dispatch)
{
    std::vector<DxuiToolbar::Entry>  entries;
    DxuiToolbar::Entry               entry;
    int                              labelPriority = kCommandCount;



    m_commands[0] = MakeCommand (PrinterCommandId::Print,    s_kpszMdl2Print,  dispatch);
    m_commands[1] = MakeCommand (PrinterCommandId::SaveAs,   s_kpszMdl2Save,   dispatch);
    m_commands[2] = MakeCommand (PrinterCommandId::Copy,     s_kpszMdl2Copy,   dispatch);
    m_commands[3] = MakeCommand (PrinterCommandId::FormFeed, s_kpszMdl2Page,   dispatch);
    m_commands[4] = MakeCommand (PrinterCommandId::Discard,  s_kpszMdl2Delete, dispatch);

    for (PrinterCommandId id : kOrder)
    {
        bool  isFirstGroup = id == PrinterCommandId::Print || id == PrinterCommandId::SaveAs || id == PrinterCommandId::Copy;

        entry                = DxuiToolbar::Entry();
        entry.command        = m_commands[(int) id - 1];
        entry.kind           = DxuiToolbar::Kind::Command;
        entry.group          = isFirstGroup ? 0 : 1;
        entry.labelPriority  = labelPriority--;
        entries.push_back (entry);
    }

    m_tools = parent.CreateChild<DxuiToolbar>();

    m_tools->SetTextRenderer     (text);
    m_tools->SetPopupHost        (popupHost);
    m_tools->SetGroupSeparators  (true);
    m_tools->SetLabelCollapse    (true);
    m_tools->SetTightGroupGapDp  (kTightGroupGapDip);
    m_tools->SetBandDp           (kBandDip);
    m_tools->SetEntries          (std::move (entries));

    SetState (0, false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::MakeCommand
//
//  The enabled state and the tip are read from the model each time they are
//  requested, so the strip has no stale copy.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<DxuiCommand> PrinterToolbar::MakeCommand (PrinterCommandId id, const wchar_t * glyph, DispatchFn dispatch)
{
    std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();



    command->id         = (int) id;
    command->label      = PrinterChromeModel::GetCommandLabel (id);
    command->glyph      = glyph;
    command->dispatch   = [id, dispatch] () { dispatch (id); };
    command->isEnabled  = [this, id] () { return IsEnabled (id); };

    return command;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::IsEnabled
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterToolbar::IsEnabled (PrinterCommandId id) const
{
    return PrinterChromeModel::IsCommandEnabled (id, m_rowsUsed, m_isPrinting);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::GetCommand
//
////////////////////////////////////////////////////////////////////////////////

DxuiCommand & PrinterToolbar::GetCommand (PrinterCommandId id) const
{
    return *m_commands[(int) id - 1];
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::SetState
//
//  An enabled entry has the tip of its action. The strip's tip lookup skips
//  a disabled entry, so GetTip returns the reason it is disabled.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterToolbar::SetState (int rowsUsed, bool isPrinting)
{
    m_rowsUsed   = rowsUsed;
    m_isPrinting = isPrinting;

    for (PrinterCommandId id : kOrder)
    {
        GetCommand (id).tip = PrinterChromeModel::GetCommandTip (id, IsEnabled (id));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::GetHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int PrinterToolbar::GetHeightPx (const DxuiDpiScaler & scaler) const
{
    return scaler.ToPx (m_tools->GetBandDp());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::Layout
//
//  The strip spans the row. The entries that fit are placed from the left,
//  with labels dropped as the row narrows.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterToolbar::Layout (const RECT & area, const DxuiDpiScaler & scaler)
{
    m_rowPx = area;

    (void) m_tools->PlanForWidth (area.right - area.left, scaler);
    m_tools->Layout (area, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::PaintUnder
//
//  The row's surface, which the strip matches.
//
////////////////////////////////////////////////////////////////////////////////

void PrinterToolbar::PaintUnder (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    UNREFERENCED_PARAMETER (text);

    painter.FillRect ((float) m_rowPx.left, (float) m_rowPx.top,
                      (float) (m_rowPx.right - m_rowPx.left),
                      (float) (m_rowPx.bottom - m_rowPx.top),
                      theme.BackgroundElevated());

    m_tools->SetStripColors (theme.BackgroundElevated(), theme.Foreground());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::OnMouse
//
//  The strip takes its pointer input from its host.
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterToolbar::OnMouse (const DxuiMouseEvent & ev)
{
    bool  isLeft    = ev.button == DxuiMouseButton::Left;
    bool  isHandled = false;



    switch (ev.kind)
    {
        case DxuiMouseEventKind::Move:  isHandled = m_tools->OnToolbarMouseMove (ev.positionDip.x, ev.positionDip.y);            break;
        case DxuiMouseEventKind::Leave: m_tools->OnToolbarMouseLeave();                                                          break;
        case DxuiMouseEventKind::Down:  isHandled = isLeft && m_tools->OnToolbarLButtonDown (ev.positionDip.x, ev.positionDip.y); break;
        case DxuiMouseEventKind::Up:    isHandled = isLeft && m_tools->OnToolbarLButtonUp (ev.positionDip.x, ev.positionDip.y);   break;
        default:                                                                                                                  break;
    }

    return isHandled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::GetTip
//
////////////////////////////////////////////////////////////////////////////////

std::wstring PrinterToolbar::GetTip (POINT pointPx, RECT & outAnchorPx) const
{
    const wchar_t *  tool    = m_tools->GetTooltipAt (pointPx.x, pointPx.y, outAnchorPx);
    std::wstring     tip;
    RECT             entryRc = {};
    bool             hasRect = false;
    bool             isOver  = false;



    if (tool != nullptr)
    {
        tip = tool;
    }

    for (PrinterCommandId id : kOrder)
    {
        hasRect = m_tools->TryGetEntryRect ((int) id, entryRc);
        isOver  = hasRect && PtInRect (&entryRc, pointPx) != FALSE;

        if (tip.empty() && isOver && !IsEnabled (id))
        {
            tip          = PrinterChromeModel::GetCommandTip (id, false);
            outAnchorPx  = entryRc;
        }
    }

    return tip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::GetEntryCount
//
////////////////////////////////////////////////////////////////////////////////

int PrinterToolbar::GetEntryCount() const
{
    return m_tools->GetEntryCount();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::CanFocusEntry
//
//  A disabled entry is not a tab stop.
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterToolbar::CanFocusEntry (int index) const
{
    int   commandId = m_tools->GetEntryCommandId (index);
    bool  isShown   = m_tools->IsEntryShown (index);



    return commandId > 0 && isShown && IsEnabled ((PrinterCommandId) commandId);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::SetFocusIndex
//
////////////////////////////////////////////////////////////////////////////////

void PrinterToolbar::SetFocusIndex (int index)
{
    m_tools->SetFocusIndex (index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::ActivateFocused
//
////////////////////////////////////////////////////////////////////////////////

void PrinterToolbar::ActivateFocused()
{
    m_tools->ActivateFocused();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterToolbar::IsPopupOpen / HandleKey
//
////////////////////////////////////////////////////////////////////////////////

bool PrinterToolbar::IsPopupOpen() const
{
    return m_tools->OwnsKeyboard();
}


bool PrinterToolbar::HandleKey (WPARAM vk)
{
    return m_tools->HandleKey (vk);
}
