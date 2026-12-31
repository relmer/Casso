#pragma once

#include "Pch.h"

#include "CassoTheme.h"
#include "Shell/Layout/DriveBarFan.h"
#include "Ui/Chrome/FocusOutline.h"





//  The contents of one drive's slot on the bar. A Disk II is drawn by its DriveWidget,
//  placed in the drive's slot, so the control draws only the slot's panel.
struct DriveBarEntryView
{
    std::wstring  title;
    std::wstring  detail;
    std::wstring  name;
    bool          busy         = false;
    bool          diskII       = false;
    float         head         = 0.5f;   // 0..1 along the rail; a hard disk sits in the middle
    int64_t       lastActiveMs = 0;      // steady-clock ms the drive was last busy
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFanControl
//
//  The drive bar's 3.5-inch drives and hard disks under the desk scene, in
//  the compact drive widget's layout: the caption in a column on the left,
//  the image's name, and a rail under it that lights while the drive is busy.
//  Each class is drawn in a box. A closed class with more drives has an up
//  arrow at the right of its box, and its open fan grows the box upward.
//
//  Adopted ahead of the Disk II widgets, so the panel is drawn behind the
//  ones placed on it.
//
////////////////////////////////////////////////////////////////////////////////

class DriveBarFanControl : public IDxuiControl
{
public:
    DriveBarFan        &  GetFan ()       { return m_fan; }
    const DriveBarFan  &  GetFan () const { return m_fan; }

    void  SetViews   (std::vector<std::vector<DriveBarEntryView>> views) { m_views = std::move (views); }
    void  SetHovered (int classIndex, int entry)                         { m_hoverClass = classIndex; m_hoverEntry = entry; }

    //  The drive or arrow with the keyboard focus, or a Stop that is not valid
    //  for none. A Disk II's widget draws its outline itself.
    void  SetFocusedStop (const DriveBarFan::Stop & stop)                 { m_focusedStop = stop; }

    //  The rectangle the focus outline is drawn around; empty for none.
    RECT  GetFocusRect () const;

    //  The label column's width, the same as the Disk II widgets' on the bar.
    void  SetCaptionWidthDip (int widthDip)                              { m_captionWidthDip = widthDip; }

    //  A box with no drives in it, around the docked recorder; empty for none.
    void  SetRecorderPanel (const RECT & panel)                          { m_recorderPanel = panel; }
    RECT  GetRecorderPanel () const                                      { return m_recorderPanel; }

    //  Cuts a name longer than `maxChars` and ends it with an ellipsis.
    static std::wstring  CutName (const std::wstring & name, size_t maxChars);

    void  Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    static constexpr int      kBodyWidthPx       = 140;
    static constexpr int      kNameHeightPx      = 20;
    static constexpr int      kBarGapPx          = 3;
    static constexpr int      kBarHeightPx       = 5;
    static constexpr int      kBottomPadPx       = 8;
    static constexpr int      kCaptionGapXPx     = 6;
    static constexpr int      kCaptionHeightPx   = 15;
    static constexpr int      kPanelRadiusPx     = 4;
    static constexpr int      kArrowHalfPx       = 4;
    static constexpr float    kNameFontDip       = 12.0f;
    static constexpr float    kCaptionFontDip    = 10.5f;
    static constexpr float    kIdleRailAlpha     = 0.14f;
    static constexpr size_t   kMaxNameChars      = 22;

    void  PaintEntry (IDxuiPainter & painter, IDxuiTextRenderer & text, const CassoTheme & theme,
                      const RECT & slot, const DriveBarEntryView & view, bool hovered);
    void  PaintArrow (IDxuiPainter & painter, const CassoTheme & theme, const RECT & slot, const RECT & panel);

    DriveBarFan                                   m_fan;
    std::vector<std::vector<DriveBarEntryView>>   m_views;
    DxuiDpiScaler                                 m_scaler;
    int                                           m_hoverClass      = -1;
    int                                           m_hoverEntry      = -1;
    int                                           m_captionWidthDip = 44;
    RECT                                          m_recorderPanel   = {};
    DriveBarFan::Stop                             m_focusedStop;
    FocusOutline                                  m_focusOutline;
};
