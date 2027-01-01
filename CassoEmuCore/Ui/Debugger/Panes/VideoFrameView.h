#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/VideoFrameModes.h"
#include "Ui/Debugger/Panes/VideoLogText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  VideoFrameView
//
//  A picture of one video frame: its 262 scanlines from top to bottom and the
//  65 cycles of each from left to right, with a band for each display mode and
//  a mark at the video log's selected change, or at the pointer's place on the
//  graph. The blanking has a color of no mode. Under the picture is the time
//  the frame started at. Each part of the picture has a tip: a mode's band, the
//  horizontal and the vertical blanking, and the mark.
//
//  Bounds are pixels, like every Dxui control.
//
////////////////////////////////////////////////////////////////////////////////

class VideoFrameView : public IDxuiControl
{
public:
    using Spans = std::vector<VideoFrameModes::Span>;

    static constexpr int  kCaptionDip = 16;

    struct Frame
    {
        Spans                      spans;
        std::vector<std::wstring>  changes;                  // for each span, what turned its mode on, or empty
        std::optional<uint32_t>    mark;                     // the marked cycle in the frame
        bool                       isMarkAtPointer = false;  // the mark is at the pointer on the graph, or else at the selected row
        std::wstring               time;
    };

    void  SetFrame (Frame frame) { m_frame = std::move (frame); }

    const Spans              & GetSpans () const { return m_frame.spans; }
    std::optional<uint32_t>    GetMark  () const { return m_frame.mark; }
    const std::wstring       & GetTime  () const { return m_frame.time; }

    //  The cycle in the frame at a point; none off the picture.
    std::optional<uint32_t>    GetCycleAt  (POINT point) const;
    bool                       TryGetTipAt (POINT point, std::wstring & text) const;

    //  The width of a picture at a height, as a television's sides.
    static int                 GetWidthFor (int heightPx) { return heightPx * 4 / 3; }

    static uint32_t            GetColor    (VideoLogText::Screen screen);

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }

    //  The modes from the top of the frame down.
    std::wstring        GetAccessibleName () const override;

private:
    RECT          GetPicture  () const;
    float         GetX        (uint32_t cycleInLine) const;
    float         GetY        (uint32_t scanline) const;
    bool          IsAtMark    (POINT point) const;
    std::wstring  GetSpanText (const VideoFrameModes::Span & span) const;
    std::wstring  GetNearText (POINT point, const VideoFrameModes::Span & span) const;
    std::wstring  GetAreaText (POINT point, uint32_t cycle) const;

    void   PaintSpan    (IDxuiPainter & painter, const VideoFrameModes::Span & span) const;
    void   PaintLabel   (IDxuiTextRenderer & text, const IDxuiTheme & theme, const VideoFrameModes::Span & span) const;

    //  The first of two texts if it fits in an area, or else the second. None
    //  is on a band lower than a line of text.
    void   PaintFit     (IDxuiTextRenderer & text, const IDxuiTheme & theme, float left, float top, float width, float height, const std::wstring & longer, const std::wstring & shorter, uint32_t color) const;
    void   PaintFitBand (IDxuiTextRenderer & text, const IDxuiTheme & theme, float left, float top, float width, float height, const std::wstring & longer, const std::wstring & shorter, uint32_t color) const;

    Frame          m_frame;
    DxuiDpiScaler  m_scaler;
};
