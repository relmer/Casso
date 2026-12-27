#pragma once

#include "Pch.h"

class IDialogBodyExtra;
class IDxuiControl;
struct DialogImage;
struct DialogTextRun;
struct DialogDefinition;





////////////////////////////////////////////////////////////////////////////////
//
//  DialogBodyContent
//
//  Dxui content panel that renders a DialogDefinition's body runs as a
//  vertical stack: normal runs become wrapped DxuiLabels, hyperlink runs
//  become DxuiButton(Link) controls whose click opens the URL. Lays itself
//  out in physical pixels (the hosted dialog passes a px content rect), so
//  the per-run heights scale with DPI. Used by the Dxui dialog path that
//  replaces the legacy DialogPrimitive for simple + hyperlink dialogs.
//
//  Each run's height starts as an estimate from its character count, for the
//  dialog's first size; TryMeasureHeightPx replaces it with the wrapped
//  height measured by the window's renderer, and the dialog is resized to
//  the total before the window appears.
//
////////////////////////////////////////////////////////////////////////////////

class DialogBodyContent : public DxuiPanel, public IDxuiMeasuredContent
{
public:
    //  Where the body's picture goes: centered over the runs, or in the top
    //  right corner with the runs that start beside it kept clear of it.
    enum class ImagePlacement
    {
        CenteredAbove,
        TrailingBeside
    };

    void  SetImagePlacement (ImagePlacement placement) { m_placement = placement; }

    // Build one child widget per body run. Normal runs render with the
    // theme's Body text role (resolved at paint); hyperlink runs become
    // DxuiButton(Link) controls whose click opens the URL.
    void  SetRuns  (const std::vector<DialogTextRun> & runs);

    // Optional centered top icon (premultiplied BGRA), drawn above the
    // run stack at `displaySizeDip` square. Pass empty pixels for none.
    void  SetIcon  (std::vector<uint32_t> bgraPremul, int srcW, int srcH, int displaySizeDip);

    // A DialogImage in the same spot, converted from straight-alpha RGBA.
    // False when the image's size and its bytes disagree.
    bool  SetImage (const DialogImage & image);

    // Straight-alpha RGBA bytes to premultiplied BGRA pixels, the form the
    // icon bitmap draw takes. Empty when the byte count is not width x
    // height x 4.
    static std::vector<uint32_t>  ToPremultipliedBgra (const DialogImage & image);

    // Optional semantic icon glyph (Segoe MDL2 Assets codepoint) drawn in
    // a left column at `sizeDip` square, with the run stack inset to its
    // right. `argb` is the glyph color. Pass glyph 0 for none. Mutually
    // exclusive in practice with SetIcon (app-bitmap dialogs don't use a
    // semantic glyph).
    void  SetGlyphIcon (wchar_t glyph, uint32_t argb, int sizeDip);

    // New text for the column rows of a body that is on screen. `runs` has the
    // runs of SetRuns in the same order, and only the text of its column rows
    // is read.
    void  UpdateColumnText (const std::vector<DialogTextRun> & runs);

    // A control above or below the text, by its placement, the body's whole
    // width, at its height. The body adopts it, so it outlives the body. Null for none.
    void  SetBodyExtra (std::shared_ptr<IDialogBodyExtra> bodyExtra);

    // Estimated stacked height in DIP, used by the caller for the hosting
    // dialog's first size.
    int   GetPreferredHeightDip () const;

    // The stacked height measured at `widthPx`, each prose run wrapped as its
    // label draws it. Layout uses the measured run heights from then on.
    bool  TryMeasureHeightPx (IDxuiTextRenderer & text, const IDxuiTheme & theme, int widthPx, int & heightPx) override;

    // Width in DIP the column rows need, or 0 when the body has none. Only
    // column rows report a width: prose wraps to whatever it is given, so a
    // body without them keeps the caller's default dialog width.
    int   GetPreferredWidthDip  () const;

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;


private:
    struct Picture
    {
        std::vector<uint32_t>  pixels;
        int                    srcW    = 0;
        int                    srcH    = 0;
        int                    sizeDip = 0;
        RECT                   rectPx  = {};
    };

    // One piece of a strip run: a picture, as an index into the run's
    // pictures, or a label, and the width it takes on the line.
    struct Piece
    {
        int             picture  = -1;
        IDxuiControl *  label    = nullptr;
        int             widthDip = 0;
    };

    struct Item
    {
        IDxuiControl *  widget   = nullptr;
        DxuiLabel *     label    = nullptr;   // the widget, for a prose run
        int             lines    = 1;
        int             heightPx = 0;         // measured; 0 until TryMeasureHeightPx

        // A three-column row owns two more widgets: the arrow between the
        // cells and the right cell. Null on an ordinary prose run.
        IDxuiControl *  arrowWidget = nullptr;
        IDxuiControl *  rightWidget = nullptr;

        // A strip run's pieces, left to right, or a leading picture's square
        // (0 for none). Either way the pictures themselves are kept here for
        // Paint.
        std::vector<Piece>    strip;
        std::vector<Picture>  pictures;
        int                   leadingDip = 0;

        // A line with one part linked: the text before the link, the link and
        // the text after it, placed side by side at paint time, when their
        // widths can be measured. Null on every other run.
        IDxuiControl *  linkBefore = nullptr;
        IDxuiControl *  link       = nullptr;
        IDxuiControl *  linkAfter  = nullptr;
        std::wstring    beforeText;
        std::wstring    linkText;
        RECT            rowPx      = {};
    };

    // Builds a strip run's pieces, one label per text piece.
    void  BuildStripRow   (const DialogTextRun & run, Item & item);

    // Builds a run with one part of its line linked: a label, the link and a
    // label. False, building nothing, when the run links no part of its text.
    bool  BuildLinkRow    (const DialogTextRun & run, Item & item);

    // Places each linked line's three pieces side by side, measured by the
    // renderer that is about to draw them.
    void  PlaceLinkRows   (IDxuiTextRenderer & text);

    // Builds a run led by a picture. False, building nothing, when the run
    // has no leading picture with pixels.
    bool  BuildLeadingRow (const DialogTextRun & run, Item & item);

    // Converts a DialogImage to a picture. False when it has no pixels or no
    // size to be shown at.
    static bool  MakePicture       (const DialogImage & image, Picture & outPicture);

    // Lines a string takes wrapped at `wrapColumns` characters, estimated the
    // same way for every run.
    static int   EstimateLineCount (const std::wstring & text, size_t wrapColumns);

    // The height a run takes on its own: its lines, or its picture, with room
    // around it when it has one.
    static int   RawItemHeightDip  (const Item & item);

    // The height a run takes in this body. Every run led by a picture takes
    // the tallest of their heights, so their pictures are evenly spaced
    // however long one row's text runs.
    int          GetItemHeightDip  (const Item & item) const;
    SIZE         GetIconFitDip     () const;

    // Centers a strip run's pieces across the line, each picture and label
    // centered on the line's height.
    static void  LayoutStripRow    (Item & item, int topPx, int heightPx, int leftPx, int rightPx, const DxuiDpiScaler & scaler);

    // Width one string needs, estimated from an average glyph width because
    // layout runs without a text renderer -- the same trade DxuiButtonRow
    // makes for button labels. Alignment does not depend on the estimate
    // being right: every row is measured the same way and every arrow is
    // placed at the same column, so they line up whatever the estimate says.
    static int  EstimateTextWidthDip (const std::wstring & text);


    // The space the extra control takes, its gap included.
    int   GetBodyExtraDip () const;


    std::vector<Item>      m_items;
    ImagePlacement         m_placement     = ImagePlacement::CenteredAbove;
    int                    m_leadingRowDip = 0;   // shared by every run led by a picture
    std::vector<uint32_t>  m_iconPixels;
    int                    m_iconSrcW      = 0;
    int                    m_iconSrcH      = 0;
    int                    m_iconSizeDip   = 0;
    RECT                   m_iconRectPx    = {};
    // Shared column geometry for every column row in this body, so their
    // arrows form one vertical line. Zero when the body has no column rows.
    int                    m_leftColDip   = 0;
    int                    m_rightColDip  = 0;

    DxuiDpiScaler          m_scaler;

    wchar_t                m_glyph        = 0;
    uint32_t               m_glyphArgb    = 0;
    int                    m_glyphSizeDip = 0;
    RECT                   m_glyphRectPx  = {};

    std::shared_ptr<IDialogBodyExtra>  m_bodyExtra;
};
