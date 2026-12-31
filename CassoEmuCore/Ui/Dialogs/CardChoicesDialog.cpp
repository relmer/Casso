#include "Pch.h"

#include "Ui/Dialogs/CardChoicesDialog.h"

#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void CardChoicesPanel::Init (const Children & children)
{
    m_kids = children;

    Adopt (*m_kids.conflictPrompt);

    for (size_t i = 0; i < m_kids.picks.size(); i++)
    {
        Adopt (*m_kids.places[i]);
        Adopt (*m_kids.picks[i]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesPanel::Layout
//
//  The prompt, then a row for each conflict.
//
////////////////////////////////////////////////////////////////////////////////

void CardChoicesPanel::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    int  prompt = scaler.ToPx (kPromptDip);
    int  row    = scaler.ToPx (kRowDip);
    int  place  = scaler.ToPx (kPlaceDip);
    int  gap    = scaler.ToPx (kGapDip);
    int  y      = boundsPx.top;



    SetBounds (boundsPx);

    m_kids.conflictPrompt->Layout (RECT { boundsPx.left, y, boundsPx.right, y + prompt }, scaler);
    y += prompt;

    for (size_t i = 0; i < m_kids.picks.size(); i++)
    {
        m_kids.places[i]->Layout (RECT { boundsPx.left,         y + gap / 4, boundsPx.left + place, y + row - gap / 4 }, scaler);
        m_kids.picks[i]->Layout  (RECT { boundsPx.left + place, y + gap / 4, boundsPx.right,        y + row - gap / 4 }, scaler);
        y += row;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesDialog::Run
//
//  The height fits the rows, and the width the longest text.
//
////////////////////////////////////////////////////////////////////////////////

CardDecision CardChoicesDialog::Run (
    HWND                 owner,
    const IDxuiTheme   * theme,
    const CardChoices  & choices)
{
    constexpr int             kChromeDip = 120;
    HRESULT                   hr         = S_OK;
    CardChoicesDialog         dialog;
    DxuiWindow::CreateParams  params;
    int                       height     = kChromeDip;



    dialog.m_theme   = theme;
    dialog.m_choices = choices;

    height += CardChoicesPanel::kPromptDip + (int) choices.conflicts.size() * CardChoicesPanel::kRowDip + CardChoicesPanel::kGapDip;

    params.title                    = L"Cards changed";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { GetWidthDip (choices), height };
    params.minSizeDip               = { 480, height };
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = owner != nullptr ? DxuiWindowPlacement::CenteredOnOwner : DxuiWindowPlacement::CenteredOnScreen;

    hr = dialog.Create (params);

    if (FAILED (hr))
    {
        return CardDecision();
    }

    dialog.SetTheme (theme);
    dialog.ShowModalDialog (IDCANCEL);

    return dialog.m_decision;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesDialog::GetPickItems
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CardChoicesDialog::GetPickItems (const MachineCardConflict & conflict)
{
    return { L"Yours: "        + TextEncoding::Utf8ToWide (conflict.user),
             L"This version: " + TextEncoding::Utf8ToWide (conflict.stock) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesDialog::GetWidthDip
//
////////////////////////////////////////////////////////////////////////////////

int CardChoicesDialog::GetWidthDip (const CardChoices & choices)
{
    constexpr int  kCharDip     = 7;
    constexpr int  kComboPadDip = 48;
    constexpr int  kEdgeDip     = 64;
    constexpr int  kMinDip      = 640;
    constexpr int  kMaxDip      = 1200;
    size_t         pick         = 0;
    int            width        = 0;



    width = (int) std::wcslen (L"This version of Casso changed cards you changed too. Choose the card for each:") * kCharDip;

    for (const MachineCardConflict & conflict : choices.conflicts)
    {
        for (const std::wstring & item : GetPickItems (conflict))
        {
            pick = std::max (pick, item.size());
        }
    }

    width = std::max (width, CardChoicesPanel::kPlaceDip + CardChoicesPanel::kGapDip + (int) pick * kCharDip + kComboPadDip);

    return std::clamp (width + kEdgeDip, kMinDip, kMaxDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesDialog::OnCreate
//
//  OK reads the picks before the dialog ends. Closing it doesn't read them,
//  so m_decision has the user's card for each conflict.
//
////////////////////////////////////////////////////////////////////////////////

void CardChoicesDialog::OnCreate()
{
    CardChoicesPanel::Children    kids;
    DxuiButton                  * ok   = nullptr;



    m_conflictPrompt.SetTextRole  (DxuiTextRole::Body);
    m_conflictPrompt.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    m_conflictPrompt.SetText      (L"This version of Casso changed cards you changed too. Choose the card for each:");

    for (const MachineCardConflict & conflict : m_choices.conflicts)
    {
        DxuiLabel     & place = m_places.emplace_back();
        DxuiComboBox  & pick  = m_picks.emplace_back();



        place.SetTextRole  (DxuiTextRole::Body);
        place.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
        place.SetText      (TextEncoding::Utf8ToWide (conflict.place));

        pick.SetPopupHost (GetPopupHost());
        pick.SetItems     (GetPickItems (conflict));
        pick.SetSelected  (0);

        kids.places.push_back (&place);
        kids.picks.push_back  (&pick);
    }

    kids.conflictPrompt = &m_conflictPrompt;

    m_body = CreateDialogContent<CardChoicesPanel>();
    m_body->Init (kids);

    ok = AddDialogButton (L"OK", IDOK);

    ok->SetOnClick ([this]()
    {
        ReadPicks();
        EndDialog (IDOK);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesDialog::ReadPicks
//
////////////////////////////////////////////////////////////////////////////////

void CardChoicesDialog::ReadPicks()
{
    m_decision.takeStock.clear();

    for (const DxuiComboBox & pick : m_picks)
    {
        m_decision.takeStock.push_back (pick.GetSelectedIndex() == 1);
    }
}
