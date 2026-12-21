#pragma once

#include "Pch.h"

#include "CassoExplorer/AppleFilePropertiesDialog.h"

class IDxuiTheme;
class RosterEditSession;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySpellBookDialog
//
//  Every spell of the character's game with its details, and a check box
//  on each known spell. OK adds and removes the spells whose check changed,
//  and the session sets the spell points by the game's formula.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySpellBookDialog : public DxuiDialogWindow
{
public:
    //  True when OK changed the spells known.
    static bool  Show (HWND owner, const IDxuiTheme * theme, RosterEditSession & session, size_t edit);

protected:
    void  OnCreate() override;

private:
    void  FillList ();

    static constexpr int  s_kWidthDip  = 1040;
    static constexpr int  s_kHeightDip = 640;
    static constexpr int  s_kListDip   = 470;

    const IDxuiTheme          * m_theme   = nullptr;
    RosterEditSession         * m_session = nullptr;
    size_t                      m_edit    = 0;
    uint64_t                    m_known   = 0;
    std::vector<int>            m_rowSpells;
    DxuiLabel                   m_prompt;
    DxuiListView                m_list;
    AppleFilePropertiesPanel  * m_body    = nullptr;
};
