#include "Pch.h"

#include "Config/StockMachines.h"
#include "Core/MachineConfig.h"
#include "Core/MachineConfigSource.h"
#include "Core/TextEncoding.h"
#include "Config/UserConfigStore.h"
#include "Config/Win32FileSystem.h"
#include "Core/JsonParser.h"
#include "Core/JsonValue.h"
#include "Core/JsonWriter.h"





static constexpr size_t  s_kDefaultIndex = 3;





////////////////////////////////////////////////////////////////////////////////
//
//  StockMachines::GetAll
//
////////////////////////////////////////////////////////////////////////////////

std::span<const StockMachine> StockMachines::GetAll (bool showExperimental)
{
    std::span<const StockMachine>  all    = kStockMachines;
    size_t                         listed = all.size();



    while (!showExperimental && listed > 0 && all[listed - 1].isExperimental)
    {
        listed--;
    }

    return all.first (listed);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockMachines::GetDefault
//
////////////////////////////////////////////////////////////////////////////////

const StockMachine & StockMachines::GetDefault()
{
    return kStockMachines[s_kDefaultIndex];
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockMachines::Find
//
////////////////////////////////////////////////////////////////////////////////

const StockMachine * StockMachines::Find (std::string_view id)
{
    const StockMachine  * found = nullptr;



    for (const StockMachine & machine : kStockMachines)
    {
        if (id.size() == strlen (machine.id) && _strnicmp (id.data(), machine.id, id.size()) == 0)
        {
            found = &machine;
            break;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockMachines::FormatUnknown
//
//  "Unknown machine 'Foo'. Expected Apple2, Apple2Plus, ... or Apple2cPlus."
//
////////////////////////////////////////////////////////////////////////////////

std::wstring StockMachines::FormatUnknown (std::string_view id)
{
    std::wstring                   text     = std::format (L"Unknown machine '{}'. Expected ", TextEncoding::NarrowToWide (std::string (id)));
    std::span<const StockMachine>  machines = GetAll();
    size_t                         count    = machines.size();



    for (size_t i = 0; i < count; i++)
    {
        if (i > 0)
        {
            text += (i + 1 == count) ? L" or " : L", ";
        }

        text += TextEncoding::NarrowToWide (machines[i].id);
    }

    text += L".";
    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockMachines::LoadConfig
//
//  Parses the model's embedded configuration. The user's saved changes to the
//  model and the copy in the Machines folder aren't read.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT StockMachines::LoadConfig (
    HINSTANCE                      hInstance,
    const StockMachine           & machine,
    const std::vector<fs::path>  & romSearchPaths,
    MachineConfig                & outConfig,
    std::string                  & outError)
{
    HRESULT      hr       = S_OK;
    std::string  jsonText;



    hr = MachineConfigSource::GetEmbeddedText (hInstance, TextEncoding::NarrowToWide (machine.id), jsonText);
    CHR (hr);

    hr = MachineConfigLoader::Load (jsonText, machine.id, romSearchPaths, outConfig, outError);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockMachines::LoadSavedConfig
//
//  The user's changes, such as a slot disabled in Machine configuration, are
//  merged over the configuration before it's built. When the merge fails,
//  the configuration is built without them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT StockMachines::LoadSavedConfig (
    HINSTANCE                      hInstance,
    const std::wstring           & machineName,
    const fs::path               & configPath,
    const std::wstring           & assetBaseDir,
    const std::vector<fs::path>  & romSearchPaths,
    MachineConfig                & outConfig,
    JsonValue                    & outDefaultJson,
    std::string                  & outError,
    MissingRomPolicy               missingRoms)
{
    HRESULT          hr        = S_OK;
    HRESULT          hrParse   = S_OK;
    HRESULT          hrMerge   = E_FAIL;
    std::string      jsonText;
    std::string      machineId = TextEncoding::WideToNarrow (machineName);
    JsonValue        mergedJson;
    JsonParseError   parseErr;
    Win32FileSystem  fileSystem;
    UserConfigStore  store (assetBaseDir);



    hr = MachineConfigSource::ReadConfigText (hInstance, machineName, configPath, jsonText);
    CHRF (hr, outError = "Cannot open machine config:\n" + TextEncoding::WideToNarrow (configPath.wstring()));

    hrParse = JsonParser::Parse (jsonText, outDefaultJson, parseErr);

    if (SUCCEEDED (hrParse))
    {
        hrMerge = store.Load (machineId, outDefaultJson, fileSystem, mergedJson);
    }

    if (SUCCEEDED (hrMerge) && mergedJson.GetType() == JsonType::Object)
    {
        jsonText = JsonWriter::Write (mergedJson);
    }

    hr = MachineConfigLoader::Load (jsonText, machineId, romSearchPaths, PathResolver::FindFile, outConfig, outError, missingRoms);
    CHRF (hr, outError = "Failed to load machine config:\n" + outError);

Error:
    return hr;
}
