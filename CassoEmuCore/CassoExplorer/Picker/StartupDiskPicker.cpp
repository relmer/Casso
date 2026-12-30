#include "Pch.h"

#include "AssetBootstrap.h"
#include "CassoExplorer/Model/CassoExplorerPrefs.h"
#include "CassoExplorer/Picker/ExplorerPickerHost.h"
#include "CassoExplorer/Picker/StartupDiskPicker.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/ImageClassifier.h"
#include "Machines/Apple2/Common/StockDisk800K.h"
#include "Seams/Win32DiskFileIo.h"
#include "Config/Win32FileSystem.h"





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::MakeRequest
//
////////////////////////////////////////////////////////////////////////////////

PickerRequest StartupDiskPicker::MakeRequest (const std::wstring & machineName, const ReceivingDrive & drive, const std::wstring & driveLabel,
                                              std::vector<StockDiskRow> stockDisks, std::vector<StockDiskRow> demoDisks)
{
    PickerRequest  request;



    request.form           = PickerForm::ModalOpen;
    request.title          = driveLabel.empty() ? std::format (L"Choose a boot disk: {}", machineName) : std::format (L"Choose a boot disk: {}, {}", machineName, driveLabel);
    request.receivingDrive = drive;
    request.driveLabel     = driveLabel;
    request.viewKey        = kViewKey;
    request.filters        = { { L"Disk images", ImageClassifier::GetDiskMask() }, { L"All files", L"*.*" } };
    request.stockDisks     = std::move (stockDisks);
    request.demoDisks      = std::move (demoDisks);
    request.onFetchStock   = &StartupDiskPicker::FetchStockDisk;
    request.confirmLabel   = L"Start";
    request.skipLabel      = L"Start without a disk";

    return request;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::GetStockDisks
//
//  The DOS 3.3 and ProDOS masters, which are 140K 5.25-inch disks, and the
//  800K ProDOS disk built from ProDOS 2.4.3. On the Apple ///, which boots
//  SOS, the Apple /// System Utilities disk instead.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<StockDiskRow> StartupDiskPicker::GetStockDisks (const ReceivingDrive & drive, bool bootsSos)
{
    std::vector<StockDiskRow>  rows;
    ImageClass                 master;
    ImageClass                 disk800K;
    std::error_code            ec;



    master.status         = ImageStatus::Classified;
    master.formFactor     = ImageFormFactor::Floppy525;
    master.layout         = ImageLayout::Sector;
    master.formattedBytes = StockDisksListing::kDiskBytes;
    master.blockCount     = StockDisksListing::kDiskBlocks;

    disk800K.status         = ImageStatus::Classified;
    disk800K.formFactor     = ImageFormFactor::Floppy35;
    disk800K.layout         = ImageLayout::Raw;
    disk800K.formattedBytes = StockDisk800K::kBytes;
    disk800K.blockCount     = StockDisk800K::kBlocks;

    if (DriveImageRule::Accepts (drive, master))
    {
        for (AssetBootstrap::StockBootDisk disk : GetMasters (bootsSos))
        {
            std::filesystem::path  path = AssetBootstrap::GetStockBootDiskPath (disk);

            rows.push_back (StockDiskRow { StockBootDisks::GetDisplayName (disk), path.wstring(), AssetBootstrap::IsStockBootDiskCached (disk), StockBootDisks::GetCompatibility (disk), master });
        }
    }

    if (!bootsSos && DriveImageRule::Accepts (drive, disk800K))
    {
        std::filesystem::path  path = GetStockDisk800KPath();

        rows.push_back (StockDiskRow { StockDisk800K::kpszDisplayName, path.wstring(), std::filesystem::exists (path, ec), StockDisk800K::kpszCompatibility, disk800K });
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::GetMasters
//
////////////////////////////////////////////////////////////////////////////////

std::vector<AssetBootstrap::StockBootDisk> StartupDiskPicker::GetMasters (bool bootsSos)
{
    if (bootsSos)
    {
        return { AssetBootstrap::StockBootDisk::SosSystemDisk };
    }

    return { AssetBootstrap::StockBootDisk::Dos33Master, AssetBootstrap::StockBootDisk::ProDosUsersDisk, AssetBootstrap::StockBootDisk::ProDos243Disk };
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::GetStockDisk800KPath
//
//  Beside the downloaded stock disks.
//
////////////////////////////////////////////////////////////////////////////////

std::filesystem::path StartupDiskPicker::GetStockDisk800KPath()
{
    return AssetBootstrap::GetStockBootDiskPath (AssetBootstrap::StockBootDisk::ProDos243Disk).parent_path() / StockDisk800K::kpszFileName;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::GetDemoDisks
//
//  Each disk is classified from its file.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<StockDiskRow> StartupDiskPicker::GetDemoDisks (IDiskFileIo & fileIo, const ReceivingDrive & drive)
{
    std::vector<StockDiskRow>    rows;
    std::vector<DiskMru::Entry>  bundled;



    AssetBootstrap::AppendBundledDemoDisks (bundled, [] (const std::wstring & path) { return ImageClassifier::IsImageExtension (std::filesystem::path (path).extension().wstring()); });

    for (const DiskMru::Entry & entry : bundled)
    {
        ImageClass  image = ImageClassifier::Classify (fileIo, TextEncoding::WideToUtf8 (entry.path.wstring()));

        if (DriveImageRule::Accepts (drive, image))
        {
            rows.push_back (StockDiskRow { entry.path.stem().wstring(), entry.path.wstring(), true, std::wstring(), image });
        }
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::GetEveryStockDisk
//
//  The 5.25-inch drive's disks, then the 3.5-inch drive's, then the Apple
//  ///'s, then SiderWare.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<StockDiskRow> StartupDiskPicker::GetEveryStockDisk()
{
    std::vector<StockDiskRow>  rows = GetStockDisks (ReceivingDrive { ReceivingDriveKind::Floppy525, 0 });



    for (StockDiskRow & row : GetStockDisks (ReceivingDrive { ReceivingDriveKind::Apple35, 0 }))
    {
        rows.push_back (std::move (row));
    }

    for (StockDiskRow & row : GetSosDisks())
    {
        rows.push_back (std::move (row));
    }

    for (StockDiskRow & row : GetSiderWareDisks())
    {
        rows.push_back (std::move (row));
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::GetSosDisks
//
////////////////////////////////////////////////////////////////////////////////

std::vector<StockDiskRow> StartupDiskPicker::GetSosDisks()
{
    return MakeFloppyRows ({ AssetBootstrap::StockBootDisk::SosSystemDisk, AssetBootstrap::StockBootDisk::SosDriverDisk, AssetBootstrap::StockBootDisk::Apple2EmulationDisk });
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::GetSiderWareDisks
//
//  The Sider's installer and support disks.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<StockDiskRow> StartupDiskPicker::GetSiderWareDisks()
{
    return MakeFloppyRows (StockBootDisks::GetSiderWareDisks());
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::MakeFloppyRows
//
//  Rows for 140K 5.25-inch stock disks.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<StockDiskRow> StartupDiskPicker::MakeFloppyRows (const std::vector<AssetBootstrap::StockBootDisk> & disks)
{
    std::vector<StockDiskRow>  rows;
    ImageClass                 disk;



    disk.status         = ImageStatus::Classified;
    disk.formFactor     = ImageFormFactor::Floppy525;
    disk.layout         = ImageLayout::Sector;
    disk.formattedBytes = StockDisksListing::kDiskBytes;
    disk.blockCount     = StockDisksListing::kDiskBlocks;

    for (AssetBootstrap::StockBootDisk which : disks)
    {
        rows.push_back (StockDiskRow { StockBootDisks::GetDisplayName (which), AssetBootstrap::GetStockBootDiskPath (which).wstring(),
                                       AssetBootstrap::IsStockBootDiskCached (which), StockBootDisks::GetCompatibility (which), disk });
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::GetEveryDemoDisk
//
////////////////////////////////////////////////////////////////////////////////

std::vector<StockDiskRow> StartupDiskPicker::GetEveryDemoDisk (IDiskFileIo & fileIo)
{
    std::vector<StockDiskRow>    rows;
    std::vector<DiskMru::Entry>  bundled;



    AssetBootstrap::AppendBundledDemoDisks (bundled, [] (const std::wstring & path) { return ImageClassifier::IsImageExtension (std::filesystem::path (path).extension().wstring()); });

    for (const DiskMru::Entry & entry : bundled)
    {
        rows.push_back (StockDiskRow { entry.path.stem().wstring(), entry.path.wstring(), true, std::wstring(), ImageClassifier::Classify (fileIo, TextEncoding::WideToUtf8 (entry.path.wstring())) });
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::FetchStockDisk
//
////////////////////////////////////////////////////////////////////////////////

bool StartupDiskPicker::FetchStockDisk (const std::wstring & path, std::wstring & outError)
{
    HRESULT                                     hr        = E_INVALIDARG;
    std::wstring                                fetched;
    std::string                                 error;
    std::vector<AssetBootstrap::StockBootDisk>  fetchable = StockBootDisks::GetSiderWareDisks();



    outError.clear();
    fetchable.insert (fetchable.begin(), { AssetBootstrap::StockBootDisk::Dos33Master, AssetBootstrap::StockBootDisk::ProDosUsersDisk, AssetBootstrap::StockBootDisk::ProDos243Disk,
                                         AssetBootstrap::StockBootDisk::SosSystemDisk, AssetBootstrap::StockBootDisk::SosDriverDisk,
                                         AssetBootstrap::StockBootDisk::Apple2EmulationDisk });

    if (_wcsicmp (GetStockDisk800KPath().c_str(), path.c_str()) == 0)
    {
        return MakeStockDisk800K (outError);
    }

    for (AssetBootstrap::StockBootDisk disk : fetchable)
    {
        if (_wcsicmp (AssetBootstrap::GetStockBootDiskPath (disk).c_str(), path.c_str()) == 0)
        {
            hr = AssetBootstrap::EnsureStockBootDisk (disk, fetched, error);
        }
    }

    if (FAILED (hr))
    {
        outError = TextEncoding::Utf8ToWide (error);
    }

    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::MakeStockDisk800K
//
//  Downloads ProDOS 2.4.3 when it is not on the disk yet, then builds the
//  800K disk from it.
//
////////////////////////////////////////////////////////////////////////////////

bool StartupDiskPicker::MakeStockDisk800K (std::wstring & outError)
{
    HRESULT          hr      = S_OK;
    Win32DiskFileIo  fileIo;
    std::wstring     fetched;
    std::string      error;
    vector<Byte>     source;
    vector<Byte>     volume;



    outError.clear();

    hr = AssetBootstrap::EnsureStockBootDisk (AssetBootstrap::StockBootDisk::ProDos243Disk, fetched, error);
    CHRF (hr, outError = TextEncoding::Utf8ToWide (error));

    hr = fileIo.ReadAllBytes (TextEncoding::WideToUtf8 (fetched), source);
    CHRF (hr, outError = L"ProDOS 2.4.3 can't be read.");

    hr = StockDisk800K::Build (source, volume);
    CHRF (hr, outError = L"The 800K disk can't be built from ProDOS 2.4.3.");

    hr = fileIo.WriteAllBytes (TextEncoding::WideToUtf8 (GetStockDisk800KPath().wstring()), volume);
    CHRF (hr, outError = L"The 800K disk can't be saved.");

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::GetPickedPath
//
//  Escape, Cancel and the close box confirm nothing, which starts the
//  machine without a disk.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring StartupDiskPicker::GetPickedPath (const PickerOutcome & outcome)
{
    return outcome.isConfirmed ? outcome.path : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartupDiskPicker::Run
//
//  OLE is initialized for the picker's drag and drop and its shell icons,
//  since the emulator's window, which does that, is not made yet.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT StartupDiskPicker::Run (HINSTANCE instance, HWND owner, const std::wstring & machineName, const ReceivingDrive & drive, const std::wstring & driveLabel,
                                const std::string & activeTheme, bool bootsSos, std::wstring & outDiskPath)
{
    HRESULT             hr       = S_OK;
    HRESULT             hrOle    = OleInitialize (nullptr);
    Win32FileSystem     fs;
    Win32DiskFileIo     fileIo;
    ExplorerPickerHost  host (fs, fileIo, AssetBootstrap::GetAssetBaseDirectory().wstring(), ExplorerPickerHost::Services { .listsStockDisks = true });



    outDiskPath.clear();

    host.Prepare (MakeRequest (machineName, drive, driveLabel, {}, {}), CassoExplorerPrefs::MapCassoTheme (activeTheme), owner, false);

    hr = host.RunModal (instance);
    CHR (hr);

    outDiskPath = GetPickedPath (host.GetOutcome());

Error:
    if (SUCCEEDED (hrOle))
    {
        OleUninitialize();
    }

    return hr;
}
