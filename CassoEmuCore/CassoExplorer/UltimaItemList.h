#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/UltimaInventory.h"

class IDxuiTheme;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCountInput
//
//  A number edit that calls its host when it gets and loses the focus.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaCountInput : public DxuiTextInput
{
public:
    void  SetOnFocus     (std::function<void (bool)> fn) { m_onFocus = std::move (fn); }
    void  OnFocusChanged (bool focused) override;

private:
    std::function<void (bool)>  m_onFocus;
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaItemList
//
//  Items in a group for each kind, and their counts. The selected item's
//  count is a number edit in its cell. F2 or a double-click focuses it, Enter
//  returns to the list, Esc also restores the count, and Delete in the list
//  sets it to 0.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaItemList : public DxuiPanel
{
public:
    struct Host
    {
        const IDxuiTheme                      * theme = nullptr;
        HWND                                    hwnd  = nullptr;
        IDxuiTextRenderer                     * text  = nullptr;
        std::function<void (IDxuiControl *)>    focus;
    };

    using CountFn  = std::function<void (const UltimaField &, const std::wstring &)>;
    using FinishFn = std::function<void (const UltimaField &)>;

    void             Init              (const Host & host);

    //  Called with each edit of a count. The host then calls SetRows.
    void             SetOnCount        (CountFn fn)  { m_onCount  = std::move (fn); }

    //  Called when the edit of a count ends.
    void             SetOnFinish       (FinishFn fn) { m_onFinish = std::move (fn); }

    //  The selection stays on its item.
    void             SetRows           (std::vector<UltimaItemRow> rows);
    void             SelectFirst       ();
    void             SelectField       (const UltimaField & field);

    DxuiListView   & GetList           () { return m_list; }
    DxuiTextInput  & GetCount          () { return m_count; }
    bool             IsInteracting     () const { return m_list.IsInteracting(); }
    void             ClearHover        ();

    void             Layout            (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void             Paint             (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool             OnMouse           (const DxuiMouseEvent & ev) override;
    bool             OnDescendantKey   (const DxuiKeyEvent & ev) override;
    LPCWSTR          GetCursorForPoint (POINT clientPx) const override;

private:
    bool             IsItemRow         (int row) const { return row >= 0 && (size_t) row < m_rows.size(); }
    int              FindRow           (const UltimaField & field) const;
    void             SelectRow         (int row);
    void             SyncRow           ();
    void             LoadCount         ();
    void             PlaceCount        ();
    void             StartEdit         ();
    void             OnCountFocus      (bool isFocused);
    bool             OnListKey         (WPARAM vk);
    bool             OnListMouse       (const DxuiMouseEvent & ev);
    void             ReportCount       (const std::wstring & text);

    static constexpr int     kCountColumnDip = 90;
    static constexpr int     kCountDip       = 60;
    static constexpr int     kCountInsetDip  = 2;
    static constexpr int     kBorderDip      = 1;
    static constexpr size_t  kCountColumn    = 1;

    Host                              m_host;
    CountFn                           m_onCount;
    FinishFn                          m_onFinish;
    std::vector<UltimaItemRow>        m_rows;   // the items, with no headings
    std::vector<DxuiListView::Group>  m_groups;
    DxuiListView                      m_list;
    UltimaCountInput                  m_count;
    DxuiDpiScaler                     m_scaler;
    int                               m_row        = -1;
    bool                              m_isLoading  = false;
    std::wstring                      m_textBefore;   // the count when its edit started
};
