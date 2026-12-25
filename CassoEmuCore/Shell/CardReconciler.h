#pragma once

#include "Pch.h"

#include "Config/IFileSystem.h"
#include "Core/JsonValue.h"
#include "Core/MachineCards.h"

class UserConfigStore;





////////////////////////////////////////////////////////////////////////////////
//
//  CardChoices
//
//  What the cards dialog lists before a machine starts: each slot or port an
//  update and the user changed differently.
//
////////////////////////////////////////////////////////////////////////////////

struct CardChoices
{
    std::vector<MachineCardConflict>  conflicts;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CardDecision
//
//  The user's answer: takeStock has true for each conflict that takes the
//  update's card. The default is the answer for a closed dialog: the user's
//  card for each conflict.
//
////////////////////////////////////////////////////////////////////////////////

struct CardDecision
{
    std::vector<bool>  takeStock;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CardReconciler
//
//  Settles a machine's cards in settings before it starts (FR-423).
//  UserConfigStore merges an update's stock cards with the user's. For the
//  conflicts the merge finds, a dialog appears and the answer is saved.
//
////////////////////////////////////////////////////////////////////////////////

class CardReconciler
{
public:
    //  Runs the dialog for the choices and returns the user's answer.
    using DialogFn = std::function<CardDecision (const CardChoices & choices)>;

    static HRESULT  Run           (const std::string  & machineName,
                                   const JsonValue    & defaultJson,
                                   UserConfigStore    & store,
                                   IFileSystem        & fs,
                                   const DialogFn     & dialog);

    //  Run for a machine about to start, with the cards dialog over owner.
    static HRESULT  RunForMachine (HWND                 owner,
                                   const IDxuiTheme   * theme,
                                   const std::string  & machineName,
                                   const JsonValue    & defaultJson,
                                   UserConfigStore    & store,
                                   IFileSystem        & fs);
};
