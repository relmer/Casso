#include "Pch.h"

#include "Machines/Apple2/Common/BlankDiskBuilder.h"
#include "Machines/Apple2/Common/CassoNscInstaller.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/FluxTrack.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/TrackstarImageCodec.h"

#include "Machines/Apple2/Common/CpmVolume.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Machines/Apple2/Common/ProDosStartup.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GetWritableContainers
//
//  In the order a chooser should offer them: WOZ first, being the one that
//  carries any filesystem.
//
////////////////////////////////////////////////////////////////////////////////

const DiskFormat * BlankDiskBuilder::GetWritableContainers (size_t & outCount)
{
    static constexpr DiskFormat  kContainers[] =
    {
        DiskFormat::Woz,
        DiskFormat::Dsk,
        DiskFormat::Do,
        DiskFormat::Po,
        DiskFormat::Nib,
        DiskFormat::App,
    };



    outCount = _countof (kContainers);

    return kContainers;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetContainers
//
//  Which containers can carry a filling.
//
//  IN CORE RATHER THAN IN THE DIALOG THAT ASKS. The create dialog used to
//  hold this as a switch restating the pairing matrix by hand, where no test
//  could reach it -- and it went stale the moment the builder learned a
//  fourth container: `.do` could be written from the command line and was
//  missing from the dropdown. Derived from CheckSpec, it cannot drift.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DiskFormat> BlankDiskBuilder::GetContainers (BlankDiskContents contents)
{
    std::vector<DiskFormat>   usable;
    const DiskFormat        * containers = nullptr;
    size_t                    count      = 0;
    size_t                    i          = 0;
    BlankDiskSpec             spec;



    containers    = GetWritableContainers (count);
    spec.contents = contents;

    for (i = 0; i < count; i++)
    {
        spec.format = containers[i];

        if (CheckSpec (spec) == BlankDiskVerdict::Ok)
        {
            usable.push_back (containers[i]);
        }
    }

    return usable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CheckSpec
//
//  Why a spec cannot be written, or Ok.
//
//  The pairing matrix:
//
//      Woz  pairs with anything (order-agnostic bit stream)
//      Dsk  pairs with DOS 3.3 or unformatted (DOS sector order)
//      Do   pairs with DOS 3.3 or unformatted, the same as Dsk -- the two
//           extensions name one container, and Build has always treated them
//           as one
//      Po   pairs with ProDOS or unformatted (ProDOS sector order)
//
//  Apple Pascal and CP/M pair with every container.
//
//  Flux tracks need a WOZ container, the only one that can hold them.
//
//  Bootable requires formatted contents -- there is no OS to install on raw
//  media. A ProDOS spec also needs a legal volume name (1-15 chars, leading
//  letter, letters / digits / periods) since it lands in the directory
//  header verbatim.
//
//  ANSWERS IN VERDICTS RATHER THAN HRESULTS so that the command line can put
//  the broken rule into a sentence without going through E_INVALIDARG, which
//  asserts because it means a caller has a bug. Every rule here is one a
//  reader can break by typing.
//
////////////////////////////////////////////////////////////////////////////////

BlankDiskVerdict BlankDiskBuilder::CheckSpec (const BlankDiskSpec & spec)
{
    constexpr size_t  kMaxProDosNameLength = 15;



    HRESULT           hr                   = S_OK;   // vestigial, for the bails
    BlankDiskVerdict  verdict              = BlankDiskVerdict::Ok;
    bool              formatOk             = false;
    bool              bootableOk           = false;
    bool              fluxOk               = false;
    bool              nameOk               = true;
    bool              isProDos             = spec.contents == BlankDiskContents::ProDos;
    bool              isPascal             = spec.contents == BlankDiskContents::Pascal;
    bool              anyContainer         = isPascal || spec.contents == BlankDiskContents::Cpm;
    size_t            i                    = 0;



    switch (spec.format)
    {
        case DiskFormat::Woz:
        case DiskFormat::Nib:
        case DiskFormat::App:
            //  All store tracks rather than sectors, so either filesystem
            //  goes in and unformatted media is expressible too.
            formatOk = true;
            break;

        case DiskFormat::Dsk:
        case DiskFormat::Do:
            formatOk = (anyContainer || spec.contents == BlankDiskContents::Dos33 ||
                        spec.contents == BlankDiskContents::Unformatted);
            break;

        case DiskFormat::Po:
            formatOk = (anyContainer || spec.contents == BlankDiskContents::ProDos ||
                        spec.contents == BlankDiskContents::Unformatted);
            break;

        default:
            formatOk = false;
            break;
    }

    CBRF (formatOk, verdict = BlankDiskVerdict::ContentsNotInContainer);

    fluxOk = spec.fluxTrackMask == 0 || CanHoldFlux (spec.format);
    CBRF (fluxOk, verdict = BlankDiskVerdict::FluxNeedsWoz);

    bootableOk = !spec.bootable || spec.contents != BlankDiskContents::Unformatted;
    CBRF (bootableOk, verdict = BlankDiskVerdict::BootableNeedsFilesystem);

    nameOk = !isPascal || PascalVolume::IsValidVolumeName (spec.volumeName);
    CBRF (nameOk, verdict = BlankDiskVerdict::PascalNameUnusable);

    //  The rest is the ProDOS volume name, so a disk that has none is done.
    BAIL_OUT_IF (!isProDos, S_OK);

    nameOk = !spec.volumeName.empty()
          && spec.volumeName.size() <= kMaxProDosNameLength
          && isalpha ((unsigned char) spec.volumeName[0]) != 0;

    for (i = 1; nameOk && i < spec.volumeName.size(); i++)
    {
        unsigned char  c = (unsigned char) spec.volumeName[i];

        nameOk = isalnum (c) != 0 || c == '.';
    }

    CBRF (nameOk, verdict = BlankDiskVerdict::ProDosNameUnusable);

Error:
    return verdict;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ValidateSpec
//
//  CheckSpec's rules as Build's own precondition.
//
//  ASSERTING ON PURPOSE, and the assert is the whole difference between the
//  two functions. A caller that takes a spec from a person settles the
//  combination before it gets here -- the create dialog by construction, the
//  `disk` subcommand through CheckSpec -- so an illegal one arriving is a
//  caller that skipped its own gate, not a reader who typed something.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlankDiskBuilder::ValidateSpec (const BlankDiskSpec & spec)
{
    HRESULT           hr      = S_OK;
    BlankDiskVerdict  verdict = CheckSpec (spec);



    CBRAEx (verdict == BlankDiskVerdict::Ok, E_INVALIDARG);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlankDiskBuilder::ConvertTracksToFlux
//
//  Each selected whole track becomes a flux track holding the same cells, so
//  it reads back exactly as the bit track it replaces.
//
////////////////////////////////////////////////////////////////////////////////

void BlankDiskBuilder::ConvertTracksToFlux (uint64_t fluxTrackMask, DiskImage & inOutImage)
{
    vector<uint8_t>  bits;
    FluxTrack        flux;
    int              track = 0;
    size_t           i     = 0;



    for (track = 0; track < NibbleFormat::kTrackCount; track++)
    {
        if ((fluxTrackMask & (1ull << track)) == 0)
        {
            continue;
        }

        bits.resize (inOutImage.GetTrackBitCount (track));

        for (i = 0; i < bits.size(); i++)
        {
            bits[i] = inOutImage.ReadBit (track, i);
        }

        flux.AssignBits (bits);
        inOutImage.SetFluxTrack (track, flux.GetBytes());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ReorderDosToPo
//
//  The skeleton buffer is DOS 3.3 logical order; a .po file stores the same
//  track's sixteen 256-byte sectors in ProDOS-block order. File index ->
//  DOS logical sector comes from composing the 2:1 ProDOS physical
//  interleave with the DOS 3.3 physical-to-logical skew.
//
////////////////////////////////////////////////////////////////////////////////

void BlankDiskBuilder::ReorderDosToPo (const vector<Byte> & dosOrdered, vector<Byte> & outPo)
{
    constexpr int  kPoFileToDosLogical[16] =
    {
        0, 14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 15
    };



    int  track = 0;
    int  file  = 0;



    outPo.assign (dosOrdered.size(), (Byte) 0);

    for (track = 0; track < NibbleFormat::kTrackCount; track++)
    {
        for (file = 0; file < NibbleFormat::kSectorsPerTrack; file++)
        {
            size_t  src = ((size_t) track * NibbleFormat::kSectorsPerTrack
                          + (size_t) kPoFileToDosLogical[file])
                        * (size_t) NibbleFormat::kSectorByteSize;
            size_t  dst = ((size_t) track * NibbleFormat::kSectorsPerTrack
                          + (size_t) file)
                        * (size_t) NibbleFormat::kSectorByteSize;

            std::copy (dosOrdered.begin() + src,
                       dosOrdered.begin() + src + NibbleFormat::kSectorByteSize,
                       outPo.begin() + dst);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Build
//
//  Skeleton buffer -> optional payload install -> format-specific output
//  bytes. All-or-nothing: outBytes is written only after every step
//  succeeded, so a failed build leaves the caller's vector untouched.
//  Deterministic by construction -- no clocks, no randomness -- so identical
//  inputs yield identical bytes.
//
//  Formatted contents produce the buffer via the skeleton writers (always in
//  DOS 3.3 logical layout; ProDOS blocks land through the interleave map).
//  The WOZ path nibblizes it (the same GCR encoding a mounted .dsk gets) and
//  serializes WOZ v2 with the write-protect INFO byte clear (a new disk is
//  never born protected). DSK output is the buffer verbatim; PO output is
//  the buffer reordered to ProDOS-block order.
//
//  "Unformatted" WOZ carries every track sized to the full bit capacity with
//  all-zero bits: the guest reads it as garbage (exactly like raw media) and
//  a guest INIT lays its own sync + sectors over the rotating track. An
//  unformatted sector image is all zeros -- no filesystem until the guest
//  INITs it.
//
//  A bootable spec additionally installs the OS from the payload: DOS 3.3
//  gets the master's tracks 0-2 plus a HELLO greeting; ProDOS gets the
//  Users Disk's boot blocks plus PRODOS and BASIC.SYSTEM as real files, and
//  CASSONSC.SYSTEM, the no-slot clock driver, ahead of BASIC.SYSTEM. An
//  empty payload fails the build cleanly -- availability is the shell's
//  problem, checked before Build is called.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlankDiskBuilder::Build (
    const BlankDiskSpec & spec,
    const BootPayload   & payload,
    vector<Byte>        & outBytes)
{
    HRESULT       hr       = S_OK;
    vector<Byte>  buffer;
    std::string   sosError;



    hr = ValidateSpec (spec);
    CHR (hr);

    buffer.assign ((size_t) NibbleFormat::kImageByteSize, (Byte) 0);

    if (spec.contents == BlankDiskContents::Dos33)
    {
        hr = Dos33Skeleton::Write (buffer, spec.volumeNumber);
        CHR (hr);

        if (spec.bootable)
        {
            bool  havePayload = !payload.dosMasterSectors.empty();

            CBREx (havePayload, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

            hr = Dos33Skeleton::InstallDos (buffer, payload.dosMasterSectors);
            CHR (hr);

            hr = Dos33FileWriter::WriteHello (buffer);
            CHR (hr);
        }
    }
    else if (spec.contents == BlankDiskContents::ProDos)
    {
        hr = ProDosSkeleton::Write (buffer, spec.volumeName);
        CHR (hr);

        if (spec.bootable && spec.bootSystem != ProDosBootSystem::AppleIII)
        {
            bool  havePayload = !payload.proDosUsersDisk.empty();

            CBREx (havePayload, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

            hr = ProDosSkeleton::InstallBoot (buffer, payload.proDosUsersDisk);
            CHR (hr);

            hr = CassoNscInstaller::Install (buffer);
            CHR (hr);
        }

        if (spec.bootable && spec.bootSystem != ProDosBootSystem::AppleII)
        {
            bool  havePayload = !payload.sosSystemDisk.empty();

            CBREx (havePayload, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

            hr = ProDosStartup::InstallSos (buffer, payload.sosSystemDisk, sosError);
            CHR (hr);
        }

        ProDosSkeleton::InstallNoSystemLoader (buffer);
    }
    else if (spec.contents == BlankDiskContents::Pascal)
    {
        PascalVolume::WriteBlank (spec.volumeName, spec.pascalDate, buffer);

        if (spec.bootable)
        {
            bool  havePayload = !payload.pascalSystem.empty();

            CBREx (havePayload, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

            hr = PascalVolume::InstallSystem (payload.pascalSystem, buffer);
            CHR (hr);
        }
    }
    else if (spec.contents == BlankDiskContents::Cpm)
    {
        CpmVolume::WriteBlank (buffer);

        if (spec.bootable)
        {
            bool  havePayload = !payload.cpmSystem.empty();

            CBREx (havePayload, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

            hr = CpmVolume::InstallSystem (payload.cpmSystem, buffer);
            CHR (hr);
        }
    }

    hr = WrapInContainer (spec.format, spec.nibbleTrackSize,
                          spec.contents == BlankDiskContents::Unformatted, spec.fluxTrackMask,
                          buffer, outBytes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlankDiskBuilder::WrapInContainer
//
//  A DOS-ordered sector buffer written as the container the caller asked for.
//
//  SPLIT OUT BECAUSE IT IS NOT THIS BUILDER'S ALONE. DirectBootBuilder produces
//  the same 143,360-byte DOS-ordered buffer and needs the same three answers,
//  and a second copy of the .po reordering or the WOZ nibblization is a second
//  place for the sector skew to be got wrong.
//
//  `unformatted` asks for raw media rather than an empty filesystem, and only
//  changes the WOZ arm: a disk with no structure gets full-capacity all-zero
//  bit tracks instead of a nibblized image of a buffer that holds nothing.
//
//  `fluxTrackMask` stores the whole tracks it selects as flux, in WOZ only.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BlankDiskBuilder::WrapInContainer (
    DiskFormat            format,
    size_t                nibbleTrackSize,
    bool                  unformatted,
    uint64_t              fluxTrackMask,
    const vector<Byte> &  sectors,
    vector<Byte>       &  outBytes)
{
    HRESULT       hr    = S_OK;
    int           track = 0;
    vector<Byte>  built;
    DiskImage     img;



    switch (format)
    {
        case DiskFormat::Woz:
            if (unformatted)
            {
                // Raw media: full-capacity all-zero bit tracks, no structure.
                for (track = 0; track < NibbleFormat::kTrackCount; track++)
                {
                    img.ResizeTrack (track, NibbleFormat::kTrackBitCapacity);
                }
            }
            else
            {
                hr = Nibblizer::NibblizeDsk (sectors, img);
                CHR (hr);
            }

            ConvertTracksToFlux (fluxTrackMask, img);

            hr = WozLoader::Serialize (img, built);
            CHR (hr);
            break;

        case DiskFormat::Dsk:
        case DiskFormat::Do:
            built = sectors;
            break;

        case DiskFormat::Po:
            ReorderDosToPo (sectors, built);
            break;

        case DiskFormat::Nib:
            if (unformatted)
            {
                for (track = 0; track < NibbleFormat::kTrackCount; track++)
                {
                    img.ResizeTrack (track, NibbleFormat::kTrackBitCapacity);
                }
            }
            else
            {
                hr = Nibblizer::NibblizeDsk (sectors, img);
                CHR (hr);
            }

            //  Zero means the caller did not name a size, which is every
            //  caller but the command line's two nibble words. The standard
            //  size is what an unnamed one is, and Build refuses anything that
            //  is neither -- so a wrong value is still a bug rather than a
            //  silently odd disk.
            hr = NibbleImageCodec::Build (img,
                                          nibbleTrackSize != 0 ? nibbleTrackSize
                                                               : NibbleImageCodec::kNibTrackSize,
                                          built);
            CHR (hr);
            break;

        case DiskFormat::App:
            if (unformatted)
            {
                for (track = 0; track < NibbleFormat::kTrackCount; track++)
                {
                    img.ResizeTrack (track, NibbleFormat::kTrackBitCapacity);
                }
            }
            else
            {
                hr = Nibblizer::NibblizeDsk (sectors, img);
                CHR (hr);
            }

            hr = TrackstarImageCodec::Serialize (img, vector<Byte>(), built);
            CHR (hr);
            break;

        default:
            CBRAEx (false, E_UNEXPECTED);
            break;
    }

    outBytes = std::move (built);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BlankDiskBuilder::GetContentsCaption
//
//  What a chooser calls a filling.
//
//  NO DEFAULT ARM. Every enumerator is named, and one added later fails to
//  compile here rather than being quietly labeled DOS 3.3 -- which is what the
//  version of this in the create dialog did, where no test could see it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring BlankDiskBuilder::GetContentsCaption (BlankDiskContents contents)
{
    std::wstring  caption;



    switch (contents)
    {
        case BlankDiskContents::Unformatted: caption = L"Unformatted";   break;
        case BlankDiskContents::Dos33:       caption = L"DOS 3.3";       break;
        case BlankDiskContents::ProDos:      caption = L"ProDOS 1.1.1";  break;
        case BlankDiskContents::Pascal:      caption = L"Apple Pascal";  break;
        case BlankDiskContents::Cpm:         caption = L"CP/M";          break;
    }

    return caption;
}
