#include "Pch.h"

#include "Machines/Apple2/Common/StockBootDisks.h"

#include "Core/PathResolver.h"



//  The names live in the header, as public constants, because AssetBootstrap
//  builds its download table out of them. See StockBootDisks.h.





////////////////////////////////////////////////////////////////////////////////
//
//  StockBootDisks::GetFileName
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * StockBootDisks::GetFileName (Which disk)
{
    switch (disk)
    {
        case Which::Dos33Master:      return kpszDos33MasterFile;
        case Which::ProDosUsersDisk:  return kpszProDosUsersDiskFile;
        case Which::ProDos243Disk:    return kpszProDos243File;
        case Which::PascalBootDisk:   return kpszPascalBootDiskFile;
        case Which::CpamBootDisk:     return kpszCpamBootDiskFile;
        case Which::SoftCardBootDisk: return kpszSoftCardBootDiskFile;
        case Which::SosSystemDisk:    return kpszSosSystemDiskFile;
        case Which::SosDriverDisk:    return kpszSosDriverDiskFile;
        case Which::Apple2EmulationDisk: return kpszApple2EmulationFile;
        case Which::SiderWareInstaller: return kpszSiderWareInstallerFile;
        case Which::SiderWareDos33:     return kpszSiderWareDos33File;
        case Which::SiderWareProDos:    return kpszSiderWareProDosFile;
        case Which::SiderWareCpm:       return kpszSiderWareCpmFile;
        case Which::SiderWarePascal:    return kpszSiderWarePascalFile;
    }

    return L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockBootDisks::GetLabel
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * StockBootDisks::GetLabel (Which disk)
{
    switch (disk)
    {
        case Which::Dos33Master:      return L"DOS 3.3";
        case Which::ProDosUsersDisk:  return L"ProDOS";
        case Which::ProDos243Disk:    return L"ProDOS 2.4.3";
        case Which::PascalBootDisk:   return L"Apple Pascal";
        case Which::CpamBootDisk:     return L"CP/AM 5.1";
        case Which::SoftCardBootDisk: return L"CP/M 2.23";
        case Which::SosSystemDisk:    return L"SOS";
        case Which::SosDriverDisk:    return L"SOS drivers";
        case Which::Apple2EmulationDisk: return L"Apple II Emulation";
        case Which::SiderWareInstaller: return L"SiderWare installer";
        case Which::SiderWareDos33:     return L"SiderWare for DOS 3.3";
        case Which::SiderWareProDos:    return L"SiderWare for ProDOS";
        case Which::SiderWareCpm:       return L"SiderWare for CP/M";
        case Which::SiderWarePascal:    return L"SiderWare for Pascal";
    }

    return L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockBootDisks::GetDisplayName
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * StockBootDisks::GetDisplayName (Which disk)
{
    switch (disk)
    {
        case Which::Dos33Master:      return L"DOS 3.3 System Master";
        case Which::ProDosUsersDisk:  return L"ProDOS 1.0.1 User's Disk";
        case Which::ProDos243Disk:    return L"ProDOS 2.4.3";
        case Which::PascalBootDisk:   return L"Apple Pascal 1.3";
        case Which::CpamBootDisk:     return L"CP/AM 5.1";
        case Which::SoftCardBootDisk: return L"CP/M 2.23";
        case Which::SosSystemDisk:    return L"Apple /// System Utilities";
        case Which::SosDriverDisk:    return L"Apple /// SOS drivers";
        case Which::Apple2EmulationDisk: return L"Apple II Emulation";
        case Which::SiderWareInstaller: return L"SiderWare installation utilities";
        case Which::SiderWareDos33:     return L"SiderWare support utilities for DOS 3.3";
        case Which::SiderWareProDos:    return L"SiderWare support utilities for ProDOS";
        case Which::SiderWareCpm:       return L"SiderWare support utilities for CP/M";
        case Which::SiderWarePascal:    return L"SiderWare support utilities for Pascal";
    }

    return L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockBootDisks::GetCompatibility
//
//  Both ProDOS disks require 64K, which a ][ or ][+ has only with a language
//  card; on a 48K ][+ they stop with a message.
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * StockBootDisks::GetCompatibility (Which disk)
{
    switch (disk)
    {
        case Which::Dos33Master:      return L"Boots on every Apple II with a Disk II drive.";
        case Which::ProDosUsersDisk:  return L"Requires 64K: a //e or //c, or a ][ or ][+ with a language card.";
        case Which::ProDos243Disk:    return L"Boots on every Apple II with 64K, which a ][ or ][+ has with a language card.";
        case Which::PascalBootDisk:
        case Which::CpamBootDisk:
        case Which::SoftCardBootDisk:
        case Which::SosSystemDisk:    return L"";
        case Which::Apple2EmulationDisk: return L"Starts an Apple /// as an Apple ][ plus with Applesoft or Integer BASIC.";
        case Which::SosDriverDisk:    return L"Drivers for SOS on an Apple ///, including the ProFile driver a 10 MB drive requires. From the Washington Apple Pi library, disk III.SYS.02.";

        case Which::SiderWareInstaller:
        case Which::SiderWareDos33:
        case Which::SiderWareProDos:
        case Which::SiderWareCpm:
        case Which::SiderWarePascal:  return L"For a Sider hard drive.";
    }

    return L"";
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockBootDisks::GetSiderWareDisks
//
////////////////////////////////////////////////////////////////////////////////

std::vector<StockBootDisks::Which> StockBootDisks::GetSiderWareDisks()
{
    return { Which::SiderWareInstaller, Which::SiderWareDos33, Which::SiderWareProDos, Which::SiderWareCpm, Which::SiderWarePascal };
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockBootDisks::TryGetStockDisk
//
////////////////////////////////////////////////////////////////////////////////

bool StockBootDisks::TryGetStockDisk (const std::string & format, const std::string & source, Which & outDisk)
{
    bool  isCpm      = _stricmp (format.c_str(), "cpm") == 0 || _stricmp (format.c_str(), "cp/m") == 0;
    bool  isSoftCard = isCpm && _stricmp (source.c_str(), kpszSoftCardWord) == 0;



    if (!source.empty() && !isSoftCard)
    {
        return false;
    }

    if (isCpm)
    {
        outDisk = isSoftCard ? Which::SoftCardBootDisk : Which::CpamBootDisk;
    }
    else if (_stricmp (format.c_str(), "pascal") == 0)
    {
        outDisk = Which::PascalBootDisk;
    }
    else if (_stricmp (format.c_str(), "prodos") == 0 || _stricmp (format.c_str(), "prodos+sos") == 0)
    {
        outDisk = Which::ProDosUsersDisk;
    }
    else if (_stricmp (format.c_str(), "sos") == 0)
    {
        outDisk = Which::SosSystemDisk;
    }
    else if (format.empty() || _strnicmp (format.c_str(), "dos", strlen ("dos")) == 0)
    {
        outDisk = Which::Dos33Master;
    }
    else
    {
        return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockBootDisks::TryGetStockDisks
//
////////////////////////////////////////////////////////////////////////////////

bool StockBootDisks::TryGetStockDisks (const std::string & format, const std::string & source, std::vector<Which> & outDisks)
{
    Which  disk = Which::Dos33Master;



    outDisks.clear();

    if (!TryGetStockDisk (format, source, disk))
    {
        return false;
    }

    outDisks.push_back (disk);

    if (_stricmp (format.c_str(), "prodos+sos") == 0)
    {
        outDisks.push_back (Which::SosSystemDisk);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockBootDisks::CacheDirectory
//
//  <data folder>\Disks, which is where the downloader puts them.
//
//  It does NOT create the directory, which is the one behavioral difference
//  from the version this was lifted out of. Asking where a file would be is
//  not the same as arranging for it to exist, and every `disk create` without
//  --bootable would otherwise leave an empty folder behind as a side effect of
//  a question it did not ask.
//
////////////////////////////////////////////////////////////////////////////////

std::string StockBootDisks::CacheDirectory()
{
    std::filesystem::path  base = PathResolver::GetDataFolder();



    return (base / L"Disks").string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockBootDisks::GetPath
//
////////////////////////////////////////////////////////////////////////////////

std::string StockBootDisks::GetPath (Which disk)
{
    std::filesystem::path  directory = CacheDirectory();



    return (directory / GetFileName (disk)).string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StockBootDisks::IsCached
//
//  Whether the master has been downloaded yet.
//
//  A caller that gets false has to say so rather than carrying on: there is no
//  operating system to copy, and a disk built without one boots to nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool StockBootDisks::IsCached (Which disk)
{
    std::error_code  ec;



    return std::filesystem::exists (std::filesystem::path (GetPath (disk)), ec);
}
