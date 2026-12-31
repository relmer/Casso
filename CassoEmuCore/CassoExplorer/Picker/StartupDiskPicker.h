#pragma once

#include "Pch.h"

#include "AssetBootstrap.h"
#include "CassoExplorer/Picker/PickerRequest.h"

class IDiskFileIo;





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker
//
//  The picker in its startup form: opened before the emulator's window, for
//  the drive the machine being started boots from. It starts on the Casso node's list
//  and has the "Stock disks" and "Demo disks" nodes. A pick boots the
//  machine with the image. "Start without a disk", Cancel, Escape and the
//  close box boot it with the drive empty.
//
//  The stock disks are the DOS 3.3 and ProDOS masters, downloaded when one
//  is picked, and an 800K ProDOS disk built from ProDOS 2.4.3. The demo
//  disks are those in the Apple2\Demos folder that comes with Casso. Each
//  is listed when the drive accepts it. A machine that boots SOS is offered
//  the Apple /// System Utilities disk and no demo disks.
//
////////////////////////////////////////////////////////////////////////////////

class StartupDiskPicker
{
public:
    static constexpr const wchar_t *  kViewKey = L"Startup";

    static PickerRequest              MakeRequest          (const std::wstring & machineName, const ReceivingDrive & drive, const std::wstring & driveLabel,
                                                            std::vector<StockDiskRow> stockDisks, std::vector<StockDiskRow> demoDisks);
    static std::vector<StockDiskRow>  GetStockDisks        (const ReceivingDrive & drive, bool bootsSos = false);
    static std::vector<StockDiskRow>  GetDemoDisks         (IDiskFileIo & fileIo, const ReceivingDrive & drive);
    static bool                       FetchStockDisk       (const std::wstring & path, std::wstring & outError);

    //  The 140K masters offered: the Apple /// System Utilities disk on a
    //  machine that boots SOS, and the DOS 3.3 and ProDOS masters elsewhere.
    static std::vector<AssetBootstrap::StockBootDisk>  GetMasters (bool bootsSos);

    //  The Apple /// System Utilities and SOS driver disks, for a running
    //  Apple ///'s drive and a window for every drive.
    static std::vector<StockDiskRow>  GetSosDisks          ();

    //  The SiderWare disks, which only a window for every drive lists.
    static std::vector<StockDiskRow>  GetSiderWareDisks    ();

    //  Every stock and demo disk, for a window that isn't for one drive.
    static std::vector<StockDiskRow>  GetEveryStockDisk    ();
    static std::vector<StockDiskRow>  GetEveryDemoDisk     (IDiskFileIo & fileIo);

    //  Where the 800K stock disk is saved once it is built.
    static std::filesystem::path      GetStockDisk800KPath ();
    static bool                       MakeStockDisk800K    (std::wstring & outError);

    //  The image to boot, or empty to start without a disk.
    static std::wstring  GetPickedPath (const PickerOutcome & outcome);

    //  `outDiskPath` is GetPickedPath of what the picker ended with.
    static HRESULT  Run (HINSTANCE              instance,
                         HWND                   owner,
                         const std::wstring   & machineName,
                         const ReceivingDrive & drive,
                         const std::wstring   & driveLabel,
                         const std::string    & activeTheme,
                         bool                   bootsSos,
                         std::wstring         & outDiskPath);

private:
    static std::vector<StockDiskRow>  MakeFloppyRows (const std::vector<AssetBootstrap::StockBootDisk> & disks);
};
