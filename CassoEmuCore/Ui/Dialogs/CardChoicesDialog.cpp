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

    if (!m_kids.picks.empty())
    {
        Adopt (*m_kids.conflictPrompt);
    }

    for (size_t i = 0; i < m_kids.picks.size(); i++)
    {
        Adopt (*m_kids.places[i]);
        Adopt (*m_kids.picks[i]);
    }

    if (m_kids.list != nullptr)
    {
        Adopt (*m_kids.statePrompt);
        Adopt (*m_kids.list);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesPanel::Layout
//
//  The conflict rows at the top, then the list to the bottom.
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

    if (!m_kids.picks.empty())
    {
        m_kids.conflictPrompt->Layout (RECT { boundsPx.left, y, boundsPx.right, y + prompt }, scaler);
        y += prompt;

        for (size_t i = 0; i < m_kids.picks.size(); i++)
        {
            m_kids.places[i]->Layout (RECT { boundsPx.left,         y + gap / 4, boundsPx.left + place, y + row - gap / 4 }, scaler);
            m_kids.picks[i]->Layout  (RECT { boundsPx.left + place, y + gap / 4, boundsPx.right,        y + row - gap / 4 }, scaler);
            y += row;
        }

        y += gap;
    }

    if (m_kids.list != nullptr)
    {
        m_kids.statePrompt->Layout (RECT { boundsPx.left, y, boundsPx.right, y + prompt }, scaler);
        y += prompt;

        m_kids.list->Layout (RECT { boundsPx.left, y, boundsPx.right, boundsPx.bottom }, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesDialog::Run
//
//  The height fits the rows, with up to eight in the list before it scrolls.
//  The width fits the longest text in each column.
//
////////////////////////////////////////////////////////////////////////////////

CardDecision CardChoicesDialog::Run (
    HWND                                   owner,
    const IDxuiTheme                     * theme,
    const std::wstring                   & machineName,
    const CardChoices                    & choices,
    const CardReconciler::DifferencesFn  & getDifferences)
{
    constexpr int             kChromeDip   = 120;
    constexpr int             kListRowDip  = 24;
    constexpr int             kMaxListRows = 8;
    HRESULT                   hr           = S_OK;
    CardChoicesDialog         dialog;
    DxuiWindow::CreateParams  params;
    int                       height       = kChromeDip;



    dialog.m_theme          = theme;
    dialog.m_machineName    = machineName;
    dialog.m_choices        = choices;
    dialog.m_getDifferences = getDifferences;

    if (!choices.conflicts.empty())
    {
        height += CardChoicesPanel::kPromptDip + (int) choices.conflicts.size() * CardChoicesPanel::kRowDip + CardChoicesPanel::kGapDip;
    }

    if (!choices.differences.empty())
    {
        height += CardChoicesPanel::kPromptDip + (std::min ((int) choices.differences.size(), kMaxListRows) + 1) * kListRowDip + 8;
    }

    params.title                    = L"Cards changed";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { GetWidthDip (machineName, choices), height };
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
    dialog.ShowModalDialog (kCurrent);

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

int CardChoicesDialog::GetWidthDip (const std::wstring & machineName, const CardChoices & choices)
{
    constexpr int  kCharDip     = 7;
    constexpr int  kCellPadDip  = 24;
    constexpr int  kComboPadDip = 48;
    constexpr int  kEdgeDip     = 64;
    constexpr int  kMinDip      = 640;
    constexpr int  kMaxDip      = 1200;
    size_t         place        = std::wcslen (L"Slot or port");
    size_t         saved        = std::wcslen (L"Saved with");
    size_t         current      = std::wcslen (L"In settings");
    size_t         pick         = 0;
    int            width        = 0;



    if (!choices.conflicts.empty())
    {
        width = (int) std::wcslen (L"This version of Casso changed cards you changed too. Choose the card for each:") * kCharDip;
    }

    for (const MachineCardConflict & conflict : choices.conflicts)
    {
        for (const std::wstring & item : GetPickItems (conflict))
        {
            pick = std::max (pick, item.size());
        }
    }

    width = std::max (width, CardChoicesPanel::kPlaceDip + CardChoicesPanel::kGapDip + (int) pick * kCharDip + kComboPadDip);

    if (!choices.differences.empty())
    {
        width = std::max (width, (int) (std::wcslen (L"The  was saved with other cards. Resume it with them?") + machineName.size()) * kCharDip);

        for (const MachineCardChange & change : choices.differences)
        {
            place   = std::max (place,   TextEncoding::Utf8ToWide (change.place).size());
            saved   = std::max (saved,   TextEncoding::Utf8ToWide (change.saved).size());
            current = std::max (current, TextEncoding::Utf8ToWide (change.current).size());
        }

        width = std::max (width, (int) (place + saved + current) * kCharDip + 3 * kCellPadDip);
    }

    return std::clamp (width + kEdgeDip, kMinDip, kMaxDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesDialog::OnCreate
//
//  Each button reads the picks before the dialog ends; closing it reads
//  none, so m_decision has the user's card for each conflict.
//
////////////////////////////////////////////////////////////////////////////////

void CardChoicesDialog::OnCreate()
{
    CardChoicesPanel::Children         kids;
    std::vector<DxuiListView::Column>  columns;
    DxuiButton                       * resume  = nullptr;
    DxuiButton                       * current = nullptr;
    DxuiButton                       * ok      = nullptr;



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
        pick.SetSelect    ([this] (int) { FillList(); });

        kids.places.push_back (&place);
        kids.picks.push_back  (&pick);
    }

    kids.conflictPrompt = &m_conflictPrompt;

    if (!m_choices.differences.empty())
    {
        m_statePrompt.SetTextRole  (DxuiTextRole::Body);
        m_statePrompt.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
        m_statePrompt.SetText      (std::format (L"The {} was saved with other cards. Resume it with them?", m_machineName));

        columns.push_back ({ L"Slot or port",        0, false, DxuiTextRenderer::HAlign::Left });
        columns.push_back ({ L"Saved with",          0, false, DxuiTextRenderer::HAlign::Left });
        columns.push_back ({ L"In settings",         0, false, DxuiTextRenderer::HAlign::Left });

        m_list.SetTheme          (m_theme);
        m_list.SetOwnerWindow    (GetHwnd());
        m_list.SetShowHeader     (true);
        m_list.SetColumns        (std::move (columns));
        m_list.SetPreciseAutoFit (true);

        kids.statePrompt = &m_statePrompt;
        kids.list        = &m_list;

        FillList();
    }

    m_body = CreateDialogContent<CardChoicesPanel>();
    m_body->Init (kids);

    if (!m_choices.differences.empty())
    {
        resume  = AddDialogButton (L"Resume with the saved cards", kResume);
        current = AddDialogButton (L"Start with the cards in settings", kCurrent);

        resume->SetOnClick ([this]()
        {
            ReadPicks();
            m_decision.isResumingSaved = true;
            EndDialog (kResume);
        });

        current->SetOnClick ([this]()
        {
            ReadPicks();
            EndDialog (kCurrent);
        });
    }
    else
    {
        ok = AddDialogButton (L"OK", IDOK);

        ok->SetOnClick ([this]()
        {
            ReadPicks();
            EndDialog (IDOK);
        });
    }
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





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesDialog::FillList
//
//  The differences for the picks selected in the dropdowns.
//
////////////////////////////////////////////////////////////////////////////////

void CardChoicesDialog::FillList()
{
    std::vector<std::vector<DxuiListView::Cell>>  rows;
    std::vector<MachineCardChange>                differences = m_choices.differences;



    if (m_choices.differences.empty())
    {
        return;
    }

    if (!m_picks.empty() && m_getDifferences)
    {
        ReadPicks();
        differences = m_getDifferences (m_decision.takeStock);
        m_decision.takeStock.clear();
    }

    for (const MachineCardChange & change : differences)
    {
        rows.push_back ({ { TextEncoding::Utf8ToWide (change.place),   false, {} },
                          { TextEncoding::Utf8ToWide (change.saved),   false, {} },
                          { TextEncoding::Utf8ToWide (change.current), false, {} } });
    }

    m_list.SetRows (std::move (rows));
    m_list.UpdateAutoFitFromRows();
    Invalidate();
}
