#pragma once

#include "Pch.h"

#include "Config/StockMachineList.h"
#include "Core/MachineConfig.h"

class JsonValue;





////////////////////////////////////////////////////////////////////////////////
//
//  StockMachines
//
//  The models `--launch` copies. A temporary machine starts from the model's
//  embedded configuration, without the user's saved changes to that model.
//
////////////////////////////////////////////////////////////////////////////////

class StockMachines
{
public:
    //  The models to list, in order, with the experimental ones only when
    //  `showExperimental` is true.
    static std::span<const StockMachine>  GetAll        (bool showExperimental = false);
    static const StockMachine          &  GetDefault    ();

    // The model with this id, matched without regard to case, or null.
    // Experimental models are found too.
    static const StockMachine          *  Find          (std::string_view id);

    // The error for an id Find doesn't match, with the models GetAll lists.
    static std::wstring                   FormatUnknown (std::string_view id);

    static HRESULT                        LoadConfig    (HINSTANCE                      hInstance,
                                                         const StockMachine           & machine,
                                                         const std::vector<fs::path>  & romSearchPaths,
                                                         MachineConfig                & outConfig,
                                                         std::string                  & outError);

    //  The machine's configuration with the user's saved changes to it, read
    //  from `configPath` unless a newer build wrote it. `outDefaultJson` is
    //  the configuration without the changes. Pass MissingRomPolicy::Allow to
    //  inspect a machine whose ROMs aren't downloaded yet.
    static HRESULT                        LoadSavedConfig (HINSTANCE                      hInstance,
                                                           const std::wstring           & machineName,
                                                           const fs::path               & configPath,
                                                           const std::wstring           & assetBaseDir,
                                                           const std::vector<fs::path>  & romSearchPaths,
                                                           MachineConfig                & outConfig,
                                                           JsonValue                    & outDefaultJson,
                                                           std::string                  & outError,
                                                           MissingRomPolicy               missingRoms = MissingRomPolicy::Fail);
};
