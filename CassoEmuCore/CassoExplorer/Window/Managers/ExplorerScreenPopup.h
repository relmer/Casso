#pragma once

#include "Pch.h"

class DxuiHwndSource;
class DxuiPopupHost;
struct DxuiIconImage;
struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerScreenPopup
//
//  The selected disk image's thumbnail at 100%, in a popup centered on the
//  window, with the file's name and its boot result under it. Space on the
//  image or a click on its picture in the preview opens it. It grows out of
//  the picture in the preview, and the point clicked there is under the pointer
//  in the popup too, unless that puts it off the monitor. A drag moves it,
//  and the mouse wheel, a two-finger swipe, or Ctrl with +, - or 0 zooms it. A
//  click outside it or any other key closes it.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerScreenPopup
{
public:
    static constexpr int  kScreenWideDip = 560;
    static constexpr int  kScreenHighDip = 420;

    //  The card's size and where its parts are drawn, relative to its top-left.
    struct CardLayout
    {
        SIZE  size    = {};
        RECT  picture = {};
        RECT  name    = {};
        RECT  result  = {};
    };

    explicit ExplorerScreenPopup (ExplorerContext & context);
    ~ExplorerScreenPopup();

    bool  TryOpen   (std::optional<POINT> clickPx = std::nullopt);
    void  Close     ();
    void  Refresh   ();
    bool  HandleKey (const DxuiKeyEvent & ev);
    void  ZoomBy    (float notches);

    bool                  IsOpen         () const { return m_popup != nullptr; }
    bool                  HasPicture     () const { return m_picture != nullptr; }
    const std::wstring  & GetName        () const { return m_name; }
    const std::wstring  & GetResult      () const { return m_result; }
    const std::wstring  & GetWaitingText () const { return m_waiting; }
    SIZE                  GetCardSize    () const { return m_card.size; }
    const RECT          & GetPictureRect () const { return m_card.picture; }
    double                GetZoom        () const { return m_zoom; }

    static double  ClampZoom        (double zoom, SIZE fullPx, SIZE roomPx);
    static SIZE    GetFullSizePx    (int width, int height, const DxuiDpiScaler & scaler);
    static RECT    CenterOver       (const RECT & over, const RECT & area, SIZE sizePx);
    static RECT    PlaceAtPoint     (POINT pointPx, const RECT & thumbPx, const CardLayout & card, const RECT & area);

private:
    static constexpr int    kPadDip         = 8;
    static constexpr int    kMinWideDip     = 240;   // room for the name under a small picture
    static constexpr int    kEdgeDip        = 24;    // the least space between the card and the monitor's edges, which its shadow is in
    static constexpr int    kGrowMs         = 250;
    static constexpr int    kTextRoomDip    = 72;    // the lines under a picture that is scaled down
    static constexpr float  kFontDip        = 13.0f;
    static constexpr float  kLineHeightDip  = 18.0f;
    static constexpr double kMinZoom        = 1.0;
    static constexpr double kMaxZoom        = 8.0;
    static constexpr double kZoomStep       = 1.1;   // a wheel notch, or a press of Ctrl with + or -

    bool        CanOpen          () const;
    bool        ReadSelection    ();
    void        SetZoom          (double zoom);
    HRESULT     Place            ();
    bool        HandleZoomKey    (const DxuiKeyEvent & ev);
    void        HandleWheel      (int wheelDelta);
    RECT        GetWindowArea    () const;
    RECT        GetPlaceArea     (const RECT & over) const;
    RECT        GetThumbRect     () const;
    SIZE        GetRoomPx        (const RECT & area) const;
    static RECT ClampTo          (RECT rect, const RECT & area);
    SIZE        GetFullSizePx    () const;
    CardLayout  MeasureCard      () const;
    int         MeasureLinePx    (const std::wstring & text, int widthPx) const;
    void        Paint            (IDxuiPainter & painter, IDxuiTextRenderer & text) const;
    static RECT GetWorkArea      (HWND hwnd, const RECT & over);
    static bool IsModifierKey    (WPARAM vk);

    ExplorerContext                      & m_context;
    DxuiHwndSource                       * m_host       = nullptr;
    DxuiPopupHost                        * m_popup      = nullptr;
    std::shared_ptr<const DxuiIconImage>   m_picture;
    std::wstring                           m_name;
    std::wstring                           m_result;
    std::wstring                           m_waiting;              // drawn in the picture's place until there is a picture
    CardLayout                             m_card;
    double                                 m_zoom       = 1.0;
    RECT                                   m_over       = {};      // the popup is centered on it: the window, or the place it was dragged to
    RECT                                   m_placed     = {};      // where the popup was last put, which it is dragged from
    bool                                   m_dropsSpace = false;   // the next character is from a Space that opened or closed the popup
};
