#pragma once

#include "Pch.h"

#include "Ui/DiskInspector/Blocks/BlockInspectorInterfaces.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"

class BlockContentsView;
class BlockDifferencesView;
class BlockImageTabs;
class BlockInspectorModel;
class BlockMapView;
class BlockSelector;
struct BlockDifferenceItem;





////////////////////////////////////////////////////////////////////////////////
//
//  IBlockCompareHost
//
//  The panel, as the comparison calls it: drawing the selection again,
//  showing the Differences tab, and a comparison that just opened.
//
////////////////////////////////////////////////////////////////////////////////

class IBlockCompareHost
{
public:
    virtual ~IBlockCompareHost() = default;

    virtual void  Refresh            () = 0;
    virtual void  ShowDifferencesTab () = 0;
    virtual void  OnComparisonOpened () = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCompareSession
//
//  Block mode's comparison, coordinated across the panel's parts: the
//  active image, whose map, partition bar and Contents are drawn; the image
//  tabs; the Differences tab's rows selected in both images, with the
//  block each selects in B; stepping through the rows; the coloring by
//  kind; and the infobar with the totals. A block selected anywhere else
//  is compared with its counterpart in B, from BlockCounterpart.
//
////////////////////////////////////////////////////////////////////////////////

class BlockCompareSession : public IBlockDifferences
{
public:
    struct Parts
    {
        BlockInspectorModel   & model;
        IBlockCompareHost     & host;
        BlockSelector         & selector;
        BlockMapView          & map;
        BlockContentsView     & contents;
        BlockImageTabs        & tabs;
        BlockDifferencesView  & diffs;
        DxuiInfoBar           & notice;
    };

    //  The parts the session coordinates, once the panel has created them.
    void  Init (const Parts & parts);

    void  SetPalette (const DiskInspectorPalette & palette) { m_palette = palette; }

    //  When a comparison ends, A is the active image again; called before
    //  Contents is built from the active image.
    void  CheckEnded ();

    //  The image tabs, the partition bar and the map's partition, then the
    //  Differences rows, the coloring and the totals, read again when the
    //  comparison changes. For a comparison that just opened,
    //  the Differences tab and its first row are selected.
    void  PresentImages      ();
    void  PresentDifferences ();

    //  The image whose map and Contents are drawn: A's model, or B's.
    BlockInspectorModel  & GetActiveModel () const;
    void                   SetActiveImage (bool isB);

    //  The block in B compared with A's `block`: a Differences row's, or
    //  its counterpart, or the same number.
    uint32_t  GetOtherBlock (uint32_t block) const;

    //  A block of the file strip selected: A's, or B's with its
    //  counterpart in A current.
    void  SelectStripBlock (uint32_t block, bool isB);

    //  An extent of the file strip selected: its first block, as by
    //  SelectStripBlock, with the map zoomed to fit the extent.
    void  SelectStripExtent (uint32_t block, uint32_t first, uint32_t last, bool isB);

    //  A block of B selected, as by a link in B's column of the fields: B
    //  is the active image, and the block is current.
    void  SelectOtherBlock (uint32_t block);

    //  The kind of the difference over each of an image's blocks.
    const vector<int8_t> &  GetKinds (bool isB) const { return isB ? m_kindsB : m_kindsA; }

    void          ShowDifferences          () override;
    void          StepDifference           (bool isForward) override;
    size_t        GetDifferenceStepCount   () const override;
    std::wstring  FormatDifferencePosition () const override;

private:
    void      SelectDifference (const BlockDifferenceItem & item);
    void      ApplyActiveImage (bool isB);
    void      SetMapKinds      ();
    void      PlaceMap         ();
    void      SelectBand       (int band);
    uint32_t  FindCounterpart  (const BlockInspectorModel & from, const BlockInspectorModel & to, uint32_t block) const;

    std::optional<Parts>    m_parts;
    DiskInspectorPalette    m_palette        = DiskInspectorPalette::MakeFallback (true);
    vector<int8_t>          m_kindsA;
    vector<int8_t>          m_kindsB;
    bool                    m_isActiveB      = false;
    uint32_t                m_pairA          = UINT32_MAX;   // a Differences row's block in A
    uint32_t                m_pairB          = UINT32_MAX;   // and in B, compared with it while A's is current
    const void            * m_shownOther     = nullptr;      // the other image the rows were last built for
    uint32_t                m_diffGeneration = 0;
};
