#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockImageFile.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockCellColors.h"
#include "Ui/DiskInspector/Blocks/BlockContentsTree.h"
#include "Ui/DiskInspector/Blocks/BlockImageTabs.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::PlanSegments
//
//  Where the bar is too narrow for every segment at `minPx`, the segments
//  share it equally.
//
////////////////////////////////////////////////////////////////////////////////

vector<RECT> BlockImageTabs::PlanSegments (const RECT & bar, const vector<uint32_t> & counts, int minPx)
{
    vector<RECT>  rects;
    int           width = std::max (0, (int) (bar.right - bar.left));
    int           n     = (int) counts.size();
    int           base  = 0;
    int           extra = 0;
    uint64_t      total = 0;
    int           x     = bar.left;
    int           w     = 0;



    if (n == 0)
    {
        return rects;
    }

    base  = std::min (std::max (0, minPx), width / n);
    extra = width - base * n;

    for (uint32_t count : counts)
    {
        total += count;
    }

    for (int i = 0; i < n; i++)
    {
        w = base + (total == 0 ? extra / n : (int) ((uint64_t) extra * counts[(size_t) i] / total));
        w = i + 1 == n ? (int) bar.right - x : std::min (w, (int) bar.right - x);

        rects.push_back ({ x, bar.top, x + w, bar.bottom });
        x += w;
    }

    return rects;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::PlanTabs
//
////////////////////////////////////////////////////////////////////////////////

vector<RECT> BlockImageTabs::PlanTabs (const RECT & area, size_t count)
{
    vector<uint32_t>  equal (count, 1);



    return PlanSegments (area, equal, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::HitTest
//
////////////////////////////////////////////////////////////////////////////////

int BlockImageTabs::HitTest (const vector<RECT> & rects, POINT point)
{
    for (size_t i = 0; i < rects.size(); i++)
    {
        if (PtInRect (&rects[i], point))
        {
            return (int) i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::BuildThumbnail
//
//  A cell with a block a difference covers has the first such kind's color;
//  otherwise a block in use makes it gray.
//
////////////////////////////////////////////////////////////////////////////////

vector<uint32_t> BlockImageTabs::BuildThumbnail (const vector<SectorRole> & roles, const vector<int8_t> & kinds, const DiskInspectorPalette & palette)
{
    uint64_t          cells  = (uint64_t) kThumbColumns * kThumbRows;
    uint64_t          count  = roles.size();
    vector<uint32_t>  colors (cells, palette.background);
    uint64_t          first  = 0;
    uint64_t          end    = 0;
    bool              isUsed = false;
    int8_t            kind   = BlockCellColors::kNoKind;



    for (uint64_t cell = 0; cell < cells && count > 0; cell++)
    {
        first  = cell * count / cells;
        end    = std::max (first + 1, (cell + 1) * count / cells);
        isUsed = false;
        kind   = BlockCellColors::kNoKind;

        for (uint64_t block = first; block < end && block < count; block++)
        {
            isUsed = isUsed || roles[block] != SectorRole::Free;
            kind   = kind == BlockCellColors::kNoKind && block < kinds.size() ? kinds[block] : kind;
        }

        colors[cell] = BlockCellColors::GetCompareColor (palette, isUsed ? SectorRole::FileData : SectorRole::Free, kind);
    }

    return colors;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::Refresh
//
//  The partitions are the active image's bands of the partition map, not a
//  volume inside another. Each image's thumbnail colors that image's blocks by
//  the kind of the difference that covers them.
//
////////////////////////////////////////////////////////////////////////////////

void BlockImageTabs::Refresh (const BlockInspectorModel & model, const BlockInspectorModel & active, const DiskInspectorPalette & palette)
{
    const vector<BlockBand>  & bands = active.GetBands();
    bool                       isNew = false;



    if (!model.IsOpen() || !active.IsOpen())
    {
        return;
    }

    isNew = model.GetMapGeneration() != m_mapGeneration || model.GetComparisonGeneration() != m_diffGeneration || model.GetOther() != m_other || &active != m_active;

    if (!isNew)
    {
        return;
    }

    m_mapGeneration  = model.GetMapGeneration();
    m_diffGeneration = model.GetComparisonGeneration();
    m_other          = model.GetOther();
    m_active         = &active;

    m_bands.clear();
    m_counts.clear();
    m_labels.clear();
    m_names.clear();

    for (vector<uint32_t> & thumbnail : m_thumbnails)
    {
        thumbnail.clear();
    }

    for (size_t i = 0; i < bands.size(); i++)
    {
        if (bands[i].isMap || bands[i].isNested || bands[i].volume < 0 || bands[i].volume >= active.GetVolumeCount())
        {
            continue;
        }

        m_bands.push_back  ((int) i);
        m_counts.push_back (bands[i].count);
        m_labels.push_back (bands[i].label + L", " + BlockContentsTree::GetFileSystemName (active.GetVolumeMap (bands[i].volume).fileSystem));
    }

    if (model.GetOtherModel() == nullptr)
    {
        return;
    }

    m_names = { L"A  " + fs::path (model.GetFile().GetPath()).filename().wstring(), L"B  " + fs::path (model.GetOther()->GetPath()).filename().wstring() };

    m_thumbnails[0] = BuildImageThumbnail (model, false, model, palette);
    m_thumbnails[1] = BuildImageThumbnail (*model.GetOtherModel(), true, model, palette);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::BuildImageThumbnail
//
//  `image`'s roles, colored by the kinds of `model`'s comparison in that
//  image's numbers.
//
////////////////////////////////////////////////////////////////////////////////

vector<uint32_t> BlockImageTabs::BuildImageThumbnail (const BlockInspectorModel & image, bool isB, const BlockInspectorModel & model, const DiskInspectorPalette & palette)
{
    vector<SectorRole>  roles (image.GetBlockCount(), SectorRole::Free);



    for (uint32_t block = 0; block < image.GetBlockCount(); block++)
    {
        roles[block] = image.GetRole (block);
    }

    return BuildThumbnail (roles, BlockCellColors::BuildKinds (model.GetVolumeDifferences(), isB, image.GetBlockCount()), palette);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::Place
//
////////////////////////////////////////////////////////////////////////////////

void BlockImageTabs::Place (const RECT & tabs, const RECT & bar, const DxuiDpiScaler & scaler)
{
    RECT  both = {};



    m_tabArea = tabs;
    m_barArea = bar;

    (void) UnionRect (&both, &tabs, &bar);
    Layout (both, scaler);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::Layout
//
////////////////////////////////////////////////////////////////////////////////

void BlockImageTabs::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);
    m_scaler = scaler;

    m_segments = IsRectEmpty (&m_barArea) ? vector<RECT>() : PlanSegments (m_barArea, m_counts, (int) std::lround (scaler.ToPxf (kMinSegmentDip)));
    m_tabRects = IsRectEmpty (&m_tabArea) ? vector<RECT>() : PlanTabs (m_tabArea, m_names.size());
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::Paint
//
//  The active segment and tab are filled in the accent color.
//
////////////////////////////////////////////////////////////////////////////////

void BlockImageTabs::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    float     pad    = m_scaler.ToPxf (kPadDip);
    float     font   = m_scaler.ToPxf (kFontDip);
    bool      isOn   = false;
    uint32_t  fill   = 0;
    HRESULT   hr     = S_OK;



    for (size_t i = 0; i < m_segments.size() && i < m_labels.size(); i++)
    {
        const RECT  & r = m_segments[i];

        isOn = m_bands[i] == m_activeBand;
        fill = isOn ? theme.Accent() : theme.ButtonIdle();

        painter.FillRect    ((float) r.left, (float) r.top, (float) (r.right - r.left), (float) (r.bottom - r.top), fill);
        painter.OutlineRect ((float) r.left, (float) r.top, (float) (r.right - r.left), (float) (r.bottom - r.top), 1.0f, theme.ButtonBorder());

        hr = text.DrawString (m_labels[i].c_str(), (float) r.left + pad, (float) r.top, std::max (0.0f, (float) (r.right - r.left) - 2 * pad), (float) (r.bottom - r.top),
                              DiskInspectorPalette::GetTextColorOn (fill), font, DxuiTheme::GetUiFace(), DxuiTextHAlign::Center, DxuiTextVAlign::Center,
                              DxuiFontWeight::Normal, false);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    for (size_t i = 0; i < m_tabRects.size(); i++)
    {
        PaintTab (painter, text, theme, i);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::PaintTab
//
//  The thumbnail at the tab's left, as tall as the tab, then the name.
//
////////////////////////////////////////////////////////////////////////////////

void BlockImageTabs::PaintTab (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, size_t index) const
{
    const RECT  & r      = m_tabRects[index];
    float         pad    = m_scaler.ToPxf (kPadDip);
    float         thumbH = std::max (0.0f, (float) (r.bottom - r.top) - 2 * pad);
    float         thumbW = thumbH * (float) kThumbColumns / (float) kThumbRows;
    float         cellW  = thumbW / (float) kThumbColumns;
    float         cellH  = thumbH / (float) kThumbRows;
    float         x      = (float) r.left + pad;
    float         y      = (float) r.top + pad;
    uint32_t      fill   = (int) index == m_activeImage ? theme.Accent() : theme.ButtonIdle();
    HRESULT       hr     = S_OK;



    painter.FillRect    ((float) r.left, (float) r.top, (float) (r.right - r.left), (float) (r.bottom - r.top), fill);
    painter.OutlineRect ((float) r.left, (float) r.top, (float) (r.right - r.left), (float) (r.bottom - r.top), 1.0f, theme.ButtonBorder());

    for (size_t cell = 0; index < m_thumbnails.size() && cell < m_thumbnails[index].size(); cell++)
    {
        painter.FillRect (x + cellW * (float) (cell % kThumbColumns), y + cellH * (float) (cell / kThumbColumns), cellW, cellH, m_thumbnails[index][cell]);
    }

    hr = text.DrawString (m_names[index].c_str(), x + thumbW + pad, (float) r.top, std::max (0.0f, (float) r.right - x - thumbW - 2 * pad), (float) (r.bottom - r.top),
                          DiskInspectorPalette::GetTextColorOn (fill), m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(), DxuiTextHAlign::Left,
                          DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::OnMouse
//
//  A press on a segment changes the map to its partition, and a press on a
//  tab makes its image the active one.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockImageTabs::OnMouse (const DxuiMouseEvent & ev)
{
    int  segment = -1;
    int  tab     = -1;



    if (ev.kind != DxuiMouseEventKind::Down || ev.button != DxuiMouseButton::Left)
    {
        return false;
    }

    segment = HitTest (m_segments, ev.positionDip);

    if (segment >= 0 && (size_t) segment < m_bands.size())
    {
        m_activeBand = m_bands[(size_t) segment];

        if (m_onBand)
        {
            m_onBand (m_activeBand);
        }

        return true;
    }

    tab = HitTest (m_tabRects, ev.positionDip);

    if (tab >= 0 && m_onImage)
    {
        m_onImage (tab);
    }

    return tab >= 0;
}
