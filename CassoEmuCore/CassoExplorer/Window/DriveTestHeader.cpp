#include "Pch.h"

#include "CassoExplorer/Window/DriveTestHeader.h"
#include "CassoExplorer/Window/DriveTestBadge.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHeader::DriveTestHeader
//
////////////////////////////////////////////////////////////////////////////////

DriveTestHeader::DriveTestHeader() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHeader::~DriveTestHeader
//
////////////////////////////////////////////////////////////////////////////////

DriveTestHeader::~DriveTestHeader() = default;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHeader::Create
//
//  The text box is made hidden and the link only when the model has one. The
//  badge is made only when the model has one.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHeader::Create (
    DxuiScrollPanel        & panel,
    IDriveTestHost         & host,
    const DriveHeaderModel & model,
    RenameFn                 onRename,
    ActionFn                 onLink,
    ActionFn                 onBeginRename)
{
    m_host     = &host;
    m_model    = model;
    m_onRename = std::move (onRename);

    m_title = panel.CreateChild<DxuiLabel>();
    m_title->SetText         (model.title);
    m_title->SetTextRole     (DxuiTextRole::Heading);
    m_title->SetFontSizeDip  (kTitleFontDip);
    m_title->SetFontWeight   (DxuiFontWeight::SemiBold);
    m_title->SetElide        (DxuiElide::Tail);

    m_input = panel.CreateChild<DxuiTextInput>();
    m_input->SetTheme        (host.GetTheme());
    m_input->SetHwnd         (host.GetHwnd());
    m_input->SetTextRenderer (host.GetTextRenderer());
    m_input->SetMaxLength    ((size_t) kMaxLabelLength);
    m_input->SetFont         (DxuiTheme::GetUiFace(), kInputFontDip);
    m_input->SetText         (model.title);
    m_input->SetVisible      (false);

    m_pencil = panel.CreateChild<DxuiIconButton>();
    m_pencil->SetGlyph          (s_kpszMdl2Edit);
    m_pencil->SetAccessibleName (L"Rename");
    m_pencil->SetOnClick        (std::move (onBeginRename));

    m_subtitle = panel.CreateChild<DxuiLabel>();
    m_subtitle->SetText     (model.GetSubtitleText());
    m_subtitle->SetTextRole (DxuiTextRole::Muted);
    m_subtitle->SetElide    (DxuiElide::Tail);

    if (model.HasLink())
    {
        m_link = panel.CreateChild<DxuiButton> (model.linkText);
        m_link->SetVariant (DxuiButton::Variant::Link);
        m_link->SetLinkCentered (true);
        m_link->SetOnClick (std::move (onLink));
    }

    if (model.HasBadge())
    {
        m_badge = panel.CreateChild<DriveTestBadge>();
        m_badge->Set    (model.badgeText, model.badgeKind);
        m_badge->SetTip (model.badgeTip, host.GetPopupHost());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHeader::GetStops
//
////////////////////////////////////////////////////////////////////////////////

std::vector<IDxuiControl *> DriveTestHeader::GetStops() const
{
    std::vector<IDxuiControl *>  stops = { m_input, m_pencil };



    if (m_link != nullptr)
    {
        stops.push_back (m_link);
    }

    if (m_badge != nullptr && m_badge->HasTip())
    {
        stops.push_back (m_badge);
    }

    return stops;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHeader::MeasureWidthPx
//
//  The width of the text in pixels. A host with no text renderer has a width
//  from the text's length.
//
////////////////////////////////////////////////////////////////////////////////

float DriveTestHeader::MeasureWidthPx (const std::wstring & text, float fontDip, DxuiFontWeight weight) const
{
    constexpr float       kAverageEm = 0.6f;
    const DxuiDpiScaler & scaler     = m_host->GetScaler();
    IDxuiTextRenderer   * renderer   = m_host->GetTextRenderer();
    float                 fontPx     = scaler.ToPxf (fontDip);
    float                 width      = (float) text.size() * fontPx * kAverageEm;
    float                 height     = 0.0f;
    HRESULT               hr         = S_OK;



    if (renderer != nullptr)
    {
        hr = renderer->MeasureStringWeighted (text.c_str(), fontPx, DxuiTheme::GetUiFace(), weight, width, height);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHeader::Place
//
//  The title is as wide as its text, with the pencil after it, and the badge
//  is at the right edge. The line under the title is as wide as its text, with
//  the link after it, wide enough for the focus ring around its text. Text
//  that does not fit is cut off with an ellipsis, and the text box has the
//  title's place.
//
////////////////////////////////////////////////////////////////////////////////

int DriveTestHeader::Place (DxuiScrollPanel & panel, int left, int right, int top)
{
    const DxuiDpiScaler & scaler     = m_host->GetScaler();
    int                   titleH     = scaler.ToPx (kTitleHeightDip);
    int                   pencilW    = scaler.ToPx (kPencilDip);
    int                   pencilGap  = scaler.ToPx (kPencilGapDip);
    int                   badgeH     = scaler.ToPx (kBadgeHeightDip);
    int                   badgeW     = m_model.HasBadge() ? (int) std::ceil (MeasureWidthPx (m_model.badgeText, kBadgeFontDip, DxuiFontWeight::SemiBold)) + 2 * scaler.ToPx (kBadgePadDip) : 0;
    int                   badgeGap   = m_model.HasBadge() ? scaler.ToPx (kBadgeGapDip) : 0;
    int                   available  = (std::max) (0, right - left - badgeW - badgeGap);
    int                   titleW     = (int) std::ceil (MeasureWidthPx (m_model.title, kTitleFontDip, DxuiFontWeight::SemiBold)) + scaler.ToPx (kLinkPadDip);
    int                   shownW     = (std::max) (0, (std::min) (titleW, available - pencilW - pencilGap));
    int                   inputW     = (std::min) (available, scaler.ToPx (kInputMaxDip));
    int                   subTop     = top + titleH + scaler.ToPx (kSubtitleGapDip);
    int                   subH       = scaler.ToPx (kSubtitleHeightDip);
    int                   linkInset  = scaler.ToPx (kLinkInsetDip);
    int                   linkW      = (m_link != nullptr) ? (int) std::ceil (MeasureWidthPx (m_model.linkText, kBodyFontDip, DxuiFontWeight::Normal)) + 2 * linkInset : 0;
    int                   textW      = (int) std::ceil (MeasureWidthPx (m_model.GetSubtitleText(), kBodyFontDip, DxuiFontWeight::Normal));
    int                   shownTextW = (std::max) (0, (std::min) (textW, right - left - linkW));



    panel.PlaceChild (*m_title,    RECT { left, top, left + shownW, top + titleH });
    panel.PlaceChild (*m_input,    RECT { left, top, left + inputW, top + titleH });
    panel.PlaceChild (*m_pencil,   RECT { left + shownW + pencilGap, top + (titleH - pencilW) / 2, left + shownW + pencilGap + pencilW, top + (titleH - pencilW) / 2 + pencilW });
    panel.PlaceChild (*m_subtitle, RECT { left, subTop, left + shownTextW, subTop + subH });

    if (m_link != nullptr)
    {
        panel.PlaceChild (*m_link, RECT { left + shownTextW, subTop, left + shownTextW + linkW, subTop + subH });
    }

    if (m_badge != nullptr)
    {
        panel.PlaceChild (*m_badge, RECT { right - badgeW, top + (titleH - badgeH) / 2, right, top + (titleH - badgeH) / 2 + badgeH });
    }

    return subTop + subH;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHeader::BeginRename
//
//  The text box replaces the title and the pencil, with the label selected.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHeader::BeginRename()
{
    if (m_isRenaming)
    {
        return;
    }

    m_isRenaming = true;

    m_input->SetText    (m_model.title);
    m_input->SelectAll();
    m_input->SetVisible (true);
    m_title->SetVisible (false);
    m_pencil->SetVisible (false);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHeader::EndRename
//
//  The title and the pencil are back. A label that is committed, is not empty,
//  and is not the old one becomes the title and is passed to the rename
//  function.
//
////////////////////////////////////////////////////////////////////////////////

void DriveTestHeader::EndRename (bool isCommitted)
{
    std::wstring  label    = m_input->GetText();
    size_t        first    = label.find_first_not_of (L' ');
    size_t        last     = label.find_last_not_of (L' ');
    bool          isNew    = first != std::wstring::npos && label.substr (first, last - first + 1) != m_model.title;



    if (!m_isRenaming)
    {
        return;
    }

    m_isRenaming = false;

    m_input->SetVisible  (false);
    m_title->SetVisible  (true);
    m_pencil->SetVisible (true);

    if (isCommitted && isNew)
    {
        m_model.title = label.substr (first, last - first + 1);

        m_title->SetText (m_model.title);

        if (m_onRename)
        {
            m_onRename (m_model.title);
        }
    }
}
