#pragma once

#include "Pch.h"

#include "Ui/Dialogs/ReleaseNotesLayout.h"
#include "Update/UpdateResult.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ReleaseNotesView
//
//  Draws formatted release notes: headings, bullets, and paragraphs with
//  bold, code and link words, flowed by ReleaseNotesLayout. Its height
//  depends on real text measurement, which only exists while painting, so
//  the flow runs in Paint and the owner reads GetMeasuredHeightPx afterward
//  to size the scroll area. Lays out and paints in physical pixels, as the
//  dialog content does.
//
////////////////////////////////////////////////////////////////////////////////

class ReleaseNotesView : public IDxuiControl
{
public:
    using OpenLinkFn = std::function<void (const std::string & url)>;

    void     SetLines             (std::vector<FormattedLine> lines);
    void     SetOnOpenLink        (OpenLinkFn fn) { m_onOpenLink = std::move (fn); }
    void     SetImage             (const std::string & src, std::shared_ptr<const NotesImage> image);
    std::vector<std::string>  GetImageSources () const;

    int      GetMeasuredHeightPx  () const { return m_measuredHeightPx; }
    int      GetEstimatedHeightPx (const DxuiDpiScaler & scaler) const;

    //  How far a heading is below the top, or -1 for no such heading and before
    //  the first paint. The key is GetHeadingKey of the heading's text.
    int      GetHeadingTopPx      (const std::string & key) const;

    //  Lowercase, with a hyphen for each run of other characters, as the links
    //  to a heading are on GitHub: "Read/write test" is "read-write-test".
    static std::string  GetHeadingKey (const FormattedLine & heading);


    void     Layout               (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void     Paint                (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnMouse              (const DxuiMouseEvent & ev) override;
    LPCWSTR  GetCursorForPoint    (POINT clientPx) const override;

private:
    void     Reflow               (IDxuiTextRenderer & text, const IDxuiTheme & theme, float widthPx);
    void     PaintImages          (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, const RECT & bounds);

    std::vector<FormattedLine>   m_lines;
    std::vector<PlacedNotesRun>  m_runs;
    std::vector<PlacedNotesImage>  m_placedImages;
    std::map<std::string, std::shared_ptr<const NotesImage>>  m_images;
    std::set<std::string>        m_failedImages;
    DxuiDpiScaler                m_scaler;
    OpenLinkFn                   m_onOpenLink;
    float                        m_flowWidthPx      = -1.0f;
    UINT                         m_flowDpi          = 0;
    int                          m_measuredHeightPx = 0;
    bool                         m_isPressedOnLink  = false;
};
