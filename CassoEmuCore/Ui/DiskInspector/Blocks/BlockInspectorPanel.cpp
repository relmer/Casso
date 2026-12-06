#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Devices/Disk/Inspector/InspectorFormat.h"
#include "Ui/DiskInspector/Blocks/BlockCellColors.h"
#include "Ui/DiskInspector/Blocks/BlockCompareSession.h"
#include "Ui/DiskInspector/Blocks/BlockDifferenceText.h"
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
#include "Ui/DiskInspector/Blocks/BlockStripRows.h"
#include "Ui/DiskInspector/Blocks/BlockStripView.h"
#include "Ui/DiskInspector/Components/InspectorCommands.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"
#include "Ui/DiskInspector/FloatingGroup.h"
#include "Ui/DiskInspector/InspectorMarquee.h"
#include "Ui/DiskInspector/Components/InspectorMetrics.h"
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
    m_model = model;
    m_text  = text;
    m_theme = theme;

    if (const DxuiTheme * dxuiTheme = dynamic_cast<const DxuiTheme *> (theme))
    {
        m_viewContext.palette = DiskInspectorPalette::Resolve (*dxuiTheme);
    }

    m_jobs.SetWorker   (worker);

    //  In a window, a block read is waited for briefly, so the hex view
    //  isn't drawn empty and then again with its bytes.
    m_jobs.SetShortWaitMs (hwnd != nullptr ? kShortJobWaitMs : 0);
    m_jobs.SetOnQueued ([this] ()
    {
        UpdateBusy();

        if (m_onQueued)
        {
            m_onQueued();
        }
    });

    m_toolbar.Create   (*this, commands, text, hwnd);
    m_toolbar.SetOnGoTo ([this] (const std::wstring & typed) { return GoToTyped (typed); });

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
    m_imageTabs = CreateChild<BlockImageTabs>();
    m_imageTabs->SetVisible (false);

    m_contents.Create      (*this, m_model, theme, hwnd, m_text);
    m_contents.SetOnSelect ([this] (int item) { m_selector.SelectItem (item); });

    m_selector.Init (m_model, &m_contents, m_map, &m_jobs, [this] () { m_toolbar.OnSelectionChanged(); Refresh(); });

    InitBlockArea();
    InitTabs();

    m_compareNotice = CreateChild<DxuiInfoBar>();

    m_compare.Init       ({ *m_model, *this, m_selector, *m_map, m_contents, *m_imageTabs, *m_diffs, *m_compareNotice });
    m_compare.SetPalette (m_viewContext.palette);

    InitStrip();

    m_notice = CreateChild<DxuiInfoBar>();
    m_notice->SetVisible  (false);
    m_notice->SetOnAction ([this] (size_t)
    {
        if (m_onRepair)
        {
            m_onRepair();
        }
    });

    m_viewContext.hwnd = hwnd;
    InitHexMenu (hwnd);

    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::InitHexMenu
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::InitHexMenu (HWND hwnd)
{
    for (BlockHexView * view : { &m_hexPane.GetHexView(), &m_hexPane.GetHexViewB() })
    {
        bool  isB = view == &m_hexPane.GetHexViewB();



        view->SetOwnerWindow   (hwnd);
        view->SetOnContextMenu ([this, hwnd, isB] (POINT atDip)
        {
            DxuiHwndSource *                host = DxuiHwndSource::FromHwnd (hwnd);
            std::vector<DxuiPopupMenuItem>  items;



            if (host == nullptr)
            {
                return;
            }

            BuildHexMenu (isB, items);
            DxuiContextMenu::Show (*host, atDip.x, atDip.y, std::move (items));
        });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::BuildHexMenu
//
//  While comparing, each view's hex menu copies the other image's block
//  into its image, and either view's menu has where B's view goes, as in
//  the Sector data tab.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::BuildHexMenu (bool isB, std::vector<DxuiPopupMenuItem> & items)
{
    BlockHexView                  & view = isB ? m_hexPane.GetHexViewB() : m_hexPane.GetHexView();
    std::shared_ptr<DxuiCommand>    copy = std::make_shared<DxuiCommand>();



    view.BuildContextMenu (items);

    if (m_model->IsComparing())
    {
        copy->label     = L"Copy block from \"" + (isB ? BlockHeaderText::GetSideNames (*m_model).a : BlockHeaderText::GetOtherName (*m_model)) + L"\"";
        copy->isEnabled = [this] () { return !IsBusy() && m_model->IsDifferent (m_model->GetBlock()); };
        copy->dispatch  = [this, isB] () { CopyBlockAcross (isB); };

        items.push_back (DxuiPopupMenuItem::ForSeparator());
        items.push_back (DxuiPopupMenuItem::ForCommand (copy));
    }

    m_hexPane.AddArrangementMenu (items, [this] () { Layout (GetBounds(), m_scaler); NotifyChanged(); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::CopyBlockAcross
//
//  The current block of the other image, as a pending edit of the view's
//  image: B's bytes into A from A's menu, A's bytes into B from B's.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::CopyBlockAcross (bool isIntoB)
{
    bool  isCopied = false;



    if (IsBusy())
    {
        return;
    }

    isCopied = isIntoB ? m_model->CopyBlockToOther (m_model->GetBlock()) : m_model->UseOtherBlock (m_model->GetBlock());

    if (isCopied)
    {
        Refresh();
    }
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
    m_issuesChip  = m_chipsGroup->CreateChild<OverlayChip> (L"Show issues");
    m_filesChip   = m_chipsGroup->CreateChild<OverlayChip> (L"Files");
    m_diffsChip   = m_chipsGroup->CreateChild<OverlayChip> (L"Differences");

    m_diffsChip->SetVisible (false);

    m_filesChip->SetOnChange ([this] (bool isOn) { SetFilesOn (isOn); });
    m_map->SetFilesColored   (m_isFilesOn);
    m_diffsChip->SetOnChange ([this] (bool isOn) { SetDiffsOn (isOn); });
    m_issuesChip->SetOnChange ([this] (bool isOn) { m_isIssuesOn = isOn; m_map->SetIssuesShown (isOn); });

    m_zoomControl->SetOnZoom ([this] (double zoom) { m_map->ZoomTo (zoom); });
    m_zoomControl->SetOnStep ([this] (double zoom, int steps) { return ZoomStops::Step (m_map->GetZoomStops(), zoom, steps); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::UpdateZoom
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::UpdateZoom (const POINT * cursorPx)
{
    if (m_zoomControl == nullptr)
    {
        return false;
    }

    m_zoomControl->SetRange (1.0, std::max (m_map->GetMostZoom(), 1.0), true);

    return m_zoomControl->FollowAt (cursorPx, m_map->GetZoom(), (int64_t) GetTickCount64());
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



    hex.GetHostEdit().SetOnType ([this] (uint64_t offset, bool isHex, bool isHigh, wchar_t ch) { return OnType (offset, isHex, isHigh, ch, false); });
    hex.SetOnNavigate   ([this] (const DxuiKeyEvent & ev) { return OnNavigateKey (ev); });

    //  B's view is edited as A's is, into B's image.
    m_hexPane.GetHexViewB().GetHostEdit().SetOnType ([this] (uint64_t offset, bool isHex, bool isHigh, wchar_t ch) { return OnType (offset, isHex, isHigh, ch, true); });
    m_hexPane.GetHexViewB().SetOnNavigate           ([this] (const DxuiKeyEvent & ev) { return OnNavigateKey (ev); });
    m_hexPane.GetHexViewB().SetOnOpen               ([this] (uint64_t offset) { OpenByte (offset, true); });
    hex.SetOnClick      ([this] (uint64_t offset)
    {
        uint32_t  block = 0;
        uint32_t  at    = 0;



        if (!IsBusy() && m_hexPane.ToBlockOffset (offset, block, at) && block == m_model->GetBlock() && m_model->IsLoaded (block) && m_model->TryFollowLink ((int) at))
        {
            m_selector.SelectModelBlock();
        }
    });

    m_hexPane.SetDescribe ([this] (uint32_t block, bool isB, std::wstring & outReason, uint32_t & ioArgb) { return DescribeBlock (block, isB, outReason, ioArgb); });
    m_hexPane.SetBoxLabel ([this] (uint32_t block, bool isB, const std::wstring & reason)
    {
        const BlockInspectorModel  * image = (m_model == nullptr) ? nullptr : isB ? m_model->GetOtherModel() : m_model;



        return image != nullptr ? BlockHeaderText::BuildBoxLabel (*image, block, reason) : BlockHeaderText::FormatBoxLabel (block, std::wstring(), std::wstring(), reason);
    });

    //  Scrolling the views or moving the caret makes the view's block
    //  current, and loads the blocks scrolled into view.
    m_hexPane.SetOnViewBlock ([this] (uint32_t block)
    {
        if (IsBusy() || m_model == nullptr || !m_model->IsOpen())
        {
            return;
        }

        if (block != m_model->GetBlock())
        {
            m_selector.FollowBlock (block);
        }

        RefreshScrolled();
    });

    hex.SetOnOpen ([this] (uint64_t offset) { OpenByte (offset, false); });

    fields.SetOnHover ([this] (const BlockField * field)
    {
        if (!IsBusy())
        {
            m_hexPane.MarkField (*m_model, field);
            NotifyChanged();
        }
    });

    fields.SetOnSelect ([this] (const BlockField * field)
    {
        if (field != nullptr && !IsBusy())
        {
            m_hexPane.SelectField (m_model->GetBlock(), *field);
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

    fields.SetOnFollowOther ([this] (const BlockField * field)
    {
        if (field != nullptr && field->link != BlockField::kNoLink && !IsBusy())
        {
            m_compare.SelectOtherBlock ((uint32_t) field->link);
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
    m_tabs = CreateChild<DxuiSegmentedControl>();
    m_tabs->SetAnimationsEnabled (false);
    m_tabs->SetSegments          ({ L"Contents", L"Issues" });
    m_tabs->SetOnChange ([this] (int index) { ShowTab (index == 0 ? Tab::Contents : index == 1 ? Tab::Issues : Tab::Differences); });

    m_issues = CreateChild<BlockIssuesView> (m_viewContext, *m_model);
    m_issues->SetVisible (false);
    m_issues->SetOnIssue ([this] (const vector<uint32_t> & blocks) { m_selector.SelectBlocks (blocks); m_map->MarkIssueHighlight(); });

    m_diffs = CreateChild<BlockDifferencesView> (m_viewContext, *m_model);
    m_diffs->SetVisible  (false);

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
//  BlockInspectorPanel::ShowDifferencesTab
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::ShowDifferencesTab()
{
    ShowTab (Tab::Differences);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::OnComparisonOpened
//
//  The Differences overlay is on when a comparison opens, and its tab is
//  shown.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::OnComparisonOpened()
{
    m_isDiffsOn = true;
    m_map->SetDiffsShown (true);
    m_diffsChip->SetOn   (true);
    ShowTab (Tab::Differences);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::InitStrip
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::InitStrip()
{
    m_strip = CreateChild<BlockStripView>();
    m_strip->SetOnSelect ([this] (uint32_t block, uint32_t first, uint32_t last, bool isB) { m_compare.SelectStripExtent (block, first, last, isB); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::ShowStrip
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::ShowStrip()
{
    const BlockInspectorModel     & active  = m_compare.GetActiveModel();
    bool                            isB     = &active != m_model;
    uint32_t                        block   = m_model->GetBlock();
    SideNames                       names   = BlockHeaderText::GetSideNames (*m_model);
    std::wstring                    name;
    vector<BlockStripCells::Row>    rows;
    std::unordered_set<uint32_t>    problems;



    for (const BlockIssue & issue : m_issues->GetIssues())
    {
        problems.insert (issue.blocks.begin(), issue.blocks.end());
    }

    rows = BlockStripRows::Build ({ m_contents.GetTree(), m_selector.GetCurrentItem(), active, isB ? m_model : m_model->GetOtherModel(), block,
                                    m_compare.GetKinds (isB), m_compare.GetKinds (!isB), m_viewContext.palette, m_isDiffsOn && m_model->IsComparing(), isB, &problems }, name);

    m_strip->SetCaptions (rows.size() == 2 ? vector<std::wstring> { names.a, names.b } : vector<std::wstring> { name });
    m_strip->SetRows     (std::move (rows));
    m_strip->SetCurrent  (block, m_compare.GetOtherBlock (block));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::GoToTyped
//
//  A block of the image, in decimal or in hex after '$'. The block is
//  selected and the keys go to the hex view.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::GoToTyped (const std::wstring & text)
{
    uint32_t  block = 0;



    if (m_model == nullptr || !m_model->IsOpen() || IsBusy() || !TryParseBlock (text, block) || block >= m_model->GetBlockCount())
    {
        return false;
    }

    m_selector.GoToBlock (block);

    if (m_onPressed)
    {
        m_onPressed (&m_hexPane.GetHexView());
    }

    return true;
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

    GetEditHexView()->GoToOffset (m_hexPane.ToViewOffset (block, (uint32_t) offset));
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
//  Starting to edit moves the keys to the hex view last clicked, as Edit
//  sector does for a sector. While comparing, both views are edited: A's
//  view changes A's image and B's view changes B's image.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SetEditing (bool isEditing)
{
    bool  isB = IsEditingB();



    m_isEditing = isEditing && m_model->IsOpen();
    m_hexPane.GetHexView().GetHostEdit().SetEditing  (m_isEditing);
    m_hexPane.GetHexViewB().GetHostEdit().SetEditing (m_isEditing && m_model->IsComparing());

    if (m_isEditing && m_onPressed)
    {
        m_onPressed (isB ? &m_hexPane.GetHexViewB() : &m_hexPane.GetHexView());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::IsEditingB
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::IsEditingB() const
{
    return m_isEditingB && m_model != nullptr && m_model->GetOtherModel() != nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::OpenByte
//
//  A double-click on a byte of either view edits that view's image, with
//  the caret on the byte and the keys in that view, whether or not
//  editing was on.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::OpenByte (uint64_t offset, bool isB)
{
    BlockHexView  & view = isB ? m_hexPane.GetHexViewB() : m_hexPane.GetHexView();



    if (IsBusy() || !m_model->IsOpen() || (isB && !m_model->IsComparing()))
    {
        return;
    }

    m_isEditingB = isB;

    if (!m_isEditing)
    {
        SetEditing (true);
    }
    else if (m_onPressed)
    {
        m_onPressed (&view);
    }

    view.GoToOffset (offset);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SelectEditView
//
//  The keys go to the view focused, so the edit commands act on its image.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::SelectEditView (const IDxuiControl * focused)
{
    if (focused == (const IDxuiControl *) &m_hexPane.GetHexViewB())
    {
        m_isEditingB = true;
        return true;
    }

    if (focused == (const IDxuiControl *) &m_hexPane.GetHexView())
    {
        m_isEditingB = false;
        return true;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SendKeyToHexView
//
//  While comparing, both hex views are in edit mode and neither checks
//  focus, so a key fanned out to the children goes to the view first in
//  the list. A key for a focused hex view goes to that view alone, and its
//  image is the one edited. False when `focused` isn't a hex view.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::SendKeyToHexView (IDxuiControl * focused, const DxuiKeyEvent & ev, bool & outHandled)
{
    if (focused == nullptr || !SelectEditView (focused))
    {
        return false;
    }

    outHandled = focused->OnKey (ev);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::GetEditHexView
//
////////////////////////////////////////////////////////////////////////////////

BlockHexView * BlockInspectorPanel::GetEditHexView() const
{
    return IsEditingB() ? &m_hexPane.GetHexViewB() : &m_hexPane.GetHexView();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::TryGetCaretByte
//
//  The block and the offset in it of the caret in the view the edit
//  commands act on.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::TryGetCaretByte (uint32_t & outBlock, int & outOffset) const
{
    BlockHexView  * view = GetEditHexView();
    uint32_t        at   = 0;



    if (view == nullptr || !view->HasSelection() || !m_hexPane.ToBlockOffset (view->GetCaret(), outBlock, at))
    {
        return false;
    }

    outOffset = (int) at;

    return true;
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
//  loaded, so typing reads the block from memory. Only the current block
//  is edited: in A's view, A's block, and in B's view, B's block of the
//  same number.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::OnType (uint64_t offset, bool isHexColumn, bool isHighNibble, wchar_t ch, bool isB)
{
    BlockInspectorModel  * modelB    = m_model->GetOtherModel();
    bool                   isChanged = false;
    uint32_t               block     = 0;
    uint32_t               at        = 0;



    if (!m_isEditing || IsBusy() || !m_model->IsOpen() || !m_model->IsLoaded (m_model->GetBlock()) || !m_hexPane.ToBlockOffset (offset, block, at) || block != m_model->GetBlock())
    {
        return false;
    }

    if (isB && modelB == nullptr)
    {
        return false;
    }

    m_isEditingB = isB;

    isChanged = isB         ? modelB->TypeAt (block, (int) at, isHexColumn, isHighNibble, ch)
              : isHexColumn ? m_model->TypeHexDigit ((int) at, isHighNibble, ch)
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
//  BlockInspectorPanel::ShowIssues
//
//  The Issues tab's findings boxed on the map. Each image with findings
//  opens on the Issues tab, with them shown and zoomed to, once the map is
//  laid out.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::ShowIssues()
{
    vector<BlockMapView::Issue>  issues;



    for (const BlockIssue & issue : m_issues->GetIssues())
    {
        issues.push_back ({ issue.text, issue.blocks });
    }

    m_map->SetIssues (std::move (issues));
    m_issuesChip->SetVisible (m_map->HasIssues());

    if (m_model->IsOpen() && m_issuesFitFile != &m_model->GetFile())
    {
        m_isIssuesOn = true;
        m_map->SetIssuesShown (true);
        m_issuesChip->SetOn   (true);

        if (m_map->ZoomToIssues (InspectorMarquee::GetClockMs()))
        {
            m_issuesFitFile = &m_model->GetFile();

            if (m_map->HasIssues())
            {
                ShowTab (Tab::Issues);
            }
        }
    }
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
//  The current block and the blocks in the hex view that aren't loaded yet
//  are loaded by a job, and drawn when it ends. The blocks drawn last stay
//  on screen until then.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::Refresh()
{
    BlockInspectorModel  * model  = m_model;
    vector<uint32_t>       blocks;
    uint32_t               first  = 0;
    uint32_t               last   = 0;



    if (m_model == nullptr || IsBusy() || !m_model->IsOpen())
    {
        return;
    }

    m_hexPane.GetShownBlocks (first, last);

    if (!m_model->IsLoaded (m_model->GetBlock()))
    {
        blocks.push_back (m_model->GetBlock());
    }

    for (uint32_t block = first; block <= last && block < m_model->GetBlockCount(); block++)
    {
        if (!m_model->IsLoaded (block) && block != m_model->GetBlock())
        {
            blocks.push_back (block);
        }
    }

    if (!blocks.empty())
    {
        m_jobs.QueueJob ({ L"", false,
                    [model, blocks] (BlockJobProgress & progress) { (void) progress; for (uint32_t block : blocks) { model->LoadBlocksAround (block); } },
                    [this] () { Refresh(); } });
        return;
    }

    Present();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::RefreshScrolled
//
//  After a scroll of the hex views: the blocks scrolled into view are
//  loaded, as Refresh loads them, and only what a scroll changes is shown
//  again.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::RefreshScrolled()
{
    BlockInspectorModel  * model  = m_model;
    vector<uint32_t>       blocks;
    uint32_t               first  = 0;
    uint32_t               last   = 0;



    if (m_model == nullptr || IsBusy() || !m_model->IsOpen())
    {
        return;
    }

    m_hexPane.GetShownBlocks (first, last);

    for (uint32_t block = first; block <= last && block < m_model->GetBlockCount(); block++)
    {
        if (!m_model->IsLoaded (block))
        {
            blocks.push_back (block);
        }
    }

    if (!m_model->IsLoaded (m_model->GetBlock()) && std::find (blocks.begin(), blocks.end(), m_model->GetBlock()) == blocks.end())
    {
        blocks.push_back (m_model->GetBlock());
    }

    if (!blocks.empty())
    {
        m_jobs.QueueJob ({ L"", false,
                    [model, blocks] (BlockJobProgress & progress) { (void) progress; for (uint32_t block : blocks) { model->LoadBlocksAround (block); } },
                    [this] () { RefreshScrolled(); } });
        return;
    }

    PresentScrolled();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::PresentScrolled
//
//  The header, the fields and the strip for the current block, and the
//  blocks scrolled into view. A scroll doesn't change the contents, the
//  issues, the differences or the layout, so they aren't shown again.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::PresentScrolled()
{
    const BlockContentsTree  & tree = m_contents.GetTree();
    vector<std::wstring>       path;



    for (int item : tree.GetPath (m_selector.GetCurrentItem()))
    {
        path.push_back (tree.GetItem (item).name);
    }

    ShowBytes (true);
    m_header.SetPath      (std::move (path));
    m_header.SetFieldLine (BlockHeaderText::BuildFieldLine (*m_model, m_model->GetBlock()));
    m_header.SetSteps     (m_model->GetBlock() > 0, m_model->GetBlock() + 1 < m_model->GetBlockCount());
    ShowStrip();
    NotifyChanged();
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

    for (IDxuiControl * control : { (IDxuiControl *) &m_contents.GetList(), (IDxuiControl *) &m_contents.GetSearch(), (IDxuiControl *) m_filesChip, (IDxuiControl *) m_diffsChip, (IDxuiControl *) m_issuesChip,
                                    (IDxuiControl *) m_diffs, (IDxuiControl *) m_tabs, (IDxuiControl *) m_issues, (IDxuiControl *) m_imageTabs,
                                    (IDxuiControl *) m_strip })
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
    m_compare.CheckEnded();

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
    m_issuesChip->SetOn     (m_isIssuesOn);
    m_diffsChip->SetVisible (isComparing);

    if (!isComparing && m_tab == Tab::Differences)
    {
        m_tab = Tab::Contents;
    }

    m_toolbar.SetComparing (isComparing);

    m_issues->Refresh();
    ShowIssues();
    m_compare.PresentImages();
    ShowStrip();

    if (m_scaler.GetDpi() != 0)
    {
        Layout (GetBounds(), m_scaler);
    }

    m_map->Refresh();
    m_compare.PresentDifferences();
    NotifyChanged();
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
//  BlockInspectorPanel::DescribeBlock
//
//  With the Differences overlay on, why an image's block differs and the
//  map's color for the difference.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::DescribeBlock (uint32_t block, bool isB, std::wstring & outReason, uint32_t & ioArgb) const
{
    VolumeDifferenceKind  kind = VolumeDifferenceKind::Changed;



    outReason.clear();

    if (!m_isDiffsOn || m_model == nullptr || !m_model->IsComparing())
    {
        return false;
    }

    outReason = BlockDifferenceText::DescribeBlock (m_model->GetVolumeDifferences(), block, isB, BlockHeaderText::GetSideNames (*m_model), kind);

    if (outReason.empty())
    {
        return false;
    }

    ioArgb = BlockCellColors::GetKindColor (m_viewContext.palette, kind);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::ShowBytes
//
//  The block's number, in the difference's color with why it differs for a
//  block that differs, its capsules and its bytes. The fields list is
//  fitted for the first block and when the comparison starts or ends, so
//  a click on another block doesn't move the views.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::ShowBytes (bool isScroll)
{
    uint32_t      blockB = m_compare.GetOtherBlock (m_model->GetBlock());
    std::wstring  title  = BlockHeaderText::BuildTitle (m_model->GetBlock(), blockB, m_model->IsComparing(), BlockHeaderText::GetSideNames (*m_model));
    std::wstring  reason;
    uint32_t      argb   = 0;



    (void) DescribeBlock (m_model->GetBlock(), false, reason, argb);

    m_hexPane.SetOtherBlock (blockB);
    m_header.ShowBlock (reason.empty() ? title : title + L": " + reason, BlockHeaderText::BuildCapsules (*m_model, m_model->GetBlock()), argb);

    if (m_hexPane.ShowBytes (*m_model, isScroll))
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
//  width are measured for the widths from the first. The fields go beside
//  the hex view when the right column fits the narrowest of each.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    BlockInspectorLayout::Inputs  in;
    BlockInspectorLayout::Frames  f;
    int                           blockW = 0;
    int                           blockH = 0;
    int                           leastH = 0;



    SetBounds (boundsPx);
    m_scaler = scaler;

    in.bounds    = boundsPx;
    in.mapShare  = m_splitters.GetMapShare();
    in.tabsShare = m_splitters.GetTabsShare();
    in.hexShare  = m_splitters.GetHexShare();
    in.headerPx    = BlockHeaderView::GetHeightPx (scaler);
    in.toolbarPx   = m_toolbar.GetHeightPx (scaler, scaler.ToPx ((int) BlockHeaderView::kRowDip));
    in.stripPx     = m_strip->GetRows().empty() ? 0 : (int) m_strip->GetRows().size() * scaler.ToPx ((int) BlockStripView::kRowDip);
    in.isComparing = m_model != nullptr && m_model->IsComparing();
    in.isCard      = m_contents.GetTree().HasCard();
    in.isCollapsed = m_splitters.IsCollapsed();
    in.fieldsPlace = m_fieldsPlace;
    in.hexMinPx    = m_hexPane.MeasureMinHexPx (scaler);
    in.fieldsMinPx = m_text != nullptr ? m_hexPane.GetFields().MeasureWidthPx (*m_text) : 0;
    in.mapPx       = GetFitMapPx (scaler);
    m_mapPx        = in.mapPx;

    f = BlockInspectorLayout::Plan (in, scaler);

    for (DxuiInfoBar * bar : { m_notice, m_compareNotice })
    {
        if (bar != nullptr && bar->IsVisible())
        {
            in.noticePx += (in.noticePx > 0 ? scaler.ToPx ((int) BlockInspectorLayout::kPadDip) : 0)
                         + static_cast<int> (std::ceil (bar->GetPreferredHeightPx (static_cast<float> (f.mapColumn.right - f.mapColumn.left), scaler)));
        }
    }

    blockW      = f.blockArea.right - f.blockArea.left;
    blockH      = f.blockArea.bottom - f.blockArea.top;
    in.hexMaxPx = std::max (1, m_hexPane.FitHexWidthPx ((int) ((float) blockW * in.hexShare), scaler));

    //  A restored share under the hex view is cut back so the fields have
    //  room for their header and BlockFieldsView::kLeastRows rows. A drag
    //  afterward can make them shorter.
    if (m_isRestoring && !f.isFieldsBeside && !in.isCollapsed && blockH > 0)
    {
        leastH      = m_hexPane.GetFields().MeasureLeastHeightPx() + scaler.ToPx ((int) BlockInspectorLayout::kSplitterDip);
        in.hexShare = std::max (BlockPanelSplitters::kMinHex, std::min (in.hexShare, 1.0f - (float) leastH / (float) blockH));

        m_splitters.FitHexAbove (in.hexShare);
        m_isRestoring = false;
    }

    f        = BlockInspectorLayout::Plan (in, scaler);
    m_frames = f;

    m_splitters.SetBarRect (BlockPanelSplitters::Bar::Map,  f.columnSplitter);
    m_splitters.SetBarRect (BlockPanelSplitters::Bar::Tabs, f.tabsSplitter);
    m_splitters.SetBarRect (BlockPanelSplitters::Bar::Hex,  f.hexSplitter);

    m_toolbar.Layout (f.toolbar, (int) f.rightColumn.left, scaler);
    m_strip->Layout  (f.strip, scaler);

    m_imageTabs->Place (f.imageTabs, f.partitionBar, scaler);
    m_imageTabs->SetVisible (!IsRectEmpty (&f.imageTabs) || !IsRectEmpty (&f.partitionBar));

    LayoutMap (f.map, scaler);
    m_imageTabs->SetMapArea (m_map->GetBounds());

    LayoutNotices (f.notice, scaler);

    LayoutTabs (f, scaler);

    (void) m_header.Layout (f.header, f.header.top, m_jobs.IsLongJob(), scaler);
    m_hexPane.Layout (f.hex, f.fields, scaler);
    m_buttons.Layout (f.hex, f.fields, m_hexPane.IsComparing(), m_hexPane.GetPairFrames().titleA.top, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::GetFitMapPx
//
//  Until the map bar is dragged or restored, the left column is as wide as
//  the contents list's columns, within the bar's range. Zero means the
//  map's share sets the width.
//
////////////////////////////////////////////////////////////////////////////////

int BlockInspectorPanel::GetFitMapPx (const DxuiDpiScaler & scaler)
{
    RECT  bounds = GetBounds();
    int   width  = (int) (bounds.right - bounds.left) - 2 * scaler.ToPx ((int) BlockInspectorLayout::kPadDip);
    int   fit    = 0;



    if (m_splitters.IsMapMoved() || width <= 0)
    {
        return 0;
    }

    fit = m_contents.MeasureFitWidthPx();

    if (fit <= 0)
    {
        return 0;
    }

    return std::clamp (fit, (int) ((float) width * BlockPanelSplitters::kMinMap), (int) ((float) width * BlockPanelSplitters::kMaxMap));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SetFieldsPlace
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SetFieldsPlace (BlockInspectorLayout::FieldsPlace place)
{
    m_fieldsPlace = place;

    if (m_scaler.GetDpi() != 0)
    {
        Layout (GetBounds(), m_scaler);
    }

    NotifyChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::SetPanes
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::SetPanes (const BlockPanes & panes)
{
    m_splitters.SetPanes ((float) panes.mapShare, (float) panes.tabsShare, (float) panes.hexShare, panes.isFieldsCollapsed);
    m_isRestoring = true;

    if (m_scaler.GetDpi() != 0)
    {
        Layout (GetBounds(), m_scaler);
    }

    NotifyChanged();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::GetPanes
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::GetPanes (BlockPanes & inOut) const
{
    float  map  = 0.0f;
    float  tabs = 0.0f;
    float  hex  = 0.0f;



    m_splitters.GetPanes (map, tabs, hex);

    inOut.mapShare          = map;
    inOut.tabsShare         = tabs;
    inOut.hexShare          = hex;
    inOut.isFieldsCollapsed = m_splitters.IsCollapsed();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::OnAreaButton
//
//  The fields' button moves the fields to the other place, which then
//  applies whatever the width. The images' button stacks views that are
//  side by side, and puts stacked views side by side, as the hex menu's "Second
//  image" items do.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::OnAreaButton (const DxuiMouseEvent & ev)
{
    BlockAreaButtons::Press  press = m_buttons.GetPress (ev);



    if (press == BlockAreaButtons::Press::Fields)
    {
        SetFieldsPlace (m_frames.isFieldsBeside ? BlockInspectorLayout::FieldsPlace::Below : BlockInspectorLayout::FieldsPlace::Beside);
        return true;
    }

    if (press == BlockAreaButtons::Press::Images)
    {
        m_hexPane.ToggleArrangement();
        Layout (GetBounds(), m_scaler);
        NotifyChanged();
        return true;
    }

    return false;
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
    int                        tabW   = scaler.ToPx (InspectorMetrics::kMinSegmentDip);
    int                        tabH   = std::min (scaler.ToPx (InspectorMetrics::kSelectorDip), (int) (f.tabs.bottom - f.tabs.top));
    int                        tabTop = f.tabs.top + (f.tabs.bottom - f.tabs.top - tabH) / 2;
    int                        boxH   = std::min (scaler.ToPx ((int) BlockHeaderView::kRowDip), (int) (f.search.bottom - f.search.top));
    int                        boxTop = f.search.top + (f.search.bottom - f.search.top - boxH) / 2;
    bool                       isDiff = IsDifferencesShown();
    bool                       isList = m_tab == Tab::Issues;
    size_t                     count  = m_issues->GetIssues().size();
    vector<std::wstring>       labels = { L"Contents", L"Issues" };



    if (m_model->IsComparing())
    {
        labels.push_back (L"Differences");
    }

    if (labels != m_tabs->GetSegments())
    {
        m_tabs->SetSegments (labels);
    }

    for (size_t i = 0; i < labels.size(); i++)
    {
        tabW = std::max (tabW, scaler.ToPx (static_cast<int> (std::ceil (labels[i].size() * InspectorMetrics::kCharWidthDip)) + InspectorMetrics::kSegmentPadDip +
                                            (i == 1 ? InspectorMetrics::kBadgeRoomDip : 0)));
    }

    m_tabs->SetBadge    (1, count > 0 ? std::to_wstring (count) : std::wstring(), DxuiSeverity::Error, m_viewContext.palette.colors.sectorBad);
    m_tabs->SetSelected (isDiff ? 2 : isList ? 1 : 0);
    m_tabs->Layout      ({ f.tabs.left, tabTop, std::min ((int) f.tabs.right, (int) f.tabs.left + tabW * (int) labels.size()), tabTop + tabH }, scaler);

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



    for (OverlayChip * chip : { m_issuesChip, m_filesChip, m_diffsChip })
    {
        chipsW += (chip->IsVisible() && text != nullptr) ? chip->GetWidthPx (*text, scaler) + gap : 0;
    }

    m_map->Layout ({ column.left, column.top + inset, column.right, std::max ((int) column.top + inset, (int) column.bottom - band) }, scaler);

    m_chipsGroup->Layout ({ left, bottom - group, left + chipsW, bottom }, scaler);
    x = left + pad;

    for (OverlayChip * chip : { m_issuesChip, m_filesChip, m_diffsChip })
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
//  For the first block, until the hex bar is dragged or restored, the
//  splitter is moved so the fields list is as wide
//  as its rows, within the splitter's range, with room left in the hex view
//  for at least BlockHexPane::kMinHexBytes in a row.
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::FitFields()
{
    int  width    = (int) (m_frames.blockArea.right - m_frames.blockArea.left);
    int  height   = (int) (m_frames.blockArea.bottom - m_frames.blockArea.top);
    int  pad      = m_scaler.ToPx ((int) BlockInspectorLayout::kPadDip);
    int  splitter = m_scaler.ToPx ((int) BlockInspectorLayout::kSplitterDip);
    int  hexMin   = 0;
    int  fieldsH  = 0;



    if (m_text == nullptr || width <= 0 || height <= 0 || m_scaler.GetDpi() == 0 || m_splitters.IsCollapsed() || m_splitters.IsHexMoved())
    {
        return;
    }

    if (m_frames.isFieldsBeside)
    {
        hexMin = m_hexPane.MeasureMinHexPx (m_scaler);

        m_splitters.FitHex ((float) (width - pad - m_hexPane.GetFields().MeasureWidthPx (*m_text)) / (float) width, (float) hexMin / (float) width);
    }
    else
    {
        //  Under the hex view, the fields are as tall as their rows, no
        //  shorter than BlockFieldsView::kLeastRows rows.
        fieldsH = std::max (m_hexPane.GetFields().MeasureHeightPx(), m_hexPane.GetFields().MeasureLeastHeightPx());

        m_splitters.FitHexAbove ((float) (height - splitter - fieldsH) / (float) height);
    }

    Layout (GetBounds(), m_scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::GetHexTooltip
//
//  How images are compared, over the comparison infobar's icon; what a
//  button over the block area does; a file strip extent's blocks; or a
//  byte's offset, then its field and the field's value, then what the
//  byte's color marks.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::GetHexTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx, vector<DxuiTooltipSwatch> & outSwatches) const
{
    RECT  icon = m_compareNotice != nullptr ? m_compareNotice->GetIconBounds() : RECT {};



    if (m_compareNotice != nullptr && m_compareNotice->IsVisible() && PtInRect (&icon, pointPx) != FALSE)
    {
        outText     = BlockDifferenceText::GetMethodTip();
        outAnchorPx = icon;
        return true;
    }

    if (m_buttons.GetTooltip (pointPx, { m_frames.isFieldsBeside, m_hexPane.GetPairFrames().isSide }, outText, outAnchorPx))
    {
        outSwatches.clear();
        return true;
    }

    if (m_header.GetTooltip (pointPx, outText, outAnchorPx))
    {
        outSwatches.clear();
        return true;
    }

    if (m_hexPane.GetFields().GetTooltip (pointPx, outText, outAnchorPx))
    {
        return true;
    }

    return m_hexPane.GetTooltip (pointPx, *m_model, outText, outAnchorPx, outSwatches);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::GetStripTooltip
//
////////////////////////////////////////////////////////////////////////////////

bool BlockInspectorPanel::GetStripTooltip (POINT pointPx, std::wstring & outText, RECT & outAnchorPx) const
{
    return m_strip->GetTooltip (pointPx, outText, outAnchorPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockInspectorPanel::Paint
//
////////////////////////////////////////////////////////////////////////////////

void BlockInspectorPanel::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    bool  isOpen = m_model != nullptr && m_model->IsOpen();



    //  Opening a Contents row can widen the list, and the column with it.
    if (isOpen && m_scaler.GetDpi() != 0 && GetFitMapPx (m_scaler) != m_mapPx)
    {
        Layout (GetBounds(), m_scaler);
    }

    m_hexPane.SetTheme (theme, m_viewContext.palette.colors);
    m_splitters.Paint (painter, theme);

    if (isOpen)
    {
        m_hexPane.PaintPanel (painter, m_scaler);
    }

    DxuiPanel::Paint (painter, text, theme);
    m_header.Paint (painter, text, theme, m_scaler, m_jobs, isOpen);

    if (isOpen)
    {
        m_hexPane.PaintTitles (text, *m_model, m_scaler);
        m_buttons.Paint (painter, { m_frames.isFieldsBeside, m_hexPane.GetPairFrames().isSide }, theme, m_hexPane.GetPanelTheme(), m_scaler);
    }

    m_imageTabs->PaintOverlay (painter, theme);

    if (m_hexPane.RefitRows())
    {
        Layout (GetBounds(), m_scaler);
        NotifyChanged();
    }

    //  The views measure their rows as they paint, so the blocks in view are
    //  known only now; any not drawn yet are loaded and drawn.
    if (isOpen && !IsBusy() && m_hexPane.IsMissingBlocks())
    {
        Refresh();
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
    RECT                        cancel  = m_header.GetCancel().GetBounds();
    RECT                        map     = m_map->GetBounds();
    RECT                        bounds  = GetBounds();
    bool                        isMoved = false;
    BlockPanelSplitters::Areas  areas   = { bounds, { m_frames.mapColumn.left, m_frames.tabContent.top, m_frames.mapColumn.right, m_frames.mapColumn.bottom },
                                            m_frames.blockArea, m_frames.isFieldsBeside, m_hexPane.GetFields().MeasureLeastHeightPx() };



    if (IsBusy())
    {
        return m_header.GetCancel().IsVisible() && PtInRect (&cancel, ev.positionDip) ? DxuiPanel::OnMouse (ev) : true;
    }

    if (m_toolbar.OnMouse (ev))
    {
        NotifyChanged();
        return true;
    }

    if (m_mouseOwner == nullptr && m_splitters.OnMouse (ev, areas, isMoved))
    {
        if (isMoved)
        {
            Layout (bounds, m_scaler);
            NotifyChanged();
        }

        return true;
    }

    if (m_mouseOwner == nullptr && OnAreaButton (ev))
    {
        return true;
    }

    //  A press moves the keyboard focus to the control under it, so the
    //  search box, Contents, the Differences list and the hex view each get
    //  keys once clicked, until a click elsewhere.
    if (ev.kind == DxuiMouseEventKind::Down && m_onPressed)
    {
        for (IDxuiControl * child : { (IDxuiControl *) &m_hexPane.GetHexView(), (IDxuiControl *) &m_hexPane.GetHexViewB(), (IDxuiControl *) &m_contents.GetSearch(), (IDxuiControl *) &m_contents.GetList(), (IDxuiControl *) m_diffs,
                                      (IDxuiControl *) m_issues, (IDxuiControl *) &m_hexPane.GetFields() })
        {
            RECT  r = child->GetBounds();

            if (child->IsVisible() && PtInRect (&r, ev.positionDip))
            {
                m_isEditingB = child == (IDxuiControl *) &m_hexPane.GetHexViewB() ? true : child == (IDxuiControl *) &m_hexPane.GetHexView() ? false : m_isEditingB;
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
        for (IDxuiControl * child : { (IDxuiControl *) &m_hexPane.GetHexView(), (IDxuiControl *) &m_hexPane.GetHexViewB(), (IDxuiControl *) &m_hexPane.GetFields(), (IDxuiControl *) &m_contents.GetList(), (IDxuiControl *) m_diffs,
                                      (IDxuiControl *) m_issues, (IDxuiControl *) m_strip })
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
    LPCWSTR  cursor = m_splitters.GetCursor (clientPx, m_frames.isFieldsBeside);



    return cursor != nullptr ? cursor : DxuiPanel::GetCursorForPoint (clientPx);
}
