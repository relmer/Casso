#include "Pch.h"

#include "CassoLink/CassoLinkProDosDisk.h"
#include "CassoLink/LinkProgram.h"
#include "ApplesoftTokenizer.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkProDosDisk::Make
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoLinkProDosDisk::Make (const std::vector<Byte> & usersDisk,
                                   const std::string       & usersPath,
                                   DWORD                     baud,
                                   size_t                    blocks,
                                   std::vector<Byte>       & outImage)
{
    HRESULT                hr      = S_OK;
    std::vector<Byte>      sectors;
    std::vector<Byte>      image;
    std::vector<Byte>      installer;
    std::vector<Byte>      startup;
    std::string            errors;
    SectorDecodeReport     report;
    ApplesoftListingError  listingError;
    Byte                   control = 0;
    bool                   known   = LinkProgram::GetSpeedControl (baud, control);
    bool                   sized   = false;



    outImage.clear();
    CBREx (known, E_INVALIDARG);

    hr = VolumeImage::Load (usersDisk, usersPath, sectors, report);
    CHR (hr);

    sized = ProDosSkeleton::IsValidVolumeSize (sectors.size());
    CBREx (sized, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    image.assign (blocks == k140KBlocks ? (size_t) NibbleFormat::kImageByteSize : blocks * (size_t) ProDosSkeleton::kBlockByteSize, 0);

    hr = ProDosSkeleton::Write (image, kVolumeName);
    CHR (hr);

    hr = ProDosSkeleton::InstallBoot (image, sectors);
    CHR (hr);

    hr = LinkProgram::BuildVirtualDrive (control, installer, errors);
    CHR (hr);

    hr = ProDosFileWriter::WriteFile (image, kInstallerName, kBinaryType, LinkProgram::kInstallerAddress, installer);
    CHR (hr);

    hr = ApplesoftTokenizer::Tokenize (std::format ("10 PRINT CHR$(4);\"BRUN {}\"\n", kInstallerName), startup, listingError);
    CHR (hr);

    hr = ProDosFileWriter::WriteFile (image, "STARTUP", kBasicType, ApplesoftTokenizer::kProgramBase, startup);
    CHR (hr);

    outImage = std::move (image);

Error:
    return hr;
}
