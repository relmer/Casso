#pragma once

#include "Pch.h"
#include "Debugger/DiagnosticsSnapshot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskHeadView
//
//  The head over the disk's tracks, at quarter-track resolution: the drive's
//  name, then a ruler with a tick for every track and a marker where the head
//  is. Under the ruler, the head's track, the word Motor, lit while the motor
//  is on, and the four stepper phase magnets in the order 3 2 1 0, each lit
//  while on, ending at the ruler's right edge.
//
//  The marker sweeps toward the head's track at the drive's stepping speed
//  rather than jumping a frame at a time. It arrives bright and settles to
//  the accent, and each quarter track it leaves fades out behind it.
//
////////////////////////////////////////////////////////////////////////////////

class DiskHeadView : public IDxuiControl
{
public:
    static constexpr int      kRulerDip     = 18;
    static constexpr int      kGapDip       = 4;
    static constexpr int      kRowDip       = 14;
    static constexpr int      kLampDip      = 12;
    static constexpr int      kLampStepDip  = 34;
    static constexpr int      kCaptionDip   = 56;
    static constexpr int      kLabelGapDip  = 12;
    static constexpr int      kDriveDip     = 60;       // the drive's name, ahead of the ruler
    static constexpr int      kQuarters     = 4;
    static constexpr int      kMajorTrack   = 5;

    //  DOS 3.3 steps a half track in about 3 ms once it is up to speed.
    static constexpr double   kMsPerQuarter = 1.5;
    static constexpr int64_t  kSettleMs     = 500;      // arrival flash down to the accent
    static constexpr int64_t  kFadeMs       = 1500;     // a track left behind, to gone

    static constexpr int      kSideBySideDip = 300;    // the narrowest a drive is drawn beside the other

    //  Which drive the view draws: the selected one, a numbered drive, the
    //  first two (Both), or every drive the payload has (All). Several are
    //  side by side in two columns where each has kSideBySideDip, and one
    //  over the next where not.
    enum class DriveChoice
    {
        Selected,
        Drive1,
        Drive2,
        Both,
        Drive3,
        Drive4,
        All,
    };

    void                         SetHead      (const DiagnosticsDiskHead & head);
    const DiagnosticsDiskHead  & GetHead      () const                         { return m_head; }
    void                         SetChoice    (DriveChoice choice);
    DriveChoice                  GetChoice    () const                         { return m_choice; }
    const DiskHeadView         * GetOther     () const                         { return m_others.empty() ? nullptr : m_others.front().get(); }
    int                          GetViewCount () const;

    //  One drive's head from the payload: the selected drive's as it is, the
    //  other's at its quarter track with its phases and motor off.
    static DiagnosticsDiskHead   MakeDriveHead (const DiagnosticsDiskHead & payload, int drive);

    //  Whether two drives go side by side in a width.
    static bool                  IsSideBySide  (int widthPx, const DxuiDpiScaler & scaler);

    //  The ruler and the row under it; two drives one over the other where
    //  they don't fit side by side.
    int                          GetPreferredHeightPx (int widthPx, const DxuiDpiScaler & scaler) const;

    //  The ruler's left edge, past the drive's name, and the head marker's
    //  left edge and width, in pixels.
    float                        GetRulerLeft () const;
    float                        GetHeadX     () const;
    float                        GetHeadWidth () const;

    //  What the colors under a point mean, for the tip there; empty off the
    //  view.
    std::wstring                 GetColorTipAt (POINT clientPx) const;

    //  The marker's color on the move and as it arrives.
    static uint32_t              GetFlashColor (const IDxuiTheme & theme);

    void                Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void                Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    void                Tick              (int64_t nowMs) override;
    DxuiAccessibleRole  GetAccessibleRole () const override { return DxuiAccessibleRole::Custom; }
    std::wstring        GetAccessibleName () const override { return L"Disk head"; }

private:
    void  PaintRuler (IDxuiPainter & painter, const IDxuiTheme & theme) const;
    void  PaintLamps (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const;

    //  The marker's color: bright on the move and as it arrives, then the
    //  accent; muted while the motor rests.
    uint32_t  GetHeadColor (const IDxuiTheme & theme) const;

    int   GetQuarterCount () const { return std::max (1, m_head.maxQuarterTrack + 1); }

    //  "Drive 1" and "Track 17.25".
    std::wstring  GetDriveText  () const;
    std::wstring  GetTrackText  () const;

    //  1 where the row under the ruler fits the ruler's width, less where it
    //  has to shrink.
    float         GetLampScale  (float widthPx) const;

    void  SetDriveHead  (const DiagnosticsDiskHead & head);
    void  SetOtherCount (int count);

    DiagnosticsDiskHead                         m_head;
    DiagnosticsDiskHead                         m_payload;
    DriveChoice                                 m_choice  = DriveChoice::Selected;
    std::vector<std::unique_ptr<DiskHeadView>>  m_others;   // the drives after the first, when several are drawn
    DxuiDpiScaler                               m_scaler;
    float                                       m_fontDip = 12.0f;   // the label's font, as last painted

    bool                         m_placed    = false;               // the marker has a position yet
    double                       m_shown     = 0.0;                 // the marker's quarter track, on its way to the head's
    int64_t                      m_nowMs     = 0;
    int64_t                      m_arriveMs  = INT64_MIN / 2;       // when the marker last reached the head
    std::map<int, int64_t>       m_trail;                           // quarter track -> when the marker left it
};
