#pragma once

#include "Pch.h"

#include "Shell/CardReconciler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoicesPanel
//
//  The cards dialog's body: a prompt, then a row for each conflict with its
//  place and a dropdown; then a prompt and a list of the automatic state's
//  cards beside the current ones. A part with no rows is left out.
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
        DxuiLabel                  * statePrompt    = nullptr;
        DxuiListView               * list           = nullptr;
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
//  The dialog for a machine's cards before it starts (FR-422, FR-423): a
//  dropdown for each slot or port an update and the user changed
//  differently, with the user's card and the update's; and, for an automatic
//  state saved with other cards, a choice between resuming it with them and
//  starting with the current cards. Closing the dialog is the same as picking
//  the user's card for each conflict and starting with the current cards.
//
////////////////////////////////////////////////////////////////////////////////

class CardChoicesDialog : public DxuiDialogWindow
{
public:
    static CardDecision  Run (HWND                                   owner,
                              const IDxuiTheme                     * theme,
                              const std::wstring                   & machineName,
                              const CardChoices                    & choices,
                              const CardReconciler::DifferencesFn  & getDifferences);

    //  The text a dropdown offers for a conflict: the user's card, then the
    //  update's.
    static std::vector<std::wstring>  GetPickItems (const MachineCardConflict & conflict);

    //  The dialog's width in DIPs: the prompts, the dropdowns and each list
    //  column at their longest text, estimated from the character counts.
    static int                        GetWidthDip  (const std::wstring & machineName, const CardChoices & choices);

protected:
    void  OnCreate() override;

private:
    void  FillList   ();
    void  ReadPicks  ();

    static constexpr int  kResume  = 100;
    static constexpr int  kCurrent = 101;

    const IDxuiTheme                     * m_theme   = nullptr;
    std::wstring                           m_machineName;
    CardChoices                            m_choices;
    CardReconciler::DifferencesFn          m_getDifferences;
    CardDecision                           m_decision;

    DxuiLabel                              m_conflictPrompt;
    std::deque<DxuiLabel>                  m_places;
    std::deque<DxuiComboBox>               m_picks;
    DxuiLabel                              m_statePrompt;
    DxuiListView                           m_list;
    CardChoicesPanel                     * m_body    = nullptr;
};
