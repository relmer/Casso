#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockImageFile.h"
#include "Devices/Disk/Inspector/Blocks/BlockInspectorModel.h"
#include "Ui/DiskInspector/Blocks/BlockCellColors.h"
#include "Ui/DiskInspector/Blocks/BlockContentsTree.h"
#include "Ui/DiskInspector/Blocks/BlockHeaderText.h"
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

    m_names      = { BlockHeaderText::GetSideNames (model).a, BlockHeaderText::GetSideNames (model).b };
    m_background = palette.background;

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
    m_scaler     = scaler;
    m_isAnimated = DxuiSystemSettings::Instance().AreAnimationsEnabled();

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
//  BlockImageTabs::PaintOverlay
//
//  The swap is drawn after every other part of the panel, so a preview
//  passes over the tab pane between the tabs and the map.
//
////////////////////////////////////////////////////////////////////////////////

void BlockImageTabs::PaintOverlay (IDxuiPainter & painter, const IDxuiTheme & theme) const
{
    if (IsVisible() && IsAnimating())
    {
        PaintSwap (painter, theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::GetThumbRect
//
//  A tab's preview, as tall as the tab less its padding, at the tab's
//  outside end: the left end of A's tab and the right end of B's.
//
////////////////////////////////////////////////////////////////////////////////

RECT BlockImageTabs::GetThumbRect (size_t index) const
{
    const RECT  & r      = m_tabRects[index];
    int           pad    = (int) std::lround (m_scaler.ToPxf (kPadDip));
    int           thumbH = std::max (0, (int) (r.bottom - r.top) - 2 * pad);
    int           thumbW = thumbH * (int) kThumbColumns / (int) kThumbRows;
    int           x      = (index == 0) ? r.left + pad : r.right - pad - thumbW;



    return { x, r.top + pad, x + thumbW, r.top + pad + thumbH };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::PaintThumbnail
//
//  An image's preview stretched over a rect, cell by cell.
//
////////////////////////////////////////////////////////////////////////////////

void BlockImageTabs::PaintThumbnail (IDxuiPainter & painter, size_t index, const RECT & r) const
{
    float  cellW = (float) (r.right - r.left) / (float) kThumbColumns;
    float  cellH = (float) (r.bottom - r.top) / (float) kThumbRows;



    painter.FillRect ((float) r.left, (float) r.top, (float) (r.right - r.left), (float) (r.bottom - r.top), m_background);

    for (size_t cell = 0; index < m_thumbnails.size() && cell < m_thumbnails[index].size(); cell++)
    {
        painter.FillRect ((float) r.left + cellW * (float) (cell % kThumbColumns), (float) r.top + cellH * (float) (cell / kThumbColumns), cellW, cellH, m_thumbnails[index][cell]);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::PaintGlow
//
//  A soft glow in the accent color behind the selected tab's preview, as
//  rings that fade out from its edge.
//
////////////////////////////////////////////////////////////////////////////////

void BlockImageTabs::PaintGlow (IDxuiPainter & painter, const RECT & r, uint32_t accent) const
{
    constexpr int    kRings     = 4;
    constexpr float  kRingDip   = 1.5f;
    constexpr float  kAlphaMost = 96.0f;



    float     ring  = m_scaler.ToPxf (kRingDip);
    float     grow  = 0.0f;
    uint32_t  alpha = 0;



    for (int i = kRings; i >= 1; i--)
    {
        grow  = ring * (float) i;
        alpha = (uint32_t) (kAlphaMost * (float) (kRings + 1 - i) / (float) (kRings + 1));

        painter.FillRoundedRect ((float) r.left - grow, (float) r.top - grow, (float) (r.right - r.left) + 2.0f * grow, (float) (r.bottom - r.top) + 2.0f * grow,
                                 grow, (accent & 0x00FFFFFFu) | (alpha << 24));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::StartSwap
//
//  The clicked tab's preview grows into the map while the map shrinks into
//  the other tab's preview, over a tab's slide time. With the system's
//  animations off, the map changes at once.
//
////////////////////////////////////////////////////////////////////////////////

void BlockImageTabs::StartSwap (int toImage, int64_t nowMs)
{
    bool  isTab = toImage >= 0 && (size_t) toImage < m_tabRects.size() && m_tabRects.size() == m_thumbnails.size();



    if (!isTab || toImage == m_activeImage || IsRectEmpty (&m_mapArea) || !m_isAnimated)
    {
        m_swapStartMs = -1;
        return;
    }

    m_swapTo      = toImage;
    m_swapFrom    = m_activeImage;
    m_swapStartMs = nowMs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::GetSwapShare
//
//  How far the swap has gone, eased in and out, from 0 to 1; 1 with no
//  swap under way.
//
////////////////////////////////////////////////////////////////////////////////

float BlockImageTabs::GetSwapShare (int64_t nowMs) const
{
    float  share = 0.0f;



    if (m_swapStartMs < 0 || nowMs - m_swapStartMs >= kSwapMs)
    {
        return 1.0f;
    }

    share = std::clamp ((float) (nowMs - m_swapStartMs) / (float) kSwapMs, 0.0f, 1.0f);

    return DxuiAnimation::ApplyEase (DxuiTweenEase::EaseInOut, share);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::IsAnimating
//
////////////////////////////////////////////////////////////////////////////////

bool BlockImageTabs::IsAnimating() const
{
    return GetSwapShare ((int64_t) GetTickCount64()) < 1.0f;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::LerpRect
//
////////////////////////////////////////////////////////////////////////////////

RECT BlockImageTabs::LerpRect (const RECT & from, const RECT & to, float share)
{
    auto  mix = [share] (LONG a, LONG b) { return (LONG) std::lround ((float) a + (float) (b - a) * share); };



    return { mix (from.left, to.left), mix (from.top, to.top), mix (from.right, to.right), mix (from.bottom, to.bottom) };
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::PaintSwap
//
//  Over the map, which already draws the new image: the map's area cleared,
//  then the old image's preview shrinking from the map into its tab and the
//  new image's growing from its tab into the map.
//
////////////////////////////////////////////////////////////////////////////////

void BlockImageTabs::PaintSwap (IDxuiPainter & painter, const IDxuiTheme & theme) const
{
    float  share = GetSwapShare ((int64_t) GetTickCount64());



    painter.FillRect ((float) m_mapArea.left, (float) m_mapArea.top, (float) (m_mapArea.right - m_mapArea.left), (float) (m_mapArea.bottom - m_mapArea.top), theme.Background());

    PaintThumbnail (painter, (size_t) m_swapFrom, LerpRect (m_mapArea, GetThumbRect ((size_t) m_swapFrom), share));
    PaintThumbnail (painter, (size_t) m_swapTo,   LerpRect (GetThumbRect ((size_t) m_swapTo), m_mapArea, share));
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::PaintTab
//
//  The preview at the tab's outside end with the name inside it: A's
//  preview at the left with its name after it, and B's at the right with
//  its name before it. The bar has no fill; the selected image's preview
//  has a glow in the accent color behind it, and its name is in the text
//  color, the other's muted. The other's preview under the pointer is
//  outlined in the accent color, and its name is in the text color.
//
////////////////////////////////////////////////////////////////////////////////

void BlockImageTabs::PaintTab (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, size_t index) const
{
    const RECT  & r          = m_tabRects[index];
    float         pad        = m_scaler.ToPxf (kPadDip);
    RECT          thumb      = GetThumbRect (index);
    bool          isSelected = (int) index == m_activeImage;
    bool          isHovered  = !isSelected && (int) index == m_hoverTab;
    bool          isLeft     = index == 0;
    float         textLeft   = isLeft ? (float) thumb.right + pad : (float) r.left + pad;
    float         textRight  = isLeft ? (float) r.right - pad : (float) thumb.left - pad;
    HRESULT       hr         = S_OK;



    if (isSelected)
    {
        PaintGlow (painter, thumb, theme.Accent());
    }

    PaintThumbnail (painter, index, thumb);
    painter.OutlineRect ((float) thumb.left, (float) thumb.top, (float) (thumb.right - thumb.left), (float) (thumb.bottom - thumb.top), isHovered ? m_scaler.ToPxf (kHoverEdgeDip) : 1.0f, isHovered ? theme.Accent() : theme.ButtonBorder());

    hr = text.DrawString (m_names[index].c_str(), textLeft, (float) r.top, std::max (0.0f, textRight - textLeft), (float) (r.bottom - r.top),
                          isSelected || isHovered ? theme.Foreground() : theme.ForegroundMuted(), m_scaler.ToPxf (kFontDip), DxuiTheme::GetUiFace(),
                          isLeft ? DxuiTextHAlign::Left : DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlockImageTabs::OnMouse
//
//  A press on a segment changes the map to its partition, and a press on a
//  tab's preview makes its image the active one. The pointer's moves mark
//  the preview under it.
//
////////////////////////////////////////////////////////////////////////////////

bool BlockImageTabs::OnMouse (const DxuiMouseEvent & ev)
{
    int           segment = -1;
    int           tab     = -1;
    vector<RECT>  thumbs;



    for (size_t i = 0; i < m_tabRects.size(); i++)
    {
        thumbs.push_back (GetThumbRect (i));
    }

    if (ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Leave)
    {
        m_hoverTab = ev.kind == DxuiMouseEventKind::Move ? HitTest (thumbs, ev.positionDip) : -1;
        return false;
    }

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

    tab = HitTest (thumbs, ev.positionDip);

    if (tab >= 0)
    {
        StartSwap (tab, (int64_t) GetTickCount64());
    }

    if (tab >= 0 && m_onImage)
    {
        m_onImage (tab);
    }

    return tab >= 0;
}
