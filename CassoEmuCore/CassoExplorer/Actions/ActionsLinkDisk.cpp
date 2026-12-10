#include "Pch.h"

#include "CassoExplorer/Actions/ActionsAppleDrive.h"
#include "CassoExplorer/Actions/ActionsCopy.h"
#include "CassoExplorer/Actions/ActionsLinkDisk.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoExplorer/Model/CassoLinkShimBuilder.h"
#include "CassoLink/CassoLinkProDosDisk.h"
#include "CassoLink/CassoLinkSosDisk.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkBlockDevices.h"
#include "CassoLink/Session/LinkImageSource.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Containers/DiskCopy42Container.h"
#include "Devices/Disk/Containers/TwoImgContainer.h"
#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/VolumeImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::ActionsLinkDisk
//
////////////////////////////////////////////////////////////////////////////////

ActionsLinkDisk::ActionsLinkDisk (CassoExplorerBrowser & browser)
    : m_browser (browser)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::SaveLinkToDisk
//
//  The link's boot disk, made in memory and written to the open Apple drive
//  over the link: its boot sector loads the shim at the link's speed. A
//  block device, such as a 3.5-inch drive, gets the block boot disk at the
//  device's size.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::SaveLinkToDisk (const std::string & link, int drive, std::function<void()> onNoDisk)
{
    ActionsTypes::Outcome               outcome;
    std::vector<Byte>                   disk;
    std::shared_ptr<ILinkImageSource>   image;
    LinkShimOptions                     options = CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), FindLinkSettings (link));
    std::vector<CassoLinkBlockDevice>   devices = m_browser.GetLinks()->GetBlockDevices (link);
    size_t                              index   = (size_t) (drive - CassoLinkBlockDevices::kFirstDrive);
    HRESULT                             hr      = S_OK;



    if (drive < CassoLinkBlockDevices::kFirstDrive)
    {
        hr = LinkProgram::BuildUniversalBootDisk (options, disk);
    }
    else if (index < devices.size())
    {
        hr = LinkProgram::BuildUniversalBlockBootDisk (options, devices[index].blocks, disk);
    }
    else
    {
        hr = HRESULT_FROM_WIN32 (ERROR_INVALID_DRIVE);
    }

    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink disk could not be made.");
        return outcome;
    }

    image = std::make_shared<MemoryImageSource> (std::format ("casso-link-{}.dsk", drive), std::move (disk));

    ActionsAppleDrive::SubmitWrite (*m_browser.GetLinks(), link, drive, [drive, image] (CassoLinkSession & session) { return session.WriteDisk (drive, image); }, outcome, std::move (onNoDisk));

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::SaveLinkDiskImage
//
//  The same boot disk as an image file on the PC, for an emulator or to
//  write to a disk some other way. A Wi-Fi modem link's disk dials this PC
//  before its first Ready. Disk35 makes the 800K 3.5-inch disk.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::SaveLinkDiskImage (const std::wstring & imagePath, LinkDiskChoices::Size size, const CassoLinkSettings & settings)
{
    ActionsTypes::Outcome  outcome;
    std::vector<Byte>      disk;
    LinkShimOptions        options = CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), settings);
    HRESULT                hr      = (size == LinkDiskChoices::Size::Disk35) ? LinkProgram::BuildUniversalBlockBootDisk (options, BlockBootBuilder::k800KBlocks, disk)
                                                                             : LinkProgram::BuildUniversalBootDisk (options, disk);



    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink disk could not be saved.");
        return outcome;
    }

    return WriteLinkDiskFile (disk, imagePath, L"The CassoLink disk could not be saved.");
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::MakeLinkDiskImage
//
//  The disk SaveLinkDiskImage or SaveLinkSosDisk saves, as the bytes of the
//  file, for a disk offered from memory.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::MakeLinkDiskImage (
    LinkDiskChoices::Kind        kind,
    LinkDiskChoices::Size        size,
    const CassoLinkSettings    & settings,
    const std::wstring         & usersDisk,
    const std::wstring         & fileName,
    std::vector<Byte>          & outFile)
{
    HRESULT                hr      = S_OK;
    ActionsTypes::Outcome  outcome;
    std::vector<Byte>      disk;
    LinkShimOptions        options = CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), settings);



    if (kind == LinkDiskChoices::Kind::Apple3Boot)
    {
        outcome = MakeLinkSosDisk (usersDisk, settings, disk);

        if (!outcome.Succeeded())
        {
            return outcome;
        }
    }
    else
    {
        hr = (size == LinkDiskChoices::Size::Disk35) ? LinkProgram::BuildUniversalBlockBootDisk (options, BlockBootBuilder::k800KBlocks, disk)
                                                     : LinkProgram::BuildUniversalBootDisk (options, disk);
    }

    if (SUCCEEDED (hr))
    {
        hr = WrapLinkDisk (disk, fileName, outFile);
    }

    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink disk could not be made.");
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::WriteLinkDiskFile
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::WriteLinkDiskFile (const std::vector<Byte> & disk, const std::wstring & imagePath, const wchar_t * failure)
{
    ActionsTypes::Outcome  outcome;
    std::vector<Byte>      file;
    HRESULT                hr      = WrapLinkDisk (disk, imagePath, file);



    if (SUCCEEDED (hr))
    {
        hr = m_browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (imagePath), file);
    }

    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, failure);
    }
    else
    {
        outcome.written++;
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::WrapLinkDisk
//
//  A 140K disk goes through the blank disk builder's containers, which take
//  DOS 3.3 sector order; a .2mg of it is in ProDOS block order. An 800K disk
//  is in block order, as a .po and a .hdv have it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ActionsLinkDisk::WrapLinkDisk (const std::vector<Byte> & disk, const std::wstring & imagePath, std::vector<Byte> & outFile)
{
    static constexpr size_t  k140KBytes = 280 * 512;
    std::wstring             extension  = std::filesystem::path (imagePath).extension().wstring();
    bool                     is140K     = disk.size() == k140KBytes;
    HRESULT                  hr         = S_OK;
    std::vector<Byte>        ordered;
    DiskCopy42Header         diskCopy;



    std::transform (extension.begin(), extension.end(), extension.begin(), [] (wchar_t c) { return (wchar_t) towlower (c); });

    outFile.clear();

    if (is140K && (extension == L".dsk" || extension == L".do"))
    {
        outFile = disk;
    }
    else if (is140K && extension == L".po")
    {
        hr = BlankDiskBuilder::WrapInContainer (DiskFormat::Po, 0, false, 0, disk, outFile);
    }
    else if (is140K && extension == L".woz")
    {
        hr = BlankDiskBuilder::WrapInContainer (DiskFormat::Woz, 0, false, 0, disk, outFile);
    }
    else if (is140K && (extension == L".nib" || extension == L".nb2"))
    {
        hr = BlankDiskBuilder::WrapInContainer (DiskFormat::Nib, extension == L".nb2" ? NibbleImageCodec::kNb2TrackSize : NibbleImageCodec::kNibTrackSize, false, 0, disk, outFile);
    }
    else if (is140K && extension == L".app")
    {
        hr = BlankDiskBuilder::WrapInContainer (DiskFormat::App, 0, false, 0, disk, outFile);
    }
    else if (is140K && extension == L".2mg")
    {
        hr = BlankDiskBuilder::WrapInContainer (DiskFormat::Po, 0, false, 0, disk, ordered);

        if (SUCCEEDED (hr))
        {
            TwoImgContainer::Build (TwoImgHeader(), ordered, outFile);
        }
    }
    else if (!is140K && (extension == L".po" || extension == L".hdv"))
    {
        outFile = disk;
    }
    else if (!is140K && extension == L".2mg")
    {
        TwoImgContainer::Build (TwoImgHeader(), disk, outFile);
    }
    else if (!is140K && extension == L".dc42" && DiskCopy42Container::TryMakeBlankHeader ((uint32_t) (disk.size() / 512), false, diskCopy))
    {
        diskCopy.name = "CassoLink";
        DiskCopy42Container::Build (diskCopy, disk, outFile);
    }
    else
    {
        hr = HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::SaveLinkProDosDisk
//
//  The CassoLink ProDOS disk, from the user's ProDOS disk at usersDisk, for
//  the link's connection, saved as an image file on the PC.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::SaveLinkProDosDisk (const std::wstring & usersDisk, const std::wstring & imagePath, LinkDiskChoices::Size size, const CassoLinkSettings & settings)
{
    std::vector<Byte>      disk;
    ActionsTypes::Outcome  outcome = MakeLinkProDosDisk (usersDisk, settings, LinkDiskChoices::GetBlocks (size), disk);



    if (!outcome.Succeeded())
    {
        return outcome;
    }

    return WriteLinkDiskFile (disk, imagePath, L"The CassoLink ProDOS disk could not be saved.");
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::CheckLinkProDosTemplate
//
//  Why a virtual drives disk can't be made from the user's ProDOS disk, or
//  nothing when it can. The disk is made in memory and dropped.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ActionsLinkDisk::CheckLinkProDosTemplate (const std::wstring & usersDisk, LinkDiskChoices::Size size, bool matchSize)
{
    std::string        source = TextEncoding::WideToNarrow (usersDisk);
    std::vector<Byte>  users;
    std::vector<Byte>  disk;
    std::wstring       error;
    HRESULT            hr     = m_browser.GetOperations().GetFileIo().ReadAllBytes (source, users);



    if (FAILED (hr))
    {
        error = L"This disk can't be read.";
    }
    else
    {
        hr = CassoLinkProDosDisk::Make (users, source, LinkShimOptions(), LinkDiskChoices::GetBlocks (size), disk);
    }

    if (error.empty() && (hr == HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND) || hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA)))
    {
        error = L"This disk must be a ProDOS disk with PRODOS and BASIC.SYSTEM.";
    }
    else if (error.empty() && FAILED (hr))
    {
        error = L"A virtual drives disk can't be made from this disk.";
    }

    if (error.empty() && matchSize)
    {
        error = CheckDiskSize (users, source, size);
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::CheckDiskSize
//
//  Why the user's disk doesn't match the disk size chosen, or nothing when
//  it does.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ActionsLinkDisk::CheckDiskSize (const std::vector<Byte> & users, const std::string & source, LinkDiskChoices::Size size)
{
    std::vector<Byte>   sectors;
    SectorDecodeReport  report;
    HRESULT             hr      = VolumeImage::Load (users, source, sectors, report);
    bool                is35    = size == LinkDiskChoices::Size::Disk35;



    if (SUCCEEDED (hr) && sectors.size() != LinkDiskChoices::GetBlocks (size) * 512)
    {
        return is35 ? L"This disk isn't 800K. Choose an 800K disk, or change the disk size."
                    : L"This disk isn't 140K. Choose a 140K disk, or change the disk size.";
    }

    return std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::MakeLinkProDosDisk
//
//  The CassoLink ProDOS disk's bytes, from the user's ProDOS disk, for the
//  link's connection.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::MakeLinkProDosDisk (const std::wstring & usersDisk, const CassoLinkSettings & settings, size_t blocks, std::vector<Byte> & outDisk)
{
    ActionsTypes::Outcome  outcome;
    std::string            source  = TextEncoding::WideToNarrow (usersDisk);
    std::vector<Byte>      users;
    HRESULT                hr      = m_browser.GetOperations().GetFileIo().ReadAllBytes (source, users);



    outDisk.clear();

    if (SUCCEEDED (hr))
    {
        hr = CassoLinkProDosDisk::Make (users, source, CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), settings), blocks, outDisk);
    }

    if (hr == HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND) || hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink ProDOS disk could not be made. The disk chosen must be a ProDOS disk with PRODOS and BASIC.SYSTEM.");
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_INVALID_NETNAME))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink ProDOS disk could not be made. For virtual drives over an Uthernet II, set the Apple's address in the connection's settings.");
    }
    else if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink ProDOS disk could not be made.");
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::SaveLinkProDosToDisk
//
//  The CassoLink ProDOS disk, made in memory for the link's connection, written
//  to the linked Apple's drive. A block device, such as a 3.5-inch drive,
//  gets the disk at the device's size.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::SaveLinkProDosToDisk (const std::string & link, int drive, const std::wstring & usersDisk, std::function<void()> onNoDisk)
{
    std::vector<Byte>                   disk;
    ActionsTypes::Outcome               outcome;
    std::shared_ptr<ILinkImageSource>   image;
    std::vector<CassoLinkBlockDevice>   devices = m_browser.GetLinks()->GetBlockDevices (link);
    size_t                              index   = (size_t) (drive - CassoLinkBlockDevices::kFirstDrive);
    size_t                              blocks  = CassoLinkProDosDisk::k140KBlocks;



    if (drive >= CassoLinkBlockDevices::kFirstDrive)
    {
        if (index >= devices.size())
        {
            ActionsCopy::AppendMessage (outcome, HRESULT_FROM_WIN32 (ERROR_INVALID_DRIVE), L"The CassoLink ProDOS disk could not be made.");
            return outcome;
        }

        blocks = devices[index].blocks;
    }

    outcome = MakeLinkProDosDisk (usersDisk, FindLinkSettings (link), blocks, disk);

    if (!outcome.Succeeded())
    {
        return outcome;
    }

    if (drive >= CassoLinkBlockDevices::kFirstDrive)
    {
        //  A block device takes its blocks in order, a 140K disk too.
        std::vector<Byte>  ordered;

        VolumeImage::SaveBlockPayload (disk, ordered);
        image = std::make_shared<MemoryImageSource> (std::format ("casso-link-prodos-{}.po", drive), std::move (ordered));
    }
    else
    {
        image = std::make_shared<MemoryImageSource> (std::format ("casso-link-prodos-{}.dsk", drive), std::move (disk));
    }

    ActionsAppleDrive::SubmitWrite (*m_browser.GetLinks(), link, drive, [drive, image] (CassoLinkSession & session) { return session.WriteDisk (drive, image); }, outcome, std::move (onNoDisk));

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::FindLinkSettings
//
//  The connection's settings by its name; the defaults when there's none.
//
////////////////////////////////////////////////////////////////////////////////

CassoLinkSettings ActionsLinkDisk::FindLinkSettings (const std::string & link) const
{
    CassoLinkSettings  found;



    for (const CassoLinkSettings & settings : m_browser.GetLinks()->GetLinks())
    {
        if (settings.name == link)
        {
            found = settings;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::CheckLinkSosTemplate
//
//  Why a CassoLink SOS disk can't be made from the user's SOS disk, or
//  nothing when it can. The disk is made in memory, at a speed the Apple
//  ///'s serial port runs, and dropped.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ActionsLinkDisk::CheckLinkSosTemplate (const std::wstring & usersDisk)
{
    static constexpr uint32_t  kSosBaud = 19200;
    std::string                source   = TextEncoding::WideToNarrow (usersDisk);
    std::vector<Byte>          users;
    std::vector<Byte>          disk;
    std::string                reason;
    std::wstring               error;
    HRESULT                    hr       = m_browser.GetOperations().GetFileIo().ReadAllBytes (source, users);



    if (FAILED (hr))
    {
        error = L"This disk can't be read.";
    }
    else
    {
        hr = CassoLinkSosDisk::Make (users, source, kSosBaud, disk, reason);
    }

    if (error.empty() && FAILED (hr) && !reason.empty())
    {
        error = std::format (L"This disk can't be used: {}.", TextEncoding::NarrowToWide (reason));
    }
    else if (error.empty() && (hr == HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND) || hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA)))
    {
        error = L"This disk must be a 140K SOS disk with SOS.KERNEL and SOS.DRIVER.";
    }
    else if (error.empty() && FAILED (hr))
    {
        error = L"A CassoLink SOS disk can't be made from this disk.";
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::MakeLinkSosDisk
//
//  The CassoLink SOS disk's bytes, from the user's SOS disk, for the link's
//  speed.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::MakeLinkSosDisk (const std::wstring & usersDisk, const CassoLinkSettings & settings, std::vector<Byte> & outDisk)
{
    ActionsTypes::Outcome  outcome;
    std::string            source  = TextEncoding::WideToNarrow (usersDisk);
    std::vector<Byte>      users;
    std::string            reason;
    HRESULT                hr      = m_browser.GetOperations().GetFileIo().ReadAllBytes (source, users);



    outDisk.clear();

    if (SUCCEEDED (hr))
    {
        hr = CassoLinkSosDisk::Make (users, source, settings.baud, outDisk, reason);
    }

    if (hr == HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink SOS disk could not be made. The Apple ///'s serial port runs at 115,200 baud or slower; choose a slower speed for this connection.");
    }
    else if (FAILED (hr) && !reason.empty())
    {
        ActionsCopy::AppendMessage (outcome, hr, std::format (L"The CassoLink SOS disk could not be made: {}. Apple's System Demo disk has SOS.KERNEL, and a SOS.DRIVER with .RS232.",
                                                              TextEncoding::NarrowToWide (reason)));
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND) || hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink SOS disk could not be made. The disk chosen must be a 140K SOS disk with SOS.KERNEL and SOS.DRIVER.");
    }
    else if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink SOS disk could not be made.");
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::SaveLinkSosDisk
//
//  The CassoLink SOS disk, from the user's SOS disk at usersDisk, for the
//  link's speed, saved as an image file on the PC.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::SaveLinkSosDisk (const std::wstring & usersDisk, const std::wstring & imagePath, const CassoLinkSettings & settings)
{
    std::vector<Byte>      disk;
    ActionsTypes::Outcome  outcome = MakeLinkSosDisk (usersDisk, settings, disk);



    if (!outcome.Succeeded())
    {
        return outcome;
    }

    return WriteLinkDiskFile (disk, imagePath, L"The CassoLink SOS disk could not be saved.");
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::SaveLinkSosToDisk
//
//  The CassoLink SOS disk, made in memory for the link's speed, written to
//  the linked Apple's drive, for an Apple /// to boot.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::SaveLinkSosToDisk (const std::string & link, int drive, const std::wstring & usersDisk, std::function<void()> onNoDisk)
{
    std::vector<Byte>                   disk;
    ActionsTypes::Outcome               outcome = MakeLinkSosDisk (usersDisk, FindLinkSettings (link), disk);
    std::shared_ptr<ILinkImageSource>   image;



    if (!outcome.Succeeded())
    {
        return outcome;
    }

    image = std::make_shared<MemoryImageSource> (std::format ("casso-link-sos-{}.dsk", drive), std::move (disk));

    ActionsAppleDrive::SubmitWrite (*m_browser.GetLinks(), link, drive, [drive, image] (CassoLinkSession & session) { return session.WriteDisk (drive, image); }, outcome, std::move (onNoDisk));

    return outcome;
}