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
#include "Machines/Apple2/Common/BlockBootBuilder.h"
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
//  before its first Ready. A .po image is the 800K 3.5-inch disk.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::SaveLinkDiskImage (const std::wstring & imagePath, const CassoLinkSettings & settings)
{
    ActionsTypes::Outcome  outcome;
    std::vector<Byte>      disk;
    LinkShimOptions        options = CassoLinkShimBuilder::MakeShimOptions (CassoLinkShimBuilder::GetPcName(), settings);
    bool                   block   = _wcsicmp (std::filesystem::path (imagePath).extension().c_str(), L".po") == 0;
    HRESULT                hr      = block ? LinkProgram::BuildUniversalBlockBootDisk (options, BlockBootBuilder::k800KBlocks, disk)
                                           : LinkProgram::BuildUniversalBootDisk (options, disk);



    if (SUCCEEDED (hr))
    {
        hr = m_browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (imagePath), disk);
    }

    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink disk could not be saved.");
    }
    else
    {
        outcome.written++;
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::SaveLinkProDosDisk
//
//  The CassoLink ProDOS disk, from the user's ProDOS disk at usersDisk, for
//  the link's speed, saved as an image file on the PC. A .po image is the
//  800K 3.5-inch disk.
//
////////////////////////////////////////////////////////////////////////////////

ActionsTypes::Outcome ActionsLinkDisk::SaveLinkProDosDisk (const std::wstring & usersDisk, const std::wstring & imagePath, const CassoLinkSettings & settings)
{
    std::vector<Byte>      disk;
    bool                   block   = _wcsicmp (std::filesystem::path (imagePath).extension().c_str(), L".po") == 0;
    ActionsTypes::Outcome  outcome = MakeLinkProDosDisk (usersDisk, settings, block ? BlockBootBuilder::k800KBlocks : CassoLinkProDosDisk::k140KBlocks, disk);
    HRESULT                hr      = S_OK;



    if (!outcome.Succeeded())
    {
        return outcome;
    }

    hr = m_browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (imagePath), disk);

    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink ProDOS disk could not be saved.");
    }
    else
    {
        outcome.written++;
    }

    return outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::CheckLinkProDosTemplate
//
//  Why a virtual drives disk can't be made from the user's ProDOS disk, or
//  nothing when it can. The disk is made in memory and dropped.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ActionsLinkDisk::CheckLinkProDosTemplate (const std::wstring & usersDisk)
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
        hr = CassoLinkProDosDisk::Make (users, source, CassoLinkSettings().baud, CassoLinkProDosDisk::k140KBlocks, disk);
    }

    if (error.empty() && (hr == HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND) || hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA)))
    {
        error = L"This disk must be a ProDOS disk with PRODOS and BASIC.SYSTEM.";
    }
    else if (error.empty() && FAILED (hr))
    {
        error = L"A virtual drives disk can't be made from this disk.";
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsLinkDisk::MakeLinkProDosDisk
//
//  The CassoLink ProDOS disk's bytes, from the user's ProDOS disk, for the
//  link's speed.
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
        hr = CassoLinkProDosDisk::Make (users, source, settings.baud, blocks, outDisk);
    }

    if (hr == HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND) || hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink ProDOS disk could not be made. The disk chosen must be a ProDOS disk with PRODOS and BASIC.SYSTEM.");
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
//  The CassoLink ProDOS disk, made in memory for the link's speed, written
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
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink SOS disk could not be made. The Apple ///'s serial port runs at 19,200 baud or slower; choose a slower speed for this connection.");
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
    HRESULT                hr      = S_OK;



    if (!outcome.Succeeded())
    {
        return outcome;
    }

    hr = m_browser.GetOperations().GetFileIo().WriteAllBytes (TextEncoding::WideToNarrow (imagePath), disk);

    if (FAILED (hr))
    {
        ActionsCopy::AppendMessage (outcome, hr, L"The CassoLink SOS disk could not be saved.");
    }
    else
    {
        outcome.written++;
    }

    return outcome;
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