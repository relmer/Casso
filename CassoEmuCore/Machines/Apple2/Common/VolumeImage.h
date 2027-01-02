#pragma once

#include "Pch.h"

#include "AppleTextCodec.h"

#include "Devices/Disk/IDiskImage.h"
#include "Devices/Disk/Containers/ImageContainer.h"

class DiskImage;
class MountDiagnosis;
class SectorDecodeReport;
#include "Devices/Disk/SectorWrite.h"

class ISectorReadObserver;
class IVolume;
struct CpmDiskParameters;
struct VolumeListing;





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeKind
//
//  Which filesystem a sector buffer carries. Determined INDEPENDENTLY of the
//  sector order, because the two are unrelated: a ProDOS volume stored in DOS
//  sector order is the common case in the wild, not an exotic one, and neither
//  property can be inferred from the other.
//
////////////////////////////////////////////////////////////////////////////////

enum class VolumeKind
{
    Unknown,
    Dos33,
    ProDos,
    Pascal,
    Cpm,

    //  A NuFX or Binary II archive, whose bytes are the buffer.
    Archive,

    //  A Gutenberg word processor disk.
    Gutenberg,

    //  A Strategic Simulations RDOS disk, which is read-only.
    Rdos,

    //  A Macintosh HFS volume, as GS/OS writes on 800K disks and hard disks.
    Hfs,

    //  An Infocom game disk, whose story is its one file. Read-only.
    Infocom,

    //  A tape recording, whose bytes are the buffer. Read-only.
    Tape,
};





////////////////////////////////////////////////////////////////////////////////
//
//  VolumeImage
//
//  Turns an image file into the one currency the volume layer speaks: a flat
//  143,360-byte buffer in DOS LOGICAL sector order.
//
//  Every skeleton and both volume readers address that layout, including the
//  ProDOS ones -- ProDOS blocks map onto DOS-ordered sectors through the
//  standard pairing. So the ordering question is settled once, here, rather
//  than by each caller remembering which format it holds.
//
//  Detection corroborates across several fields rather than trusting one, and
//  that is not defensive tidiness. Probing a real DOS 3.3 disk at the offset
//  where a ProDOS volume header would sit finds a storage-type nibble of $F --
//  exactly what a genuine header looks like -- because those bytes are 6502
//  boot code. A single-field check calls that disk ProDOS. The name that
//  follows decodes to garbage, which is what gives it away, so the name is
//  validated too and the other filesystem's own structures are cross-checked.
//
////////////////////////////////////////////////////////////////////////////////

class VolumeImage
{
public:
    //  Whether a format stores tracks rather than sectors.
    static bool  IsBitStreamFormat (DiskFormat format);

    //  The file system's name as a listing's heading uses it, and an empty
    //  string for Unknown.
    static const char * GetSystemName (VolumeKind kind);

    //  The same for a volume that has been listed, which is "DOS 3.2" for a
    //  13-sector DOS disk and "SOS" for a ProDOS volume with the SOS loader in
    //  block 0.
    static const char * GetSystemName (VolumeKind kind, const VolumeListing & listing);

    //  The form a host text file is written in on a file system: plain ASCII
    //  with $0D line ends on ProDOS and HFS, as GS/OS reads it, and high-bit
    //  text with $8D line ends on DOS 3.3 and a Gutenberg disk.
    static AppleTextConvention  GetTextConvention (VolumeKind kind);

    //  Any mountable image file to a DOS-logical sector buffer. The report
    //  describes what the track layer could recover, and is empty of meaning
    //  for a sector-order file, which has no tracks to decode.
    static HRESULT  Load (const vector<Byte>   & fileBytes,
                          const std::string    & path,
                          vector<Byte>         & outSectors,
                          SectorDecodeReport   & outReport);

    //  The same load, saying why it refused. The console's `disk` commands
    //  take this form so a user gets the same specific reason the emulator's
    //  mount does -- the two arrive at the refusal through the same loaders,
    //  and a reason only one of them could give would be a reason the other
    //  went looking for and did not find.
    static HRESULT  Load (const vector<Byte>   & fileBytes,
                          const std::string    & path,
                          vector<Byte>         & outSectors,
                          SectorDecodeReport   & outReport,
                          MountDiagnosis       & outDiagnosis);

    //  The same sector buffer with only the listed tracks decoded and zeros
    //  on every other track, for a caller that reads a few blocks of a
    //  16-sector disk. Decoding a bit-stream image takes most of the time of
    //  a load. An image with no bit stream is loaded whole.
    static HRESULT  LoadTracks (const vector<Byte>   & fileBytes,
                                const std::string    & path,
                                std::span<const int>   tracks,
                                vector<Byte>         & outSectors);

    //  An edited sector buffer rendered back into the container it came from.
    //  A bit-stream image keeps every track the edit did not touch VERBATIM,
    //  so timing, sync patterns and weak bits survive a write elsewhere.
    //
    //  Refusal is WHOLE-OPERATION. If any track the edit lands on cannot be
    //  rewritten as standard sectors, nothing is produced at all -- skipping
    //  that track and committing the rest is precisely the half-written image
    //  the all-or-nothing rule exists to forbid, and it would be reported as
    //  success.
    static HRESULT  Save (const vector<Byte>  & originalFileBytes,
                          const std::string   & path,
                          const vector<Byte>  & editedSectors,
                          vector<Byte>        & outFileBytes,
                          std::string         & outRefusalReason);

    //  A .nib or .woz file with the volume in every address field set to
    //  olume, for a DOS 3.3 volume number change. Any other file comes back
    //  as it is, since its address fields are made when it is read.
    static HRESULT  SetAddressVolume (const vector<Byte>  & fileBytes,
                                      const std::string   & path,
                                      Byte                  volume,
                                      vector<Byte>        & outFileBytes,
                                      std::string         & outRefusalReason);

    //  Where a write-protected image file has its flag, such as "the flag in
    //  its WOZ file", for a message. Empty for a file that isn't protected.
    static std::string  GetWriteProtectFlag (const vector<Byte> & fileBytes);

    //  Tracks whose sectors differ between two buffers of the same volume.
    //  Ascending, and empty when the two agree.
    static void     CollectChangedTracks (const vector<Byte> & priorSectors,
                                          const vector<Byte> & editedSectors,
                                          vector<int>        & outTracks);

    //  Reorders a ProDOS-ordered file image into DOS logical order. Public
    //  because the inverse is what writing a .po image needs.
    static void     ProDosFileToDosLogical (const vector<Byte> & fileBytes, vector<Byte> & outSectors);
    static void     DosLogicalToProDosFile (const vector<Byte> & sectors,   vector<Byte> & outFileBytes);

    //  Which filesystem the DOS-logical buffer carries.
    static VolumeKind  DetectFilesystem (const vector<Byte> & sectors);

    //  Every file system on the buffer, the one DetectFilesystem returns
    //  first: two for a hybrid disk, and none for an unrecognized buffer.
    static void  DetectFilesystems (const vector<Byte> & sectors, vector<VolumeKind> & outKinds);

    //  The volume of `kind` over the buffer, which must outlive it. Each read
    //  of a sector is reported to the observer, when there is one. An Unknown
    //  kind has a NullVolume, whose operations all fail.
    static std::unique_ptr<IVolume>  CreateVolume (VolumeKind kind, const vector<Byte> & sectors, ISectorReadObserver * observer = nullptr);

    //  The same for a partition: a CP/M volume with the disk parameter block
    //  of the partition's map, when it has one.
    static std::unique_ptr<IVolume>  CreatePartitionVolume (VolumeKind                                kind,
                                                            const vector<Byte>                      & sectors,
                                                            const std::optional<CpmDiskParameters>  & cpm,
                                                            ISectorReadObserver                     * observer = nullptr);

    //  The volume layer's buffer as blocks in ProDOS order: a 140K one
    //  reordered from DOS logical order, a larger one as it is.
    static void  SaveBlockPayload (const vector<Byte> & sectors, vector<Byte> & outPayload);

private:
    //  The bit-stream half of Save: decode, judge, re-encode only what changed.
    //  Shared by every container that stores tracks rather than sectors; the
    //  format decides only how the bits are read out of the file and put back.
    static HRESULT  SaveBitStream (DiskFormat            format,
                                   const vector<Byte>  & originalFileBytes,
                                   const vector<Byte>  & editedSectors,
                                   vector<Byte>        & outFileBytes,
                                   std::string         & outRefusalReason);

    //  One bit-stream container's file into a DiskImage, and back out again.
    //  Two small dispatches rather than a branch at each of the four call
    //  sites, so a container added to one is added to the other.
    static HRESULT  LoadBitStream      (DiskFormat format, const vector<Byte> & fileBytes,
                                        DiskImage & outImage);
    static HRESULT  SerializeBitStream (DiskFormat format, const DiskImage & image,
                                        const vector<Byte> & originalFileBytes,
                                        vector<Byte> & outFileBytes);

    //  A bit-stream image as a sector buffer: a 13-sector disk in the layout
    //  of a .d13 file, any other in DOS logical order.
    static HRESULT  DenibblizeBitStream  (const DiskImage & image, vector<Byte> & outSectors, SectorDecodeReport & outReport);

    //  True for a path with the .d13 extension.
    static bool     IsThirteenSectorFile (const std::string & path);

    //  The containers Load and Save read beside the emulator's formats: raw
    //  block images, 2IMG and Disk Copy 4.2.
    static HRESULT  LoadContainer (ImageContainerKind     kind,
                                   const vector<Byte>   & fileBytes,
                                   const std::string    & innerPath,
                                   vector<Byte>         & outSectors,
                                   SectorDecodeReport   & outReport,
                                   MountDiagnosis       & outDiagnosis);
    static HRESULT  SaveContainer (ImageContainerKind     kind,
                                   const vector<Byte>   & originalFileBytes,
                                   const std::string    & innerPath,
                                   const vector<Byte>   & editedSectors,
                                   vector<Byte>         & outFileBytes,
                                   std::string          & outRefusalReason);

    //  A block-order payload as the volume layer's buffer: a 140K one in DOS
    //  logical order, a larger one as it is.
    static HRESULT  LoadBlockPayload    (const vector<Byte> & payload, vector<Byte> & outSectors);
    static HRESULT  ExtractShrinkItDisk (const vector<Byte> & fileBytes, vector<Byte> & outDisk, std::string & outError);
    static HRESULT  ReplaceShrinkItDisk (const vector<Byte> & originalFileBytes, const vector<Byte> & disk, vector<Byte> & outFileBytes, std::string & outRefusalReason);

    static std::string  DescribeUnwritableTrack (int track);
    static void         CollectSectorWrites     (const vector<Byte> & priorSectors, const vector<Byte> & editedSectors, vector<SectorWrite> & outWrites);

    static bool  LooksLikeDos33  (const vector<Byte> & sectors);
    static bool  LooksLikeProDos (const vector<Byte> & sectors);

    //  A ProDOS volume name: 1-15 characters, letter first, then letters,
    //  digits or periods. Boot code masquerading as a header fails this.
    static bool  IsPlausibleVolumeName (const vector<Byte> & sectors, size_t nameLength);
};
