#include "Pch.h"

#include "CassoExplorer/Window/DriveTestAreaPane.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::DriveTestAreaPane
//
////////////////////////////////////////////////////////////////////////////////

DriveTestAreaPane::DriveTestAreaPane (IDriveTestHost & host)
    : DriveTestFormPane (host)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::CreatePanels
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestAreaPane::CreatePanels()
{
    m_settings     = AddPanel();
    m_settingsRule = m_host.GetChildPanel().CreateChild<DxuiDivider>();
    m_results      = AddPanel();
    m_actionsRule  = m_host.GetChildPanel().CreateChild<DxuiDivider>();
    m_actions      = AddPanel();
    m_panel        = m_results;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::RemovePanels
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestAreaPane::RemovePanels()
{
    RemovePanel (m_settings);
    RemoveRule  (m_settingsRule);
    RemovePanel (m_results);
    RemoveRule  (m_actionsRule);
    RemovePanel (m_actions);

    m_panel    = nullptr;
    m_stateDot = nullptr;
    m_state    = nullptr;
    m_time     = nullptr;
    m_note     = nullptr;
    m_action   = nullptr;

    m_followUps.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::RemoveRule
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestAreaPane::RemoveRule (DxuiDivider *& rule)
{
    HRESULT  hr = S_OK;



    if (rule != nullptr)
    {
        hr = m_host.GetChildPanel().Remove (rule);
        IGNORE_RETURN_VALUE (hr, S_OK);

        rule = nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::ShowPanels
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestAreaPane::ShowPanels (bool isShown)
{
    if (m_results != nullptr)
    {
        m_settings->SetVisible     (isShown && HasSettings());
        m_settingsRule->SetVisible (isShown && HasSettings());
        m_results->SetVisible      (isShown);
        m_actionsRule->SetVisible  (isShown);
        m_actions->SetVisible      (isShown);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::CreateAreas
//
//  The action bar's button and the status row are created first, since the
//  page's controls set them. The stops are added in reading order.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestAreaPane::CreateAreas()
{
    m_isCreating = true;

    m_panel  = m_actions;
    m_note   = CreateLabel (L"", DxuiTextRole::Muted);
    m_action = m_panel->CreateChild<DxuiButton> (L"Start");
    m_action->SetOnClick ([this]()
    {
        std::function<void()>  onAction = m_onAction;

        if (onAction)
        {
            onAction();
        }
    });

    m_panel = m_results;
    m_state = CreateHeading (L"");

    m_stateDot = m_panel->CreateChild<DxuiStatusDot>();
    m_stateDot->SetColorFn ([this] (const IDxuiTheme & theme) { return DriveTestTreeModel::GetHealthColor (m_health, theme); });
    m_stateDot->SetVisible (false);

    m_time  = CreateLabel   (L"", DxuiTextRole::Muted);
    m_time->SetTextAlign (DxuiTextHAlign::Right, DxuiTextVAlign::Center);

    m_panel = m_settings;
    CreateSettings();

    if (m_helpLink != nullptr)
    {
        AddStop (*m_helpLink);
    }

    m_panel = m_results;
    CreateControls();

    for (const FollowUp & each : m_followUps)
    {
        AddStop (*each.button);
    }

    AddStop (*m_action);

    ShowPanels (true);

    m_isCreating = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::LayoutAreas
//
//  The settings and the action bar are as tall as their controls. The settings
//  have at most half of the pane, and scroll past that. The link to the help page
//  is under them.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestAreaPane::LayoutAreas (const RECT & content, int left, int right)
{
    const DxuiDpiScaler  & scaler    = m_host.GetScaler();
    int                    pad       = ToPx (kPaddingDip);
    int                    barPad    = ToPx (kBarPaddingDip);
    int                    ruleH     = (std::max) (1, ToPx (kRuleHeightDip));
    int                    barH      = 0;
    int                    settingsH = 0;
    RECT                   rest      = content;



    if (m_action == nullptr)
    {
        return;
    }

    m_panel  = m_actions;
    barH     = PlaceActions (left, right, content.top + barPad) + barPad - content.top;
    rest.top = (std::max) (content.top, content.bottom - barH);

    PlaceActions (left, right, rest.top + barPad);
    m_actions->Layout (rest, scaler);

    rest = RECT { content.left, content.top, content.right, (std::max) (content.top, rest.top - ruleH) };

    m_actionsRule->Layout (RECT { content.left, rest.bottom, content.right, rest.bottom + ruleH }, scaler);

    if (HasSettings())
    {
        m_panel   = m_settings;
        settingsH = PlaceHelpLink (left, PlaceSettings (left, right, content.top + pad)) - ToPx (kRowGapDip) + pad - content.top;
        settingsH = (std::min) (settingsH, (int) (rest.bottom - rest.top) / 2);

        m_settings->Layout     (RECT { content.left, content.top, content.right, content.top + settingsH }, scaler);
        m_settingsRule->Layout (RECT { content.left, content.top + settingsH, content.right, content.top + settingsH + ruleH }, scaler);

        rest.top += settingsH + ruleH;
    }

    m_panel = m_results;

    PlaceControls (left, right, PlaceStatus (left, right, rest.top + pad));

    m_results->Layout (rest, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::PlaceStatus
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestAreaPane::PlaceStatus (int left, int right, int top)
{
    bool  hasTime = !m_time->GetText().empty();
    int   timeL   = hasTime ? (std::max) (left, right - ToPx (kTimeWidthDip)) : right;
    int   dotPx   = (int) std::ceil (DxuiStatusDot::GetDiameterPx (m_host.GetScaler()));
    int   textL   = left + (m_health != DriveHealth::Untested ? dotPx + ToPx (kDotGapDip) : 0);
    int   dotY    = top + (ToPx (kHeadingHeightDip) - dotPx) / 2;
    int   height  = 0;



    if (!m_state->GetText().empty() || hasTime)
    {
        height = (std::max) (ToPx (kHeadingHeightDip), GetTextHeightPx (*m_state, timeL - textL));
    }

    m_panel->PlaceChild (*m_stateDot, RECT { left, dotY, left + dotPx, dotY + dotPx });
    m_panel->PlaceChild (*m_state,    RECT { textL, top, timeL, top + height });
    m_panel->PlaceChild (*m_time,     RECT { timeL, top, right, top + (height > 0 ? ToPx (kHeadingHeightDip) : 0) });

    return top + height + (height > 0 ? ToPx (kRowGapDip) : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::PlaceActions
//
//  The follow-up buttons wrap to more rows, and the page's button is at the
//  right of the last one. Returns the bottom of the last row.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestAreaPane::PlaceActions (int left, int right, int top)
{
    int  gap     = ToPx (kRowGapDip);
    int  rowH    = ToPx (kRowHeightDip);
    int  actionW = (std::max) (ToPx (kActionWidthDip), GetButtonWidthPx (m_actionLabel));
    int  limit   = right - actionW - gap;
    int  x       = left;
    int  width   = 0;



    for (const FollowUp & each : m_followUps)
    {
        width = GetButtonWidthPx (each.label);

        if (x > left && x + width > limit)
        {
            x    = left;
            top += rowH + gap;
        }

        m_panel->PlaceChild (*each.button, RECT { x, top, x + width, top + rowH });
        x += width + gap;
    }

    m_panel->PlaceChild (*m_note,   RECT { x, top, (std::max) (x, limit), top + rowH });
    m_panel->PlaceChild (*m_action, RECT { right - actionW, top, right, top + rowH });

    return top + rowH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::PlaceSetting
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestAreaPane::PlaceSetting (DxuiLabel * label, IDxuiControl & control, int widthPx, int left, int top)
{
    int  rowH     = ToPx (kRowHeightDip);
    int  controlL = left + ToPx (kSettingLabelDip);



    if (label != nullptr)
    {
        m_panel->PlaceChild (*label, RECT { left, top, controlL - ToPx (kRowGapDip), top + rowH });
    }

    m_panel->PlaceChild (control, RECT { controlL, top, controlL + widthPx, top + rowH });

    return top + rowH + ToPx (kRowGapDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::PlaceText
//
//  A label with no text is placed at the bottom of the row above, so an area
//  that ends with one isn't taller for it.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestAreaPane::PlaceText (DxuiLabel & label, int left, int right, int top, int gapDip)
{
    int  height = label.GetText().empty() ? 0 : GetTextHeightPx (label, right - left);
    int  labelT = (height > 0) ? top : top - ToPx (kRowGapDip);



    m_panel->PlaceChild (label, RECT { left, labelT, right, labelT + height });

    return top + height + (height > 0 ? ToPx (gapDip) : 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::AddFollowUp
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * DriveTestAreaPane::AddFollowUp (const std::wstring & label, bool isPrimary, std::function<void()> onClick)
{
    DxuiButton  * button = m_actions->CreateChild<DxuiButton> (label);



    button->SetVariant (isPrimary ? DxuiButton::Variant::Primary : DxuiButton::Variant::Default);
    button->SetOnClick (std::move (onClick));

    m_followUps.push_back (FollowUp { button, label });

    return button;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::SetStatus
//
//  New text can be more or fewer lines than the last, so the page is laid out
//  again.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestAreaPane::SetStatus (const std::wstring & state, bool isError, const std::wstring & time, DriveHealth health)
{
    bool  isChanged = false;



    if (m_state == nullptr)
    {
        return;
    }

    isChanged = m_state->GetText() != state || m_time->GetText().empty() != time.empty() || m_health != health;
    m_health  = health;

    m_stateDot->SetVisible (health != DriveHealth::Untested);

    m_state->SetText     (state);
    m_state->SetTextRole (isError ? DxuiTextRole::Error : DxuiTextRole::Heading);
    m_time->SetText      (time);

    if (isChanged)
    {
        LayoutAgain();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::LayoutAgain
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestAreaPane::LayoutAgain()
{
    if (!m_isCreating)
    {
        Layout (m_content);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::SetAction
//
//  The button's click calls a copy of `onClick`, since the click can set the
//  button's next one.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestAreaPane::SetAction (const std::wstring & label, bool isPrimary, bool isEnabled, std::function<void()> onClick)
{
    if (m_action == nullptr)
    {
        return;
    }

    m_actionLabel = label;
    m_onAction    = std::move (onClick);

    m_action->SetLabel   (label);
    m_action->SetVariant (isPrimary ? DxuiButton::Variant::Primary : DxuiButton::Variant::Default);
    m_action->SetEnabled (isEnabled);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::SetNote
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestAreaPane::SetNote (const std::wstring & note)
{
    if (m_note != nullptr)
    {
        m_note->SetText (note);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestAreaPane::Tick
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestAreaPane::Tick (int64_t nowMs)
{
    if (m_isVisible && m_results != nullptr)
    {
        m_settings->Tick (nowMs);
        m_results->Tick  (nowMs);
        m_actions->Tick  (nowMs);
    }
}
