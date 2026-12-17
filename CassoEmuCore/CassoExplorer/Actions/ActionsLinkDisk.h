#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/ActionsTypes.h"
#include "CassoExplorer/Model/LinkDiskChoices.h"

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
    //  Each image file is the disk of the size given, in the file type its
    //  path's extension indicates.
    ActionsTypes::Outcome  SaveLinkToDisk          (const std::string & link, int drive, std::function<void()> onNoDisk = {});
    ActionsTypes::Outcome  SaveLinkDiskImage       (const std::wstring & imagePath, LinkDiskChoices::Size size, const CassoLinkSettings & settings);
    ActionsTypes::Outcome  SaveLinkProDosDisk      (const std::wstring & usersDisk, const std::wstring & imagePath, LinkDiskChoices::Size size, const CassoLinkSettings & settings);
    ActionsTypes::Outcome  SaveLinkProDosToDisk    (const std::string & link, int drive, const std::wstring & usersDisk, std::function<void()> onNoDisk = {});
    //  With matchSize, the user's disk must be the size given.
    std::wstring           CheckLinkProDosTemplate (const std::wstring & usersDisk, LinkDiskChoices::Size size, bool matchSize);
    std::wstring           CheckLinkSosTemplate    (const std::wstring & usersDisk);
    ActionsTypes::Outcome  SaveLinkSosDisk         (const std::wstring & usersDisk, const std::wstring & imagePath, const CassoLinkSettings & settings);
    ActionsTypes::Outcome  SaveLinkSosToDisk       (const std::string & link, int drive, const std::wstring & usersDisk, std::function<void()> onNoDisk = {});

    //  The boot disk of the size, or the SOS disk made from usersDisk, in
    //  memory, in the file type fileName's extension indicates.
    ActionsTypes::Outcome  MakeLinkDiskImage       (LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, const CassoLinkSettings & settings, const std::wstring & usersDisk,
                                                    const std::wstring & fileName, std::vector<Byte> & outFile);

    //  A 140K disk in DOS 3.3 sector order, or a larger one in ProDOS block
    //  order, as the file type imagePath's extension indicates.
    //  ERROR_BAD_FORMAT for an extension that can't store the disk's size.
    static HRESULT  WrapLinkDisk (const std::vector<Byte> & disk, const std::wstring & imagePath, std::vector<Byte> & outFile);

private:
    ActionsTypes::Outcome  WriteLinkDiskFile  (const std::vector<Byte> & disk, const std::wstring & imagePath, const wchar_t * failure);
    CassoLinkSettings      FindLinkSettings   (const std::string & link) const;
    static std::wstring    CheckDiskSize      (const std::vector<Byte> & users, const std::string & source, LinkDiskChoices::Size size);
    ActionsTypes::Outcome  MakeLinkProDosDisk (const std::wstring & usersDisk, const CassoLinkSettings & settings, size_t blocks, std::vector<Byte> & outDisk);
    ActionsTypes::Outcome  MakeLinkSosDisk    (const std::wstring & usersDisk, const CassoLinkSettings & settings, std::vector<Byte> & outDisk);
    CassoExplorerBrowser & m_browser;
};
