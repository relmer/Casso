#pragma once

#include "Pch.h"

#include "CassoExplorer/CharacterPanel.h"
#include "CassoExplorer/Model/UltimaEditSession.h"
#include "CassoExplorer/UltimaCharacterPage.h"
#include "CassoExplorer/UltimaPartyPage.h"

class IDxuiTheme;
class IRosterWriteTarget;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterPanel
//
//  A CharacterPanel with a second list, the inventory, in one of its sections.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaCharacterPanel : public CharacterPanel
{
public:
    void  SetItemList (UltimaItemList * items) { m_items = items; }
    bool  OnMouse     (const DxuiMouseEvent & ev) override;

private:
    UltimaItemList  * m_items = nullptr;
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaCharacterDialog
//
//  The characters of an Ultima saved game, grouped as in the party and not in
//  it, and the selected one's page. The one character of Ultima I and II has
//  a page with no list. OK writes every change through the target
//  in one write, and is disabled while nothing changed or a field is invalid.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaCharacterDialog : public DxuiDialogWindow
{
public:
    //  OK writes the changes and then calls `onWritten`, which doesn't wait for
    //  another window's dialog to close.
    static void  Show (HWND owner, const IDxuiTheme * theme, const std::wstring & title, UltimaEditSession & session, IRosterWriteTarget & target,
                       std::function<void()> onWritten);

protected:
    void  OnCreate     () override;
    void  OnDialogTick () override;
    void  Paint        (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    IDxuiControl            * GetFirstControl ();
    void                      CreateList      ();
    void                      SetKeys         ();
    void                      ShowPage        (IUltimaPage & page);
    size_t                    GetFirstEntry   () const;
    void                      FillList        ();
    void                      RefreshList     ();
    std::vector<bool>         GetIsItem       () const;
    int                       GetItemRow      (int row) const;
    void                      OnListSelection (int row);
    void                      SelectEntry     (size_t entry);
    bool                      OnListKey       (WPARAM vk);
    void                      OnChanged       ();
    void                      Relayout        ();
    void                      ShowTip         (const DxuiMouseEvent & ev);
    bool                      Commit          ();
    void                      Undo            ();
    void                      Cancel          ();

    static constexpr int   s_kWidthDip  = 800;
    static constexpr int   s_kHeightDip = 872;

    //  For a game with one character, whose dialog has no list.
    static constexpr int   s_kSingleWidthDip  = 620;
    static constexpr int   s_kSingleHeightDip = 800;
    static constexpr UINT  s_kTipTickMs       = 50;

    const IDxuiTheme                      * m_theme   = nullptr;
    UltimaEditSession                     * m_session = nullptr;
    IRosterWriteTarget                    * m_target  = nullptr;
    std::function<void()>                   m_onWritten;
    size_t                                  m_current = 0;
    int                                     m_listRow = 0;
    std::vector<std::optional<size_t>>      m_rowEntries;     // empty for a heading
    DxuiListView                            m_list;
    DxuiTooltip                             m_tip;
    UltimaCharacterPage                     m_character;
    UltimaPartyPage                         m_party;
    IUltimaPage                           * m_page    = nullptr;       // the one displayed
    UltimaCharacterPanel                  * m_body    = nullptr;
    DxuiButton                            * m_ok      = nullptr;
    DxuiButton                            * m_undo    = nullptr;
};
