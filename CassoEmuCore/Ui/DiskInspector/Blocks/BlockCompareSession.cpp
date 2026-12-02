#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockCellColors.h"
#include "Ui/DiskInspector/Blocks/BlockCompareSession.h"
#include "Ui/DiskInspector/Blocks/BlockContentsView.h"
#include "Ui/DiskInspector/Blocks/BlockCounterpart.h"
#include "Ui/DiskInspector/Blocks/BlockDifferencesView.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
#include "Ui/DiskInspector/Blocks/BlockImageTabs.h"
#include "Ui/DiskInspector/Blocks/BlockMapView.h"
#include "Ui/DiskInspector/Blocks/BlockSelector.h"
#include "Ui/DiskInspector/InspectorMarquee.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::Init
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::Init (const Parts & parts)
{
    m_parts.emplace (parts);

    m_parts->tabs.SetOnImage ([this] (int image) { SetActiveImage (image == 1); });
    m_parts->tabs.SetOnBand  ([this] (int band) { SelectBand (band); });
    m_parts->diffs.SetOnPair ([this] (const BlockDifferenceItem & item) { SelectDifference (item); });

    m_parts->notice.SetVisible  (false);
    m_parts->notice.SetSeverity (DxuiInfoBar::Severity::Info);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::SelectBand
//
//  A click on a partition's segment selects its volume's Contents row, so
//  the map changes to that volume.
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::SelectBand (int band)
{
    const BlockContentsTree  & tree   = m_parts->contents.GetTree();
    const vector<BlockBand>  & bands  = GetActiveModel().GetBands();
    int                        volume = band >= 0 && (size_t) band < bands.size() ? bands[(size_t) band].volume : -1;



    for (size_t item = 0; item < tree.GetItemCount() && volume >= 0; item++)
    {
        if (tree.GetItem ((int) item).kind == BlockContentsItem::Kind::Volume && tree.GetItem ((int) item).volume == volume)
        {
            m_parts->selector.SelectItem ((int) item);
            return;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::CheckEnded
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::CheckEnded()
{
    if (m_isActiveB && m_parts->model.GetOtherModel() == nullptr)
    {
        ApplyActiveImage (false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::PresentImages
//
//  While B is active, B's map draws the current block outlined too.
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::PresentImages()
{
    BlockInspectorModel  * other = m_parts->model.GetOtherModel();



    if (m_isActiveB && other != nullptr && other->GetBlockCount() > 0)
    {
        other->ReplaceBlock (std::min (GetOtherBlock (m_parts->model.GetBlock()), other->GetBlockCount() - 1));
    }

    m_parts->tabs.Refresh (m_parts->model, GetActiveModel(), m_palette);
    PlaceMap();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::PlaceMap
//
//  For a card, the map draws the partition with the current block; a
//  block outside every partition, such as the partition map's, doesn't
//  change the map. Any other image's map draws the whole image.
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::PlaceMap()
{
    const vector<BlockBand>  & bands = GetActiveModel().GetBands();
    const vector<int>        & parts = m_parts->tabs.GetBands();
    uint32_t                   block = m_parts->model.GetBlock();



    if (!m_parts->contents.GetTree().HasCard())
    {
        m_parts->map.SetRange (0, 0);
        return;
    }

    for (int band : parts)
    {
        if (bands[(size_t) band].Contains (block))
        {
            m_parts->map.SetRange (bands[(size_t) band].first, bands[(size_t) band].count);
            m_parts->tabs.SetActiveBand (band);
            return;
        }
    }

    if (m_parts->tabs.GetActiveBand() < 0 && !parts.empty())
    {
        m_parts->tabs.SetActiveBand (parts.front());
        m_parts->map.SetRange (bands[(size_t) parts.front()].first, bands[(size_t) parts.front()].count);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::PresentDifferences
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::PresentDifferences()
{
    BlockInspectorModel  & model = m_parts->model;
    bool                   isNew = model.GetOther() != m_shownOther && model.GetOther() != nullptr;



    if (model.GetOther() != m_shownOther || model.GetComparisonGeneration() != m_diffGeneration)
    {
        m_shownOther     = model.GetOther();
        m_diffGeneration = model.GetComparisonGeneration();
        m_parts->diffs.Refresh();

        m_kindsA = model.IsComparing() ? BlockCellColors::BuildKinds (model.GetVolumeDifferences(), false, model.GetBlockCount()) : vector<int8_t>();
        m_kindsB = model.IsComparing() && model.GetOtherModel() != nullptr ? BlockCellColors::BuildKinds (model.GetVolumeDifferences(), true, model.GetOtherModel()->GetBlockCount()) : vector<int8_t>();

        SetMapKinds();
        m_parts->map.Refresh();

        m_parts->notice.SetText    (model.IsComparing() ? BlockDifferenceText::FormatSummary (model.GetVolumeDifferences(), BlockHeaderText::GetSideNames (model)) : std::wstring());
        m_parts->notice.SetVisible (model.IsComparing());
    }

    if (isNew)
    {
        m_parts->host.OnComparisonOpened();
        m_parts->diffs.SelectFirst();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::SelectDifference
//
//  A row of the Differences tree selected in both images: A's block is
//  current, and B's block is the one the hex view and the header line
//  compare it with. A row only in B makes B the active image, and its
//  block is current. A run's blocks are all highlighted.
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::SelectDifference (const BlockDifferenceItem & item)
{
    bool                      isOnlyInB = item.blockA == BlockDifferenceItem::kNoBlock && item.blockB != BlockDifferenceItem::kNoBlock;
    uint32_t                  block     = isOnlyInB ? item.blockB : item.blockA;
    const vector<uint32_t>  & run       = isOnlyInB ? item.runB : item.runA;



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

    if (run.size() > 1)
    {
        m_parts->selector.SelectBlocks (run);
        return;
    }

    m_parts->selector.SelectBlock (block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::SelectStripBlock
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::SelectStripBlock (uint32_t block, bool isB)
{
    BlockInspectorModel  * other = m_parts->model.GetOtherModel();
    uint32_t               a     = block;



    if (isB && other != nullptr)
    {
        a       = FindCounterpart (*other, m_parts->model, block);
        a       = a == BlockCounterpart::kNoBlock ? block : a;
        m_pairA = a;
        m_pairB = block;
    }

    m_parts->selector.SelectBlock (a);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::SelectStripExtent
//
//  The block clicked is selected as a cell of the strip selects its
//  block, and the map flies to fit the extent. The map draws the
//  active image, so an extent of the other image is fitted by its first
//  and last blocks' counterparts there.
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::SelectStripExtent (uint32_t block, uint32_t first, uint32_t last, bool isB)
{
    BlockInspectorModel  * other = m_parts->model.GetOtherModel();
    uint32_t               from  = first;
    uint32_t               to    = last;



    SelectStripBlock (block, isB);

    if (other != nullptr && isB != m_isActiveB)
    {
        const BlockInspectorModel  & image  = isB ? *other : m_parts->model;
        const BlockInspectorModel  & active = GetActiveModel();

        from = FindCounterpart (image, active, first);
        to   = FindCounterpart (image, active, last);
        from = from == BlockCounterpart::kNoBlock ? first : from;
        to   = to == BlockCounterpart::kNoBlock ? last : to;
    }

    m_parts->map.ZoomToBlocks (std::min (from, to), std::max (from, to), InspectorMarquee::GetClockMs());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::SelectOtherBlock
//
//  As a Differences row only in B selects its block.
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::SelectOtherBlock (uint32_t block)
{
    if (m_parts->model.GetOtherModel() == nullptr)
    {
        return;
    }

    SetActiveImage (true);

    m_pairA = block;
    m_pairB = block;

    m_parts->selector.SelectBlock (block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::GetOtherBlock
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockCompareSession::GetOtherBlock (uint32_t block) const
{
    const BlockInspectorModel  * other = m_parts->model.GetOtherModel();
    uint32_t                     found = BlockCounterpart::kNoBlock;



    if (block == m_pairA && m_pairB != BlockDifferenceItem::kNoBlock)
    {
        return m_pairB;
    }

    if (other != nullptr)
    {
        found = FindCounterpart (m_parts->model, *other, block);
    }

    return found == BlockCounterpart::kNoBlock ? block : found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::FindCounterpart
//
//  The volumes are paired by their place on the card, so a block of
//  `from`'s volume is looked for in `to`'s volume of the same index.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t BlockCompareSession::FindCounterpart (const BlockInspectorModel & from, const BlockInspectorModel & to, uint32_t block) const
{
    int       volume = from.FindVolume (block);
    uint32_t  found  = BlockCounterpart::kNoBlock;



    if (volume < 0 || volume >= to.GetVolumeCount())
    {
        return block;
    }

    found = BlockCounterpart::Find (from.GetVolumeMap (volume), to.GetVolumeMap (volume), block - from.GetVolumeFirst (volume));

    return found == BlockCounterpart::kNoBlock ? BlockCounterpart::kNoBlock : to.GetVolumeFirst (volume) + found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::SetActiveImage
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::SetActiveImage (bool isB)
{
    bool  isActiveB = isB && m_parts->model.GetOtherModel() != nullptr;



    if (isActiveB == m_isActiveB)
    {
        return;
    }

    ApplyActiveImage (isActiveB);
    m_parts->host.Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::ApplyActiveImage
//
//  The map, the image tabs and Contents set to the active image, without
//  drawing it. B stays read-only: the hex view and the fields are A's with
//  B's beside them whichever image is active.
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::ApplyActiveImage (bool isB)
{
    m_isActiveB = isB && m_parts->model.GetOtherModel() != nullptr;

    m_parts->map.SetModel            (&GetActiveModel());
    m_parts->tabs.SetActiveImage     (m_isActiveB ? 1 : 0);
    m_parts->contents.SetModel       (&GetActiveModel());

    SetMapKinds();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::SetMapKinds
//
//  The active image's difference kinds, and the other image's filename,
//  so either image's map is colored by the differences.
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::SetMapKinds()
{
    SideNames  names = BlockHeaderText::GetSideNames (m_parts->model);



    m_parts->map.SetDifferenceKinds (m_isActiveB ? m_kindsB : m_kindsA);
    m_parts->map.SetOtherName       (m_parts->model.IsComparing() ? (m_isActiveB ? names.a : names.b) : std::wstring());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::GetActiveModel
//
////////////////////////////////////////////////////////////////////////////////

BlockInspectorModel & BlockCompareSession::GetActiveModel() const
{
    return m_isActiveB && m_parts->model.GetOtherModel() != nullptr ? *m_parts->model.GetOtherModel() : m_parts->model;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::ShowDifferences
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::ShowDifferences()
{
    m_parts->host.ShowDifferencesTab();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::StepDifference
//
////////////////////////////////////////////////////////////////////////////////

void BlockCompareSession::StepDifference (bool isForward)
{
    if (m_parts.has_value() && m_parts->model.IsComparing())
    {
        m_parts->host.ShowDifferencesTab();
        m_parts->diffs.Step (isForward);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::GetDifferenceStepCount
//
////////////////////////////////////////////////////////////////////////////////

size_t BlockCompareSession::GetDifferenceStepCount() const
{
    return m_parts.has_value() && m_parts->model.IsComparing() ? m_parts->diffs.GetStepCount() : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession::FormatDifferencePosition
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlockCompareSession::FormatDifferencePosition() const
{
    return m_parts.has_value() ? m_parts->diffs.FormatPosition() : std::wstring();
}
