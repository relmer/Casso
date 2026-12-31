#pragma once

#include "Pch.h"
#include "Theme/DxuiColor.h"

struct DiskInspectorColors;





////////////////////////////////////////////////////////////////////////////////
//
//  IDxuiTheme
//
//  Pure-virtual theme interface consumed by every Dxui widget. The
//  concrete implementation lives in the host application and supplies
//  whatever palette and typography that application uses. Widgets MUST
//  depend on this interface only -- never on a concrete host type --
//  so the Dxui framework stays portable to any host that supplies an
//  `IDxuiTheme` implementation.
//
//  All accessors are `const`, allocation-free, and state-free. Theme
//  objects are effectively immutable; a "theme change" swaps the
//  pointer / reference and broadcasts to listeners (Phase 6 wires the
//  broadcast). Colors are packed ARGB (UINT32) for Direct2D friendliness;
//  fonts are returned as opaque `DxuiFontHandle` values that consumers
//  hand to the text renderer without unwrapping.
//
////////////////////////////////////////////////////////////////////////////////



//
//  Font weight on the standard OpenType weight axis. Widgets and themes
//  speak this native enum so the public API never exposes DirectWrite;
//  DxuiTextRenderer maps it to DWRITE_FONT_WEIGHT internally.
//
enum class DxuiFontWeight : int
{
    Normal   = 400,
    SemiBold = 600,
    Bold     = 700,

    //  Regular weight in the italic style. The bit above the weights marks
    //  the style, so one parameter holds both.
    Italic   = 0x10000 | 400,
};



//
//  Packed 32-bit ARGB color (FR-127). A thin, implicitly-convertible
//  wrapper over the uint32_t the render facades speak: color-typed APIs
//  read as `DxuiArgb`, yet the value still flows into Direct2D-friendly
//  packed uint32_t with no per-call-site churn.
//
struct DxuiArgb
{
    uint32_t  argb = 0;

    constexpr DxuiArgb () = default;
    constexpr DxuiArgb (uint32_t packed) : argb (packed) {}   // implicit: DxuiArgb c = 0xFF204060;
    constexpr operator uint32_t () const { return argb; }     // implicit: painter.FillRect(..., color);
};



//
//  Semantic text-color role. A text-bearing widget stores WHICH kind of
//  text it is -- not a resolved color -- and the theme maps the role to a
//  packed-ARGB value at paint time via TextColor(). This keeps color out
//  of widget state: a theme change (or a preview theme) simply repaints
//  and every widget re-resolves, so nothing caches a stale color or a
//  dangling theme pointer. (Foreground/background is a fill dichotomy that
//  does not describe text, so text roles are named by their SEMANTICS --
//  Body, Heading, Error, ... -- not by "foreground".)
//
enum class DxuiTextRole
{
    Body,       // primary body text   -> Foreground()
    Heading,    // title / column head -> HeadingForeground()
    Muted,      // secondary / accel   -> ForegroundMuted()
    Disabled,   // disabled-state text -> ForegroundDisabled()
    Error,      // invalid-input text  -> ErrorForeground()
    Link,       // hyperlink text      -> Accent()
};



//
//  Sentinel font size (DIP) meaning "resolve the default at paint time"
//  -- a text-bearing widget left at this size draws with the theme's body
//  font size (IDxuiTheme::BodyFont().sizeDip) rather than a hard-coded
//  value, so default typography lives in one place (the theme).
//
constexpr float kDxuiDefaultFontSizeDip = -1.0f;



//
//  Font descriptor: a face name, DIP size, and weight. Concrete themes
//  return these from the typography accessors; widgets pass them to the
//  text renderer's handle overloads instead of repeating literal face
//  names and sizes. `face` points at a string literal owned by the theme
//  (stable for the process lifetime); a null face means "renderer default".
//
struct DxuiFontHandle
{
    const wchar_t     * face    = nullptr;
    float               sizeDip = 13.0f;
    DxuiFontWeight      weight  = DxuiFontWeight::Normal;
};



//
//  A theme's typography: the body face's font bytes and size scale, the
//  text glow, and whether glyphs are drawn in the text color. The defaults
//  are the system face with no glow. The bytes are owned by the theme and
//  stay valid for the process lifetime.
//
struct DxuiTypographySpec
{
    const void  * bodyFaceBytes     = nullptr;
    size_t        bodyFaceByteCount = 0;
    float         bodyFaceScale     = 1.0f;
    uint8_t       glowAlpha         = 0;
    float         glowRadiusEm      = 0.0f;
    bool          monochromeGlyphs  = false;
};



class IDxuiTheme
{
public:
    virtual ~IDxuiTheme() = default;

    // Surface backgrounds (packed ARGB).
    virtual uint32_t  Background          () const = 0;  // primary panel fill
    virtual uint32_t  BackgroundElevated  () const = 0;  // popup / dropdown / text-input surface
    virtual uint32_t  HoverBackground     () const = 0;  // row / menu-item hover fill

    // The background of list rows and tree items, and of the status bar.
    // Windows fills each differently from the panel behind it (in dark mode,
    // Explorer's list is darker than its window, and its status bar differs
    // again), so a theme that paints all three the same does not look
    // native. Both default to the panel color.
    virtual uint32_t  ContentBackground   () const { return Background(); }
    virtual uint32_t  StatusBackground    () const { return Background(); }

    // The fill of a control set into a bar, such as an address box. Explorer
    // draws it a step above the bar it sits in, which is a different color
    // from the popup surface. Defaults to the popup surface.
    virtual uint32_t  ControlBackground   () const { return BackgroundElevated(); }

    // The background of a text or code view: a console, a memory view, a
    // source file. Visual Studio's light theme fills these white while its
    // lists and pane titles sit a step below white. Defaults to the content
    // fill.
    virtual uint32_t  TextViewBackground  () const { return ContentBackground(); }

    // Lines drawn INSIDE a content surface: a list header's underline, the
    // separators between its columns, the sash between two panes. Lower
    // contrast than Border(), which outlines a panel.
    virtual uint32_t  ContentEdge         () const { return Border(); }

    // The lighter of a splitter's two lines; with the dark line beside it,
    // the sash appears in relief. Defaults to the panel edge color.
    virtual uint32_t  SplitterHighlight   () const { return Border(); }

    // Hover and selection fills for rows in a content surface. Both are
    // neutral in Windows (Explorer's are a few levels off its list
    // background), while a menu item's hover uses the accent. Separate tokens
    // because the two surfaces differ; a theme that does not set them falls
    // back to the menu's colors.
    virtual uint32_t  ContentHover        () const { return HoverBackground(); }
    virtual uint32_t  ContentSelection    () const { return SelectionBackground(); }

    // The outline Explorer draws around a selected row while the list has
    // focus. Zero, the default, draws none.
    virtual uint32_t  ContentSelectionEdge () const { return 0; }

    // A selected row while its pane does not have focus, a selected row
    // other than the one the keyboard is on in a multiple selection, and the
    // outline of the row the keyboard is on in one. See DxuiRowLook and
    // DxuiListRows.
    virtual uint32_t  ContentSelectionInactive  () const { return ContentSelection(); }
    virtual uint32_t  ContentSelectionMulti     () const { return ContentSelection(); }
    virtual uint32_t  ContentSelectionMultiEdge () const { return Accent(); }

    // The outline on a selected row whose pane does not have focus; none by
    // default.
    virtual uint32_t  ContentSelectionInactiveEdge () const { return 0; }

    // The lines between a list header's columns.
    virtual uint32_t  ContentHeaderDivider () const { return ContentEdge(); }

    // The line between a menu's groups.
    virtual uint32_t  MenuSeparator () const { return Divider(); }

    // The fill under a menu item the pointer is over.
    virtual uint32_t  MenuHover () const { return HoverBackground(); }

    // The label and accelerator text on that fill. A theme with a bright
    // MenuHover, such as an inverse-video highlight, overrides both with a
    // dark color.
    virtual uint32_t  MenuHoverForeground      () const { return Foreground();      }
    virtual uint32_t  MenuHoverForegroundMuted () const { return ForegroundMuted(); }

    // The line along the bottom of a tab strip, broken under the selected tab
    // where it joins the row below; none by default.
    virtual uint32_t  TabStripEdge () const { return 0; }

    virtual uint32_t  PressedBackground   () const = 0;  // pressed-state fill
    virtual uint32_t  SelectionBackground () const = 0;  // selected text / row highlight

    // Foreground / text colors.
    virtual uint32_t  Foreground          () const = 0;  // primary body text
    virtual uint32_t  ForegroundMuted     () const = 0;  // secondary / accelerator text
    virtual uint32_t  ForegroundDisabled  () const = 0;  // disabled-state text
    virtual uint32_t  ErrorForeground     () const = 0;  // invalid-input / error text
    virtual uint32_t  HeadingForeground   () const = 0;  // column header / title text

    //  The disk inspector colors the theme sets, or nullptr for a theme that
    //  sets none.
    virtual const DiskInspectorColors * GetDiskInspectorColors () const { return nullptr; }

    //
    //  Resolve a semantic text role to a packed-ARGB color. Default maps
    //  each role onto the accessors above; a theme may override for a
    //  bespoke mapping. Text-bearing widgets call this at paint time so
    //  color never lives in widget state.
    //
    virtual DxuiArgb  TextColor (DxuiTextRole role) const
    {
        switch (role)
        {
            case DxuiTextRole::Heading:  return HeadingForeground();
            case DxuiTextRole::Muted:    return ForegroundMuted();
            case DxuiTextRole::Disabled: return ForegroundDisabled();
            case DxuiTextRole::Error:    return ErrorForeground();
            case DxuiTextRole::Link:     return Accent();
            case DxuiTextRole::Body:     return Foreground();
        }

        return Foreground();
    }

    // Accent / focus / borders.
    virtual uint32_t  Accent              () const = 0;
    virtual uint32_t  FocusRing           () const = 0;

    //  What marks the pane or tab the user is working in: the accent, or its
    //  complement where the accent's hue is the background's own and would
    //  not stand out from it.
    virtual uint32_t  FocusAccent         () const { return DxuiColor::ComputeFocusAccent (Accent(), Background()); }
    virtual uint32_t  Border              () const = 0;
    virtual uint32_t  Divider             () const = 0;

    //  The background between docked panes and around them. On a dark theme
    //  it is the darker of the panel and content fills, darkened: Visual
    //  Studio's dark theme puts #1C1C1C between panes of #282828, 0.70 of it.
    //  On a light theme it is the content fill alone, darkened, since a
    //  darker panel would pull it below Visual Studio's light #EEEEEE between
    //  panes of #F9F9F9, 0.956 of it.
    virtual uint32_t  DockGap             () const
    {
        constexpr float  kLightLuminance = 0.5f;
        constexpr float  kLightScale     = 0.956f;
        constexpr float  kDarkScale      = 0.70f;

        uint32_t  background = Background();
        uint32_t  content    = ContentBackground();
        bool      isLight    = DxuiColor::ComputeRelativeLuminance (content) > kLightLuminance;
        uint32_t  darker     = (DxuiColor::ComputeRelativeLuminance (background) < DxuiColor::ComputeRelativeLuminance (content)) ? background : content;

        return isLight ? DxuiColor::Darken (content, kLightScale) : DxuiColor::Darken (darker, kDarkScale);
    }

    //  The band behind a pane's tabs, across the pane's full width: a step
    //  below the content fill, as Visual Studio's #262626 is below #282828 in
    //  its dark theme and #F7F7F7 below #F9F9F9 in its light one.
    virtual uint32_t  PaneBand            () const
    {
        constexpr float  kLightLuminance = 0.5f;
        constexpr float  kLightScale     = 0.992f;
        constexpr float  kDarkScale      = 0.95f;

        uint32_t  content = ContentBackground();
        bool      isLight = DxuiColor::ComputeRelativeLuminance (content) > kLightLuminance;

        return DxuiColor::Darken (content, isLight ? kLightScale : kDarkScale);
    }

    //  A drop target's cross while a pane is dragged: its border ring, and
    //  its translucent fill.
    virtual uint32_t  DockGuideBorder     () const
    {
        constexpr float  kBorderMix = 0.38f;

        return DxuiColor::Mix (ContentBackground(), Border(), kBorderMix);
    }

    virtual uint32_t  DockGuideFill       () const
    {
        constexpr float     kFillScale = 0.80f;
        constexpr uint32_t  kAlpha     = 0x99000000u;

        return (DxuiColor::Darken (ContentBackground(), kFillScale) & 0x00FFFFFFu) | kAlpha;
    }

    //  A drop target's button as the one under the pointer shows it, opaque:
    //  its border and its fill. Every other button is drawn at 70% over the
    //  cross. Through Mix's and Darken's truncation these give Visual
    //  Studio's #3D3D3D and #1F1F1F from its #282828 and #454545.
    virtual uint32_t  DockGuideButtonBorder () const
    {
        constexpr float  kBorderMix = 0.74f;

        return DxuiColor::Mix (ContentBackground(), Border(), kBorderMix);
    }

    virtual uint32_t  DockGuideButtonFill () const
    {
        constexpr float  kFillScale = 0.78f;

        return DxuiColor::Darken (ContentBackground(), kFillScale);
    }

    //  The picture on a drop target's button, of where the pane would go,
    //  and the arrow toward it, on the button under the pointer.
    virtual uint32_t  DockGuideGlyph      () const { return Foreground(); }
    virtual uint32_t  DockGuideArrow      () const { return DockGuideGlyph(); }

    //  The shade over where a dragged pane would go while a drop target is
    //  under the pointer: the accent, faint, as Visual Studio shades it.
    virtual uint32_t  DockPreview         () const
    {
        constexpr uint32_t  kAlpha = 0x1E000000u;

        return (Accent() & 0x00FFFFFFu) | kAlpha;
    }

    //  The color of the shadow under a surface lifted off its place, such as
    //  a toolbar carried by its handle; the shadow brings its own alpha.
    virtual uint32_t  LiftShadow          () const { return 0xFF000000u; }

    //  The thin frame around the picture under the pointer in a strip of
    //  pictures, drawn over the picture's edge, and the line just outside it.
    //  The frame is near white, so it reads against the pictures whatever the
    //  theme; the outer line is dark on a light background, where a near-white
    //  edge would run into the panel beside it, and absent on a dark one.
    virtual uint32_t  PictureHoverFrame     () const { return 0xFFF0F0F0u; }
    virtual uint32_t  PictureHoverFrameEdge () const
    {
        constexpr float     kLightLuminance = 0.5f;
        constexpr uint32_t  kDarkEdge       = 0xFF5D5D5Du;

        return (DxuiColor::ComputeRelativeLuminance (Background()) > kLightLuminance) ? kDarkEdge : 0u;
    }

    //  The line at the point under the pointer in a strip of pictures with a
    //  playhead: a gray, light on a dark background and darker on a light one,
    //  so it reads as the playhead line's lighter form and not as a second
    //  playhead in the accent.
    virtual uint32_t  PlayheadHoverLine     () const
    {
        constexpr float     kLightLuminance = 0.5f;
        constexpr uint32_t  kOnDark         = 0xFFA0A0A0u;
        constexpr uint32_t  kOnLight        = 0xFF707070u;

        return (DxuiColor::ComputeRelativeLuminance (Background()) > kLightLuminance) ? kOnLight : kOnDark;
    }

    // Button palette. Default-styled buttons read these directly rather
    // than remapping from Background/Hover/Pressed because button
    // surfaces are typically tinted distinctly from generic panels.
    virtual uint32_t  ButtonIdle          () const = 0;
    virtual uint32_t  ButtonHover         () const = 0;
    virtual uint32_t  ButtonPressed       () const = 0;
    virtual uint32_t  ButtonBorder        () const = 0;
    virtual uint32_t  ButtonText          () const = 0;

    // Caption / system buttons (host-window chrome). `TitleBarTop` /    // `TitleBarBottom` feed the caption gradient; the system-button
    // hover / pressed pairs feed the Win11-style overlay (min and max
    // share the neutral pair; close uses the red pair).
    virtual uint32_t  CaptionBackground   () const = 0;
    virtual uint32_t  CaptionForeground   () const = 0;
    virtual uint32_t  TitleBarTop         () const = 0;
    virtual uint32_t  TitleBarBottom      () const = 0;
    virtual uint32_t  SystemButtonHover   () const = 0;
    virtual uint32_t  SystemButtonPressed () const = 0;
    virtual uint32_t  SystemCloseHover    () const = 0;
    virtual uint32_t  SystemClosePressed  () const = 0;

    // Tooltip surface: the fill, the border around it and the text on it.
    virtual uint32_t  TooltipBackground   () const = 0;
    virtual uint32_t  TooltipBorder       () const = 0;
    virtual uint32_t  TooltipForeground   () const = 0;

    //
    //  Info-banner surface (a bounded, bordered notice strip -- NOT a button or
    //  tooltip). The defaults derive from the theme's OWN accent + foreground so
    //  the banner is themed and aligned in every theme automatically: a subtle
    //  accent tint over the panel (unobtrusive but distinct), a full-strength
    //  accent border that stands out, and body-strength text that stays readable.
    //  A theme may override any of these for a bespoke look.
    //
    virtual uint32_t  InfoBarBackground () const
    {
        constexpr uint32_t  kTintAlpha = 0x16u << 24;   // ~9% accent tint: a subtle callout, not a button fill

        return (Accent() & 0x00FFFFFFu) | kTintAlpha;
    }

    virtual uint32_t  InfoBarBorder     () const
    {
        constexpr uint32_t  kBorderAlpha = 0x99u << 24;   // muted accent edge, not a bright button border

        return (Accent() & 0x00FFFFFFu) | kBorderAlpha;
    }

    virtual uint32_t  InfoBarForeground () const { return Foreground(); }

    //
    //  Warning severity. A warning is not an accent-colored notice -- it has
    //  to read as caution regardless of what the theme's accent happens to
    //  be, so it carries its own hue rather than deriving from Accent(). The
    //  default is the same amber the damaged-disk badge uses, so a warning in
    //  a dialog and a warning on a drive are recognizably the same thing.
    //
    virtual uint32_t  WarningAccent () const { return 0xFFE8A317u; }

    virtual uint32_t  WarningEdge   () const { return 0xFF7A4E00u; }

    virtual uint32_t  WarningMark   () const { return 0xFF241500u; }

    virtual uint32_t  InfoBarWarningBackground () const
    {
        constexpr uint32_t  kTintAlpha = 0x16u << 24;   // matches the info tint's weight

        return (WarningAccent() & 0x00FFFFFFu) | kTintAlpha;
    }

    virtual uint32_t  InfoBarWarningBorder () const
    {
        constexpr uint32_t  kBorderAlpha = 0x99u << 24;

        return (WarningAccent() & 0x00FFFFFFu) | kBorderAlpha;
    }

    //
    //  Error severity: the theme's error color, tinted and edged as a
    //  warning is, for a notice that something is damaged or failed.
    //
    virtual uint32_t  InfoBarErrorBackground () const
    {
        constexpr uint32_t  kTintAlpha = 0x1Fu << 24;

        return (ErrorForeground() & 0x00FFFFFFu) | kTintAlpha;
    }

    virtual uint32_t  InfoBarErrorBorder () const
    {
        constexpr uint32_t  kBorderAlpha = 0xCCu << 24;

        return (ErrorForeground() & 0x00FFFFFFu) | kBorderAlpha;
    }

    // Typography. Returned handles are opaque to widgets.
    virtual DxuiFontHandle  BodyFont      () const = 0;
    virtual DxuiFontHandle  BodyBoldFont  () const = 0;
    virtual DxuiFontHandle  CaptionFont   () const = 0;
    virtual DxuiFontHandle  HeadingFont   () const = 0;
    virtual DxuiFontHandle  MonospaceFont () const = 0;

    // The body face and glow every window drawn in this theme uses.
    virtual DxuiTypographySpec  GetTypography () const { return {}; }

    // Metrics (device-independent pixels). `BodyLineHeightDip` feeds the
    // focus-manager row-epsilon heuristic in Phase 6.
    virtual float  BodyLineHeightDip () const = 0;
    virtual float  CornerRadiusDip   () const = 0;
    virtual float  FocusRingWidthDip () const = 0;
};
