#include "Pch.h"

#include "Shell/CardReconciler.h"

#include "Config/UserConfigStore.h"
#include "Ui/Dialogs/CardChoicesDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CardReconciler::Run
//
//  No dialog appears when the merge has no conflicts.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CardReconciler::Run (
    const std::string  & machineName,
    const JsonValue    & defaultJson,
    UserConfigStore    & store,
    IFileSystem        & fs,
    const DialogFn     & dialog)
{
    HRESULT       hr        = S_OK;
    JsonValue     merged;
    CardChoices   choices;
    CardDecision  decision;
    bool          isAsking  = false;



    hr = store.Load (machineName, defaultJson, fs, merged);
    CHR (hr);

    choices.conflicts = store.GetCardConflicts (machineName);

    isAsking = !choices.conflicts.empty();
    BAIL_OUT_IF (!isAsking, S_OK);

    decision = dialog (choices);

    hr = store.ResolveCards (machineName, defaultJson, decision.takeStock, fs, merged);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardReconciler::RunForMachine
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CardReconciler::RunForMachine (
    HWND                 owner,
    const IDxuiTheme   * theme,
    const std::string  & machineName,
    const JsonValue    & defaultJson,
    UserConfigStore    & store,
    IFileSystem        & fs)
{
    HRESULT   hr      = S_OK;
    DialogFn  dialog;



    dialog = [&] (const CardChoices & choices)
    {
        return CardChoicesDialog::Run (owner, theme, choices);
    };

    hr = Run (machineName, defaultJson, store, fs, dialog);
    CHR (hr);

Error:
    return hr;
}
