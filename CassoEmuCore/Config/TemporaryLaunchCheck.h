#pragma once

#include "Pch.h"

struct MachineConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryLaunchRequest
//
//  machine is a stock machine ID, or empty for the last one selected. disk2 is
//  empty for no image in drive 2.
//
////////////////////////////////////////////////////////////////////////////////

struct TemporaryLaunchRequest
{
    std::string  machine;
    std::string  disk1;
    std::string  disk2;
};





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryLaunchCheck
//
//  Why Casso can't start a temporary machine, found before it is started. Casso
//  reports the same problems in message boxes and download dialogs, which a
//  client with no user at the screen can't close.
//
////////////////////////////////////////////////////////////////////////////////

class TemporaryLaunchCheck
{
public:
    //  Empty when the machine can start. `cassoExe` is the Casso.exe to be
    //  started: its folder is searched for ROMs as it searches it, and its
    //  resources have the machine configurations. The empty string is returned
    //  too when it can't be loaded, since starting it reports that.
    static std::string  FindProblem       (const std::filesystem::path & cassoExe, const TemporaryLaunchRequest & request);

    //  "The Apple //e is missing these ROMs: a.rom, b.rom." and how to get
    //  them; empty for no ROMs.
    static std::string  FormatMissingRoms (std::wstring_view machineLabel, const std::vector<std::string> & roms);

    //  The ROMs the drive with this image, and its card, don't have.
    static std::vector<std::string>  ListMissingDriveRoms (const MachineConfig & config, const std::string & imagePath);

private:
    static HRESULT  FindInModule (HINSTANCE module, const std::filesystem::path & cassoExe, const TemporaryLaunchRequest & request, std::string & outProblem);
};
