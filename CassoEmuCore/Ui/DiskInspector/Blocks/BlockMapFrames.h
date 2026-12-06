#pragma once

#include "Pch.h"

class BlockMapGrid;
class DxuiDpiScaler;
class IDxuiPainter;
class IDxuiTextRenderer;
class IDxuiTheme;





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapFrames
//
//  The outlines block mode's map draws around each volume inside another,
//  such as DOS Master's DOS volumes in a ProDOS volume: a stepped outline
//  with rounded corners in the gaps around the volume's cells, and the
//  volume's label in a break in its top edge, over the cells. A label
//  fades as the pointer nears it, so the cells under it can be seen. The
//  frames are drawn only; they take no mouse input.
//
////////////////////////////////////////////////////////////////////////////////

class BlockMapFrames
{
public:
    static constexpr float  kCornerDip   = 4.0f;
    static constexpr float  kFontDip     = 11.0f;
    static constexpr float  kLabelPadDip = 4.0f;
    static constexpr float  kNearDip     = 32.0f;   // how near the pointer starts to fade a label
    static constexpr float  kFadedAlpha  = 0.15f;   // a label's opacity with the pointer on it
    static constexpr float  kLineHeight  = 1.4f;    // a label's height against its text

    //  A volume's blocks, from the first of the map's range, and its label.
    struct Frame
    {
        uint32_t      first = 0;
        uint32_t      count = 0;
        std::wstring  label;
    };

    //  A rectangle in pixels, with fractions.
    struct Box
    {
        float  left   = 0.0f;
        float  top    = 0.0f;
        float  right  = 0.0f;
        float  bottom = 0.0f;
    };

    //  A top edge a label can break: its ends and height, from the grid's
    //  top left.
    struct Edge
    {
        float  left  = 0.0f;
        float  right = 0.0f;
        float  y     = 0.0f;
    };

    void                   SetFrames (vector<Frame> frames) { m_frames = std::move (frames); }
    const vector<Frame>  & GetFrames () const               { return m_frames; }

    //  The closed outlines around blocks first to last, and the top edges a
    //  label can go on, first the one along the first row. Each line runs
    //  through the gap before a cell, so an outline is clear of its cells.
    static void  GetOutlines (const BlockMapGrid            & grid,
                              uint32_t                        first,
                              uint32_t                        last,
                              vector<vector<DxuiPointF>>    & outOutlines,
                              vector<Edge>                  & outEdges);

    //  A label's opacity with the pointer at a point: faded on the label,
    //  rising to opaque at `nearPx` from it.
    static float  GetLabelAlpha (const Box & label, POINT pointerPx, float nearPx);

    //  The frames on the grid, whose top left is at (left, top). The pointer
    //  fades the labels near it; a pointer off the map is at INT_MIN.
    void  Paint (IDxuiPainter         & painter,
                 IDxuiTextRenderer    & text,
                 const IDxuiTheme     & theme,
                 const DxuiDpiScaler  & scaler,
                 const BlockMapGrid   & grid,
                 float                  left,
                 float                  top,
                 POINT                  pointerPx) const;

    //  Whether a pointer at either point has any label at another opacity,
    //  as the last Paint placed the labels.
    bool  IsFadeChanged (POINT fromPx, POINT toPx, const DxuiDpiScaler & scaler) const;

private:
    static bool  TryPlaceLabel  (IDxuiTextRenderer    & text,
                                 const DxuiDpiScaler  & scaler,
                                 const Frame          & frame,
                                 const vector<Edge>   & edges,
                                 float                  left,
                                 float                  top,
                                 Box                  & outBox);
    static void  DrawBrokenLine (IDxuiPainter & painter, DxuiPointF from, DxuiPointF to, const vector<Box> & labels, float thickness, uint32_t argb);

    vector<Frame>        m_frames;
    mutable vector<Box>  m_labelRects;   // where the last Paint drew each label
};
