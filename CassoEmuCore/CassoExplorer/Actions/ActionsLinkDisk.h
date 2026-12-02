#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/ActionsTypes.h"

class CassoExplorerBrowser;
struct CassoLinkSettings;





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk
//
//  The CassoLink boot media: the boot disk, the ProDOS and SOS virtual drives
//  disks and the cassette bootstrap, saved as files on the PC or written to a
//  linked Apple's drive.
//
////////////////////////////////////////////////////////////////////////////////

class ActionsLinkDisk
{
public:
    explicit ActionsLinkDisk (CassoExplorerBrowser & browser);

    //  Each write to a drive calls onNoDisk, when set, for a drive with no disk.
    ActionsTypes::Outcome  SaveLinkToDisk          (const std::string & link, int drive, std::function<void()> onNoDisk = {});
    ActionsTypes::Outcome  SaveLinkDiskImage       (const std::wstring & imagePath, const CassoLinkSettings & settings);
    ActionsTypes::Outcome  SaveLinkProDosDisk      (const std::wstring & usersDisk, const std::wstring & imagePath, const CassoLinkSettings & settings);
    ActionsTypes::Outcome  SaveLinkProDosToDisk    (const std::string & link, int drive, const std::wstring & usersDisk, std::function<void()> onNoDisk = {});
    std::wstring           CheckLinkProDosTemplate (const std::wstring & usersDisk);
    std::wstring           CheckLinkSosTemplate    (const std::wstring & usersDisk);
    ActionsTypes::Outcome  SaveLinkSosDisk         (const std::wstring & usersDisk, const std::wstring & imagePath, const CassoLinkSettings & settings);
    ActionsTypes::Outcome  SaveLinkSosToDisk       (const std::string & link, int drive, const std::wstring & usersDisk, std::function<void()> onNoDisk = {});

private:
    CassoLinkSettings      FindLinkSettings   (const std::string & link) const;
    ActionsTypes::Outcome  MakeLinkProDosDisk (const std::wstring & usersDisk, const CassoLinkSettings & settings, size_t blocks, std::vector<Byte> & outDisk);
    ActionsTypes::Outcome  MakeLinkSosDisk    (const std::wstring & usersDisk, const CassoLinkSettings & settings, std::vector<Byte> & outDisk);
    CassoExplorerBrowser & m_browser;
};
