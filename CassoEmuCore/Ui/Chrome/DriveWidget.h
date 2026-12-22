#pragma once

#include "Pch.h"

#include "CassoTheme.h"
#include "LedIndicator.h"
#include "../DriveWidgetState.h"





class IDriveCommandSink;


enum class DriveWidgetRegion
{
    None,
    Body,
    Eject,

    // The write-protect padlock stamped on the faceplate. Its own region
    // because the tooltip that explains protection belongs to the badge that
    // signals it, not to the whole drive: a dwell anywhere on the case was
    // answering a question the user had not asked.
    Padlock,

    // The info icon after the name of a WOZ image whose declared hardware or
    // RAM conflicts with the running machine. Its own region so a click on it
    // does not eject the disk: the icon explains, it does not act.
    Info,
};


//
//  Where the name row's parts go: the badge before the name, the name, and
//  the info icon after it. A zero width means the part is absent.
//
struct DriveNameRowLayout
{
    float  badgeX   = 0.0f;
    float  nameLeft = 0.0f;
    float  nameW    = 0.0f;
    float  iconX    = 0.0f;
    bool   fits     = false;
};


//
//  DriveWidget is the flat 2D Disk ][ drive of the compact themes; the
//  skeuomorphic theme's drives are 3D objects in the desk scene. The
//  IDxuiControl Paint signature uses an IDxuiTheme, but the widget
//  expects that theme is actually a CassoTheme and static_casts to
//  read the drive label and LED palette fields. A debug
//  dynamic_cast guard in Paint pins the contract.
//
class DriveWidget : public IDxuiControl
{
public:
    DriveWidget  ();
    ~DriveWidget () override = default;

    void               Initialize      (int slot, int drive, IDriveCommandSink * pSink);

    // Hide the whole widget: a machine with no Disk ][ controller must show
    // NO disk UI at all. Zeroing the rects alone is not enough -- Paint has no
    // bounds guard and would still stamp the "IN USE" label + LED at stale /
    // origin positions -- so also latch m_hidden, which makes Paint early-out.
    // Layout (positioning the widget for a machine that HAS a controller)
    // clears the latch.
    void               Hide            ()
    {
        m_bodyRect     = {};
        m_ejectRect    = {};
        m_labelRect    = {};
        m_barRect      = {};
        m_captionRect  = {};
        m_infoIconRect = {};
        m_hidden       = true;
    }

    void               SetFocused      (bool focused)    { m_focused = focused; }
    bool               IsFocused       () const          { return m_focused; }
    void               SyncFromState   (const DriveWidgetState & state);

    // Marquee hover trigger. The shell calls this each mouse move with
    // whether the pointer is over the widget; a fresh enter restarts the
    // one-shot basename scroll so the full filename can be re-read on
    // demand. Owns the enter-edge detection so a stationary hover doesn't
    // continuously re-trigger.
    // Returns whether the BAND-hover state changed. The compact widget draws
    // a button treatment for it, and a state nothing repaints is a state
    // nobody sees. The marquee never needed this: it is already animating, so
    // frames were arriving anyway.
    bool               UpdateMarqueeHover (bool inside, bool onInfoIcon, int64_t nowMs)
    {
        bool  wasHovered = m_bandHovered;

        if (inside && !m_marqueeHovered)
        {
            m_marqueeStartMs = nowMs;
        }

        // The compact band's button treatment rides this same signal rather
        // than a second hit test, so the highlight and the marquee can never
        // disagree about whether the pointer is on the control. The info icon
        // is the one hole: a click there does nothing, so the band is not lit
        // while the pointer is on it. The marquee still treats the pointer as
        // inside.
        m_bandHovered = inside && !onInfoIcon;

        m_marqueeHovered = inside;

        return m_bandHovered != wasHovered;
    }

    void               Paint           (IDxuiPainter        & painter,
                                        IDxuiTextRenderer   & text,
                                        const IDxuiTheme    & theme) override;

    // Crops the widget's text to a rect; null clears it. On the slide-up
    // strip the text is drawn after every fill, so without the crop it is
    // drawn over the //c switch strip while the strip slides.
    void               SetTextClip     (const RECT * clipPx)
    {
        m_textClip    = (clipPx != nullptr) ? *clipPx : RECT {};
        m_hasTextClip = (clipPx != nullptr);
    }

    // The drive bar's two-line label in place of "DRIVE N": the drive's name
    // beside the image's name and its form factor beside the rail, in a
    // label column `widthDip` wide. An empty title restores "DRIVE N" and the
    // compact column. Takes effect at the next Layout.
    void               SetBarCaption   (const std::wstring & title, const std::wstring & detail, int widthDip)
    {
        m_barTitle        = title;
        m_barDetail       = detail;
        m_captionWidthDip = title.empty() ? 0 : widthDip;
    }

    //
    //  IDxuiControl::Layout — treats boundsDip.left / boundsDip.top as
    //  the widget's anchor and computes its own body / face / slot /
    //  eject / label rects from per-DPI metrics scaled off
    //  scaler.GetDpi(). boundsDip.right / bottom are ignored (the widget
    //  has an intrinsic size; SetBounds is overwritten with the
    //  computed GetOuterRect at the end).
    //
    void               Layout          (const RECT          & boundsDip,
                                        const DxuiDpiScaler & scaler) override;

    DriveWidgetRegion  HitTest         (int x, int y) const;
    HRESULT            OnDrop          (const std::wstring & path);

    // Write-protect breakdown of the mounted image, refreshed by
    // SyncFromState. The shell reads it to decide whether to surface the
    // hover tooltip and to compose the source-specific message.
    const WriteProtectInfo  & WriteProtect     () const { return m_state.writeProtect; }
    bool                      IsWriteProtected () const { return m_state.writeProtect.Any(); }

    // Whether what the mounted WOZ image declares about the machine it needs
    // conflicts with the running one, refreshed by SyncFromState.
    bool               HasWozConflict   () const { return m_state.wozConflict; }

    // Where the info icon was last painted, or empty when it is not showing.
    // Only Paint can place it, since it follows the measured name.
    RECT               GetInfoIconRect  () const { return m_infoIconRect; }

    // The info icon's glyph and the font that has it: a Segoe MDL2 glyph, in
    // the private use area, so no other family draws it. Shared with the desk
    // scene's names, which wear the same icon.
    static constexpr const wchar_t  * kInfoIconFamily = L"Segoe MDL2 Assets";

    // How far below the text's layout center the glyph's box sits, as a
    // fraction of the font size. Centering the two boxes leaves the ring
    // riding high, because the icon font's ink sits higher in its box than
    // the body face's capitals do in theirs; this puts the ring's center on
    // the capitals' center. Measured from rendered captures.
    static constexpr float            kInfoIconDropEm = 0.17f;

    // Places the name row's parts. Pure, so the arithmetic Paint relies on can
    // be checked without a renderer.
    static DriveNameRowLayout  LayoutNameRow (float  labelLeft,
                                              float  labelW,
                                              float  textW,
                                              float  badgeW,
                                              float  iconW,
                                              float  gap);

    RECT               GetBodyRect  () const { return m_bodyRect; }
    RECT               GetOuterRect () const
    {
        RECT  r = m_bodyRect;
        if (m_labelRect.bottom > r.bottom) { r.bottom = m_labelRect.bottom; }

        // The caption sits to the LEFT of the body, so the occupied
        // region starts at the caption rather than at the click band. Without
        // this the placement centers the band alone and every caption hangs
        // off the left of where the row was meant to be. The caption rect is
        // empty before the first Layout and after Hide, hence the guard.
        if (m_captionRect.right > m_captionRect.left)
        {
            if (m_captionRect.left   < r.left)   { r.left   = m_captionRect.left;   }
            if (m_captionRect.bottom > r.bottom) { r.bottom = m_captionRect.bottom; }
        }

        return r;
    }

    // Whether the name roll is mid-flight, so the shell can ask
    // for the frames it needs. The door FSM covers this in the ordinary cases
    // because the two start together, but an insert into an ALREADY CLOSED
    // door animates no door at all, and the label still has to move.
    bool               IsNameRolling (int64_t nowMs) const
    {
        int64_t  since = nowMs - m_rollStartMs;

        return m_rollStartMs != 0
               && since >= 0
               && since < DriveWidgetState::kDoorAnimationMs;
    }

    RECT               GetEjectRect () const { return m_ejectRect; }
    LedState           GetLed       () const { return m_led.GetState(); }
    int                GetDrive     () const { return m_drive; }

    // Where the lit core sits along the head bar, for a head at the given
    // QUARTER-track. Pulled out of the painter and made public because it is
    // the part of the readout that can be got wrong silently: the drive
    // engine's range of positions is wider than the rail this scale draws, so
    // an over-stepped head has to be brought back to the scale rather than
    // running off the end of it, and nothing on screen says which happened.
    static float       GetHeadCoreCenterX (int   quarterTrack,
                                           int   barLeftPx,
                                           int   barWidthPx,
                                           float coreHalfPx);
    static float       GetHeadFraction    (int   quarterTrack);

    // The lit core on a 2D drive's rail: bright while the drive is active,
    // fading to a dim idle glow after lastActiveMs.
    static void        PaintHeadCore (IDxuiPainter      & painter,
                                      const CassoTheme  & theme,
                                      float               cx,
                                      float               cy,
                                      float               coreHalf,
                                      float               barH,
                                      bool                active,
                                      int64_t             lastActiveMs,
                                      int64_t             nowMs);

    static constexpr int  kCompactBarCoreHalfPx  = 6;

private:
    // Widget geometry, palette, and the primitive-drawing helpers that
    // consume it. Every reader is a DriveWidget method, so the whole block
    // belongs to the class rather than to the translation unit.
    static constexpr int              kBaseDpi            = 96;
    static constexpr float            kBasenameFontDip    = 11.0f;
    static constexpr const wchar_t  * kFontFamily         = DxuiTheme::kBodyFace;

    // Marquee timing for an overflowing basename label, which scrolls only
    // while the pointer is over the widget. The hold delay is the pause
    // between replays while it lingers.
    static constexpr int64_t kMarqueeHoldMs         = 2000;
    static constexpr float   kMarqueeSpeedDipPerSec = 45.0f;
    static constexpr float   kMarqueeGapDip         = 25.0f;

    // Widget dimensions. There is NO
    // card: the mounted disk's name is the control, and clicking it is
    // clicking the door. A card would be a picture of hardware, which is the
    // one thing a flat theme is not trying to show.
    //
    //     DRIVE 1  [ casso-rocks.dsk ]   name, the control, marquees
    //              [ ....(o).......... ]  head position, or the lamp
    //
    // The caption sits to the LEFT of the stack and is bottom aligned with
    // the rail, so both drives' captions land on one line.
    //
    // The band is a FIXED width so the click target does not shrink with the
    // filename. "(empty)" is the state where clicking matters most and would
    // otherwise offer the smallest target on screen.
    static constexpr int  kCompactBodyWidthPx     = 140;
    static constexpr int  kCompactNameHeightPx    = 20;
    static constexpr int  kCompactBarGapPx        = 3;
    static constexpr int  kCompactBarHeightPx     = 5;
    static constexpr int  kCompactCaptionHeightPx = 14;

    // The caption's own column, left of the stack. Fixed rather than measured
    // so drive 1 and drive 2 put their names at the same x and the two stacks
    // line up. A measured column would drift with the font.
    static constexpr int     kCompactCaptionWidthPx  = 44;
    static constexpr int     kCompactCaptionGapXPx   = 6;

    // Descent allowance under the caption. DxuiTextVAlign::Bottom aligns the
    // layout BOX, which carries the font's descent below the baseline, so a
    // box bottom sitting on the rail put the baseline a couple of DIP above
    // it and the word read as floating in the middle of the rail. Dropping
    // the box by roughly the descent lands the baseline on the rail instead.
    static constexpr int     kCompactCaptionDescentPx = 2;

    // The empty drive's label. A state, not a title, so it takes the muted
    // role wherever it is drawn.
    static constexpr const wchar_t *  kCompactEmptyLabel = L"(empty)";

    // Dead space below the rail, inside the click band. The widget is bottom
    // anchored in the drive bar with a 2 dp gap under it, so without this the
    // rail sits on the window edge and the lit core is clipped in half. It is
    // part of the band rather than a separate margin so the click target
    // gains it too, which a target this thin can use.
    static constexpr int    kCompactBottomPadPx    = 8;
    static constexpr float  kCompactCaptionFontDip = 9.0f;

    // The head-position bar spans the disk's 140 quarter-tracks. The lit core
    // is drawn as stacked ellipses of falling alpha rather than one shape,
    // which is how the diffuse edge is built without a blur.
    static constexpr int  kCompactBarLayers = 4;
    static constexpr int  kMaxQuarterTrack  = 139;

    // Alpha the lit core settles to once the drive has been quiet through the
    // whole fade.
    static constexpr float   kCompactBarIdleAlpha   = 0.35f;

    // Write-protect padlock badge. The lock glyph drawn beside the mounted
    // disk's BASENAME whenever that disk is write-protected by any source --
    // the same glyph the 3D scene's name strip
    // shows. It sat on the faceplate and beside the compact LED before, which
    // put a fact about the image on the picture of the drive; a Disk II has
    // no such lamp, and swapping disks does not change the hardware. The
    // glyph is drawn at the basename's size and measured for its box; these
    // are the box when measuring fails.
    static constexpr int       kWpBadgeWidthPx    = 13;
    static constexpr int       kWpBadgeHeightPx   = 15;
    static constexpr int       kWpBadgeLabelGapPx = 4;   // badge -> basename

    // Damaged-image badge, shown in the padlock's place when the mounted
    // image's stored checksum did not match its contents. A deliberately
    // different mark, not a variant of the padlock: an ordinary write-protect
    // is a setting the user chose and can clear, while this is the file
    // itself being wrong, and the two must not read as the same state. Amber
    // warning triangle, which is louder than the brass on purpose.
    static constexpr int      kDamageBadgeWidthPx  = 15;
    static constexpr int      kDamageBadgeHeightPx = 14;
    static constexpr uint32_t kDamageFillArgb      = 0xFFE8A317;   // amber body
    static constexpr uint32_t kDamageEdgeArgb      = 0xFF7A4E00;   // darker amber edge
    static constexpr uint32_t kDamageMarkArgb      = 0xFF241500;   // exclamation mark

    // Info icon after the name, shown when the mounted WOZ image's declared
    // hardware or RAM conflicts with the running machine. The box stands in
    // when measuring fails, as the padlock's does.
    static constexpr int              kInfoIconWidthPx  = 13;
    static constexpr int              kInfoIconHeightPx = 15;

    // The head-position bar under the disk name.
    void  PaintCompactHeadBar (IDxuiPainter & painter, const CassoTheme & theme, UINT dpi);

    static bool  IsPointInRect (const RECT & rect, int x, int y);
    static int   Scale         (int value, UINT dpi);

    // Draws a warning triangle with an exclamation mark inside the given
    // box from flat fills. Used for a damaged image, where "write-protected"
    // would understate the problem.
    static void  DrawDamageBadge (IDxuiPainter & painter,
                                  float left, float top, float w, float h,
                                  uint32_t fill, uint32_t edge, uint32_t mark);

    void                PaintBasenameLabel (IDxuiPainter      & painter,
                                            IDxuiTextRenderer & text,
                                            const CassoTheme & theme,
                                            UINT                dpi);

    int                  m_slot              = 6;
    int                  m_drive             = 0;
    IDriveCommandSink  * m_sink              = nullptr;
    RECT                 m_bodyRect          = {};
    RECT                 m_ejectRect         = {};
    RECT                 m_labelRect         = {};

    // The head-position bar and the "DRIVE N" caption beside it.
    RECT                 m_barRect           = {};
    RECT                 m_captionRect       = {};

    // The info icon's hover and click target, set by Paint and empty whenever
    // the icon is not on screen, so a stale target never outlives it.
    RECT                 m_infoIconRect      = {};

    // The crop SetTextClip applies to every string the widget draws.
    RECT                 m_textClip          = {};
    bool                 m_hasTextClip       = false;

    // The drive bar's label, set by SetBarCaption; empty off the bar.
    std::wstring         m_barTitle;
    std::wstring         m_barDetail;
    int                  m_captionWidthDip   = 0;

    // True while the pointer is inside the hit band, which
    // gives the name its button treatment. The shell already tells the widget
    // about hover for the marquee, so this rides that same signal.
    bool                 m_bandHovered       = false;

    // The name ROLL, which is how a mount and an eject read
    // when there is no door to swing. The outgoing name slides out of the
    // name row and the incoming one slides in behind it: up on an eject, down
    // on a mount, so the direction says which way the disk went.
    //
    // The outgoing text has to be remembered here because BeginEject clears
    // mountedImagePath the moment it starts, so by the time the animation
    // runs the name it is rolling away is already gone from the state.
    //
    // Timed off the door FSM's own clock rather than a second one. The widget
    // has no door on screen, but the machine still runs it and the drive
    // sounds are cut from it, so borrowing it keeps the three in step.
    std::wstring         m_rollFromText;
    std::wstring         m_rollToText;
    int64_t              m_rollStartMs       = 0;
    bool                 m_rollUp            = false;

    // What the name row is showing, so a change can be noticed. Empty before
    // the first sync, which is why the first label does not roll in.
    std::wstring         m_shownText;
    bool                 m_shownValid        = false;

    // The name row's current label, basename or the empty
    // placeholder, without any of the marquee or badge machinery.
    std::wstring  CompactDisplayName () const;

    // Cross-fade-free vertical roll between two labels.
    void  PaintCompactNameRoll (IDxuiTextRenderer & text,
                                const CassoTheme  & theme,
                                UINT                dpi,
                                float               t);
    LedIndicator         m_led;
    DriveWidgetState     m_state;
    UINT                 m_dpi               = 96;
    bool                 m_focused           = false;

    // Latched by Hide(), cleared by Layout(). When set, Paint draws nothing so
    // a controller-less machine shows no drive body, LED, or "IN USE" text.
    bool                m_hidden            = false;

    // Marquee state for the mounted-disk basename label. m_marqueeStartMs
    // is when scroll motion begins (in the future during a mount's lead-in
    // delay; "now" on a hover enter). m_marqueePath detects remounts;
    // m_marqueeHovered debounces the hover trigger and gates the replay.
    std::wstring        m_marqueePath;
    int64_t             m_marqueeStartMs    = 0;
    bool                m_marqueeHovered    = false;
};
