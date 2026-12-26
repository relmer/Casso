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

    struct Row
    {
        std::wstring  name;
        std::wstring  value;
        int           id = kNoId;
    };

    using ChooseFn = std::function<void (int id)>;

    void  SetRows       (const std::vector<Row> & rows);
    void  SetChosenText (const std::wstring & text) { m_chosenText = text; }
    void  SetOnChoose   (ChooseFn fn)               { m_onChoose   = std::move (fn); }

    bool  HasChoices    () const { return std::any_of (m_rows.begin(), m_rows.end(), [] (const Row & each) { return each.id != kNoId; }); }
    int   GetChosenId   () const { return m_chosen >= 0 ? m_rows[(size_t) m_chosen].id : kNoId; }
    int   GetHeightDip  () const { return (int) m_rows.size() * kRowDip; }

    void  Layout         (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint          (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse        (const DxuiMouseEvent & ev) override;
    bool  OnKey          (const DxuiKeyEvent & ev) override;
    void  OnFocusChanged (bool isFocused) override { m_isFocused = isFocused; }

    std::wstring  GetAccessibleName () const override;

private:
    void  Choose  (int row);
    int   FindRow (int from, int step) const;

    DxuiDpiScaler     m_scaler;
    std::vector<Row>  m_rows;
    std::wstring      m_chosenText;
    ChooseFn          m_onChoose;
    int               m_chosen    = -1;
    bool              m_isFocused = false;
};

