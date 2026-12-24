#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/InspectorSearch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FindBar
//
//  Find, over the top right corner of the inspector's content (FR-056): the pattern, the
//  kind of search, Whole disk and Any bit offset, the selected hit's place
//  among the hits, steps to the previous and next hit, a button for the
//  Find results tab, and a close button. An info tip after the kind of
//  search has the format of that kind of pattern, with an example; a
//  pattern that cannot be read gets its reason in red after the options.
//  Enter searches for a new query and steps to the next hit of
//  the same one; Shift+Enter steps back; Escape closes the bar.
//
////////////////////////////////////////////////////////////////////////////////

class FindBar : public DxuiPanel
{
public:
    using SearchFn = std::function<void (const DiskSearchQuery & query)>;
    using StepFn   = std::function<void (int step)>;
    using ActionFn = std::function<void ()>;

    FindBar();

    void  Init        (HWND hwnd, IDxuiTextRenderer * text, DxuiHwndSource * popupHost, const IDxuiTheme * theme);
    void  SetOnSearch (SearchFn search) { m_search = std::move (search); }
    void  SetOnStep   (StepFn step)     { m_step   = std::move (step); }
    void  SetOnList   (ActionFn list)   { m_list   = std::move (list); }
    void  SetOnClose  (ActionFn close)  { m_close  = std::move (close); }

    //  The query in the controls, and the one the hits are for.
    void             SetQuery    (const DiskSearchQuery & query);
    DiskSearchQuery  GetQuery    () const;
    void             SetSearched (const DiskSearchQuery & query) { m_searched = query; m_hasSearched = true; }

    //  The selected hit's place among the hits, as "3 of 16" or "No
    //  matches"; and why a pattern could not be read, or nothing.
    void  SetResult (int index, int count);
    void  SetError  (const std::wstring & message);

    void  SetInputFocused (bool isFocused);
    bool  IsInputFocused  () const;

    IDxuiControl *  GetInput () const { return m_input; }

    //  Whether the bar has the focus: its pattern, one of its other controls
    //  or the bar itself.
    void  SetFocusedLook (bool isFocused) { m_hasFocusedLook = isFocused; }
    bool  HasFocusedLook () const         { return m_hasFocusedLook; }

    //  The format of each kind of pattern, for the info tip.
    static std::wstring  GetHint (SearchKind kind);

    //  Why a pattern can't be read, as it is typed, and in general for a kind.
    static std::wstring  GetPatternError      (SearchKind kind, const std::wstring & text);
    static std::wstring  GetBadPatternMessage (SearchKind kind);

    //  Whether two queries find the same hits.
    static bool  IsSame (const DiskSearchQuery & a, const DiskSearchQuery & b);

    void  Layout  (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;
    void  Paint   (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;
    bool  OnMouse (const DxuiMouseEvent & ev) override;
    bool  OnKey   (const DxuiKeyEvent & ev) override;

private:
    void  Submit   (int step);
    void  ShowHint ();

    DxuiTextInput    * m_input          = nullptr;
    DxuiComboBox     * m_kind           = nullptr;
    DxuiCheckbox     * m_wholeDisk      = nullptr;
    DxuiCheckbox     * m_anyBit         = nullptr;
    DxuiLabel        * m_count          = nullptr;
    DxuiButton       * m_prev           = nullptr;
    DxuiButton       * m_next           = nullptr;
    DxuiButton       * m_listButton     = nullptr;
    DxuiButton       * m_closeButton    = nullptr;
    DxuiInfoTip      * m_hintTip        = nullptr;
    DxuiLabel        * m_error          = nullptr;
    SearchFn           m_search;
    StepFn             m_step;
    ActionFn           m_list;
    ActionFn           m_close;
    DiskSearchQuery    m_searched;
    bool               m_hasSearched    = false;
    bool               m_isError        = false;
    bool               m_hasFocusedLook = false;
    RECT               m_areaPx         = {};
    DxuiDpiScaler      m_scaler;
};
