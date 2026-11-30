#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/FileMap/FileMap.h"
#include "Ui/DiskInspector/DiskInspectorPalette.h"

class BlockInspectorModel;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs
//
//  What is over block mode's map. For a card, the partition bar: a segment
//  for each partition, as wide as its share of the blocks but never too
//  narrow to click, labeled with its name and file system; a click on one
//  calls the band function with its band. While comparing, the A and B
//  tabs: each with its image's file name and a thumbnail of its map in the
//  difference coloring; a click on one calls the image function. Refresh
//  reads the models, so Paint doesn't.
//
////////////////////////////////////////////////////////////////////////////////

class BlockImageTabs : public IDxuiControl
{
public:
    using BandFn  = std::function<void (int band)>;
    using ImageFn = std::function<void (int image)>;

    static constexpr float     kMinSegmentDip = 40.0f;
    static constexpr float     kPadDip        = 4.0f;
    static constexpr float     kFontDip       = 12.0f;
    static constexpr uint32_t  kThumbColumns  = 24;
    static constexpr uint32_t  kThumbRows     = 12;

    //  The segments across a bar for partitions of these block counts: each
    //  at least `minPx` wide where they fit, the rest of the width shared by
    //  the counts, the last to the bar's end.
    static vector<RECT>  PlanSegments (const RECT & bar, const vector<uint32_t> & counts, int minPx);

    //  Tabs side by side, each an equal share of the area.
    static vector<RECT>  PlanTabs (const RECT & area, size_t count);

    //  The index of the rect with the point, or -1.
    static int  HitTest (const vector<RECT> & rects, POINT point);

    //  A thumbnail's cells, kThumbColumns by kThumbRows, row by row, from
    //  each block's role and the kind of the difference that covers it. A
    //  cell has the color of its most notable block.
    static vector<uint32_t>  BuildThumbnail (const vector<SectorRole> & roles, const vector<int8_t> & kinds, const DiskInspectorPalette & palette);

    void  SetOnBand  (BandFn fn)  { m_onBand  = std::move (fn); }

    //  A press on a tab, with its image, 0 for A and 1 for B.
    void  SetOnImage (ImageFn fn) { m_onImage = std::move (fn); }

    //  The image whose tab is drawn as the active one.
    void  SetActiveImage (int image) { m_activeImage = image; }

    //  The partitions, the tabs' labels and the thumbnails from the model,
    //  read again when its maps or its comparison change.
    void  Refresh (const BlockInspectorModel & model, const BlockInspectorModel & active, const DiskInspectorPalette & palette);

    //  The band whose segment is drawn as the one on the map.
    void  SetActiveBand (int band) { m_activeBand = band; }
    int   GetActiveBand () const   { return m_activeBand; }

    //  The bar's band at an index of the segments, and the segments and tabs
    //  as laid out.
    const vector<int>   & GetBands    () const { return m_bands; }
    const vector<RECT>  & GetSegments () const { return m_segments; }
    const vector<RECT>  & GetTabs     () const { return m_tabRects; }

    //  The tabs in `tabs` and the bar in `bar`; either can be empty.
    void  Place (const RECT & tabs, const RECT & bar, const DxuiDpiScaler & scaler);

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;

private:
    void  PaintTab (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, size_t index) const;

    static vector<uint32_t>  BuildImageThumbnail (const BlockInspectorModel & image, bool isB, const BlockInspectorModel & model, const DiskInspectorPalette & palette);

    DxuiDpiScaler                      m_scaler;
    BandFn                             m_onBand;
    ImageFn                            m_onImage;
    vector<int>                        m_bands;
    vector<uint32_t>                   m_counts;
    vector<std::wstring>               m_labels;
    vector<std::wstring>               m_names;                      // each image's tab label
    std::array<vector<uint32_t>, 2>    m_thumbnails;                 // A's, then B's
    vector<RECT>                       m_segments;
    vector<RECT>                       m_tabRects;
    RECT                               m_tabArea        = {};
    RECT                               m_barArea        = {};
    int                                m_activeBand     = -1;
    uint32_t                           m_mapGeneration  = 0;
    uint32_t                           m_diffGeneration = 0;
    const void                       * m_other          = nullptr;   // the other image the thumbnails were built for
    const void                       * m_active         = nullptr;   // and the image the partitions were read from
    int                                m_activeImage    = 0;
};
