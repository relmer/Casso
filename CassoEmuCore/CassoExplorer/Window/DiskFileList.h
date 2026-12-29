#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileList
//
//  Rows with text at the left and at the right, a line above each. A row with
//  an id can be chosen by a click or by Up, Down, Home, and End, and is chosen
//  until it is clicked again, Space or Enter is pressed on it, or another row
//  is chosen. OnChoose gets the row's id, or kNoId for none.
//  With a summary, the list starts closed, as one line with the summary's text.
//  A click on the line, Space, Enter, or Right opens it, and Left closes it.
//
////////////////////////////////////////////////////////////////////////////////

class DiskFileList : public IDxuiControl
{
public:
    static constexpr int    kNoId       = -1;
    static constexpr int    kRowDip     = 26;
    static constexpr float  kFontDip    = 13.0f;
    static constexpr float  kPadDip     = 6.0f;
    static constexpr float  kRadiusDip  = 3.0f;
    static constexpr float  kValueShare = 0.7f;
    static constexpr float  kArrowDip   = 8.0f;

    struct Row
    {
        std::wstring  name;
        std::wstring  value;
        int           id = kNoId;
    };

    using ChooseFn = std::function<void (int id)>;
    using ResizeFn = std::function<void()>;

    void  SetRows       (const std::vector<Row> & rows);
    void  SetChosenText (const std::wstring & text) { m_chosenText = text; }
    void  SetOnChoose   (ChooseFn fn)               { m_onChoose   = std::move (fn); }

    //  onResized is called after the list opens or closes.
    void  SetSummary    (const std::wstring & summary, ResizeFn onResized);

    bool  HasChoices    () const { return std::any_of (m_rows.begin(), m_rows.end(), [] (const Row & each) { return each.id != kNoId; }); }
    int   GetChosenId   () const { return m_chosen >= 0 ? m_rows[(size_t) m_chosen].id : kNoId; }
    bool  IsOpen        () const { return m_isOpen; }
    int   GetHeightDip  () const { return (GetFirstLine() + (m_isOpen ? (int) m_rows.size() : 0)) * kRowDip; }

    void  Layout         (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint          (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse        (const DxuiMouseEvent & ev) override;
    bool  OnKey          (const DxuiKeyEvent & ev) override;
    void  OnFocusChanged (bool isFocused) override { m_isFocused = isFocused; }

    std::wstring  GetAccessibleName () const override;

private:
    void  Choose       (int row);
    int   FindRow      (int from, int step) const;
    void  SetOpen      (bool isOpen);
    void  PaintSummary (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) const;

    //  The lines above the first row.
    int   GetFirstLine () const { return m_summary.empty() ? 0 : 1; }

    DxuiDpiScaler     m_scaler;
    std::vector<Row>  m_rows;
    std::wstring      m_chosenText;
    std::wstring      m_summary;
    ChooseFn          m_onChoose;
    ResizeFn          m_onResized;
    int               m_chosen    = -1;
    bool              m_isOpen    = true;
    bool              m_isFocused = false;
};

