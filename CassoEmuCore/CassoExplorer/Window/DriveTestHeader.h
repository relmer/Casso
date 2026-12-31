#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/DriveHeaderModel.h"
#include "CassoExplorer/Window/IDriveTestHost.h"

class DriveTestBadge;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHeader
//
//  The top of a computer's page and of a drive's page: the label as a large
//  title, a pencil button that starts renaming it in place, one line of
//  secondary text under it, a link at the end of that line, and a badge at
//  the right edge. The label is text until the rename starts. During it a
//  text box replaces the title and the pencil. Ending the rename calls the
//  rename function with the new label when it changed and is not empty.
//
//  Its controls are made in the page's scroll panel, which makes them again
//  when the page is rebuilt, so the header is made again too. Tab visits the
//  text box, which is hidden except during a rename, then the pencil, the
//  link, and a badge with a tip.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestHeader
{
public:
    using RenameFn = std::function<void (const std::wstring & label)>;
    using ActionFn = std::function<void()>;

    DriveTestHeader();
    ~DriveTestHeader();

    static constexpr float  kTitleFontDip      = 22.0f;
    static constexpr float  kInputFontDip      = 18.0f;
    static constexpr float  kBodyFontDip       = 13.0f;
    static constexpr float  kBadgeFontDip      = 12.0f;
    static constexpr int    kTitleHeightDip    = 36;
    static constexpr int    kSubtitleHeightDip = 22;
    static constexpr int    kSubtitleGapDip    = 2;
    static constexpr int    kPencilDip         = 28;
    static constexpr int    kPencilGapDip      = 6;
    static constexpr int    kBadgeHeightDip    = 24;
    static constexpr int    kBadgePadDip       = 12;
    static constexpr int    kBadgeGapDip       = 12;
    static constexpr int    kLinkPadDip        = 4;
    static constexpr int    kLinkInsetDip      = 6;
    static constexpr int    kInputMaxDip       = 360;
    static constexpr int    kMaxLabelLength    = 64;

    //  Makes the controls in `panel`. `onRename` is called with a label that
    //  a rename ended with; `onLink` when the link is pressed, and
    //  `onBeginRename` when the pencil is.
    void  Create (DxuiScrollPanel       & panel,
                  IDriveTestHost        & host,
                  const DriveHeaderModel & model,
                  RenameFn                onRename,
                  ActionFn                onLink,
                  ActionFn                onBeginRename);

    //  Places the controls from `left` to `right` under `top`, and returns
    //  the bottom of the header.
    int  Place (DxuiScrollPanel & panel, int left, int right, int top);

    //  The text box, the pencil, the link, and a badge with a tip, in the order
    //  Tab visits them.
    std::vector<IDxuiControl *>  GetStops () const;

    void  BeginRename ();
    void  EndRename   (bool isCommitted);
    bool  IsRenaming  () const { return m_isRenaming; }

    DxuiTextInput  * GetInput  () const { return m_input; }
    DxuiIconButton * GetPencil () const { return m_pencil; }
    DxuiButton     * GetLink   () const { return m_link; }

private:
    float  MeasureWidthPx (const std::wstring & text, float fontDip, DxuiFontWeight weight) const;

    IDriveTestHost   * m_host         = nullptr;
    DxuiLabel        * m_title        = nullptr;
    DxuiTextInput    * m_input        = nullptr;
    DxuiIconButton   * m_pencil       = nullptr;
    DxuiLabel        * m_subtitle     = nullptr;
    DxuiButton       * m_link         = nullptr;
    DriveTestBadge   * m_badge        = nullptr;
    DriveHeaderModel   m_model;
    RenameFn           m_onRename;
    bool               m_isRenaming   = false;
};
