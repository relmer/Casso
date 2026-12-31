#include "Pch.h"

#include "CassoExplorer/Window/DrivePage.h"
#include "CassoExplorer/Model/DriveTestConnections.h"
#include "CassoLink/Diagnostics/DiagnosticStore.h"
#include "Core/TextEncoding.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::DrivePage
//
////////////////////////////////////////////////////////////////////////////////

DrivePage::DrivePage (IDriveTestHost & host, DriveTestServices & services)
    : DriveTestFormPane (host),
      m_services        (services)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::Open
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::Open (const std::string & driveId)
{
    m_driveId = driveId;

    Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::Refresh
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::Refresh()
{
    if (IsShowing())
    {
        RequestRebuild();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::CreateControls
//
//  The model is set from the catalog first. The drive's commands are enabled
//  while the drive is detected on a connected computer.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::CreateControls()
{
    DiagnosticStore                  & store       = *m_services.store;
    const Drive                      * drive       = store.FindDrive (m_driveId);
    const Computer                   * computer    = nullptr;
    bool                               isConnected = false;
    const DriveRunsByDrive           & runs        = m_services.getRuns();
    auto                               found       = runs.find (m_driveId);
    DiskDiagnosis                      diagnosis;



    m_tiles.clear();
    m_groups.clear();

    m_verdict = Verdict();
    m_noTests = nullptr;

    if (drive == nullptr)
    {
        return;
    }

    m_cause     = CauseChecklist::FindDriveTopic (runs, m_driveId);
    diagnosis   = DiskDiagnosis::Build (runs, store.GetCatalog());
    computer    = drive->computerId.empty() ? nullptr : store.FindComputer (drive->computerId);
    isConnected = m_services.connections->GetConnectedComputerIds().contains (drive->computerId);

    m_model.Set (*drive, computer, isConnected, (found != runs.end()) ? found->second : std::vector<DiagnosticRun>(), m_services.getRunState (m_driveId), diagnosis);
    m_model.SetDiagnosis (store.GetCatalog(), diagnosis);

    CreateHeader (m_model.GetHeader(), [this] (const std::wstring & label) { Rename (label); }, nullptr);

    if (!m_model.HasTests())
    {
        m_noTests = CreateLabel (m_model.GetNoTestsText(), DxuiTextRole::Muted);
        return;
    }

    CreateVerdict (m_model.GetVerdict());

    for (const DriveCheckTile & tile : m_model.GetTiles())
    {
        m_tiles.push_back (CreateTile (tile));
    }

    m_groups.push_back (CreateGroup (DrivePageModel::GetSingleTestsHeadingText(), DriveButtonGroup::DriveTests));
    m_groups.push_back (CreateGroup (DrivePageModel::GetDiskTestsHeadingText(),   DriveButtonGroup::DiskTests));
    m_groups.push_back (CreateGroup (DrivePageModel::GetToolsHeadingText(),       DriveButtonGroup::Tools));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::ApplyPending
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::ApplyPending()
{
    std::function<void()>  pending = std::move (m_pending);



    m_pending = nullptr;

    if (pending)
    {
        pending();
        return;
    }

    DriveTestFormPane::ApplyPending();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::RunLater
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::RunLater (const CheckFn & fn, DriveCheck check)
{
    if (fn)
    {
        m_pending = [fn, check]() { fn (check); };

        m_host.Invalidate();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::CreateVerdict
//
//  The card is created first, so its text and buttons are drawn on it.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::CreateVerdict (const DriveVerdict & verdict)
{
    m_verdict.card = m_panel->CreateChild<DriveTestTile>();

    m_verdict.card->Set             (verdict.heading, std::wstring(), verdict.health);
    m_verdict.card->SetTitleFontDip (kHeadingFontDip);
    m_verdict.card->SetDetail       (verdict.findingText);

    m_verdict.finding = verdict.findingText.empty() ? nullptr : CreateLabel (verdict.findingText);
    m_verdict.advice  = verdict.adviceText.empty()  ? nullptr : CreateLabel (verdict.adviceText);
    if (m_cause.has_value())
    {
        m_verdict.cause = m_panel->CreateChild<DxuiButton> (CauseChecklist::GetOpenText (m_services.getRuns(), *m_cause));
        m_verdict.cause->SetVariant (DxuiButton::Variant::Primary);
        m_verdict.cause->SetOnClick ([this]()
        {
            m_pending = [this, topic = *m_cause]() { if (m_services.openCause) { m_services.openCause (topic); } };
            m_host.Invalidate();
        });

        AddStop (*m_verdict.cause);
    }

    m_verdict.verify  = verdict.verifyText.empty()  ? nullptr : CreateLabel (verdict.verifyText, DxuiTextRole::Muted);

    for (const DriveVerifyStep & each : verdict.steps)
    {
        m_verdict.steps.push_back (CreateStep (each));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::CreateStep
//
//  The full suite's button calls the action handler. The alignment test's
//  starts the test after the message about its disk, as a tile's button does.
//
////////////////////////////////////////////////////////////////////////////////

DrivePage::StepRow DrivePage::CreateStep (const DriveVerifyStep & each)
{
    StepRow      row;
    DriveAction  action = each.action;



    row.label      = CreateLabel (each.text);
    row.buttonText = each.buttonText;

    row.label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    if (!each.buttonText.empty())
    {
        row.button = m_panel->CreateChild<DxuiButton> (each.buttonText);

        row.button->SetEnabled (each.isEnabled);
        row.button->SetVariant (each.isPrimary ? DxuiButton::Variant::Primary : DxuiButton::Variant::Default);
        row.button->SetOnClick ([this, action]()
        {
            if (action == DriveAction::Alignment)
            {
                RunLater (m_onRetest, DriveCheck::Alignment);
            }
            else if (m_onAction)
            {
                m_onAction (action);
            }
        });

        AddStop (*row.button);
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::CreateTile
//
////////////////////////////////////////////////////////////////////////////////

DrivePage::Tile DrivePage::CreateTile (const DriveCheckTile & each)
{
    Tile        tile;
    DriveCheck  check = each.check;



    tile.card = m_panel->CreateChild<DriveTestTile>();
    tile.card->Set    (each.name, each.statusText, each.health);
    tile.card->SetTip (each.tipText, m_host.GetPopupHost());
    tile.card->SetDetail (each.graph.valueText.empty() ? each.reasonText : each.graph.valueText);

    if (each.hasHistory)
    {
        tile.card->SetOnOpen ([this, check]() { RunLater (m_onHistory, check); });

        AddStop (*tile.card);
    }

    if (each.graph.kind != DriveGraphKind::None)
    {
        tile.graph  = m_panel->CreateChild<DriveCheckGraphView>();
        tile.graphH = DriveCheckGraphView::GetHeightDip (each.graph.kind);
        tile.graph->Set (each.graph);
    }

    tile.isTextFirst = each.graph.kind == DriveGraphKind::Tracks;

    tile.reason = each.reasonText.empty() ? nullptr : CreateLabel (each.reasonText);
    tile.next   = each.nextText.empty()   ? nullptr : CreateLabel (each.nextText, DxuiTextRole::Muted);
    tile.note   = each.noteText.empty()   ? nullptr : CreateLabel (each.noteText, DxuiTextRole::Muted);

    if (tile.note != nullptr)
    {
        tile.note->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    if (each.hasRetest || each.hasRun)
    {
        tile.buttonText = each.hasRetest ? kRetestText : kRunText;
        tile.retest     = m_panel->CreateChild<DxuiButton> (tile.buttonText);
        tile.retest->SetEnabled (each.canRetest);
        tile.retest->SetOnClick ([this, check]() { RunLater (m_onRetest, check); });

        AddStop (*tile.retest);
    }

    return tile;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::CreateGroup
//
////////////////////////////////////////////////////////////////////////////////

DrivePage::Group DrivePage::CreateGroup (const std::wstring & heading, DriveButtonGroup kind)
{
    Group  group;
    bool   isFirstErasing = kind == DriveButtonGroup::DriveTests;



    group.heading = CreateSectionHeading (heading);

    //  The full suite is the first button of the page. A row with no buttons
    //  isn't made.
    for (bool isErasing : { isFirstErasing, !isFirstErasing })
    {
        bool  hasButtons = std::ranges::any_of (m_model.GetButtons(), [kind, isErasing] (const DriveActionButton & each)
        {
            return each.group == kind && each.isErasing == isErasing;
        });

        if (hasButtons)
        {
            group.rows.push_back (CreateRow (kind, isErasing));
        }
    }

    return group;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::CreateRow
//
////////////////////////////////////////////////////////////////////////////////

DrivePage::ButtonRow DrivePage::CreateRow (DriveButtonGroup kind, bool isErasing)
{
    ButtonRow  row;



    row.label = CreateLabel (isErasing ? kErasesText : kReadsText, DxuiTextRole::Muted);
    row.label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);

    for (const DriveActionButton & each : m_model.GetButtons())
    {
        if (each.group != kind || each.isErasing != isErasing)
        {
            continue;
        }

        row.buttons.push_back (CreateActionButton (each));
        row.texts.push_back   (each.label);

        if (each.action == DriveAction::FullSuite)
        {
            row.buttons.back()->SetVariant (DxuiButton::Variant::Primary);
        }
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::CreateActionButton
//
//  A button that calls the action handler with the command, and is a stop.
//
////////////////////////////////////////////////////////////////////////////////

DxuiButton * DrivePage::CreateActionButton (const DriveActionButton & each)
{
    DxuiButton  * button = m_panel->CreateChild<DxuiButton> (each.label);
    DriveAction   action = each.action;



    button->SetEnabled (each.isEnabled);
    button->SetOnClick ([this, action]()
    {
        if (m_onAction)
        {
            m_onAction (action);
        }
    });

    AddStop (*button);

    return button;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::PlaceControls
//
//
//  The header, the tiles in two columns, and the groups of buttons. A drive
//  with no tests has the note under the header.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::PlaceControls (int left, int right, int top)
{
    int  rowH  = ToPx (kRowHeightDip);



    if (m_noTests == nullptr && m_groups.empty())
    {
        return;
    }

    top = PlaceHeader (left, right, top) + ToPx (kSectionGapDip);

    if (m_noTests != nullptr)
    {
        m_panel->PlaceChild (*m_noTests, RECT { left, top, right, top + rowH });
        return;
    }

    top = PlaceVerdict (left, right, top) + ToPx (kTileGapDip);
    top = PlaceTiles (left, right, top) + ToPx (kSectionGapDip);

    for (const Group & group : m_groups)
    {
        top = PlaceGroup (group, left, right, top) + ToPx (kSectionGapDip);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::PlaceVerdict
//
//  The finding and the next step are under the heading, then the steps that
//  verify the drive, each with its button at the right edge. Returns the
//  bottom of the card.
//
////////////////////////////////////////////////////////////////////////////////

int DrivePage::PlaceVerdict (int left, int right, int top)
{
    int   pad           = ToPx (DriveTestTile::kPadDip);
    int   gap           = ToPx (kRowGapDip);
    int   rowH          = ToPx (kRowHeightDip);
    int   textL         = left + DriveTestTile::GetTextInsetPx (m_host.GetScaler());
    int   textR         = right - pad;
    int   at            = top + pad + ToPx (DriveTestTile::kLineDip);
    bool  isCausePlaced = false;



    if (m_verdict.card == nullptr)
    {
        return top;
    }

    for (DxuiLabel * label : { m_verdict.finding, m_verdict.advice, m_verdict.verify })
    {
        if (label != nullptr)
        {
            int  textH = GetTextHeightPx (*label, textR - textL);

            //  The steps are a section of the card, apart from the finding.
            at += (label == m_verdict.verify && at > top + pad + ToPx (DriveTestTile::kLineDip)) ? pad : gap;

            m_panel->PlaceChild (*label, RECT { textL, at, textR, at + textH });
            at += textH;
        }

        if (label == m_verdict.advice && m_verdict.cause != nullptr && !isCausePlaced)
        {
            at += gap;

            m_panel->PlaceChild (*m_verdict.cause, RECT { textL, at, textL + GetButtonWidthPx (m_verdict.cause->GetAccessibleName()), at + rowH });
            at += rowH;

            isCausePlaced = true;
        }
    }

    for (const StepRow & row : m_verdict.steps)
    {
        int  buttonL = (row.button != nullptr) ? textR - GetButtonWidthPx (row.buttonText) : textR;

        at += gap;

        m_panel->PlaceChild (*row.label, RECT { textL, at, buttonL - gap, at + rowH });

        if (row.button != nullptr)
        {
            m_panel->PlaceChild (*row.button, RECT { buttonL, at, textR, at + rowH });
        }

        at += rowH;
    }

    m_panel->PlaceChild (*m_verdict.card, RECT { left, top, right, at + pad });

    return at + pad;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::PlaceTiles
//
//
//  Tiles in a row are as tall as the tallest of them. Returns the bottom of the
//  last row.
//
////////////////////////////////////////////////////////////////////////////////

int DrivePage::PlaceTiles (int left, int right, int top)
{
    int  gap    = ToPx (kTileGapDip);
    int  width  = (std::max) (0, (right - left - gap) / kTileColumns);
    int  height = 0;



    for (size_t first = 0; first < m_tiles.size(); first += kTileColumns)
    {
        size_t  end = (std::min) (m_tiles.size(), first + kTileColumns);



        top   += (first == 0) ? 0 : gap;
        height = 0;

        for (bool isMeasured : { false, true })
        {
            for (size_t index = first; index < end; index++)
            {
                int  x = left + (int) (index - first) * (width + gap);



                height = (std::max) (height, PlaceTile (m_tiles[index], x, x + width, top, isMeasured ? height : 0));
            }
        }

        top += height;
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::PlaceTile
//
//
//  The graph, the reason, and the next step are under the first line, and the
//  note and the button are at the bottom of the card. Returns the height the tile needs, or
//  `height` when that is taller.
//
////////////////////////////////////////////////////////////////////////////////

int DrivePage::PlaceTile (const Tile & tile, int left, int right, int top, int height)
{
    int                                          pad    = ToPx (DriveTestTile::kPadDip);
    int                                          gap    = ToPx (kRowGapDip);
    int                                          rowH   = ToPx (kRowHeightDip);
    int                                          textL  = left + DriveTestTile::GetTextInsetPx (m_host.GetScaler());
    int                                          textR  = right - pad;
    int                                          at     = top + pad + ToPx (DriveTestTile::kLineDip);
    int                                          action = 0;
    std::vector<std::pair<IDxuiControl *, int>>  parts;



    //  A strip is under its text, and a bar has its value, so its text is
    //  under it.
    for (DxuiLabel * label : { tile.reason, tile.next })
    {
        if (label != nullptr)
        {
            parts.push_back ({ label, GetTextHeightPx (*label, textR - textL) });
        }
    }

    if (tile.graph != nullptr)
    {
        parts.insert (parts.begin() + ((tile.isTextFirst && tile.reason != nullptr) ? 1 : 0), { tile.graph, ToPx (tile.graphH) });
    }

    for (const auto & [control, partH] : parts)
    {
        m_panel->PlaceChild (*control, RECT { textL, at + gap, textR, at + gap + partH });
        at += gap + partH;
    }

    height = (std::max) (height, at - top + pad + (tile.retest != nullptr ? gap + rowH : 0));
    action = top + height - pad - rowH;

    if (tile.retest != nullptr)
    {
        int  buttonL = textR - GetButtonWidthPx (tile.buttonText);



        m_panel->PlaceChild (*tile.retest, RECT { buttonL, action, textR, action + rowH });

        if (tile.note != nullptr)
        {
            m_panel->PlaceChild (*tile.note, RECT { textL, action, buttonL - gap, action + rowH });
        }
    }

    m_panel->PlaceChild (*tile.card, RECT { left, top, right, top + height });

    return height;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::PlaceGroup
//
//
//  Returns the bottom of the last row.
//
////////////////////////////////////////////////////////////////////////////////

int DrivePage::PlaceGroup (const Group & group, int left, int right, int top)
{
    m_panel->PlaceChild (*group.heading, RECT { left, top, right, top + ToPx (kHeadingHeightDip) });
    top += ToPx (kHeadingHeightDip);

    for (const ButtonRow & row : group.rows)
    {
        top = PlaceRow (row, left, right, top + ToPx (kRowGapDip));
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::PlaceRow
//
//
//  The buttons are under the row's label and wrap at the right edge.
//
////////////////////////////////////////////////////////////////////////////////

int DrivePage::PlaceRow (const ButtonRow & row, int left, int right, int top)
{
    int  gap     = ToPx (kRowGapDip);
    int  rowH    = ToPx (kRowHeightDip);
    int  buttonL = left;
    int  x       = buttonL;
    int  buttonW = 0;



    m_panel->PlaceChild (*row.label, RECT { left, top, right, top + ToPx (kRowLabelHeightDip) });
    top += ToPx (kRowLabelHeightDip);

    for (size_t index = 0; index < row.buttons.size(); index++)
    {
        buttonW = GetButtonWidthPx (row.texts[index]);

        if (x > buttonL && x + buttonW > right)
        {
            x    = buttonL;
            top += rowH + gap;
        }

        m_panel->PlaceChild (*row.buttons[index], RECT { x, top, x + buttonW, top + rowH });
        x += buttonW + ToPx (kButtonGapDip);
    }

    return top + rowH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::Rename
//
//  The label is changed and saved when a rename ends, and the window
//  refreshes its tree.
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::Rename (const std::wstring & label)
{
    HRESULT  hr = S_OK;



    hr = m_services.store->RenameDrive (m_driveId, TextEncoding::WideToUtf8 (label));
    CHR (hr);

    hr = m_services.store->Save();
    CHR (hr);

    m_services.onChanged (std::wstring());

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::ShowTests
//
////////////////////////////////////////////////////////////////////////////////

void DrivePage::ShowTests (bool isShown)
{
    if (m_panel != nullptr)
    {
        m_panel->SetScrollPosPx (isShown ? m_panel->GetMaxScrollPosPx() : 0);
        Layout (m_content);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::GetSummaryRect
//
//  The page above the first group of buttons.
//
////////////////////////////////////////////////////////////////////////////////

RECT DrivePage::GetSummaryRect() const
{
    RECT  rect = {};



    if (m_panel != nullptr && !m_groups.empty())
    {
        rect        = m_panel->GetBounds();
        rect.bottom = GetGroupRect (m_groups.front()).top - ToPx (kSectionGapDip) / 2;
    }

    return ClipToPanel (rect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::GetTestsRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DrivePage::GetTestsRect() const
{
    RECT  rect  = {};
    RECT  group = {};



    for (const Group & each : m_groups)
    {
        group = GetGroupRect (each);
        UnionRect (&rect, &rect, &group);
    }

    return ClipToPanel (rect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::GetDriveTestsRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DrivePage::GetDriveTestsRect() const
{
    return m_groups.empty() ? RECT {} : ClipToPanel (GetGroupRect (m_groups.front()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrivePage::GetGroupRect
//
//  With a margin around the controls.
//
////////////////////////////////////////////////////////////////////////////////

RECT DrivePage::GetGroupRect (const Group & group) const
{
    RECT  rect  = group.heading->GetBounds();
    RECT  other = {};
    int   gap   = ToPx (kButtonGapDip);



    for (const ButtonRow & row : group.rows)
    {
        for (const DxuiButton * button : row.buttons)
        {
            other = button->GetBounds();
            UnionRect (&rect, &rect, &other);
        }
    }

    InflateRect (&rect, gap, gap);

    return rect;
}





