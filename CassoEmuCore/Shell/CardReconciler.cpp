#include "Pch.h"

#include "Shell/CardReconciler.h"

#include "Config/UserConfigStore.h"
#include "Core/JsonWriter.h"
#include "Core/MachineConfig.h"
#include "Core/PathResolver.h"
#include "Core/TextEncoding.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStateStream.h"
#include "Ui/Dialogs/CardChoicesDialog.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CardReconciler::Run
//
//  No dialog appears when the merge has no conflicts and the automatic
//  state's cards match.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CardReconciler::Run (
    const std::string   & machineName,
    const JsonValue     & defaultJson,
    const std::string   & savedCards,
    UserConfigStore     & store,
    IFileSystem         & fs,
    const WriteCardsFn  & writeCards,
    const DialogFn      & dialog,
    bool                & outIsDeletingAutoState)
{
    HRESULT        hr        = S_OK;
    JsonValue      merged;
    CardChoices    choices;
    CardDecision   decision;
    bool           isAsking  = false;
    DifferencesFn  getDifferences;



    outIsDeletingAutoState = false;

    hr = store.Load (machineName, defaultJson, fs, merged);
    CHR (hr);

    choices.conflicts = store.GetCardConflicts (machineName);

    getDifferences = [&] (const std::vector<bool> & takeStock)
    {
        return GetDifferences (machineName, defaultJson, savedCards, store, fs, writeCards, takeStock);
    };

    choices.differences = getDifferences (std::vector<bool>());

    isAsking = !choices.conflicts.empty() || !choices.differences.empty();
    BAIL_OUT_IF (!isAsking, S_OK);

    decision = dialog (choices, getDifferences);

    if (!choices.conflicts.empty())
    {
        hr = store.ResolveCards (machineName, defaultJson, decision.takeStock, fs, merged);
        CHR (hr);
    }

    if (!choices.differences.empty() && decision.isResumingSaved)
    {
        hr = MachineCards::Splice (savedCards, merged);
        CHR (hr);

        hr = store.SaveDelta (machineName, merged, defaultJson, fs);
        CHR (hr);
    }

    outIsDeletingAutoState = !choices.differences.empty() && !decision.isResumingSaved;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardReconciler::RunForMachine
//
//  A state that can't be read is left for the resume to report.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CardReconciler::RunForMachine (
    HWND                                        owner,
    const IDxuiTheme                          * theme,
    const std::string                         & machineName,
    const JsonValue                           & defaultJson,
    const std::vector<std::filesystem::path>  & romSearchPaths,
    UserConfigStore                           & store,
    IFileSystem                               & fs,
    const std::filesystem::path               & autoStatePath)
{
    HRESULT       hr                    = S_OK;
    std::string   displayName           = machineName;
    bool          isDeletingAutoState   = false;
    WriteCardsFn  writeCards;
    DialogFn      dialog;



    (void) defaultJson.HasString ("name", displayName);

    writeCards = [&] (const JsonValue & config, std::string & outCards)
    {
        MachineConfig  built;
        std::string    error;
        HRESULT        hrLoad = MachineConfigLoader::Load (JsonWriter::Write (config), machineName, romSearchPaths, built, error);



        outCards = SUCCEEDED (hrLoad) ? MachineCards::Write (built) : std::string();

        return hrLoad;
    };

    dialog = [&] (const CardChoices & choices, const DifferencesFn & getDifferences)
    {
        return CardChoicesDialog::Run (owner, theme, TextEncoding::Utf8ToWide (displayName), choices, getDifferences);
    };

    hr = Run (machineName, defaultJson, ReadSavedCards (autoStatePath, fs), store, fs, writeCards, dialog, isDeletingAutoState);
    CHR (hr);

    if (isDeletingAutoState)
    {
        hr = fs.Delete (autoStatePath.wstring());
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardReconciler::ReadSavedCards
//
//  Empty without a state, or for one that can't be read.
//
////////////////////////////////////////////////////////////////////////////////

std::string CardReconciler::ReadSavedCards (const std::filesystem::path & autoStatePath, IFileSystem & fs)
{
    HRESULT               hr     = S_OK;
    std::string           text;
    std::string           cards;
    MachineStateContents  contents;
    MachineStateError     error;
    bool                  exists = !autoStatePath.empty() && fs.Exists (autoStatePath.wstring());



    BAIL_OUT_IF (!exists, S_OK);

    hr = fs.ReadAllText (autoStatePath.wstring(), text);
    CHR (hr);

    hr = MachineStateFile::Parse (std::vector<Byte> (text.begin(), text.end()), contents, error);
    CHR (hr);

    hr = MachineStateStream::ReadSavedCards (contents.machineState, cards);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        cards.clear();
    }

    return cards;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CardReconciler::GetDifferences
//
//  None when no state resumes, or when the machine's cards can't be built:
//  the state then fails to resume as any other would.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<MachineCardChange> CardReconciler::GetDifferences (
    const std::string        & machineName,
    const JsonValue          & defaultJson,
    const std::string        & savedCards,
    UserConfigStore          & store,
    IFileSystem              & fs,
    const WriteCardsFn       & writeCards,
    const std::vector<bool>  & takeStock)
{
    HRESULT                         hr       = S_OK;
    JsonValue                       merged;
    std::string                     current;
    std::vector<MachineCardChange>  changes;



    BAIL_OUT_IF (savedCards.empty(), S_OK);

    hr = store.PreviewCards (machineName, defaultJson, takeStock, fs, merged);
    CHR (hr);

    hr = writeCards (merged, current);
    CHR (hr);

    hr = MachineCards::Compare (savedCards, current, changes);
    CHR (hr);

Error:
    if (FAILED (hr))
    {
        changes.clear();
    }

    return changes;
}
