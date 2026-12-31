#pragma once

#include "Pch.h"

#include "Core/JsonParser.h"
#include "Ui/Settings/IMachineSettingsSource.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeMachineSettingsSource
//
//  In-memory machine documents by id. A machine not in the list fails to
//  load, and every load is counted.
//
////////////////////////////////////////////////////////////////////////////////

class FakeMachineSettingsSource : public IMachineSettingsSource
{
public:
    std::map<std::string, std::string>  documents;
    std::map<std::string, int>          loads;

    HRESULT LoadMachineSettings (const std::string & machineId, JsonValue & outDefaultJson, JsonValue & outMergedJson) override
    {
        HRESULT         hr    = S_OK;
        JsonParseError  error;
        auto            found = documents.find (machineId);



        ++loads[machineId];

        BAIL_OUT_IF (found == documents.end(), HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

        hr = JsonParser::Parse (found->second, outDefaultJson, error);
        CHR (hr);

        outMergedJson = outDefaultJson;

    Error:
        return hr;
    }
};
