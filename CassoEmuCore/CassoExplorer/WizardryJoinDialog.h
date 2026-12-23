#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/RosterEditSession.h"

class IDxuiTheme;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinPanel
//
//  The Join party dialog's content: the list of parties at the left with a
//  line under it, and the map of the selected party's level at the right
//  over its legend, or a line of text with no map. The map zooms and pans as
//  the preview's do. Without the text's label, the list has the whole width,
//  as in the dialog that copies a saved game.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryJoinPanel : public DxuiPanel
{
public:
    struct Parts
    {
        DxuiLabel     * heading = nullptr;
        DxuiListView  * list    = nullptr;
        DxuiLabel     * reason  = nullptr;
        DxuiLabel     * noMap   = nullptr;
    };

    void     Init              (const Parts & parts);
    void     SetOnChildPressed (std::function<void (IDxuiControl *)> fn) { m_onPressed = std::move (fn); }
    void     SetOnListKey      (std::function<bool (WPARAM)> fn) { m_onListKey = std::move (fn); }
    void     SetOnMouse        (std::function<void (const DxuiMouseEvent &)> fn) { m_onMouse = std::move (fn); }
    void     SetAccessKey      (WPARAM vk) { m_accessKey = vk; }

    //  The map and its legend, or none for a paragraph with no picture.
    void     SetMap            (Paragraph && map, Paragraph && legend);

    //  The tip of the map's square at a point, or null off the map.
    const PictureTip * GetMapTipAt (POINT point) const;

    //  True when the ping's rings moved and the panel has to be painted.
    bool     TickPing          (int64_t nowMs);

    void     Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void     Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool     OnMouse           (const DxuiMouseEvent & ev) override;
    bool     OnKey             (const DxuiKeyEvent & ev) override;
    bool     OnDescendantKey   (const DxuiKeyEvent & ev) override;
    LPCWSTR  GetCursorForPoint (POINT clientPx) const override;

    static constexpr int  kListWidthDip  = 360;
    static constexpr int  kLineDip       = 24;
    static constexpr int  kReasonDip     = 40;
    static constexpr int  kGapDip        = 16;
    static constexpr int  kLegendLineDip = 20;
    static constexpr int  kLegendGapDip  = 6;
    static constexpr int  kLegendColumns = 4;
    static constexpr int  kSwatchDip     = 10;

private:
    int                  CountLegendRows () const;
    DxuiPictureMap::Key  GetMapKey       () const;
    bool                 GetMapFrame     (DxuiPictureMap::Frame & outFrame) const;
    bool                 HitTestMap      (POINT point, int & outX, int & outY) const;
    void                 SetOutline      (POINT point);
    bool                 OnMapMouse      (const DxuiMouseEvent & ev);
    void                 PaintMap        (IDxuiTextRenderer & text, const IDxuiTheme & theme) const;
    void                 PaintOutline    (IDxuiTextRenderer & text, const IDxuiTheme & theme, float left, float top, float scale) const;
    void                 PaintLegend     (IDxuiTextRenderer & text, const IDxuiTheme & theme) const;

    Parts            m_parts;
    Paragraph        m_map;         // the map's tips; its pixels are in m_picture
    Paragraph        m_legend;
    DxuiTextPicture  m_picture;
    DxuiPictureMap   m_view;
    RECT             m_outline   = {};      // the square under the pointer, in the picture's pixels
    RECT             m_mapPlace  = {};
    DxuiDpiScaler    m_scaler;
    WPARAM           m_accessKey = 'P';
    std::function<void (IDxuiControl *)>            m_onPressed;
    std::function<bool (WPARAM)>                    m_onListKey;
    std::function<void (const DxuiMouseEvent &)>    m_onMouse;
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryJoinDialog
//
//  The parties out in the maze, a row for each square, and the map of the
//  selected party's level with its square marked. OK is disabled on a party
//  the character can't join, and the line under the list is the reason.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryJoinDialog : public DxuiDialogWindow
{
public:
    //  True when OK chose a party; `outMember` is one of its characters.
    static bool  Show (HWND owner, const IDxuiTheme * theme, const RosterEditSession & session, size_t edit, size_t & outMember);

protected:
    void  OnCreate     () override;
    void  OnDialogTick () override;
    void  Paint        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    void  FillList    ();
    void  SelectParty (int row);
    bool  OnListKey   (WPARAM vk);
    void  ShowTip     (const DxuiMouseEvent & ev);
    void  ShowMapTip  (const PictureTip & tip, POINT point);

    static constexpr int   s_kWidthDip   = 880;
    static constexpr int   s_kHeightDip  = 600;
    static constexpr int   s_kPlaceDip   = 170;
    static constexpr UINT  s_kTickMs     = 50;

    const IDxuiTheme                          * m_theme   = nullptr;
    const RosterEditSession                   * m_session = nullptr;
    size_t                                      m_edit    = 0;
    int                                         m_row     = -1;
    std::vector<RosterEditSession::OutParty>    m_parties;
    DxuiLabel                                   m_heading;
    DxuiListView                                m_list;
    DxuiLabel                                   m_reason;
    DxuiLabel                                   m_noMap;
    DxuiTooltip                                 m_tip;
    WizardryJoinPanel                         * m_body    = nullptr;
    DxuiButton                                * m_ok      = nullptr;
};
