#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  StockBootDisks
//
//  Where the operating-system masters live once they have been downloaded.
//
//  MAKING A DISK BOOTABLE MEANS COPYING AN OPERATING SYSTEM ONTO IT, so
//  something has to specify which file that is. The emulator downloads each of
//  the two when the user picks it in a disk picker or clicks Download in
//  Create new disk, and keeps them in a cache beside its other assets; this
//  is the half of that knowledge a tool needs in order to FIND one.
//
//  IT LIVES HERE BECAUSE BOTH EXECUTABLES NEED IT. All of it sat in
//  Casso.exe's AssetBootstrap, so the command line could not reach the cache
//  at all and `disk create --bootable` had to be told the path by hand. The
//  downloading stays there -- it starts from a click in a dialog, reports
//  failure through one, and needs a network stack, none of which belong in a
//  library -- and only the locating moved, which is the part with no platform
//  in it beyond a directory name.
//
//  NOTHING HERE CREATES ANYTHING. Asking where a file would be is not the same
//  as arranging for it to exist, and a locator that made a directory as a side
//  effect of being asked a question would leave empty folders behind every
//  time a disk was created without --bootable.
//
////////////////////////////////////////////////////////////////////////////////

class StockBootDisks
{
public:
    //  The disks a bootable disk can be built out of with no image supplied.
    enum class Which
    {
        Dos33Master,
        ProDosUsersDisk,
        ProDos243Disk,
        PascalBootDisk,
        CpamBootDisk,
        SoftCardBootDisk,
        SosSystemDisk,

        //  SOS driver files for the Apple ///, from Washington Apple Pi's
        //  library. A download beside the masters, not a system to copy.
        SosDriverDisk,

        //  Apple's Apple II Emulation disk for the Apple ///. It has the
        //  Apple II ROM that an Apple /// in Apple II emulation runs.
        Apple2EmulationDisk,

        //  The Sider's SiderWare disks. Not systems to copy: they are offered as
        //  downloads beside the masters.
        SiderWareInstaller,
        SiderWareDos33,
        SiderWareProDos,
        SiderWareCpm,
        SiderWarePascal,
    };

    //  The names the two masters are cached under, and the ONE place either
    //  is spelled.
    //
    //  They are the DOWNLOADED names rather than the names on the servers they
    //  come from: the emulator renames each one as it saves it, so this is
    //  what is actually on disk.
    //
    //  PUBLIC, AND constexpr, so the downloader can build its own table from
    //  them. AssetBootstrap held a second copy for a while; the two agreed by
    //  hand, and a rename in one would have left the command line looking for
    //  a file the emulator no longer writes -- with nothing to catch it,
    //  because each half was internally consistent.
    static constexpr const wchar_t *  kpszDos33MasterFile     = L"DOS 3.3 System Master.dsk";
    static constexpr const wchar_t *  kpszProDosUsersDiskFile = L"ProDOS Users Disk.dsk";
    static constexpr const wchar_t *  kpszProDos243File       = L"ProDOS 2.4.3.po";
    static constexpr const wchar_t *  kpszPascalBootDiskFile  = L"Apple Pascal Boot Disk.dsk";
    static constexpr const wchar_t *  kpszCpamBootDiskFile    = L"CPAM 5.1 Boot Disk.dsk";
    static constexpr const wchar_t *  kpszSoftCardBootDiskFile = L"CPM 2.23 SoftCard Boot Disk.dsk";
    static constexpr const wchar_t *  kpszSosSystemDiskFile    = L"Apple III System Utilities.dsk";
    static constexpr const wchar_t *  kpszSosDriverDiskFile    = L"Apple III SOS Drivers.dsk";
    static constexpr const wchar_t *  kpszApple2EmulationFile  = L"Apple III Apple II Emulation.dsk";
    static constexpr const wchar_t *  kpszSiderWareInstallerFile = L"SIDERWARE_INSTALLATION_UTILS.dsk";
    static constexpr const wchar_t *  kpszSiderWareDos33File     = L"SIDERWARE_SUPPORT_UTILS_FOR_DOS3.3.dsk";
    static constexpr const wchar_t *  kpszSiderWareProDosFile    = L"SIDERWARE_SUPPORT_UTILS_FOR_PRODOS.dsk";
    static constexpr const wchar_t *  kpszSiderWareCpmFile       = L"SIDERWARE_SUPPORT_UTILS_FOR_CPM.dsk";
    static constexpr const wchar_t *  kpszSiderWarePascalFile    = L"SIDERWARE_SUPPORT_UTILS_FOR_PASCAL.dsk";

    //  The word that selects CP/M for a Microsoft SoftCard over the default,
    //  CP/AM for Applied Engineering's card, in place of an image's path.
    static constexpr const char *     kpszSoftCardWord        = "softcard";

    //  The stock disk for a `--format` word and the value of `--bootable`, or
    //  false when the value is an image's path or the format has no system.
    static bool  TryGetStockDisk (const std::string & format, const std::string & source, Which & outDisk);

    //  Every stock disk for a format and source: two for "prodos+sos",
    //  which starts an Apple II and an Apple ///, and none for an image's path.
    static bool  TryGetStockDisks (const std::string & format, const std::string & source, std::vector<Which> & outDisks);

    //  The SiderWare disks, the installer first.
    static std::vector<Which>  GetSiderWareDisks ();

    //  What a message or prompt calls it.
    static const wchar_t *  GetLabel (Which disk);

    //  What a disk picker lists it as, with its version, and the Apple II
    //  models it boots on, for the row's tooltip.
    static const wchar_t *  GetDisplayName   (Which disk);
    static const wchar_t *  GetCompatibility (Which disk);

    //  Where that master sits in the cache, whether or not it is there yet.
    //
    //  NARROW, because that is what IDiskFileIo takes and what the command
    //  line hands it. std::filesystem::path converts both ways with the same
    //  encoding, so this is the exact inverse of the widening the file layer
    //  does on the way back in.
    static std::string  GetPath (Which disk);

    //  Whether it has actually been downloaded. A caller that gets false has
    //  to say so rather than proceeding: there is no operating system to copy.
    static bool  IsCached (Which disk);

    //  The directory the two of them share. Public because the message a
    //  caller gives when one is missing is more useful for naming it.
    static std::string  CacheDirectory();

    //  What the file is called, so a diagnostic can name the one that is
    //  missing rather than describing it.
    static const wchar_t *  GetFileName (Which disk);
};
