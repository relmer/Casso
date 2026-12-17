#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DialogDefinition
//
//  Pure value type describing a modal dialog: title, optional icon,
//  wrapped body runs (plain + hyperlink), action buttons, and the
//  window-close result code. Consumed by EmulatorShell::ShowModalDialog,
//  which hosts it as a MessageDialog (a DxuiWindow shown via ShowModalDialog).
//  All types are intentionally Win32-light so the value can be built
//  headlessly.
//
////////////////////////////////////////////////////////////////////////////////



class IDialogBodyExtra;
class IDxuiPainter;
class IDxuiTextRenderer;
struct CassoTheme;



enum class DialogIcon
{
    None,
    AppPhotoreal,    // IDI_CASSO_PHOTOREAL
    AppFlat,         // IDI_CASSO_FLAT
    Info,
    Warning,
    Error
};



//
//  A picture: straight-alpha RGBA rows, top first, and the square it is shown
//  in. It goes above the body, or inline in a run. An About box that explains
//  a name with pictures is the case; an app icon keeps using DialogIcon.
//
struct DialogImage
{
    std::vector<Byte>  rgba;
    int                width     = 0;
    int                height    = 0;
    float              displayDp = 0.0f;
};



//
//  One piece of a strip run: the picture when `image` has pixels, otherwise
//  `text`. A piece with neither takes no room.
//
struct DialogInlinePiece
{
    DialogImage   image;
    std::wstring  text;
};



struct DialogTextRun
{
    std::wstring  text;
    bool          isHyperlink   = false;
    std::wstring  hyperlinkUrl;   // the link's target, for isHyperlink or linkText

    // When set, the run is one line of prose with this part of `text` linked
    // to hyperlinkUrl, the rest of the line plain around it. The line does not
    // wrap.
    std::wstring  linkText;

    // When set, the run is an aligned three-column row rather than a line of
    // prose: `text`, an arrow, then `rightText`. Every column row in one body
    // shares its column positions, measured across all of them, so the arrows
    // form a single vertical line whatever the rows say.
    std::wstring  rightText;

    // When not empty, the run is one centered line of pictures and short
    // text, an equation of icons for instance, and `text` is not shown.
    // Nothing in it wraps.
    std::vector<DialogInlinePiece>  strip;

    // A picture at the start of the run, with `text` wrapping beside it. A
    // picture without pixels leaves an ordinary line of prose.
    std::optional<DialogImage>  leadingImage;

    // A hyperlink wins: SetRuns tests this first, and a run carrying both
    // would otherwise render as plain text with the URL silently dropped.
    bool IsColumnRow () const { return !rightText.empty() && !isHyperlink; }
};



struct DialogButton
{
    std::wstring  label;
    int           resultCode = 0;
    bool          isDefault  = false;
    bool          isCancel   = false;
    // Pins the button bottom-left as a secondary / navigation action (e.g.
    // "Browse...") instead of joining the right-aligned OK/Cancel group.
    bool          anchorLeft = false;
};



struct DialogPaintContext
{
    IDxuiPainter      * painter        = nullptr;
    IDxuiTextRenderer * text           = nullptr;
    const CassoTheme  * theme          = nullptr;
    RECT                customBodyRect = {};
    float               dpiScale       = 1.0f;
    DxuiDpiScaler       scaler         = {};
};



struct DialogInputEvent
{
    enum class  Kind       { MouseMove, LeftButtonDown, LeftButtonUp, KeyDown, Char, Wheel };
    Kind        kind       = Kind::MouseMove;
    int         xPx        = 0;
    int         yPx        = 0;
    int         vkCode     = 0;   // valid for KeyDown
    wchar_t     ch         = 0;   // valid for Char
    int         wheelDelta = 0;   // valid for Wheel (WHEEL_DELTA multiples, +up / -down)
    bool        wheelHorz  = false;   // Wheel: true = horizontal (WM_MOUSEHWHEEL), false = vertical
};



struct DialogDefinition
{
    std::wstring title;
    DialogIcon   icon  = DialogIcon::None;

    // Per-dialog icon size override in DIPs. 0 = use the default
    // icon size.
    float                      iconSizeOverrideDp = 0.0f;
    std::vector<DialogTextRun> body;
    std::vector<DialogButton>  buttons;

    // A picture above the body. Takes the place of an app icon when both are
    // set, since the two occupy the same spot.
    std::optional<DialogImage> image;

    // A control above or below the body's text, the whole body's width, or
    // null for none.
    std::shared_ptr<IDialogBodyExtra> bodyExtra;

    // When set, a window-close gesture (title-bar X, Alt+F4, Escape)
    // returns this result code instead of the cancel button's. Use to
    // distinguish "user closed the window" from "user clicked Cancel".
    std::optional<int> closeBoxResult;
};
