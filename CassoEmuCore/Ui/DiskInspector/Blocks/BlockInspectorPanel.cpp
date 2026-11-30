#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Ui/DiskInspector/Blocks/BlockCellColors.h"
#include "Ui/DiskInspector/Blocks/BlockDifferencesView.h"
#include "Ui/DiskInspector/Blocks/BlockFieldsView.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderView.h"
#include "Ui/DiskInspector/Blocks/BlockHexView.h"
#include "Ui/DiskInspector/Blocks/BlockImageTabs.h"
#include "Ui/DiskInspector/Blocks/BlockInspectorPanel.h"
#include "Ui/DiskInspector/Blocks/BlockIssuesView.h"
#include "Ui/DiskInspector/Blocks/BlockMapGrid.h"
#include "Ui/DiskInspector/Blocks/BlockMapView.h"
#include "Ui/DiskInspector/Components/InspectorCommands.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"
#include "Ui/DiskInspector/FloatingGroup.h"
#include "Ui/DiskInspector/InspectorMarquee.h"
#include "Ui/DiskInspector/OverlayChip.h"
#include "Ui/DiskInspector/ZoomStops.h"
#include "Core/NumberFormat.h"





static constexpr int      s_kGroupDip       = 36;
static constexpr int      s_kGroupPadDip    = 4;
static constexpr int      s_kGroupGapDip    = 6;
static constexpr int      s_kInsetDip       = 4;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::BlockInspectorPanel
//
////////////////////////////////////////////////////////////////////////////////

BlockInspectorPanel::BlockInspectorPanel()  = default;
BlockInspectorPanel::~BlockInspectorPanel() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::Init
//
//  The grid is created before its corner groups, so the groups are in front
//  of it and take the pointer first.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::Init (BlockInspectorModel * model, BlockInspectorWorker * worker, const IDxuiTheme * theme, HWND hwnd, IDxuiTextRenderer * text,
                                const InspectorCommands * commands)
{
    m_model    = model;
    m_text     = text;
    m_theme    = theme;
    m_commands = commands;

    if (const DxuiTheme * dxuiTheme = dynamic_cast<const DxuiTheme *> (theme))
    {
        m_viewContext.palette = DiskInspectorPalette::Resolve (*dxuiTheme);
        m_hexPane.SetDifferenceArgb (m_viewContext.palette.colors.difference);
    }

    m_jobs.SetWorker   (worker);
    m_jobs.SetOnQueued ([this] ()
    {
        UpdateBusy();

        if (m_onQueued)
        {
            m_onQueued();
        }
    });

    if (commands != nullptr && commands->goTo != nullptr)
    {
        m_tools = CreateChild<DxuiToolbar>();
        m_tools->SetTextRenderer (text);
        SetToolEntries (false);
    }

    m_map = CreateChild<BlockMapView>();
    m_map->SetModel    (model);
    m_map->SetZoomable (true);
    m_map->SetOnSelect ([this] (uint32_t block) { m_selector.SelectMapBlock (block); });
    m_map->SetOnOpen   ([this] (uint32_t block) { OpenBlock (block); });
    m_map->SetOnHover  ([this] (const std::wstring & value)
    {
        if (m_onHint)
        {
            m_onHint (value);
        }
    });

    InitCorners();
    InitImageTabs();
    m_imageTabs->SetOnImage ([this] (int image) { SetActiveImage (image == 1); });

    m_contents.Create      (*this, m_model, theme, hwnd, m_text);
    m_contents.SetOnSelect ([this] (int item) { m_selector.SelectItem (item); });

    m_selector.Init (m_model, &m_contents, m_map, &m_jobs, [this] () { Refresh(); });

    InitBlockArea();
    InitTabs();

    m_compareNotice = CreateChild<DxuiInfoBar>();
    m_compareNotice->SetVisible  (false);
    m_compareNotice->SetSeverity (DxuiInfoBar::Severity::Info);

    m_notice = CreateChild<DxuiInfoBar>();
    m_notice->SetVisible  (false);
    m_notice->SetOnAction ([this] (size_t)
    {
        if (m_onRepair)
        {
            m_onRepair();
        }
    });

    InitHexMenu (hwnd);

    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::InitHexMenu
//
//  While comparing, A's hex menu can take the other image's block.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::InitHexMenu (HWND hwnd)
{
    m_hexPane.GetHexView().SetOwnerWindow  (hwnd);

    m_hexPane.GetHexView().SetOnContextMenu ([this, hwnd] (POINT atDip)
    {
        DxuiHwndSource *                host = DxuiHwndSource::FromHwnd (hwnd);
        std::vector<DxuiPopupMenuItem>  items;
        std::shared_ptr<DxuiCommand>    copy = std::make_shared<DxuiCommand>();



        if (host == nullptr)
        {
            return;
        }

        m_hexPane.GetHexView().BuildContextMenu (items);

        if (m_model->IsComparing())
        {
            copy->label     = L"Copy block from \"" + BlockHeaderText::GetOtherName (*m_model) + L"\"";
            copy->isEnabled = [this] () { return !IsBusy() && m_model->IsDifferent (m_model->GetBlock()); };
            copy->dispatch  = [this] () { if (!IsBusy() && m_model->UseOtherBlock (m_model->GetBlock())) { Refresh(); } };

            items.push_back (DxuiPopupMenuItem::ForSeparator());
            items.push_back (DxuiPopupMenuItem::ForCommand (copy));
        }

        DxuiContextMenu::Show (*host, atDip.x, atDip.y, std::move (items));
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SetNotice
//
//  The infobar over the tabs, laid out again when its text or its button
//  changes. Empty text hides it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SetNotice (const std::wstring & text, bool isBad, bool canRepair, ActionFn onRepair)
{
    bool  isChanged = text != m_notice->GetText() || m_notice->IsVisible() == text.empty() || (m_notice->GetActionCount() > 0) != canRepair;



    m_onRepair = std::move (onRepair);

    m_issues->SetRepair (canRepair, [this] () { if (m_onRepair) { m_onRepair(); } });

    if (!isChanged)
    {
        return;
    }

    m_notice->SetText     (text);
    m_notice->SetVisible  (!text.empty());
    m_notice->SetSeverity (isBad ? DxuiInfoBar::Severity::Error : DxuiInfoBar::Severity::Warning);
    m_notice->SetActions  (canRepair ? vector<std::wstring> { L"Repair..." } : vector<std::wstring>());

    Layout (GetBounds(), m_scaler);
    NotifyChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::NotifyChanged
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::NotifyChanged() const
{
    if (m_onChanged)
    {
        m_onChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::InitCorners
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::InitCorners()
{
    m_chipsGroup  = CreateChild<FloatingGroup>();
    m_zoomControl = CreateChild<DxuiZoomControl>();
    m_filesChip   = m_chipsGroup->CreateChild<OverlayChip> (L"Files");
    m_diffsChip   = m_chipsGroup->CreateChild<OverlayChip> (L"Differences");

    m_diffsChip->SetVisible (false);

    m_filesChip->SetOnChange ([this] (bool isOn) { SetFilesOn (isOn); });
    m_map->SetFilesColored   (m_isFilesOn);
    m_diffsChip->SetOnChange ([this] (bool isOn) { SetDiffsOn (isOn); });

    m_zoomControl->SetOnZoom ([this] (double zoom) { m_map->ZoomTo (zoom); });
    m_zoomControl->SetOnStep ([this] (double zoom, int steps) { return ZoomStops::Step (m_map->GetZoomStops(), zoom, steps); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::UpdateZoom
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::UpdateZoom (HWND owner)
{
    if (m_zoomControl == nullptr)
    {
        return false;
    }

    m_zoomControl->SetRange (1.0, std::max (m_map->GetMostZoom(), 1.0), true);

    return m_zoomControl->Follow (owner, m_map->GetZoom(), (int64_t) GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::InitBlockArea
//
//  The header line, whose path links select their rows, and the hex view
//  beside the fields.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::InitBlockArea()
{
    m_header.Create (*this, [this] (int64_t delta) { m_selector.Step (delta); }, [this] () { if (m_onCopy) { m_onCopy(); } }, [this] () { m_jobs.CancelJobs(); }, m_text);
    m_header.SetOnPathLink ([this] (size_t index) { m_selector.SelectPathPart (index); });

    m_hexPane.Create (*this);

    InitHexEvents();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::InitHexEvents
//
//  A click on a block number in the hex view or the fields selects the
//  block, as a click on the map does.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::InitHexEvents()
{
    BlockHexView     & hex    = m_hexPane.GetHexView();
    BlockFieldsView  & fields = m_hexPane.GetFields();



    hex.GetHostEdit().SetOnType ([this] (uint64_t offset, bool isHex, bool isHigh, wchar_t ch) { return OnType (offset, isHex, isHigh, ch); });
    hex.SetOnNavigate   ([this] (const DxuiKeyEvent & ev) { return OnNavigateKey (ev); });
    hex.SetOnClick      ([this] (uint64_t offset)
    {
        bool      isB = false;
        uint32_t  at  = 0;



        if (!IsBusy() && m_model->IsLoaded (m_model->GetBlock()) && m_hexPane.ToBlockOffset (offset, isB, at) && !isB && m_model->TryFollowLink ((int) at))
        {
            m_selector.SelectModelBlock();
        }
    });

    //  A double-click on a byte starts editing with the caret on it.
    hex.SetOnOpen ([this] (uint64_t offset)
    {
        if (!m_isEditing && !IsBusy() && m_model->IsOpen())
        {
            SetEditing (true);
            m_hexPane.GetHexView().GoToOffset (offset);
        }
    });

    fields.SetOnHover ([this] (const BlockField * field)
    {
        if (!IsBusy())
        {
            m_hexPane.MarkField (*m_model, field);
            NotifyChanged();
        }
    });

    fields.SetOnFollow ([this] (const BlockField * field)
    {
        if (field != nullptr && field->link != BlockField::kNoLink && !IsBusy())
        {
            m_selector.SelectBlock ((uint32_t) field->link);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::InitTabs
//
//  Contents, and while comparing, Differences. A row selected in the
//  Differences list goes to its block, as F8 does.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::InitTabs()
{
    m_tabs = CreateChild<DxuiTabStrip>();
    m_tabs->SetTabs     ({ { {}, L"Contents" } });
    m_tabs->SetSelected (0);
    m_tabs->SetOnChange ([this] (int index) { ShowTab (index == 0 ? Tab::Contents : index == 1 ? Tab::Issues : Tab::Differences); });

    m_issues = CreateChild<BlockIssuesView> (m_viewContext, *m_model);
    m_issues->SetVisible (false);
    m_issues->SetOnIssue ([this] (const vector<uint32_t> & blocks) { m_selector.SelectBlocks (blocks); });

    m_diffs = CreateChild<BlockDifferencesView> (m_viewContext, *m_model);
    m_diffs->SetVisible  (false);
    m_diffs->SetOnPair   ([this] (const BlockDifferenceItem & item) { SelectDifference (item); });

    //  A search filters Contents, so typing in the search box selects the
    //  Contents tab.
    m_contents.SetOnQuery ([this] ()
    {
        if (m_tab != Tab::Contents)
        {
            ShowTab (Tab::Contents);
        }
    });

    //  Dates and Location change the rows, and the blocks they cover.
    m_diffs->SetOnOptionsChanged ([this] () { Refresh(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SetToolEntries
//
//  Back, Forward, Go to, Edit, Save and Compare with..., and while
//  comparing, the previous and next difference buttons around the count of
//  differences, and End comparison.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SetToolEntries (bool isComparing)
{
    vector<DxuiToolbar::Entry>  entries;
    int                         group   = 0;



    m_isToolsCompare = isComparing;

    if (m_tools == nullptr || m_commands == nullptr)
    {
        return;
    }

    for (const InspectorCommands::Command & command : { m_commands->back, m_commands->forward })
    {
        if (command != nullptr)
        {
            DxuiToolbar::Entry  entry = { command, DxuiToolbar::Kind::Command, group };

            entry.iconOnly = command->glyph != nullptr;
            entries.push_back (entry);
        }
    }

    for (const InspectorCommands::Command & command : { m_commands->goTo, m_commands->editSector, m_commands->save, m_commands->compareWith })
    {
        if (command != nullptr)
        {
            entries.push_back ({ command, DxuiToolbar::Kind::Command, ++group });
        }
    }

    if (isComparing && m_commands->previousDifference != nullptr && m_commands->nextDifference != nullptr && m_commands->differenceCount != nullptr)
    {
        DxuiToolbar::Entry  previous = { m_commands->previousDifference, DxuiToolbar::Kind::Command, ++group };
        DxuiToolbar::Entry  next     = { m_commands->nextDifference,     DxuiToolbar::Kind::Command, group };

        previous.iconOnly = true;
        next.iconOnly     = true;

        entries.push_back (previous);
        entries.push_back ({ m_commands->differenceCount, DxuiToolbar::Kind::Command, group });
        entries.push_back (next);

        if (m_commands->endComparison != nullptr)
        {
            entries.push_back ({ m_commands->endComparison, DxuiToolbar::Kind::Command, group });
        }
    }

    m_tools->SetEntries (std::move (entries));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::InitImageTabs
//
//  A click on a partition's segment selects its volume's Contents row, so
//  the map changes to that volume.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::InitImageTabs()
{
    m_imageTabs = CreateChild<BlockImageTabs>();
    m_imageTabs->SetVisible (false);
    m_imageTabs->SetOnBand  ([this] (int band)
    {
        const BlockContentsTree  & tree   = m_contents.GetTree();
        int                        volume = band >= 0 && (size_t) band < GetActiveModel().GetBands().size() ? GetActiveModel().GetBands()[(size_t) band].volume : -1;



        for (size_t item = 0; item < tree.GetItemCount() && volume >= 0; item++)
        {
            if (tree.GetItem ((int) item).kind == BlockContentsItem::Kind::Volume && tree.GetItem ((int) item).volume == volume)
            {
                m_selector.SelectItem ((int) item);
                return;
            }
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::PlaceMap
//
//  For a card, the map draws the partition with the current block; a
//  block outside every partition, such as the partition map's, doesn't
//  change the map. Any other image's map draws the whole image.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::PlaceMap()
{
    const vector<BlockBand>  & bands = GetActiveModel().GetBands();
    uint32_t                   block = m_model->GetBlock();



    if (!m_contents.GetTree().HasCard())
    {
        m_map->SetRange (0, 0);
        return;
    }

    for (int band : m_imageTabs->GetBands())
    {
        if (bands[(size_t) band].Contains (block))
        {
            m_map->SetRange (bands[(size_t) band].first, bands[(size_t) band].count);
            m_imageTabs->SetActiveBand (band);
            return;
        }
    }

    if (m_imageTabs->GetActiveBand() < 0 && !m_imageTabs->GetBands().empty())
    {
        m_imageTabs->SetActiveBand (m_imageTabs->GetBands().front());
        m_map->SetRange (bands[(size_t) m_imageTabs->GetBands().front()].first, bands[(size_t) m_imageTabs->GetBands().front()].count);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SelectDifference
//
//  A row of the Differences tree selected in both images: A's block is
//  current, and B's block is the one the hex view and the header line
//  compare it with. A row only in B makes B the active image, and its
//  block is current.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SelectDifference (const BlockDifferenceItem & item)
{
    bool      isOnlyInB = item.blockA == BlockDifferenceItem::kNoBlock && item.blockB != BlockDifferenceItem::kNoBlock;
    uint32_t  block     = isOnlyInB ? item.blockB : item.blockA;



    if (block == BlockDifferenceItem::kNoBlock)
    {
        return;
    }

    if (isOnlyInB)
    {
        SetActiveImage (true);
    }

    m_pairA = block;
    m_pairB = item.blockB;

    m_selector.SelectBlock (block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SetActiveImage
//
//  The image whose map and Contents are drawn: A, or while comparing, B
//  from the model's maps of B. B stays read-only: the hex view and the
//  fields are A's with B's beside them whichever image is active.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SetActiveImage (bool isB)
{
    bool  isActiveB = isB && m_model->GetOtherModel() != nullptr;



    if (isActiveB == m_isActiveB)
    {
        return;
    }

    ApplyActiveImage (isActiveB);
    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::ApplyActiveImage
//
//  The map, the image tabs and Contents set to the active image, without
//  drawing it.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::ApplyActiveImage (bool isB)
{
    m_isActiveB = isB && m_model->GetOtherModel() != nullptr;

    m_map->SetModel             (&GetActiveModel());
    m_map->SetDifferenceKinds   (m_isActiveB ? m_kindsB : m_kindsA);
    m_imageTabs->SetActiveImage (m_isActiveB ? 1 : 0);
    m_contents.SetModel         (&GetActiveModel());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::GetActiveModel
//
////////////////////////////////////////////////////////////////////////////////

BlockInspectorModel & BlockInspectorPanel::GetActiveModel() const
{
    return m_isActiveB && m_model->GetOtherModel() != nullptr ? *m_model->GetOtherModel() : *m_model;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SetCompareNotice
//
//  The infobar with the comparison's totals by kind, while comparing.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SetCompareNotice()
{
    bool  isComparing = m_model->IsComparing();



    m_compareNotice->SetText    (isComparing ? BlockDifferenceText::FormatTotals (BlockDifferenceText::CountKinds (m_model->GetVolumeDifferences())) : std::wstring());
    m_compareNotice->SetVisible (isComparing);

    if (m_scaler.GetDpi() != 0)
    {
        Layout (GetBounds(), m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::LayoutNotices
//
//  The volume's infobar, then the comparison's, down the notice's rect.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::LayoutNotices (const RECT & area, const DxuiDpiScaler & scaler)
{
    int  y = area.top;
    int  h = 0;



    for (DxuiInfoBar * bar : { m_notice, m_compareNotice })
    {
        if (bar == nullptr || !bar->IsVisible())
        {
            continue;
        }

        h = static_cast<int> (std::ceil (bar->GetPreferredHeightPx (static_cast<float> (area.right - area.left), scaler)));
        h = std::min (h, std::max (0, (int) area.bottom - y));

        bar->Layout ({ area.left, y, area.right, y + h }, scaler);
        y += h + scaler.ToPx ((int) BlockInspectorLayout::kPadDip);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::StepDifference
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::StepDifference (bool isForward)
{
    if (!IsBusy() && m_model->IsComparing())
    {
        ShowTab (Tab::Differences);
        m_diffs->Step (isForward);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::GetDifferenceStepCount
//
////////////////////////////////////////////////////////////////////////////////

size_t BlockInspectorPanel::GetDifferenceStepCount() const
{
    return m_model != nullptr && m_model->IsComparing() ? m_diffs->GetStepCount() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::FormatDifferencePosition
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockInspectorPanel::FormatDifferencePosition() const
{
    return m_diffs->FormatPosition();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::TryParseBlock
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::TryParseBlock (const std::wstring & text, uint32_t & outBlock)
{
    constexpr int  kHex     = 16;
    constexpr int  kDecimal = 10;



    std::wstring  trimmed = text;
    wchar_t     * end     = nullptr;
    int           base    = kDecimal;
    uint64_t      value   = 0;



    trimmed.erase (0, trimmed.find_first_not_of (L' '));
    trimmed.erase (trimmed.find_last_not_of (L' ') + 1);

    if (!trimmed.empty() && trimmed[0] == L'$')
    {
        trimmed.erase (0, 1);
        base = kHex;
    }
    else
    {
        //  A decimal block number may have thousands separators.
        trimmed = NumberFormat::RemoveThousandsSeparators (trimmed);
    }

    if (trimmed.empty() || !iswxdigit (trimmed[0]))
    {
        return false;
    }

    value = wcstoull (trimmed.c_str(), &end, base);

    if (end == nullptr || *end != L'\0' || value > UINT32_MAX)
    {
        return false;
    }

    outBlock = (uint32_t) value;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::ShowBlockByte
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::ShowBlockByte (uint32_t block, int offset)
{
    if (m_model->GetBlock() != block)
    {
        m_selector.SelectBlock (block);
    }

    m_hexPane.GetHexView().GoToOffset (m_hexPane.ToViewOffset ((uint32_t) offset));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::OpenBlock
//
//  A double-click on a block on the map: the block is selected, and the
//  hex view gets the keyboard.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::OpenBlock (uint32_t block)
{
    if (IsBusy() || !m_model->IsOpen() || block >= m_model->GetBlockCount())
    {
        return;
    }

    if (block != m_model->GetBlock())
    {
        m_selector.SelectBlock (block);
    }

    if (m_onPressed)
    {
        m_onPressed (&m_hexPane.GetHexView());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SetEditing
//
//  Starting to edit moves the keys to the hex view, as Edit sector does for
//  a sector.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SetEditing (bool isEditing)
{
    m_isEditing = isEditing && m_model->IsOpen();
    m_hexPane.GetHexView().GetHostEdit().SetEditing (m_isEditing);

    if (m_isEditing && m_onPressed)
    {
        m_onPressed (&m_hexPane.GetHexView());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SetEditState
//
//  The edit controls, and the layout again when the controls in the
//  header's second row change.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SetEditState (const BlockEditState & state)
{
    if (m_header.SetEditState (state) && m_scaler.GetDpi() != 0)
    {
        Layout (GetBounds(), m_scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::OnNavigateKey
//
//  Page Up and Page Down step a block; Alt+Left and Alt+Right go back and
//  forward.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::OnNavigateKey (const DxuiKeyEvent & ev)
{
    if (ev.vk == VK_PRIOR)
    {
        m_selector.Step (-1);
    }
    else if (ev.vk == VK_NEXT)
    {
        m_selector.Step (1);
    }
    else if (ev.alt && ev.vk == VK_LEFT)
    {
        m_selector.GoBack();
    }
    else if (ev.alt && ev.vk == VK_RIGHT)
    {
        m_selector.GoForward();
    }
    else
    {
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::OnType
//
//  Typing changes the block only while editing, as Edit block turns on.
//  The header isn't edited here, and a block is edited only once it is
//  loaded, so typing reads the block from memory. While comparing, B's
//  rows are read-only.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::OnType (uint64_t offset, bool isHexColumn, bool isHighNibble, wchar_t ch)
{
    bool      isChanged = false;
    bool      isB       = false;
    uint32_t  at        = 0;



    if (!m_isEditing || IsBusy() || !m_model->IsOpen() || !m_model->IsLoaded (m_model->GetBlock()) || !m_hexPane.ToBlockOffset (offset, isB, at) || isB)
    {
        return false;
    }

    isChanged = isHexColumn ? m_model->TypeHexDigit ((int) at, isHighNibble, ch)
                            : m_model->TypeCharacter ((int) at, ch);

    if (isChanged)
    {
        Refresh();
    }

    return isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SetFilesOn
//
//  The Files overlay draws each file's blocks in a different color.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SetFilesOn (bool isOn)
{
    if (IsBusy())
    {
        return;
    }

    m_isFilesOn = isOn;
    m_map->SetFilesColored (isOn);
    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SetDiffsOn
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SetDiffsOn (bool isOn)
{
    m_isDiffsOn = isOn;
    m_map->SetDiffsShown (isOn);
    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::Refresh
//
//  A block not loaded yet is loaded by a job, and drawn when it ends. The
//  last block drawn stays on screen until then.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::Refresh()
{
    BlockInspectorModel  * model = m_model;
    uint32_t               block = 0;



    if (m_model == nullptr || IsBusy() || !m_model->IsOpen())
    {
        return;
    }

    block = m_model->GetBlock();

    if (!m_model->IsLoaded (block))
    {
        m_jobs.QueueJob ({ L"", false,
                    [model, block] (BlockJobProgress & progress) { (void) progress; model->LoadBlock (block); },
                    [this] () { Refresh(); } });
        return;
    }

    Present();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::UpdateBusy
//
//  While a long job is queued or running, every control but Cancel is
//  disabled and the grid isn't laid out again from the model. A short job,
//  such as loading a block, changes nothing on screen.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::UpdateBusy()
{
    bool  wasLong = m_jobs.IsLongJob();
    bool  isLong  = false;



    if (!m_jobs.HasWorker())
    {
        return;
    }

    m_jobs.Poll();
    isLong = m_jobs.IsLongJob();

    m_map->SetFrozen     (IsBusy());
    m_header.SetBusy     (isLong, m_jobs.CanCancel());

    for (IDxuiControl * control : { (IDxuiControl *) &m_contents.GetList(), (IDxuiControl *) &m_contents.GetSearch(), (IDxuiControl *) m_filesChip, (IDxuiControl *) m_diffsChip,
                                    (IDxuiControl *) m_diffs, (IDxuiControl *) m_tabs, (IDxuiControl *) m_issues, (IDxuiControl *) m_imageTabs })
    {
        control->SetEnabled (!isLong);
    }

    if (wasLong != isLong && m_scaler.GetDpi() != 0)
    {
        Layout (GetBounds(), m_scaler);
    }

    if (isLong || wasLong)
    {
        NotifyChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::Present
//
//  The current block, loaded, and the controls set from the model. Maps
//  read again build Contents again, and the selection starts over.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::Present()
{
    bool                       isComparing = m_model->IsComparing();
    const BlockContentsTree  & tree        = m_contents.GetTree();
    vector<std::wstring>       path;



    //  When a comparison ends, A is the active image again.
    if (m_isActiveB && m_model->GetOtherModel() == nullptr)
    {
        ApplyActiveImage (false);
    }

    if (m_contents.Sync())
    {
        m_selector.ForgetItems();
        m_splitters.SetDefaultMap (m_model->GetBlockCount());
        m_selector.Start();
    }

    for (int item : tree.GetPath (m_selector.GetCurrentItem()))
    {
        path.push_back (tree.GetItem (item).name);
    }

    ShowBytes();
    m_header.SetPath      (std::move (path));
    m_header.SetFieldLine (BlockHeaderText::BuildFieldLine (*m_model, m_model->GetBlock()));
    m_header.SetSteps     (m_model->GetBlock() > 0, m_model->GetBlock() + 1 < m_model->GetBlockCount());
    m_filesChip->SetOn      (m_isFilesOn);
    m_diffsChip->SetOn      (m_isDiffsOn);
    m_diffsChip->SetVisible (isComparing);

    if (!isComparing && m_tab == Tab::Differences)
    {
        m_tab = Tab::Contents;
    }

    if (isComparing != m_isToolsCompare)
    {
        SetToolEntries (isComparing);
    }

    m_issues->Refresh();
    //  B's map draws the current block outlined too.
    if (m_isActiveB && m_model->GetOtherModel()->GetBlockCount() > 0)
    {
        m_model->GetOtherModel()->ReplaceBlock (std::min (m_model->GetBlock(), m_model->GetOtherModel()->GetBlockCount() - 1));
    }

    m_imageTabs->Refresh (*m_model, GetActiveModel(), m_viewContext.palette);
    PlaceMap();

    if (m_scaler.GetDpi() != 0)
    {
        Layout (GetBounds(), m_scaler);
    }

    m_map->Refresh();
    PresentDiffs();
    NotifyChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::PresentDiffs
//
//  The Differences list built again when the blocks that are different
//  change, with the current block's row selected. When a comparison has
//  just opened, its Differences tab is selected and so is the block of its
//  first row.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::PresentDiffs()
{
    bool  isNew = m_model->GetOther() != m_shownOther && m_model->GetOther() != nullptr;



    if (m_model->GetOther() != m_shownOther || m_model->GetComparisonGeneration() != m_diffGeneration)
    {
        m_shownOther     = m_model->GetOther();
        m_diffGeneration = m_model->GetComparisonGeneration();
        m_diffs->Refresh();

        m_kindsA = BlockCellColors::BuildKinds (m_model->GetVolumeDifferences(), false, m_model->GetBlockCount());
        m_kindsB = m_model->GetOtherModel() != nullptr ? BlockCellColors::BuildKinds (m_model->GetVolumeDifferences(), true, m_model->GetOtherModel()->GetBlockCount()) : vector<int8_t>();
        m_map->SetDifferenceKinds (m_isActiveB ? m_kindsB : m_kindsA);
        m_map->Refresh();

        SetCompareNotice();
    }

    if (isNew)
    {
        m_isDiffsOn = true;
        m_map->SetDiffsShown (true);
        m_diffsChip->SetOn   (true);
        ShowTab (Tab::Differences);
        m_diffs->SelectFirst();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::ShowTab
//
//  Contents, the Issues list, or the Differences list. The Differences
//  tab is there only while comparing.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::ShowTab (Tab tab)
{
    m_tab = tab == Tab::Differences && (m_model == nullptr || !m_model->IsComparing()) ? Tab::Contents : tab;

    if (m_scaler.GetDpi() != 0)
    {
        Layout (GetBounds(), m_scaler);
    }

    NotifyChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::IsDifferencesShown
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::IsDifferencesShown() const
{
    return m_tab == Tab::Differences && m_model != nullptr && m_model->IsComparing();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::ShowBytes
//
//  The block's number, its capsules and its bytes. The fields list is
//  fitted again for each new block.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::ShowBytes()
{
    uint32_t  blockB = m_model->GetBlock() == m_pairA && m_pairB != BlockDifferenceItem::kNoBlock ? m_pairB : m_model->GetBlock();



    m_hexPane.SetOtherBlock (blockB);
    m_header.ShowBlock (BlockHeaderText::BuildTitle (m_model->GetBlock(), blockB, m_model->IsComparing()), BlockHeaderText::BuildCapsules (*m_model, m_model->GetBlock()));

    if (m_hexPane.ShowBytes (*m_model))
    {
        FitFields();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::BuildBlockText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockInspectorPanel::BuildBlockText() const
{
    BlockInspectorModel::Block  bytes = {};
    HRESULT                     hr    = S_OK;



    if (m_model == nullptr || !m_model->IsOpen())
    {
        return std::wstring();
    }

    hr = m_model->ReadBlock (m_model->GetBlock(), bytes);

    return SUCCEEDED (hr) ? BlockHeaderText::BuildBlockText (bytes, BlockHexPane::kBytesPerRow) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::GetSelectionLine
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockInspectorPanel::GetSelectionLine() const
{
    return m_contents.GetSelectionLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::Layout
//
//  The plan is made twice. The infobar's height and the hex view's fitted
//  width are measured for the widths from the first.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    BlockInspectorLayout::Inputs  in;
    BlockInspectorLayout::Frames  f;
    int                           blockW = 0;



    SetBounds (boundsPx);
    m_scaler = scaler;

    in.bounds    = boundsPx;
    in.mapShare  = m_splitters.GetMapShare();
    in.tabsShare = m_splitters.GetTabsShare();
    in.hexShare  = m_splitters.GetHexShare();
    in.headerPx    = BlockHeaderView::GetHeightPx (scaler);
    in.toolbarPx   = m_tools != nullptr ? std::max (scaler.ToPx (m_tools->GetBandDp()), scaler.ToPx ((int) BlockHeaderView::kRowDip)) : 0;
    in.isComparing = m_model != nullptr && m_model->IsComparing();
    in.isCard      = m_contents.GetTree().HasCard();

    f = BlockInspectorLayout::Plan (in, scaler);

    for (DxuiInfoBar * bar : { m_notice, m_compareNotice })
    {
        if (bar != nullptr && bar->IsVisible())
        {
            in.noticePx += (in.noticePx > 0 ? scaler.ToPx ((int) BlockInspectorLayout::kPadDip) : 0)
                         + static_cast<int> (std::ceil (bar->GetPreferredHeightPx (static_cast<float> (f.rightColumn.right - f.rightColumn.left), scaler)));
        }
    }

    blockW      = f.blockArea.right - f.blockArea.left;
    in.hexMaxPx = std::max (1, m_hexPane.FitHexWidthPx ((int) ((float) blockW * in.hexShare), scaler));

    f        = BlockInspectorLayout::Plan (in, scaler);
    m_frames = f;

    m_splitters.SetBarRect (BlockPanelSplitters::Bar::Map,  f.columnSplitter);
    m_splitters.SetBarRect (BlockPanelSplitters::Bar::Tabs, f.tabsSplitter);
    m_splitters.SetBarRect (BlockPanelSplitters::Bar::Hex,  f.hexSplitter);

    if (m_tools != nullptr)
    {
        (void) m_tools->PlanForWidth (f.toolbar.right - f.toolbar.left, scaler);
        m_tools->Layout (f.toolbar, scaler);
    }

    m_imageTabs->Place (f.imageTabs, f.partitionBar, scaler);
    m_imageTabs->SetVisible (!IsRectEmpty (&f.imageTabs) || !IsRectEmpty (&f.partitionBar));

    LayoutMap (f.map, scaler);

    LayoutNotices (f.notice, scaler);

    LayoutTabs (f, scaler);

    (void) m_header.Layout (f.header, f.header.top, m_jobs.IsLongJob(), scaler);
    m_hexPane.Layout (f.hex, f.fields, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::LayoutTabs
//
//  The tabs at the left of their row and the search box at its right, the
//  search box as tall as a header row; under them, Contents or the
//  Differences list.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::LayoutTabs (const BlockInspectorLayout::Frames & f, const DxuiDpiScaler & scaler)
{
    constexpr int  kTabDip = 110;



    int                        tabW   = scaler.ToPx (kTabDip);
    int                        boxH   = std::min (scaler.ToPx ((int) BlockHeaderView::kRowDip), (int) (f.search.bottom - f.search.top));
    int                        boxTop = f.search.top + (f.search.bottom - f.search.top - boxH) / 2;
    bool                       isDiff = IsDifferencesShown();
    bool                       isList = m_tab == Tab::Issues;
    vector<DxuiTabStrip::Tab>  tabs;
    int                        x      = f.tabs.left;



    for (LPCWSTR label : { L"Contents", L"Issues", L"Differences" })
    {
        if (tabs.size() == 2 && !m_model->IsComparing())
        {
            break;
        }

        tabs.push_back ({ { x, f.tabs.top, std::min (x + tabW, (int) f.tabs.right), f.tabs.bottom }, label });
        x = std::min (x + tabW, (int) f.tabs.right);
    }

    m_tabs->SetTabs     (std::move (tabs));
    m_tabs->SetSelected (isDiff ? 2 : isList ? 1 : 0);
    m_tabs->Layout      (f.tabs, scaler);

    m_contents.GetSearch().Layout ({ f.search.left, boxTop, f.search.right, boxTop + boxH }, scaler);

    m_contents.GetList().SetVisible (!isDiff && !isList);
    m_contents.GetList().Layout     (f.tabContent, scaler);

    m_issues->SetVisible (isList);
    m_issues->Layout     (f.tabContent, scaler);

    m_diffs->SetVisible (isDiff);
    m_diffs->Layout     (f.tabContent, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::LayoutMap
//
//  The grid fills its column above a band at the bottom, for the overlays
//  and the zoom, so the groups don't cover blocks.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::LayoutMap (const RECT & column, const DxuiDpiScaler & scaler)
{
    int                  inset  = scaler.ToPx (s_kInsetDip);
    int                  group  = scaler.ToPx (s_kGroupDip);
    int                  pad    = scaler.ToPx (s_kGroupPadDip);
    int                  gap    = scaler.ToPx (s_kGroupGapDip);
    int                  band   = group + 2 * inset;
    int                  left   = column.left + inset;
    int                  right  = column.right - inset;
    int                  bottom = column.bottom - inset;
    int                  chipsW = 2 * pad;
    int                  x      = 0;
    int                  w      = 0;
    IDxuiTextRenderer  * text   = m_text;



    for (OverlayChip * chip : { m_filesChip, m_diffsChip })
    {
        chipsW += (chip->IsVisible() && text != nullptr) ? chip->GetWidthPx (*text, scaler) + gap : 0;
    }

    m_map->Layout ({ column.left, column.top + inset, column.right, std::max ((int) column.top + inset, (int) column.bottom - band) }, scaler);

    m_chipsGroup->Layout ({ left, bottom - group, left + chipsW, bottom }, scaler);
    x = left + pad;

    for (OverlayChip * chip : { m_filesChip, m_diffsChip })
    {
        w = (chip->IsVisible() && text != nullptr) ? chip->GetWidthPx (*text, scaler) : 0;
        chip->Layout ({ x, bottom - group + pad, x + w, bottom - pad }, scaler);
        x += (w > 0) ? w + gap : 0;
    }

    m_zoomControl->PlaceInRow ({ right - scaler.ToPx (DxuiZoomControl::kWidthDip), bottom - group, right, bottom }, column, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::FitFields
//
//  For each new block, the splitter is moved so the fields list is as wide
//  as its rows, within the splitter's range, with room left in the hex view
//  for at least BlockHexPane::kMinHexBytes in a row.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::FitFields()
{
    int  width  = (int) (m_frames.blockArea.right - m_frames.blockArea.left);
    int  pad    = m_scaler.ToPx ((int) BlockInspectorLayout::kPadDip);
    int  hexMin = 0;



    if (m_text == nullptr || width <= 0 || m_scaler.GetDpi() == 0)
    {
        return;
    }

    hexMin = m_hexPane.MeasureMinHexPx (m_scaler);

    m_splitters.FitHex ((float) (width - pad - m_hexPane.GetFields().MeasureWidthPx (*m_text)) / (float) width, (float) hexMin / (float) width);
    Layout (GetBounds(), m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::GetHexTooltip
//
//  A byte's offset, then its field and the field's value, then what the
//  byte's color marks.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::GetHexTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx, vector<DxuiTooltipSwatch> & outSwatches) const
{
    return m_hexPane.GetTooltip (pointPx, *m_model, outText, outAnchorPx, outSwatches);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::Paint
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    m_hexPane.SetTheme (theme);
    m_splitters.Paint (painter, theme);

    DxuiPanel::Paint (painter, text, theme);
    m_header.Paint (painter, text, theme, m_scaler, m_jobs, m_model != nullptr && m_model->IsOpen());

    if (m_hexPane.RefitRows (m_scaler))
    {
        Layout (GetBounds(), m_scaler);
        NotifyChanged();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::OnMouse
//
//  The splitters move between the parts. A press moves the keyboard focus
//  to the control under it. While a job is queued or running, only Cancel
//  gets mouse events, so pointing at the grid or a field doesn't read the
//  model.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::OnMouse (const DxuiMouseEvent & ev)
{
    RECT  cancel  = m_header.GetCancel().GetBounds();
    RECT  map     = m_map->GetBounds();
    RECT  bounds  = GetBounds();
    RECT  right   = { m_frames.rightColumn.left, m_frames.tabContent.top, m_frames.rightColumn.right, m_frames.rightColumn.bottom };
    bool  isMoved = false;



    if (IsBusy())
    {
        return m_header.GetCancel().IsVisible() && PtInRect (&cancel, ev.positionDip) ? DxuiPanel::OnMouse (ev) : true;
    }

    m_hexPane.UpdateFieldTip (ev, m_text, m_theme);

    if (RouteToolbar (ev))
    {
        NotifyChanged();
        return true;
    }

    if (m_mouseOwner == nullptr && m_splitters.OnMouse (ev, bounds, right, (int) m_frames.rightColumn.bottom, isMoved))
    {
        if (isMoved)
        {
            Layout (bounds, m_scaler);
            NotifyChanged();
        }

        return true;
    }

    //  A press moves the keyboard focus to the control under it, so the
    //  search box, Contents, the Differences list and the hex view each get
    //  keys once clicked, until a click elsewhere.
    if (ev.kind == DxuiMouseEventKind::Down && m_onPressed)
    {
        for (IDxuiControl * child : { (IDxuiControl *) &m_hexPane.GetHexView(), (IDxuiControl *) &m_contents.GetSearch(), (IDxuiControl *) &m_contents.GetList(), (IDxuiControl *) m_diffs,
                                      (IDxuiControl *) m_issues })
        {
            RECT  r = child->GetBounds();

            if (child->IsVisible() && PtInRect (&r, ev.positionDip))
            {
                m_onPressed (child);
                break;
            }
        }
    }

    //  The wheel over the grid zooms it, as the wheel over the platter does,
    //  whichever control has the keyboard. Over any other control, the wheel
    //  scrolls that control alone.
    if (ev.kind == DxuiMouseEventKind::Wheel && !ev.ctrl && PtInRect (&map, ev.positionDip))
    {
        return m_map->OnMouse (ev);
    }

    if (ev.kind == DxuiMouseEventKind::Wheel && !ev.ctrl)
    {
        for (IDxuiControl * child : { (IDxuiControl *) &m_hexPane.GetHexView(), (IDxuiControl *) &m_hexPane.GetFields(), (IDxuiControl *) &m_contents.GetList(), (IDxuiControl *) m_diffs,
                                      (IDxuiControl *) m_issues })
        {
            RECT  r = child->GetBounds();

            if (child->IsVisible() && PtInRect (&r, ev.positionDip))
            {
                return child->OnMouse (ev);
            }
        }

        return false;
    }

    //  A press on a Contents row's arrow opens or closes the row.
    if (m_contents.OnPress (ev))
    {
        NotifyChanged();
        return true;
    }

    return RouteMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::RouteToolbar
//
//  DxuiToolbar is driven through its press, release and move calls, not
//  OnMouse, so the panel makes those calls: a press on the toolbar and
//  its release run the button under them, and a move over it hovers its
//  buttons. True for an event the toolbar took.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::RouteToolbar (const DxuiMouseEvent & ev)
{
    RECT  bounds   = m_tools != nullptr ? m_tools->GetBounds() : RECT {};
    bool  isInside = m_tools != nullptr && m_tools->IsVisible() && PtInRect (&bounds, ev.positionDip) != FALSE;
    int   x        = ev.positionDip.x;
    int   y        = ev.positionDip.y;



    if (m_tools == nullptr)
    {
        return false;
    }

    if (ev.kind == DxuiMouseEventKind::Down && ev.button == DxuiMouseButton::Left && isInside)
    {
        m_isToolsPressed = true;
        (void) m_tools->OnToolbarLButtonDown (x, y);
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Up && m_isToolsPressed)
    {
        m_isToolsPressed = false;
        (void) m_tools->OnToolbarLButtonUp (x, y);
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move && isInside)
    {
        (void) m_tools->OnToolbarMouseMove (x, y);
        return true;
    }

    if (ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Leave)
    {
        m_tools->OnToolbarMouseLeave();
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::RouteMouse
//
//  A press goes only to the child under it, front first, since a child
//  that doesn't test its bounds would take a press meant for another. That
//  child has the moves and the release that follow. A move with no press
//  goes to every child, for their hover.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::RouteMouse (const DxuiMouseEvent & ev)
{
    IDxuiControl  * owner    = m_mouseOwner;
    bool            consumed = false;



    if (ev.kind == DxuiMouseEventKind::Down)
    {
        m_mouseOwner = FindChildAt (ev.positionDip);

        return m_mouseOwner != nullptr && m_mouseOwner->OnMouse (ev);
    }

    if (owner == nullptr)
    {
        return DxuiPanel::OnMouse (ev);
    }

    if (ev.kind == DxuiMouseEventKind::Up)
    {
        m_mouseOwner = nullptr;
    }

    consumed = owner->OnMouse (ev);

    return consumed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::FindChildAt
//
//  The front visible, enabled child whose bounds have the point, or null.
//
////////////////////////////////////////////////////////////////////////////////

IDxuiControl * BlockInspectorPanel::FindChildAt (POINT point) const
{
    IDxuiControl  * child = nullptr;
    RECT            r     = {};



    for (size_t i = GetChildCount(); i > 0; i--)
    {
        child = GetChild (i - 1);
        r     = child->GetBounds();

        if (child->IsVisible() && child->IsEnabled() && PtInRect (&r, point))
        {
            return child;
        }
    }

    return nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR BlockInspectorPanel::GetCursorForPoint (POINT clientPx) const
{
    LPCWSTR  cursor = m_splitters.GetCursor (clientPx);



    return cursor != nullptr ? cursor : DxuiPanel::GetCursorForPoint (clientPx);
}
