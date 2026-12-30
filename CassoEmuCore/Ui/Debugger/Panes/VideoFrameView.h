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
//  the frame started at. A tip at the pointer has the scanline, the
//  cycle in it and the mode there.
//
//  Bounds are pixels, like every Dxui control.
//
////////////////////////////////////////////////////////////////////////////////

class VideoFrameView : public IDxuiControl
{
public:
    using Spans = std::vector<VideoFrameModes::Span>;

    static constexpr int  kCaptionDip = 16;

    //  The marked cycle in the frame, or none, and the frame's time.
    void  SetFrame (Spans spans, std::optional<uint32_t> mark, std::wstring time);

    const Spans              & GetSpans () const { return m_spans; }
    std::optional<uint32_t>    GetMark  () const { return m_mark; }
    const std::wstring       & GetTime  () const { return m_time; }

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
    RECT   GetPicture () const;
    float  GetX       (uint32_t cycleInLine) const;
    float  GetY       (uint32_t scanline) const;
    void   PaintSpan  (IDxuiPainter & painter, const VideoFrameModes::Span & span) const;
    void   PaintLabel (IDxuiTextRenderer & text, const IDxuiTheme & theme, const VideoFrameModes::Span & span) const;

    //  The first of two texts if it fits in an area, or else the second; none
    //  in an area lower than a line of text.
    void   PaintFit   (IDxuiTextRenderer & text, const IDxuiTheme & theme, float left, float top, float width, float height, const std::wstring & longer, const std::wstring & shorter, uint32_t color) const;

    Spans                    m_spans;
    std::optional<uint32_t>  m_mark;
    std::wstring             m_time;
    DxuiDpiScaler            m_scaler;
};
