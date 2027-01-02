#pragma once

#include "Pch.h"

#include "Shell/CardReconciler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesPanel
//
//  The cards dialog's body: a prompt, then a row for each conflict with its
//  place and a dropdown.
//
////////////////////////////////////////////////////////////////////////////////

class CardChoicesPanel : public DxuiPanel
{
public:
    struct Children
    {
        DxuiLabel                  * conflictPrompt = nullptr;
        std::vector<DxuiLabel *>     places;
        std::vector<DxuiComboBox *>  picks;
    };

    void  Init   (const Children & children);
    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override;

    static constexpr int  kPromptDip = 24;
    static constexpr int  kRowDip    = 30;
    static constexpr int  kPlaceDip  = 96;
    static constexpr int  kGapDip    = 12;

private:
    Children  m_kids;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesDialog
//
//  The dialog for a machine's cards before it starts (FR-423): a dropdown
//  for each slot or port an update and the user changed differently, with
//  the user's card and the update's. Closing the dialog is the same as
//  picking the user's card for each.
//
////////////////////////////////////////////////////////////////////////////////

class CardChoicesDialog : public DxuiDialogWindow
{
public:
    static CardDecision  Run (HWND                 owner,
                              const IDxuiTheme   * theme,
                              const CardChoices  & choices);

    //  The text a dropdown offers for a conflict: the user's card, then the
    //  update's.
    static std::vector<std::wstring>  GetPickItems (const MachineCardConflict & conflict);

    //  The dialog's width in DIPs: the prompt and the dropdowns at their
    //  longest text, estimated from the character counts.
    static int                        GetWidthDip  (const CardChoices & choices);

protected:
    void  OnCreate() override;

private:
    void  ReadPicks();

    const IDxuiTheme          * m_theme   = nullptr;
    CardChoices                 m_choices;
    CardDecision                m_decision;

    DxuiLabel                   m_conflictPrompt;
    std::deque<DxuiLabel>       m_places;
    std::deque<DxuiComboBox>    m_picks;
    CardChoicesPanel          * m_body    = nullptr;
};
