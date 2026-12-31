#include "Pch.h"
#include "Theme/DxuiColor.h"
#include "Core/DxuiUnicodeSymbols.h"
#include "Theme/DxuiTheme.h"

#include "DxuiToolbar.h"
#include "DxuiToolbarLabelPlan.h"
#include "DxuiMenuBar.h"
#include "Window/DxuiHwndSource.h"
#include "Render/DxuiShadow.h"
#include "Widgets/DxuiShimmer.h"




// An in-window menu is kept inside the host client rect. Until a host says
// what that is, nothing constrains it.
static constexpr LONG s_kUnboundedClientPx = 1L << 28;





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::DxuiToolbar
//
////////////////////////////////////////////////////////////////////////////////

DxuiToolbar::DxuiToolbar()
{
    m_focusable         = false;
    m_hostClient.left   = -s_kUnboundedClientPx;
    m_hostClient.top    = -s_kUnboundedClientPx;
    m_hostClient.right  =  s_kUnboundedClientPx;
    m_hostClient.bottom =  s_kUnboundedClientPx;

    RefreshMetrics();
    WireDropDown();
    EnableSeeMore (s_kpszMdl2More, L"See more");
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::~DxuiToolbar
//
////////////////////////////////////////////////////////////////////////////////

DxuiToolbar::~DxuiToolbar()
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::SetEntries
//
//  Replaces the table and resets every runtime state, since the old rects
//  and hover flags belong to entries that no longer exist. A menu or flyout
//  open on the old table comes down with it.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::SetEntries (std::vector<Entry> entries)
{
    m_dropdown.Hide();
    CloseFlyout();
    m_focusIndex = -1;

    m_slots.clear();
    m_slots.reserve (entries.size());

    for (Entry & e : entries)
    {
        Slot  slot;

        //  The See more button closes the leading entries, before the first
        //  trailing one.
        if (m_seeMore != nullptr && e.trailing && (m_slots.empty() || !m_slots.back().entry.trailing))
        {
            Slot  more;

            more.entry.command    = m_seeMore;
            more.entry.group      = kSeeMoreId;
            more.entry.iconOnly   = true;
            more.entry.vectorIcon = m_seeMoreIcon;
            m_slots.push_back (std::move (more));
        }

        slot.entry = std::move (e);
        m_slots.push_back (std::move (slot));
    }

    if (m_seeMore != nullptr && (m_slots.empty() || !m_slots.back().entry.trailing))
    {
        Slot  more;

        more.entry.command    = m_seeMore;
        more.entry.group      = kSeeMoreId;
        more.entry.iconOnly   = true;
        more.entry.vectorIcon = m_seeMoreIcon;
        m_slots.push_back (std::move (more));
    }

    m_tight = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::EnableSeeMore
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::EnableSeeMore (const wchar_t * glyph, const wchar_t * tip, const DxuiVectorIcon * icon)
{
    std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();



    command->id       = kSeeMoreId;
    command->label    = L"See more";
    command->glyph    = glyph;
    command->tip      = tip;
    command->dispatch = [this]() { OpenSeeMore(); };

    m_seeMore     = std::move (command);
    m_seeMoreIcon = icon;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::IsInSeeMore
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::IsInSeeMore (int commandId) const
{
    const Slot *  slot = FindSlot (commandId);



    return slot != nullptr && slot->hidden;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::PlanSeeMore
//
//  Everything the menu always holds goes there first. Then, while the strip
//  is too wide with every label showing, the rightmost leading entry still
//  on the strip joins them, and the button appears. Once no leading entry
//  is left, the trailing ones follow, rightmost first, so a window too
//  narrow for them does not cut them off at its edge.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::PlanSeeMore (int clientWidthPx)
{
    Slot *  moreSlot = nullptr;
    bool    any      = false;



    for (Slot & slot : m_slots)
    {
        bool  isMore = slot.entry.command != nullptr && slot.entry.command->id == kSeeMoreId;

        if (isMore)
        {
            moreSlot = &slot;
            continue;
        }

        slot.hidden   = slot.entry.seeMoreOnly;
        slot.shrinkPx = 0;
        any           = any || slot.hidden;
    }

    if (moreSlot == nullptr)
    {
        ShrinkCustomEntries (clientWidthPx);
        return;
    }

    moreSlot->hidden = !any;
    m_overflowed     = false;

    while (GetTotalWidthPx() > clientWidthPx)
    {
        Slot *  victim = nullptr;

        for (Slot & slot : m_slots)
        {
            bool  isCandidate = !slot.hidden && !slot.entry.trailing && !slot.entry.pinned && &slot != moreSlot && slot.entry.custom == nullptr;

            if (isCandidate && (victim == nullptr || slot.entry.overflowPriority <= victim->entry.overflowPriority))
            {
                victim = &slot;
            }
        }

        for (Slot & slot : m_slots)
        {
            if (victim == nullptr || victim->entry.trailing)
            {
                if (!slot.hidden && slot.entry.trailing && !slot.entry.pinned && slot.entry.custom == nullptr)
                {
                    victim = &slot;
                }
            }
        }

        if (victim == nullptr)
        {
            break;
        }

        victim->hidden   = true;
        moreSlot->hidden = false;
        m_overflowed     = true;
    }

    ShrinkCustomEntries (clientWidthPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::ShrinkCustomEntries
//
//  The strip's overrun after every movable entry is in See more comes out
//  of the custom entries, in proportion to how far each can shrink.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::ShrinkCustomEntries (int clientWidthPx)
{
    int  over = GetTotalWidthPx() - clientWidthPx;
    int  room = 0;



    if (over <= 0)
    {
        return;
    }

    for (const Slot & slot : m_slots)
    {
        if (!slot.hidden && slot.entry.custom != nullptr)
        {
            room += GetCustomRoomPx (slot);
        }
    }

    if (room <= 0)
    {
        return;
    }

    for (Slot & slot : m_slots)
    {
        if (!slot.hidden && slot.entry.custom != nullptr)
        {
            int  share = GetCustomRoomPx (slot);

            slot.shrinkPx = (std::min) (share, (over * share + room - 1) / room);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::GetCustomRoomPx
//
////////////////////////////////////////////////////////////////////////////////

int DxuiToolbar::GetCustomRoomPx (const Slot & slot) const
{
    return (std::max) (0, slot.entry.custom->GetWidthPx    (true, m_scaler, m_textRenderer)
                        - slot.entry.custom->GetMinWidthPx (true, m_scaler, m_textRenderer));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::SetStripColors
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::SetStripColors (uint32_t stripArgb, uint32_t textArgb)
{
    m_stripColorsSet = true;
    m_stripOverride  = stripArgb;
    m_textOverride   = textArgb;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::SetPopupHost
//
//  A live popup is released before the host is repointed, as the menu bar
//  does.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::SetPopupHost (DxuiHwndSource * host)
{
    if (host != m_dropdown.GetPopupHost())
    {
        m_dropdown.Hide();
    }

    m_dropdown.SetPopupHost (host);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::WireDropDown
//
//  The one menu serves every drop-down entry; which picker is open decides
//  where the three callbacks route.
//
//  The menu hides BEFORE it reports a pick, and says on the way out whether
//  a pick is what closed it. That is what lets the settle be unconditional:
//  on a dismissal it puts the row the menu opened on back, and on a pick it
//  stands aside for the commit that is about to arrive.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::WireDropDown()
{
    m_dropdown.SetOnHighlightChange ([this] (int index)
    {
        auto  it = m_pickers.find (m_openPicker);

        if (it != m_pickers.end())
        {
            it->second.previewed = true;

            if (it->second.preview)
            {
                it->second.preview (index);
            }
        }
    });

    m_dropdown.SetOnSelect ([this] (int index)
    {
        auto  it = m_pickers.find (m_openPicker);

        if (it != m_pickers.end())
        {
            it->second.previewed = false;

            if (it->second.commit)
            {
                it->second.commit (index);
            }
        }

        m_openPicker = -1;
    });

    m_dropdown.SetOnClosed ([this] (bool committed)
    {
        auto  it = m_pickers.find (m_openPicker);

        if (it != m_pickers.end())
        {
            if (!committed && it->second.previewed && it->second.openedOn >= 0 && it->second.preview)
            {
                it->second.preview (it->second.openedOn);
            }

            it->second.previewed = false;
        }

        if (!committed)
        {
            m_openPicker = -1;
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::SetDropDownItems / SetDropDownSinks
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::SetDropDownItems (int commandId, std::vector<DxuiPopupMenuItem> items)
{
    m_pickers[commandId].items = std::move (items);
}


void DxuiToolbar::SetDropDownSinks (int commandId, ChoiceFn preview, ChoiceFn commit)
{
    m_pickers[commandId].preview = std::move (preview);
    m_pickers[commandId].commit  = std::move (commit);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::SetOverflowPriority
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::SetOverflowPriority (int commandId, int priority)
{
    bool  isChanged = false;



    for (Slot & slot : m_slots)
    {
        bool  isMatch = slot.entry.command != nullptr && slot.entry.command->id == commandId;

        if (isMatch && slot.entry.overflowPriority != priority)
        {
            slot.entry.overflowPriority = priority;
            isChanged                   = true;
        }
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::SetLabelPriority
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::SetLabelPriority (int commandId, int priority)
{
    bool  isChanged = false;



    for (Slot & slot : m_slots)
    {
        bool  isMatch = slot.entry.command != nullptr && slot.entry.command->id == commandId;

        if (isMatch && slot.entry.labelPriority != priority)
        {
            slot.entry.labelPriority = priority;
            isChanged                = true;
        }
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::SetFlyoutControl
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::SetFlyoutControl (int commandId, IDxuiControl * control, SIZE panelDp)
{
    CloseFlyout();

    m_flyoutId      = commandId;
    m_flyoutControl = control;
    m_flyoutPanelDp = panelDp;

    LayoutFlyout();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::OpenFlyout / CloseFlyout
//
//  A flyout opened by keyboard gives its hosted control focus, so the keys
//  that follow reach it, and only Escape or a collapse closes it; the
//  pointer wandering off cannot. Closing takes the focus back.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::OpenFlyout (bool byKeyboard)
{
    if (m_flyoutControl == nullptr)
    {
        return;
    }

    m_flyoutOpen = true;

    if (byKeyboard && !m_flyoutKeyboard)
    {
        m_flyoutKeyboard = true;
        m_flyoutControl->OnFocusChanged (true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::CloseFlyout
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::CloseFlyout()
{
    if (m_flyoutKeyboard && m_flyoutControl != nullptr)
    {
        m_flyoutControl->OnFocusChanged (false);
    }

    m_flyoutOpen     = false;
    m_flyoutKeyboard = false;
    m_flyoutPressed  = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::SetFocusIndex / ActivateFocused / OwnsKeyboard
//
//  Focus moving off an entry closes a flyout it opened by keyboard, since
//  the panel's keys belong to that entry.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::SetFocusIndex (int index)
{
    if (index < 0 || index >= (int) m_slots.size())
    {
        index = -1;
    }

    if (index != m_focusIndex && m_flyoutKeyboard)
    {
        CloseFlyout();
    }

    m_focusIndex = index;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::ActivateFocused
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::ActivateFocused()
{
    Slot *                              slot = (m_focusIndex >= 0 && m_focusIndex < (int) m_slots.size()) ? &m_slots[(size_t) m_focusIndex] : nullptr;
    std::shared_ptr<const DxuiCommand>  cmd;



    // The slot is tested on its own, ahead of the command it carries. A
    // command reached through the slot is proof enough for a reader that the
    // slot exists, but not for the analyzer, which reads the switch below as
    // a dereference of a pointer that was allowed to be null.
    if (slot == nullptr)
    {
        return;
    }

    cmd = slot->entry.command;

    if (cmd == nullptr || !cmd->IsEnabled())
    {
        return;
    }

    switch (slot->entry.kind)
    {
    case Kind::DropDown:
        OpenDropDown (cmd->id);
        break;

    case Kind::Flyout:
        if (cmd->id == m_flyoutId && m_flyoutControl != nullptr)
        {
            OpenFlyout (true);
        }
        else if (cmd->dispatch)
        {
            cmd->dispatch();
        }

        break;

    case Kind::Command:
    case Kind::Toggle:
        if (cmd->dispatch) { cmd->dispatch(); }
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::OwnsKeyboard
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::OwnsKeyboard() const
{
    return m_dropdown.IsVisible() || (m_flyoutOpen && m_flyoutKeyboard);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::IsFlyoutOpen
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::IsFlyoutOpen (int commandId) const
{
    return m_flyoutOpen && commandId == m_flyoutId;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::IsPointOnFlyout
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::IsPointOnFlyout (int x, int y) const
{
    return m_flyoutPressed || (m_flyoutOpen && IsPointInRect (m_flyoutRc, x, y));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::OnToolbarWheel
//
//  Forwards the wheel over an open flyout to the hosted control. Returns true
//  even when the control ignores it, so the host does not scroll or zoom what
//  the panel covers.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::OnToolbarWheel (int x, int y, float notches)
{
    DxuiMouseEvent  ev     = {};
    bool            isOver = m_flyoutControl != nullptr && m_flyoutOpen && IsPointInRect (GetFlyoutKeepAliveRc(), x, y);



    if (isOver)
    {
        ev.kind        = DxuiMouseEventKind::Wheel;
        ev.positionDip = POINT { x, y };
        ev.wheelDelta  = notches;

        m_flyoutControl->OnMouse (ev);
    }

    return isOver;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::IsMenuOpen / HandleKey
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::IsMenuOpen() const
{
    return m_dropdown.IsVisible();
}


bool DxuiToolbar::HandleKey (WPARAM vk)
{
    bool  handled = false;



    if (m_dropdown.IsVisible())
    {
        handled = m_dropdown.OnKey (vk);
    }
    else if (m_flyoutOpen && m_flyoutKeyboard && m_flyoutControl != nullptr)
    {
        // The panel owns the keyboard: Escape gives it back to the entry,
        // everything else is the hosted control's.
        if (vk == VK_ESCAPE)
        {
            CloseFlyout();
            handled = true;
        }
        else
        {
            DxuiKeyEvent  ev;

            ev.kind  = DxuiKeyEventKind::Down;
            ev.vk    = vk;
            ev.shift = (GetKeyState (VK_SHIFT)   & 0x8000) != 0;
            ev.ctrl  = (GetKeyState (VK_CONTROL) & 0x8000) != 0;

            handled = m_flyoutControl->OnKey (ev);
        }
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::IsPointInRect / HitTest
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::IsPointInRect (const RECT & rc, int x, int y)
{
    return x >= rc.left && x < rc.right && y >= rc.top && y < rc.bottom;
}


bool DxuiToolbar::HitTest (int x, int y) const
{
    return IsPointInRect (m_barRect, x, y) ||
           (m_flyoutOpen && IsPointInRect (m_flyoutRc, x, y));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::GetBandDp
//
////////////////////////////////////////////////////////////////////////////////

int DxuiToolbar::GetBandDp() const
{
    return m_bandDp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::FindSlot / IsLabeled
//
////////////////////////////////////////////////////////////////////////////////

const DxuiToolbar::Slot * DxuiToolbar::FindSlot (int commandId) const
{
    for (const Slot & slot : m_slots)
    {
        if (slot.entry.command != nullptr && slot.entry.command->id == commandId)
        {
            return &slot;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::FindSlot
//
////////////////////////////////////////////////////////////////////////////////

DxuiToolbar::Slot * DxuiToolbar::FindSlot (int commandId)
{
    return const_cast<Slot *> (static_cast<const DxuiToolbar *> (this)->FindSlot (commandId));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::IsLabeled
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::IsLabeled (int commandId) const
{
    const Slot *  slot = FindSlot (commandId);



    return slot != nullptr && IsSlotLabeled (*slot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::MeasureLabelPx
//
//  Measured when the renderer can, and estimated from a character width
//  when it cannot, so a plan made before the renderer exists still lands
//  near the truth. Icon glyphs in the label are measured in the icon face.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiToolbar::MeasureLabelPx (const wchar_t * text, float fontPx) const
{
    std::wstring  label = (text != nullptr) ? text : L"";
    int           width = 0;
    size_t        start = 0;
    size_t        count = 0;



    for (start = 0; start < label.size(); start += count)
    {
        count  = GetRunLength (label, start);
        width += MeasureRunPx (label.substr (start, count), IsIconGlyph (label[start]), fontPx);
    }

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::GetRunLength
//
////////////////////////////////////////////////////////////////////////////////

size_t DxuiToolbar::GetRunLength (const std::wstring & label, size_t start)
{
    size_t  end = start + 1;



    while (end < label.size() && IsIconGlyph (label[end]) == IsIconGlyph (label[start]))
    {
        end++;
    }

    return end - start;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::MeasureRunPx
//
////////////////////////////////////////////////////////////////////////////////

int DxuiToolbar::MeasureRunPx (const std::wstring & run, bool isIcon, float fontPx) const
{
    float    w         = 0.0f;
    float    h         = 0.0f;
    HRESULT  hrMeasure = E_FAIL;



    //  A drawn icon is a square the height of the text.
    if (FindInlineIcon (run) != nullptr)
    {
        return (int) (fontPx + 0.5f);
    }

    if (m_textRenderer != nullptr)
    {
        hrMeasure = m_textRenderer->MeasureString (run.c_str(), fontPx, isIcon ? m_iconFace : DxuiTheme::GetUiFace(), w, h);
    }

    if (SUCCEEDED (hrMeasure) && w > 0.0f)
    {
        return (int) (w + 0.5f);
    }

    return (int) ((float) run.size() * kFallbackCharPx * fontPx / kFallbackFontDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::FindInlineIcon
//
////////////////////////////////////////////////////////////////////////////////

const DxuiVectorIcon * DxuiToolbar::FindInlineIcon (const std::wstring & run) const
{
    auto  found = (run.size() == 1) ? m_inlineIcons.find (run[0]) : m_inlineIcons.end();



    return (found != m_inlineIcons.end()) ? found->second : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::PaintLabel
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::PaintLabel (
    IDxuiTextRenderer   & text,
    const std::wstring  & label,
    float                 left,
    float                 top,
    float                 width,
    float                 height,
    uint32_t              ink,
    float                 fontPx) const
{
    HRESULT                 hr     = S_OK;
    float                   x      = left;
    size_t                  start  = 0;
    size_t                  count  = 0;
    bool                    isIcon = false;
    std::wstring            run;
    const DxuiVectorIcon  * drawn  = nullptr;



    for (start = 0; start < label.size(); start += count)
    {
        count  = GetRunLength (label, start);
        run    = label.substr (start, count);
        isIcon = IsIconGlyph (label[start]);
        drawn  = FindInlineIcon (run);

        if (drawn != nullptr)
        {
            hr = text.FillVectorIcon (*drawn, x, top + (height - fontPx) * 0.5f, fontPx, ink, ink);
        }
        else
        {
            hr = text.DrawString (run.c_str(), x, top, left + width - x, height, ink, fontPx,
                                  isIcon ? m_iconFace : DxuiTheme::GetUiFace(),
                                  DxuiTextHAlign::Left,
                                  isIcon ? DxuiTextVAlign::Center : DxuiTextVAlign::CenterOnCapHeight);
        }

        IGNORE_RETURN_VALUE (hr, S_OK);

        x += (float) MeasureRunPx (run, isIcon, fontPx);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::GetEntryWidthPx
//
//  One entry costs its icon plus padding, and its label when it can still
//  afford one. A custom entry states its own cost in both forms.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiToolbar::GetEntryWidthPx (const Slot & slot, bool labeled) const
{
    int           padX    = GetButtonPadPx();
    int           iconGap = (int) std::lround (m_scaler.ToPxf (m_iconGapDip));
    float         fontPx  = GetChromeFontPx();
    int           iconW   = (int) (m_scaler.ToPxf (m_iconDip) + 0.5f);
    int           width   = 0;
    std::wstring  label;



    if (slot.entry.custom != nullptr)
    {
        return (std::max) (slot.entry.custom->GetMinWidthPx (labeled, m_scaler, m_textRenderer),
                           slot.entry.custom->GetWidthPx    (labeled, m_scaler, m_textRenderer) - slot.shrinkPx);
    }

    labeled = labeled || !HasGlyph (slot);
    width   = GetLeadPadPx (labeled) + padX + (HasGlyph (slot) ? iconW : 0);

    if (labeled && slot.entry.command != nullptr)
    {
        label  = GetFittedButtonText (*slot.entry.command, m_textRenderer, fontPx);
        width += (HasGlyph (slot) ? iconGap : 0) + MeasureLabelPx (label.c_str(), fontPx);

        if (slot.entry.command->widestLabelText)
        {
            width += (std::max) (0, MeasureLabelPx (slot.entry.command->widestLabelText().c_str(), fontPx) - MeasureLabelPx (label.c_str(), fontPx));
        }
    }

    if (slot.entry.kind == Kind::DropDown && m_chevrons && (m_chevronOnIcons || !HasGlyph (slot)))
    {
        width += (int) std::lround (m_scaler.ToPxf (m_chevronGapDip)) + m_scaler.ToPx (kChevronDp);
    }

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::GetButtonText
//
//  A command without a short label falls back to its menu label, which marks
//  the Alt mnemonic with '&'. The menu bar consumes that marker; a toolbar
//  button or its tooltip has no mnemonic, so it is stripped here or it shows
//  as a literal ampersand ("&Full screen").
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiToolbar::GetButtonText (const DxuiCommand & cmd)
{
    std::wstring  stripped;
    int           mnIdx    = -1;
    wchar_t       mnCh     = 0;



    DxuiMenuBar::ParseMnemonic (cmd.GetShortText(), stripped, mnIdx, mnCh);

    return stripped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::GetFittedButtonText
//
//  The button text shortened to the command's label fit, when it has one.
//  Measuring and painting both take their text from here, so the strip
//  reserves exactly the width of the string it draws. Without a renderer
//  there is nothing to measure the fit against, and the text is left whole.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DxuiToolbar::GetFittedButtonText (
    const DxuiCommand  & cmd,
    IDxuiTextRenderer  * text,
    float                fontPx) const
{
    std::wstring          label    = GetButtonText (cmd);
    const DxuiLabelFit  * fit      = nullptr;
    size_t                keptLen  = 0;
    bool                  isFitted = cmd.labelFit.has_value() && text != nullptr;



    if (!isFitted)
    {
        return label;
    }

    fit = &cmd.labelFit.value();

    if (!fit->keptSuffix.empty() && label.ends_with (fit->keptSuffix))
    {
        keptLen = fit->keptSuffix.size();
    }

    for (const std::wstring & suffix : fit->keptSuffixes)
    {
        if (suffix.size() > keptLen && label.ends_with (suffix))
        {
            keptLen = suffix.size();
        }
    }

    return DxuiTextElide::ToWidth (*text, label, fontPx, DxuiTheme::GetUiFace(),
                                   m_scaler.ToPxf (fit->maxWidthDip), fit->mode, keptLen);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::GetTotalWidthPx
//
//  Entries in one group sit a button gap apart; a change of group opens the
//  wider group gap instead.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiToolbar::GetTotalWidthPx() const
{
    int  barPad   = m_scaler.ToPx (m_barPadDp);
    int  btnGap   = m_scaler.ToPx (kBtnGapDp);
    int  groupGap = GetGroupGapPx();
    int  width    = barPad * 2;



    const Slot *  previous = nullptr;



    for (const Slot & slot : m_slots)
    {
        if (slot.hidden)
        {
            continue;
        }

        if (previous != nullptr)
        {
            width += (previous->entry.group != slot.entry.group) ? groupGap : btnGap;
        }

        width   += GetEntryWidthPx (slot, !slot.entry.iconOnly && slot.planLabeled);
        previous = &slot;
    }

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::GetGroupGapPx
//
//  The tight gap once the plan has closed the gaps, the normal one otherwise.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiToolbar::GetGroupGapPx() const
{
    return m_scaler.ToPx (m_tight ? m_tightGroupGapDp : m_groupGapDp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::PlanLabels
//
//  With label collapse on, works out which entries are labeled at
//  this width and whether the group gaps close, over the entries that can be
//  on the strip. See more's button and the entries that live in its menu take
//  no part. Entries without a glyph, custom entries, icon-only entries and
//  entries with a negative priority are drawn as they are.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::PlanLabels (int clientWidthPx)
{
    std::vector<DxuiToolbarPlanItem>  items;
    std::vector<Slot *>               planned;
    DxuiToolbarLabelPlan::Result      result;
    int                               barPad     = m_scaler.ToPx (m_barPadDp);
    int                               btnGap     = m_scaler.ToPx (kBtnGapDp);
    int                               normalGap  = m_scaler.ToPx (m_groupGapDp);
    int                               tightGap   = (m_tightGroupGapDp >= 0) ? m_scaler.ToPx (m_tightGroupGapDp) : normalGap;
    int                               spacing    = barPad * 2;
    int                               tightSpace = barPad * 2;



    m_tight = false;

    for (Slot & slot : m_slots)
    {
        DxuiToolbarPlanItem  item;
        bool                 isMore = slot.entry.command != nullptr && slot.entry.command->id == kSeeMoreId;

        slot.planLabeled = true;

        if (!m_labelCollapse || isMore || slot.entry.seeMoreOnly)
        {
            continue;
        }

        if (!planned.empty())
        {
            bool  isGroupChange = planned.back()->entry.group != slot.entry.group;

            spacing    += isGroupChange ? normalGap : btnGap;
            tightSpace += isGroupChange ? tightGap  : btnGap;
        }

        item.labeledPx   = GetEntryWidthPx (slot, !slot.entry.iconOnly);
        item.iconPx      = GetEntryWidthPx (slot, false);
        item.priority    = slot.entry.labelPriority;
        item.collapsible = !slot.entry.iconOnly && HasGlyph (slot) && slot.entry.custom == nullptr && slot.entry.labelPriority >= 0;

        items.push_back (item);
        planned.push_back (&slot);
    }

    if (planned.empty())
    {
        return;
    }

    result = DxuiToolbarLabelPlan::Plan (items, spacing, tightSpace, clientWidthPx);

    for (size_t i = 0; i < planned.size(); i++)
    {
        planned[i]->planLabeled = result.labeled[i];
    }

    m_tight = result.tight;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::RefreshMetrics
//
//  Re-reads the chrome font for the scaler's DPI. The strip asks for the
//  size on every width plan and every paint, and the metrics come from a
//  system-parameters query that has no business running per frame.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::RefreshMetrics()
{
    m_metrics = DxuiMenuMetrics::FromSystem (m_scaler.GetDpi());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::PlanForWidth
//
//  With label collapse on, drops labels and closes the group gaps first (see
//  PlanLabels). Then, while the strip is too wide, moves whole entries
//  into See more FROM THE RIGHT, so the leftmost entries stay longest and
//  nothing is ever pushed off the end. The band thickness is fixed:
//  everything stays on one row.
//
////////////////////////////////////////////////////////////////////////////////

int DxuiToolbar::PlanForWidth (int clientWidthPx, const DxuiDpiScaler & scaler)
{
    m_scaler = scaler;
    RefreshMetrics();
    PlanLabels  (clientWidthPx);
    PlanSeeMore (clientWidthPx);

    return m_bandDp;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::Layout
//
//  Places the entries left to right. The collapse is re-planned against
//  this exact strip width so the plan and the placement can never disagree.
//  A flyout entry that collapses while its flyout is open loses the flyout,
//  and the collapsed icon reopens it on the next dwell.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int           marginY         = 0;
    int           btnGap          = 0;
    int           groupGap        = 0;
    int           barPad          = 0;
    int           x               = 0;
    int           top             = 0;
    int           bottom          = 0;
    int           freeLeft        = 0;
    int           freeRight       = 0;
    const Slot  * previousVisible = nullptr;



    PlanForWidth (boundsDip.right - boundsDip.left, scaler);

    marginY  = m_scaler.ToPx (kBtnMarginYDp);
    btnGap   = m_scaler.ToPx (kBtnGapDp);
    groupGap = GetGroupGapPx();
    barPad   = m_scaler.ToPx (m_barPadDp);
    x        = boundsDip.left + barPad;
    top      = boundsDip.top + marginY + (int) std::lround (m_scaler.ToPxf (m_contentDropDip));
    bottom   = boundsDip.bottom - marginY + (int) std::lround (m_scaler.ToPxf (m_contentDropDip));

    m_barRect = boundsDip;

    for (Slot & slot : m_slots)
    {
        int  width = 0;

        //  An entry off the strip has nowhere to hang a flyout from.
        if (slot.hidden)
        {
            if (slot.entry.command != nullptr && slot.entry.command->id == m_flyoutId)
            {
                CloseFlyout();
            }

            slot.rc      = RECT {};
            slot.hovered = false;
            slot.pressed = false;
            continue;
        }

        if (previousVisible != nullptr)
        {
            x += (previousVisible->entry.group != slot.entry.group) ? groupGap : btnGap;
        }

        slot.labeled    = IsSlotLabeled (slot);
        width           = GetEntryWidthPx (slot, slot.labeled);
        slot.rc         = RECT { x, top, x + width, bottom };
        x              += width;
        previousVisible = &slot;
    }

    PlaceTrailingEntries (boundsDip.right - barPad);
    PlaceCenteredEntry();

    freeLeft  = boundsDip.left + barPad;
    freeRight = boundsDip.right - barPad;

    for (const Slot & slot : m_slots)
    {
        if (slot.hidden)
        {
            continue;
        }

        if (slot.entry.trailing)
        {
            freeRight = (std::min) (freeRight, (int) slot.rc.left - groupGap);
        }
        else
        {
            freeLeft = (std::max) (freeLeft, (int) slot.rc.right + groupGap);
        }
    }

    m_freeRect = (freeRight > freeLeft) ? RECT { freeLeft, top, freeRight, bottom } : RECT {};

    for (Slot & slot : m_slots)
    {
        if (slot.entry.custom != nullptr)
        {
            slot.entry.custom->Layout (slot.rc, slot.labeled, m_scaler);
        }
    }

    LayoutFlyout();
    SetBounds (m_barRect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::PlaceTrailingEntries
//
//  Moves the trailing entries right so the last one ends at `rightPx`. They
//  never move left, so a strip too narrow for the gap keeps its order.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::PlaceTrailingEntries (int rightPx)
{
    int  shift = 0;



    if (m_slots.empty() || !m_slots.back().entry.trailing)
    {
        return;
    }

    shift = (std::max) (0, rightPx - (int) m_slots.back().rc.right);

    for (Slot & slot : m_slots)
    {
        if (slot.entry.trailing)
        {
            slot.rc.left  += shift;
            slot.rc.right += shift;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::PlaceCenteredEntry
//
//  Moves the centered entry to the middle of the strip, no closer than a group
//  gap to the first trailing entry. Its leftmost position is directly after the
//  leading entries, which preserves the order in a narrow strip.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::PlaceCenteredEntry()
{
    Slot  * centered = nullptr;
    int     groupGap = GetGroupGapPx();
    int     limit    = (int) m_barRect.right - m_scaler.ToPx (m_barPadDp);
    int     width    = 0;
    int     left     = 0;



    for (Slot & slot : m_slots)
    {
        if (slot.hidden)
        {
            continue;
        }

        if (slot.entry.centered)
        {
            centered = &slot;
        }
        else if (slot.entry.trailing)
        {
            limit = (std::min) (limit, (int) slot.rc.left - groupGap);
        }
    }

    if (centered == nullptr)
    {
        return;
    }

    width = centered->rc.right - centered->rc.left;
    left  = (int) (m_barRect.left + m_barRect.right - width) / 2;
    left  = (std::max) ((int) centered->rc.left, (std::min) (left, limit - width));

    centered->rc.left  = left;
    centered->rc.right = left + width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::LayoutFlyout
//
//  The flyout hangs under its entry, centered on it and never off the left
//  of the strip; the hosted control fills it inside the padding.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::LayoutFlyout()
{
    const Slot *  slot   = FindSlot (m_flyoutId);
    int           flyW   = m_scaler.ToPx ((int) m_flyoutPanelDp.cx);
    int           flyH   = m_scaler.ToPx ((int) m_flyoutPanelDp.cy);
    int           flyPad = m_scaler.ToPx (kFlyoutPadDp);
    int           drop   = m_scaler.ToPx (kFlyoutDropDp);
    int           fx     = 0;
    RECT          inner  = {};



    if (slot == nullptr || m_flyoutControl == nullptr)
    {
        m_flyoutRc = {};
        return;
    }

    fx = slot->rc.left + ((slot->rc.right - slot->rc.left) - flyW) / 2;
    fx = (std::max) (fx, (int) m_barRect.left);

    m_flyoutRc = m_opensAbove ? RECT { fx, m_barRect.top - drop - flyH, fx + flyW, m_barRect.top - drop }
                              : RECT { fx, m_barRect.bottom + drop, fx + flyW, m_barRect.bottom + drop + flyH };

    inner = RECT { m_flyoutRc.left + flyPad,  m_flyoutRc.top + flyPad,
                   m_flyoutRc.right - flyPad, m_flyoutRc.bottom - flyPad };

    m_flyoutControl->Layout (inner, m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::GetFlyoutKeepAliveRc
//
//  The union of the flyout entry and its panel, so the pointer can travel
//  between them across the bar's margin without the flyout closing.
//
////////////////////////////////////////////////////////////////////////////////

RECT DxuiToolbar::GetFlyoutKeepAliveRc() const
{
    const Slot *  slot = FindSlot (m_flyoutId);
    RECT          rc   = m_flyoutRc;



    if (slot != nullptr)
    {
        rc        = slot->rc;
        rc.left   = (std::min) (rc.left,   m_flyoutRc.left);
        rc.right  = (std::max) (rc.right,  m_flyoutRc.right);
        rc.top    = (std::min) (rc.top,    m_flyoutRc.top);
        rc.bottom = (std::max) (rc.bottom, m_flyoutRc.bottom);
    }

    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::GetTooltipAt
//
//  A collapsed entry has no label on the strip, so its full name surfaces
//  as a tooltip (the host owns the tooltip widget and its dwell timing). An
//  entry whose command carries an explicit tip shows it in every form,
//  since that tip says something the label cannot. A custom entry is asked
//  first, so its own parts can carry tips of their own.
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * DxuiToolbar::GetTooltipAt (int x, int y, RECT & anchor) const
{
    const wchar_t *  tip = nullptr;



    for (const Slot & slot : m_slots)
    {
        const DxuiCommand *  cmd  = slot.entry.command.get();
        bool                 over = false;

        if (tip != nullptr)
        {
            break;
        }

        if (slot.entry.custom != nullptr)
        {
            tip = slot.entry.custom->GetTooltipAt (x, y, anchor);
        }

        over = tip == nullptr && cmd != nullptr && cmd->IsEnabled() && IsPointInRect (slot.rc, x, y);

        if (!over)
        {
            continue;
        }

        if (cmd->IsChecked() && !cmd->checkedTip.empty())
        {
            anchor = slot.rc;
            tip    = cmd->checkedTip.c_str();
        }
        else if (!cmd->tip.empty())
        {
            anchor = slot.rc;
            tip    = cmd->tip.c_str();
        }
        else if (!slot.labeled)
        {
            m_tipText = GetButtonText (*cmd);
            anchor    = slot.rc;
            tip       = m_tipText.c_str();
        }
    }

    return tip;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::ForwardToFlyout
//
//  Hands one pointer event to the hosted control, and remembers a press it
//  took so the flyout stays up until the release even if the pointer wanders
//  out.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::ForwardToFlyout (DxuiMouseEventKind kind, DxuiMouseButton button, int x, int y, bool & handled)
{
    DxuiMouseEvent  ev = {};



    if (m_flyoutControl == nullptr || (!m_flyoutOpen && !m_flyoutPressed))
    {
        return;
    }

    ev.kind        = kind;
    ev.button      = button;
    ev.positionDip = POINT { x, y };

    if (m_flyoutControl->OnMouse (ev))
    {
        handled = true;

        if (kind == DxuiMouseEventKind::Down) { m_flyoutPressed = true; }
    }

    if (kind == DxuiMouseEventKind::Up)
    {
        m_flyoutPressed = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::OnToolbarMouseMove
//
//  Host-forwarded pointer motion. The hosted control gets first claim while
//  its flyout is up; otherwise hover states update per entry. An expanded
//  custom entry IS its parts, so the entry itself never draws hover chrome
//  around them.
//
//  The flyout opens on hover over its entry and stays while the pointer
//  remains in the entry-panel corridor -- the union rect, so the travel
//  across the bar's bottom margin cannot close it. A press in progress on
//  the hosted control pins it open regardless.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::OnToolbarMouseMove (int x, int y)
{
    bool  over       = false;
    bool  overFlyout = false;



    ForwardToFlyout (DxuiMouseEventKind::Move, DxuiMouseButton::None, x, y, over);

    for (Slot & slot : m_slots)
    {
        bool  enabled = slot.entry.command != nullptr && slot.entry.command->IsEnabled();

        slot.hovered = enabled && IsPointInRect (slot.rc, x, y);

        if (slot.entry.custom != nullptr)
        {
            over = slot.entry.custom->OnMouseMove (x, y) || over;

            if (slot.labeled) { slot.hovered = false; }
        }

        if (!slot.hovered) { slot.pressed = false; }
        over = over || slot.hovered;

        if (slot.entry.command != nullptr && slot.entry.command->id == m_flyoutId && m_flyoutControl != nullptr)
        {
            overFlyout = slot.hovered;
        }
    }

    if (overFlyout)
    {
        OpenFlyout (false);
    }
    else if (m_flyoutOpen && !m_flyoutKeyboard && !m_flyoutPressed && !IsPointInRect (GetFlyoutKeepAliveRc(), x, y))
    {
        CloseFlyout();
    }

    return over || (m_flyoutOpen && IsPointInRect (m_flyoutRc, x, y)) ||
           IsPointInRect (m_barRect, x, y);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::OnToolbarMouseLeave
//
//  The pointer left the window entirely; a press on the hosted control can
//  survive that (the host keeps forwarding while captured), so the flyout
//  only closes when idle. An open menu is a separate window the pointer has
//  just moved into, so leaving the strip must not close that either.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::OnToolbarMouseLeave()
{
    ClearHover();

    if (!m_flyoutPressed && !m_flyoutKeyboard)
    {
        CloseFlyout();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::OnMouse
//
//  The host routes pointer input to the toolbar through OnToolbarMouseMove
//  and the calls beside it. A DxuiMouseEventKind::Leave event from the
//  window, sent when the pointer moves off the strip, clears the buttons'
//  hover. An open flyout is closed only by the host.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::OnMouse (const DxuiMouseEvent & ev)
{
    if (ev.kind == DxuiMouseEventKind::Leave)
    {
        ClearHover();
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::ClearHover
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::ClearHover()
{
    for (Slot & slot : m_slots)
    {
        slot.hovered = false;
        slot.pressed = false;

        if (slot.entry.custom != nullptr)
        {
            slot.entry.custom->OnMouseLeave();
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::OnToolbarLButtonDown
//
//  Press handling: arm an entry, start a press on the hosted control, or
//  eat the click.
//
//  AN OPEN MENU TAKES THE PRESS AND NOTHING ELSE DOES. Clicking anywhere on
//  the strip while a menu is up dismisses it, which is what makes the
//  drop-down buttons toggle instead of reopening the menu the same click just
//  closed.
//
//  A press only ARMS an entry; the command fires on release. That is what
//  makes press-then-drag-off cancel, the behavior every Windows button has.
//  A custom entry that takes the press for one of its parts is armed the
//  same way, so its OnClick sees the release.
//
//  A press on the bar's DEAD SPACE is still consumed. The toolbar sits over
//  the host's content, so an unclaimed click would otherwise reach whatever
//  is behind it.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::OnToolbarLButtonDown (int x, int y)
{
    bool  handled = false;



    //  A press with a menu open closes it. On another drop-down button it
    //  also opens that one in the same click, as Explorer's command bar does;
    //  on the open menu's own button it only closes, so the button toggles.
    if (m_dropdown.IsVisible())
    {
        int  open = m_openPicker;

        m_dropdown.Hide();

        for (const Slot & slot : m_slots)
        {
            bool  other = slot.entry.command != nullptr && slot.entry.command->id != open && slot.entry.command->IsEnabled();

            //  See more opens a menu too, and switches the same way.
            if (other && slot.entry.command->id == kSeeMoreId && IsPointInRect (slot.rc, x, y))
            {
                OpenSeeMore();
            }
            else if (other && slot.entry.kind == Kind::DropDown && IsPointInRect (slot.rc, x, y))
            {
                OpenDropDown (slot.entry.command->id);
            }
        }

        return true;
    }

    ForwardToFlyout (DxuiMouseEventKind::Down, DxuiMouseButton::Left, x, y, handled);

    for (Slot & slot : m_slots)
    {
        bool  enabled = slot.entry.command != nullptr && slot.entry.command->IsEnabled();
        bool  took    = false;

        if (handled || !enabled || !IsPointInRect (slot.rc, x, y))
        {
            continue;
        }

        if (slot.entry.custom != nullptr)
        {
            took = slot.entry.custom->OnLButtonDown (x, y);
        }

        // An expanded custom entry is armed only through one of its parts;
        // everywhere else the entry itself is the button.
        if (took || slot.entry.custom == nullptr || !slot.labeled)
        {
            slot.pressed = true;
            handled      = true;
        }
    }

    return handled || IsPointInRect (m_barRect, x, y) ||
           (m_flyoutOpen && IsPointInRect (m_flyoutRc, x, y));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::OnToolbarLButtonUp
//
//  Release handling: act on a completed click, and clear every pressed visual.
//
//  The loop clears EVERY entry's pressed state regardless of where the release
//  landed, because a press that ends elsewhere is a cancel and must leave
//  nothing stuck down. Only a press and release on the SAME entry acts.
//
//  What "act" means is the entry's kind, unless a custom entry consumed the
//  click itself. A drop-down opens after the loop, so opening a menu cannot
//  disturb the pressed-state sweep that is still in progress.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::OnToolbarLButtonUp (int x, int y)
{
    bool  handled    = false;
    bool  hasOpening = false;
    int   opening    = 0;



    ForwardToFlyout (DxuiMouseEventKind::Up, DxuiMouseButton::Left, x, y, handled);

    for (Slot & slot : m_slots)
    {
        std::shared_ptr<const DxuiCommand>  cmd        = slot.entry.command;
        bool                                wasPressed = slot.pressed;
        bool                                consumed   = false;

        slot.pressed = false;

        if (handled || !wasPressed || cmd == nullptr || !cmd->IsEnabled() || !IsPointInRect (slot.rc, x, y))
        {
            continue;
        }

        if (slot.entry.custom != nullptr)
        {
            consumed = slot.entry.custom->OnClick (x, y);
        }

        if (!consumed)
        {
            switch (slot.entry.kind)
            {
            case Kind::DropDown:
                hasOpening = true;
                opening    = cmd->id;
                break;

            case Kind::Command:
            case Kind::Toggle:
            case Kind::Flyout:
                if (cmd->dispatch) { cmd->dispatch(); }
                break;
            }
        }

        handled = true;
    }

    if (hasOpening)
    {
        OpenDropDown (opening);
    }

    return handled || IsPointInRect (m_barRect, x, y) ||
           (m_flyoutOpen && IsPointInRect (m_flyoutRc, x, y));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::OpenSeeMore
//
//  The entries off the strip in their strip order, a drop-down as a submenu
//  of its own rows, then the ones that always live here.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::OpenSeeMore()
{
    const Slot *                    moreSlot = FindSlot (kSeeMoreId);
    std::vector<DxuiPopupMenuItem>  overflow;
    std::vector<DxuiPopupMenuItem>  pinned;
    std::vector<DxuiPopupMenuItem>  rows;



    if (moreSlot == nullptr || m_textRenderer == nullptr)
    {
        return;
    }

    for (const Slot & slot : m_slots)
    {
        std::vector<DxuiPopupMenuItem> &  into   = slot.entry.seeMoreOnly ? pinned : overflow;
        auto                              picker = m_pickers.end();

        if (!slot.hidden || slot.entry.command == nullptr || slot.entry.command->id == kSeeMoreId)
        {
            continue;
        }

        picker = m_pickers.find (slot.entry.command->id);

        if (slot.entry.kind == Kind::DropDown && picker != m_pickers.end())
        {
            into.push_back (DxuiPopupMenuItem::ForSubmenu (slot.entry.command, picker->second.items));
        }
        else
        {
            into.push_back (DxuiPopupMenuItem::ForCommand (slot.entry.command));
        }
    }

    if (m_seeMoreRows)
    {
        rows = m_seeMoreRows();
    }

    //  The host's rows, with no separator next to another.
    for (DxuiPopupMenuItem & item : rows)
    {
        if (overflow.empty() || item.kind != DxuiPopupMenuItem::Kind::Separator || overflow.back().kind != DxuiPopupMenuItem::Kind::Separator)
        {
            overflow.push_back (std::move (item));
        }
    }

    if (!overflow.empty() && !pinned.empty() && overflow.back().kind != DxuiPopupMenuItem::Kind::Separator)
    {
        overflow.push_back (DxuiPopupMenuItem::ForSeparator());
    }

    for (DxuiPopupMenuItem & item : pinned)
    {
        overflow.push_back (std::move (item));
    }

    if (overflow.empty())
    {
        return;
    }

    RECT  anchor = { moreSlot->rc.left, m_barRect.top, moreSlot->rc.right, m_barRect.bottom };

    m_openPicker = kSeeMoreId;
    m_dropdown.SetOnClickOutside (m_onDropDownClickOutside);
    if (m_opensAbove)
    {
        m_dropdown.ShowAbove (anchor, std::move (overflow), *m_textRenderer, m_hostClient);
    }
    else
    {
        m_dropdown.ShowUnder (anchor, std::move (overflow), *m_textRenderer, m_hostClient);
    }

    if (!m_dropdown.IsVisible())
    {
        m_openPicker = -1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::OpenDropDown
//
//  Hangs the one menu under a drop-down entry with that entry's rows. The
//  row the menu opened on is the checked one, which is what a dismissal
//  replays. The menu's own reopen guard refuses a show that follows its
//  dismissal on the same click, which is what makes the button toggle.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::OpenDropDown (int commandId)
{
    const Slot *  slot = FindSlot (commandId);
    auto          it   = m_pickers.find (commandId);



    if (slot == nullptr || it == m_pickers.end() || it->second.items.empty() || m_textRenderer == nullptr)
    {
        return;
    }

    it->second.openedOn  = -1;
    it->second.previewed = false;

    for (size_t i = 0; i < it->second.items.size() && it->second.openedOn < 0; i++)
    {
        const DxuiCommand *  row = it->second.items[i].command.get();

        if (row != nullptr && row->IsChecked())
        {
            it->second.openedOn = (int) i;
        }
    }

    // UNDER THE ENTRY, not at a point. A point-placed popup is never flipped,
    // only slid back onto the monitor, so a window near the bottom of the
    // screen opened its drop-down downward anyway and left it lying against
    // the taskbar. Anchored to the entry, it opens above the bar instead when
    // the room below runs out, the way the menu bar's menus already do.
    RECT  anchor = { slot->rc.left, m_barRect.top, slot->rc.right, m_barRect.bottom };

    m_openPicker = commandId;
    m_dropdown.SetOnClickOutside (m_onDropDownClickOutside);
    if (m_opensAbove)
    {
        m_dropdown.ShowAbove (anchor, it->second.items, *m_textRenderer, m_hostClient);
    }
    else
    {
        m_dropdown.ShowUnder (anchor, it->second.items, *m_textRenderer, m_hostClient);
    }

    if (!m_dropdown.IsVisible())
    {
        m_openPicker = -1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::PaintFaceText
//
//  The lines are measured at a reference size and scaled together to the
//  smaller of two sizes: the widest line as wide as the button, or the lines
//  as tall as it. The block of lines is centered.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::PaintFaceText (const Slot & slot, IDxuiTextRenderer & text, float left, float top, float width, float height, uint32_t ink)
{
    HRESULT                    hr       = S_OK;
    std::vector<std::wstring>  lines;
    std::wstring_view          face     = slot.entry.faceText;
    const wchar_t            * font     = (slot.entry.faceFont != nullptr) ? slot.entry.faceFont : kFaceFont;
    float                      margin   = m_scaler.ToPxf (kFillMarginDip);
    float                      widest   = 0.0f;
    float                      lineH    = 0.0f;
    float                      scale    = 0.0f;
    float                      size     = 0.0f;
    float                      y        = 0.0f;
    size_t                     start    = 0;



    while (start <= face.size())
    {
        size_t  end = face.find (L'\n', start);

        end = (end == std::wstring_view::npos) ? face.size() : end;
        lines.emplace_back (face.substr (start, end - start));
        start = end + 1;
    }

    for (const std::wstring & line : lines)
    {
        float  w = 0.0f;
        float  h = 0.0f;

        hr = text.MeasureString (line.c_str(), kFaceReferencePx, font, w, h);
        IGNORE_RETURN_VALUE (hr, S_OK);

        widest = (std::max) (widest, w);
        lineH  = (std::max) (lineH, h);
    }

    if (widest <= 0.0f || lineH <= 0.0f)
    {
        return;
    }

    scale = (std::min) ((width - 2.0f * margin) / widest, (height - 2.0f * margin) / (lineH * (float) lines.size()));
    size  = kFaceReferencePx * scale;
    y     = top + (height - lineH * scale * (float) lines.size()) * 0.5f;

    for (const std::wstring & line : lines)
    {
        hr = text.DrawString (line.c_str(), left, y, width, lineH * scale, ink, size, font,
                              DxuiTextHAlign::Center, DxuiTextVAlign::Top, DxuiFontWeight::SemiBold, false);
        IGNORE_RETURN_VALUE (hr, S_OK);

        y += lineH * scale;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::PaintEntryIcon
//
//  One glyph in the icon face, left-aligned in its column and vertically
//  centered on the entry -- or, for an entry with a vector icon, that icon
//  in the same square, its outline in the ink and its accent part in the
//  accent.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::PaintEntryIcon (const Slot & slot, IDxuiTextRenderer & text, const DxuiToolbarIconBox & icon, uint32_t ink, uint32_t accent)
{
    HRESULT          hr    = S_OK;
    const wchar_t *  glyph = (slot.entry.command != nullptr) ? slot.entry.command->glyph : nullptr;



    const DxuiVectorIcon *  vector = slot.entry.vectorIcon;

    if (slot.entry.checkedVectorIcon != nullptr && slot.entry.command != nullptr && slot.entry.command->IsChecked())
    {
        vector = slot.entry.checkedVectorIcon;
    }

    if (vector != nullptr)
    {
        hr = text.FillVectorIcon (*vector, icon.x, icon.top + (icon.rowH - icon.size) * 0.5f, icon.size, ink, accent);
        IGNORE_RETURN_VALUE (hr, S_OK);
        return;
    }

    //  The command's own SVG, as Explorer draws its command bar, where the
    //  renderer can draw one; the glyph stands in where it cannot.
    if (slot.entry.command != nullptr && slot.entry.command->menuSvg != nullptr)
    {
        hr = text.DrawSvgIcon (*slot.entry.command->menuSvg, icon.x, icon.top + (icon.rowH - icon.size) * 0.5f, icon.size);

        if (SUCCEEDED (hr))
        {
            return;
        }
    }

    if (glyph == nullptr || glyph[0] == 0)
    {
        return;
    }

    hr = text.DrawString (glyph, icon.x, icon.top, icon.size + 2.0f, icon.rowH,
                          ink, icon.size, m_iconFace,
                          DxuiTextHAlign::Left,
                          DxuiTextVAlign::Center);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::PaintSlot
//
//  Draws one entry: an icon, and its label beside it when it still has one.
//
//  Background chrome is drawn ONLY when hovered or pressed, or while a
//  toggle's command is checked. An idle toolbar shows bare icons on the bar,
//  which is what keeps a row of ten buttons from reading as ten boxes.
//
//  Disabled entries dim the ink by rewriting its ALPHA rather than
//  substituting a theme color, so the disabled look follows whatever the
//  theme's foreground is instead of needing a matching swatch per theme.
//
//  The decoration is handed the ICON's box, not the entry's rect, so
//  whatever it draws stays pinned to the glyph regardless of how much label
//  space the entry's current form leaves around it. A custom entry paints
//  everything inside the chrome itself.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::PaintSlot (Slot & slot, IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    HRESULT              hr      = S_OK;
    const DxuiCommand *  cmd     = slot.entry.command.get();
    bool                 enabled = cmd != nullptr && cmd->IsEnabled();
    bool                 checked = slot.entry.kind == Kind::Toggle && cmd != nullptr && cmd->IsChecked();
    //  The entry whose menu is open is not lit as hovered, as Explorer's is not.
    bool                menuOpen = m_dropdown.IsVisible() && cmd != nullptr && cmd->id == m_openPicker;
    bool                hovered  = slot.hovered && !menuOpen;
    bool                active   = hovered || slot.pressed || checked;
    float               bl       = (float) slot.rc.left;
    float               bt       = (float) slot.rc.top;
    float               bw       = (float) (slot.rc.right  - slot.rc.left);
    float               bh       = (float) (slot.rc.bottom - slot.rc.top);
    float               fontDip  = GetChromeFontPx();
    float               iconDip  = m_scaler.ToPxf (m_iconDip);
    int                 padX     = GetButtonPadPx();
    int                 iconGap  = (int) std::lround (m_scaler.ToPxf (m_iconGapDip));
    uint32_t            ink      = m_stripColorsSet ? m_textOverride : theme.ButtonText();
    uint32_t            accent   = theme.Accent();
    float               textX    = 0.0f;
    DxuiToolbarIconBox  icon;
    std::wstring        label;



    //  A disabled icon dims both its tones alike, as Explorer's do.
    if (!enabled)
    {
        ink    = (ink    & 0x00FFFFFFu) | kDisabledInkAlpha;
        accent = (accent & 0x00FFFFFFu) | kDisabledInkAlpha;
    }

    if (active && m_flat)
    {
        //  WinUI's subtle fills, and its secondary text while pressed.
        bool  bright = DxuiColor::ComputeRelativeLuminance (ink) > 0.5f;

        painter.FillRoundedRect (bl, bt, bw, bh, m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip),
                                 (slot.pressed || checked) ? theme.SystemButtonPressed() : theme.SystemButtonHover());

        if (slot.pressed)
        {
            ink = (ink & 0x00FFFFFFu) | (bright ? kPressedInkAlphaDark : kPressedInkAlphaLight);
        }
    }
    else if (active)
    {
        uint32_t  fill = (slot.pressed || checked) ? theme.ButtonPressed()
                                                   : (hovered ? theme.ButtonHover() : theme.ButtonIdle());

        painter.FillRoundedRect    (bl, bt, bw, bh, m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip), fill);
        painter.OutlineRoundedRect (bl, bt, bw, bh, m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip), 1.0f, theme.ButtonBorder());
    }

    // The keyboard focus ring sits just outside the entry, as the drive
    // widgets draw theirs, so it never covers the hover chrome. Its radius is
    // the entry's plus the gap between them, which keeps the ring parallel to
    // the rounded entry; the entry's own radius would pinch in at the corners.
    if (&slot == &m_slots[(size_t) (std::max) (m_focusIndex, 0)] && m_focusIndex >= 0 && IsFocusCueVisible())
    {
        float  ring = (float) m_scaler.ToPx (kFocusRingGapDp);
        float  pen  = (float) (std::max) (1, m_scaler.ToPx (1));

        painter.OutlineRoundedRect (bl - ring, bt - ring, bw + ring * 2.0f, bh + ring * 2.0f,
                                    m_scaler.ToPxf (DxuiTheme::kCornerRadiusDip) + ring,
                                    pen, theme.FocusRing());
    }

    if (slot.entry.custom != nullptr)
    {
        slot.entry.custom->Paint (painter, text, theme, slot.hovered, slot.pressed, slot.labeled);
        return;
    }

    // A labeled entry keeps its icon left-padded with the label beside it; a
    // collapsed one centers the icon in what is left.
    icon.x    = slot.labeled ? bl + (float) GetLeadPadPx (true) : bl + (bw - iconDip) * 0.5f;
    icon.top  = bt;
    icon.size = iconDip;
    icon.rowH = bh;

    if (slot.entry.fillsButton && !slot.labeled)
    {
        icon.size = (std::min) (bw, bh) - 2.0f * m_scaler.ToPxf (kFillMarginDip);
        icon.x    = bl + (bw - icon.size) * 0.5f;
    }

    if (slot.entry.faceText != nullptr && !slot.labeled)
    {
        PaintFaceText (slot, text, bl, bt, bw, bh, ink);
    }
    else
    {
        PaintEntryIcon (slot, text, icon, ink, accent);
    }

    if (slot.entry.decoration)
    {
        slot.entry.decoration (painter, theme, icon, !slot.labeled);
    }

    if (slot.labeled && cmd != nullptr)
    {
        label = GetFittedButtonText (*cmd, &text, fontDip);

        if (!label.empty())
        {
            textX = bl + (float) GetLeadPadPx (true) + (HasGlyph (slot) ? iconDip + (float) iconGap : 0.0f);

            if (cmd->widestLabelText)
            {
                textX += (float) (std::max) (0, MeasureLabelPx (cmd->widestLabelText().c_str(), fontDip) - MeasureLabelPx (label.c_str(), fontDip)) * 0.5f;
            }

            PaintLabel (text, label, textX, bt, (float) slot.rc.right - textX, bh, ink, fontDip);
        }
    }

    //  The sparkle lights the icon and label, drawn again in its color, and
    //  its glints span the button less its padding.
    if (m_sparkleSweep.has_value() && IsSparkling (slot))
    {
        constexpr float  kGlintDip = 2.5f;

        DxuiShimmer::Paint (text, bl, bt, bw, bh, bl + (float) padX, bw - 2.0f * (float) padX, fontDip,
                            m_scaler.ToPxf (kGlintDip), *m_sparkleSweep, m_sparkleGlints,
                            [&] (uint32_t argb)
                            {
                                PaintEntryIcon (slot, text, icon, argb, argb);

                                PaintLabel (text, label, textX, bt, (float) slot.rc.right - textX, bh, argb, fontDip);
                            });
    }

    //  The font's ChevronDown rather than two drawn lines, which stair-step:
    //  the glyph is smoothed the way the icon beside it is. It is drawn in
    //  the secondary ink File Explorer uses, a step dimmer than the label.
    if (slot.entry.kind == Kind::DropDown && m_chevrons && (m_chevronOnIcons || !HasGlyph (slot)))
    {
        float     size      = m_scaler.ToPxf ((float) kChevronDp);
        float     left      = (float) slot.rc.right - (float) padX - size;
        uint32_t  secondary = (ink & 0x00FFFFFFu) | ((((ink >> 24) & 0xFFu) * kChevronAlphaPercent / 100u) << 24);

        hr = text.DrawString (s_kpszMdl2ChevronDown, left, bt, size, bh,
                              secondary, m_scaler.ToPxf (kChevronFontDip), m_iconFace,
                              DxuiTextHAlign::Center,
                              DxuiTextVAlign::Center);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::SetSparkles
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::SetSparkles (int commandId, bool sparkles)
{
    bool  isChanged = false;



    for (Slot & slot : m_slots)
    {
        bool  isMatch = slot.entry.command != nullptr && slot.entry.command->id == commandId;

        if (isMatch && slot.entry.sparkles != sparkles)
        {
            slot.entry.sparkles = sparkles;
            isChanged           = true;
        }
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::HasSparkle
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::HasSparkle() const
{
    return std::any_of (m_slots.begin(), m_slots.end(), [] (const Slot & slot) { return slot.entry.sparkles; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::IsSparkling
//
//  A new entry on the strip, or See more while a new entry is in it.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::IsSparkling (const Slot & slot) const
{
    bool  isMore = slot.entry.command != nullptr && slot.entry.command->id == kSeeMoreId;



    if (isMore)
    {
        return std::any_of (m_slots.begin(), m_slots.end(), [] (const Slot & other) { return other.entry.sparkles && other.hidden; });
    }

    return slot.entry.sparkles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::TickSparkle
//
//  The first sweep runs kSparkleFirstMs after the first tick with a new
//  entry, and then one every kSparklePeriodMs, as the update indicator's do.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::TickSparkle (int64_t nowMs, bool animate)
{
    std::optional<float>  sweep;
    int64_t               elapsed    = 0;
    int64_t               intoPeriod = 0;
    bool                  isChanged  = false;



    if (!HasSparkle() || !animate)
    {
        m_sparkleStartMs = -1;
    }
    else
    {
        if (m_sparkleStartMs < 0)
        {
            m_sparkleStartMs = nowMs;
        }

        elapsed = nowMs - m_sparkleStartMs;

        if (elapsed >= kSparkleFirstMs)
        {
            intoPeriod = (elapsed - kSparkleFirstMs) % kSparklePeriodMs;

            if (intoPeriod < DxuiShimmer::kSweepMs)
            {
                sweep = (float) intoPeriod / (float) DxuiShimmer::kSweepMs;
            }
        }
    }

    // A new sweep scatters its glints afresh.
    if (sweep.has_value() && !m_sparkleSweep.has_value())
    {
        m_sparkleGlints = DxuiShimmer::MakeSweepGlints ([this] (size_t count) { m_sparkleSeed = m_sparkleSeed * 1664525u + 1013904223u; return (size_t) (m_sparkleSeed >> 8) % count; });
    }

    isChanged      = sweep.has_value() || m_sparkleSweep.has_value();
    m_sparkleSweep = sweep;

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::GetMsUntilSparkle
//
//  0 during a sweep, so a frame is due now.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int64_t> DxuiToolbar::GetMsUntilSparkle (int64_t nowMs) const
{
    int64_t  elapsed    = 0;
    int64_t  intoPeriod = 0;



    if (!HasSparkle() || m_sparkleStartMs < 0)
    {
        return std::nullopt;
    }

    elapsed = nowMs - m_sparkleStartMs;

    if (elapsed < kSparkleFirstMs)
    {
        return kSparkleFirstMs - elapsed;
    }

    intoPeriod = (elapsed - kSparkleFirstMs) % kSparklePeriodMs;

    return (intoPeriod < DxuiShimmer::kSweepMs) ? 0 : kSparklePeriodMs - intoPeriod;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::Paint
//
//  A bottom hairline separates the strip from whatever is below it; entries
//  paint over the strip fill, frameless until hovered.
//
//  The menu paints into its own popup window, outside this call, so it is
//  handed the theme here; without it the popup comes up as an empty box.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    float     bl    = (float) m_barRect.left;
    float     btTop = (float) m_barRect.top;
    float     bw    = (float) (m_barRect.right - m_barRect.left);
    float     bhAll = (float) (m_barRect.bottom - m_barRect.top);
    uint32_t  strip = m_stripColorsSet ? m_stripOverride : theme.Background();



    m_dropdown.SetTheme (&theme);

    if (bw <= 0.0f)
    {
        return;
    }

    painter.FillRect (bl, btTop, bw, bhAll, strip);
    painter.FillRect (bl, (float) (m_barRect.bottom - GetEdgePx (m_scaler)), bw, (float) GetEdgePx (m_scaler),
                      (m_edgeOverride != 0) ? m_edgeOverride : theme.ContentEdge());

    for (Slot & slot : m_slots)
    {
        if (!slot.hidden)
        {
            PaintSlot (slot, painter, text, theme);
        }
    }

    if (m_groupSeparators)
    {
        PaintGroupSeparators (painter, theme);
    }

    // The flyout paints LAST: it hangs below the bar over whatever is there,
    // and everything on the bar must be under it. The menu is a real popup
    // window and paints itself.
    if (m_flyoutOpen)
    {
        PaintFlyout (painter, text, theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::PaintGroupSeparators
//
//  A line centered in each gap between two groups. Only a gap of the ordinary
//  group width gets one: the stretch that pushes a group to the far end of the
//  bar is space, not a division. A line that would cover or touch the focus
//  ring is left out, which happens with a narrow gap.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::PaintGroupSeparators (IDxuiPainter & painter, const IDxuiTheme & theme)
{
    const Slot  * previous = nullptr;
    int           groupGap = m_scaler.ToPx (m_groupGapDp);
    float         top      = (float) m_barRect.top + m_scaler.ToPxf (kSeparatorTopDip);
    float         height   = (float) m_barRect.bottom - m_scaler.ToPxf (kSeparatorBottomDip) - top;
    float         width    = (std::max) (1.0f, std::round (m_scaler.ToPxf (1.0f)));
    float         ring     = (float) m_scaler.ToPx (kFocusRingGapDp);
    const Slot  * focused  = (m_focusIndex >= 0 && m_focusIndex < (int) m_slots.size()) ? &m_slots[(size_t) m_focusIndex] : nullptr;



    for (const Slot & slot : m_slots)
    {
        int   gap     = 0;
        bool  seeMore = slot.entry.command != nullptr && slot.entry.command->id == kSeeMoreId;

        if (slot.hidden)
        {
            continue;
        }

        if (previous != nullptr && previous->entry.group != slot.entry.group && !(seeMore && m_overflowed))
        {
            gap = (int) slot.rc.left - (int) previous->rc.right;

            if (gap > 0 && gap <= groupGap + groupGap / 2)
            {
                float  left      = (float) previous->rc.right + std::floor (((float) gap - width) * 0.5f);
                bool   underRing = focused != nullptr && !focused->hidden &&
                                   left <= (float) focused->rc.right + ring && left + width >= (float) focused->rc.left - ring;

                if (!underRing)
                {
                    painter.FillRect (left, top, width, height, theme.Divider());
                }
            }
        }

        previous = &slot;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::PaintFlyout
//
//  A small panel hanging under its entry: strip surface, hairline border,
//  and the hosted control inside. The panel background must be OPAQUE -- it
//  floats over live content, and a translucent flyout would read as a
//  rendering artifact.
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::PaintFlyout (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    float     fl    = (float) m_flyoutRc.left;
    float     ft    = (float) m_flyoutRc.top;
    float     fw    = (float) (m_flyoutRc.right  - m_flyoutRc.left);
    float     fh    = (float) (m_flyoutRc.bottom - m_flyoutRc.top);
    uint32_t  strip = m_stripColorsSet ? m_stripOverride : theme.Background();



    if (m_flyoutControl == nullptr)
    {
        return;
    }

    // Text is composited after the fills it was queued with, so the text
    // under the flyout is flushed first, or it is drawn over the panel.
    painter.FlushLayer();

    // The flyout floats over the window like a popup, so it wears the same
    // shadow and overlay radius a popup's card does -- drawn here in the
    // window, since the flyout is not a separate surface.
    DxuiShadow::Paint (painter, fl, ft, fw, fh,
                       m_scaler.ToPxf (DxuiTheme::kOverlayCornerRadiusDip),
                       m_scaler.ToPxf (1.0f));
    painter.FillRoundedRect (fl - 1.0f, ft - 1.0f, fw + 2.0f, fh + 2.0f,
                             m_scaler.ToPxf (DxuiTheme::kOverlayCornerRadiusDip) + 1.0f,
                             theme.ButtonBorder());
    painter.FillRoundedRect (fl, ft, fw, fh,
                             m_scaler.ToPxf (DxuiTheme::kOverlayCornerRadiusDip),
                             strip);

    m_flyoutControl->Paint (painter, text, theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::TryGetEntryRect
//
//  Where an entry is laid out, for a host hanging a menu from it.
//
////////////////////////////////////////////////////////////////////////////////

bool DxuiToolbar::TryGetEntryRect (int commandId, RECT & outRect) const
{
    const Slot *  slot = FindSlot (commandId);



    if (slot != nullptr)
    {
        outRect = slot->rc;
    }

    return slot != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DxuiToolbar::SetEntryVectorIcon
//
////////////////////////////////////////////////////////////////////////////////

void DxuiToolbar::SetEntryVectorIcon (int commandId, const DxuiVectorIcon * icon)
{
    for (Slot & slot : m_slots)
    {
        if (slot.entry.command != nullptr && slot.entry.command->id == commandId)
        {
            slot.entry.vectorIcon = icon;
        }
    }
}
