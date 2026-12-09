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
//  update and the user changed differently, and each that differs between
//  the automatic state about to resume and the machine's cards in settings.
//
////////////////////////////////////////////////////////////////////////////////

struct CardChoices
{
    std::vector<MachineCardConflict>  conflicts;
    std::vector<MachineCardChange>    differences;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CardDecision
//
//  The user's answer: takeStock has true for each conflict that takes the
//  update's card, and isResumingSaved is true to resume the automatic state
//  with the cards it was saved with. The default is the answer for a closed
//  dialog: the user's card for each conflict, and the current cards.
//
////////////////////////////////////////////////////////////////////////////////

struct CardDecision
{
    std::vector<bool>  takeStock;
    bool               isResumingSaved = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CardReconciler
//
//  Settles a machine's cards before it starts (FR-422, FR-423).
//  UserConfigStore merges an update's stock cards with the user's. For the
//  conflicts the merge finds, and for an automatic state saved with other
//  cards, a dialog appears and the answer is saved. Resuming with the saved
//  cards puts them in settings, so the machine is built with them. Starting
//  with the current cards deletes the automatic state, and the machine
//  starts cold.
//
////////////////////////////////////////////////////////////////////////////////

class CardReconciler
{
public:
    //  The cards a machine config's JSON builds, as MachineCards::Write
    //  produces them.
    using WriteCardsFn = std::function<HRESULT (const JsonValue & config, std::string & outCards)>;

    //  The differences for a set of picks. The dialog's list is refilled
    //  with them when a pick changes.
    using DifferencesFn = std::function<std::vector<MachineCardChange> (const std::vector<bool> & takeStock)>;

    //  Runs the dialog for the choices and returns the user's answer.
    using DialogFn = std::function<CardDecision (const CardChoices & choices, const DifferencesFn & getDifferences)>;

    //  savedCards has the automatic state's cards, or is empty when no state
    //  resumes.
    static HRESULT  Run (const std::string   & machineName,
                         const JsonValue     & defaultJson,
                         const std::string   & savedCards,
                         UserConfigStore     & store,
                         IFileSystem         & fs,
                         const WriteCardsFn  & writeCards,
                         const DialogFn      & dialog,
                         bool                & outIsDeletingAutoState);

    //  Run for a machine about to start, with the cards dialog over owner.
    //  autoStatePath is the automatic state about to resume, or empty; the
    //  file is deleted when the user starts with the current cards.
    static HRESULT  RunForMachine (HWND                                         owner,
                                   const IDxuiTheme                           * theme,
                                   const std::string                          & machineName,
                                   const JsonValue                            & defaultJson,
                                   const std::vector<std::filesystem::path>   & romSearchPaths,
                                   UserConfigStore                            & store,
                                   IFileSystem                                & fs,
                                   const std::filesystem::path                & autoStatePath);

private:
    static std::string  ReadSavedCards (const std::filesystem::path & autoStatePath, IFileSystem & fs);

    static std::vector<MachineCardChange>  GetDifferences (const std::string       & machineName,
                                                           const JsonValue         & defaultJson,
                                                           const std::string       & savedCards,
                                                           UserConfigStore         & store,
                                                           IFileSystem             & fs,
                                                           const WriteCardsFn      & writeCards,
                                                           const std::vector<bool> & takeStock);
};
