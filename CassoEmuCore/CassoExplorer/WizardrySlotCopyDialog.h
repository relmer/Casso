#pragma once

#include "Pch.h"

class IDxuiTheme;
class WizardryJoinPanel;
class WizardrySlotSession;





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySlotCopyDialog
//
//  The slots a Wizardry IV saved game can be copied to, a row for each, and
//  a line under the list that indicates whether the selected one has a saved
//  game to replace. Copy confirms before
//  replacing one.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySlotCopyDialog : public DxuiDialogWindow
{
public:
    //  True when Copy chose a slot.
    static bool  Show (HWND owner, const IDxuiTheme * theme, const WizardrySlotSession & session, int slot, int & outTarget);

protected:
    void  OnCreate () override;
    void  Paint    (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

private:
    void  FillList   ();
    void  SelectSlot (int row);
    bool  OnListKey  (WPARAM vk);
    void  Copy       ();

    static constexpr int  s_kWidthDip   = 480;
    static constexpr int  s_kHeightDip  = 400;
    static constexpr int  s_kSlotDip    = 80;

    const IDxuiTheme           * m_theme   = nullptr;
    const WizardrySlotSession  * m_session = nullptr;
    int                          m_slot    = 0;
    int                          m_row     = 0;
    std::vector<int>             m_targets;
    DxuiLabel                    m_heading;
    DxuiListView                 m_list;
    DxuiLabel                    m_note;
    WizardryJoinPanel          * m_body    = nullptr;
};
