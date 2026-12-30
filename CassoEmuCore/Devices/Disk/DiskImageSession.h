#pragma once

#include "Pch.h"

#include "CommitPlan.h"
#include "IDiskFileIo.h"
#include "Machines/Apple2/Common/CpmDiskParameters.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"

struct DiskCommandResult;

enum class VolumeKind;
struct PartitionEntry;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImageSession
//
//  ONE IMAGE, OPENED AND COMMITTED AS A TRANSACTION. Reading records the
//  stamp a later commit re-verifies, the commit writes beside and replaces
//  atomically, and a refusal leaves the target byte-for-byte as it was.
//  This was the runner's open/commit half; it was already public there
//  for the commit-path tests, and naming it a class states what that had
//  already decided.
//
//  It reaches the host only through IDiskFileIo, for the same reason the
//  runner does: the test assembly does not link the console executable.
//
////////////////////////////////////////////////////////////////////////////////

class DiskImageSession
{
public:
    //
    //  One image, read and identified, together with what a later commit over
    //  it will need.
    //
    //  The stamp is here rather than beside the commit because it has to be
    //  taken at READ time to mean anything -- a stamp read just before writing
    //  would agree with itself and prove nothing. Keeping the two in one object
    //  makes it awkward to write a commit that forgot to record one.
    //
    struct OpenedImage
    {
        std::string         imagePath;

        //  The container's own bytes, kept because rendering an edited volume
        //  back needs them: a bit-stream image preserves every track the edit
        //  did not touch verbatim, and it can only do that from the file it
        //  came from. Re-reading here instead would let the two halves of the
        //  write disagree about what the image held.
        std::vector<Byte>   fileBytes;

        std::vector<Byte>   sectors;
        VolumeKind          kind          = VolumeKind {};
        SectorDecodeReport  report;
        FileStamp           stamp;

        //  The disk parameter block of a CP/M partition whose map has one.
        std::optional<CpmDiskParameters>  cpm;

        //  False when the platform could not tell us the size and time. A
        //  commit refuses rather than proceeding without the check, because a
        //  guarantee quietly not applied is indistinguishable from one applied.
        bool                stampRecorded = false;

        //
        //  Set when the target does not exist yet, which is `create` and
        //  nothing else.
        //
        //  THE FRESHNESS CHECK IS THE WRONG QUESTION FOR A FILE THAT IS NOT
        //  THERE. It asks whether the image changed between being read and
        //  being written, and a file nobody has read cannot have: with no
        //  stamp to compare, the commit refused every new disk with "could
        //  not be checked for changes". Everything else about the write is
        //  unchanged, the in-use probe included, so a name another program
        //  is already holding is still refused.
        bool                isNew         = false;
    };

    explicit DiskImageSession (IDiskFileIo & fileIo)
        : m_fileIo (fileIo)
    {
    }

    //  The filesystem of an image with no recognized filesystem.
    void        SetChosenKind (VolumeKind kind) { m_chosenKind = kind; }
    VolumeKind  GetChosenKind () const          { return m_chosenKind; }

    //  Loads the image, identifies its filesystem and records its stamp, or
    //  explains why not.
    //  `requireFilesystem` is what every command but `stamp` wants: a disk with
    //  no catalog is nothing they can act on, so identifying none is a
    //  refusal. `stamp` writes to a track and a sector and asks nothing of
    //  the filesystem, so for it an unrecognized disk is an ordinary one.
    HRESULT  OpenImage (const std::string  & imagePath,
                        OpenedImage        & outOpened,
                        DiskCommandResult  & result,
                        bool                 requireFilesystem = true);

    HRESULT  CommitImage (const OpenedImage        & opened,
                          const std::vector<Byte>  & newImageBytes,
                          DiskCommandResult        & result);

    //
    //  What a commit says when another program is holding the image.
    //
    //  It lives here, beside the code that performs the probe, so the claim and
    //  the capability cannot drift apart -- and so a test can read it, since the
    //  console executable is not linked by the test assembly.
    //
    //  IT IS A DIAGNOSTIC RATHER THAN HELP TEXT, which is the whole change. The
    //  help used to carry a paragraph describing the probe; a user meets the
    //  probe by having a write refused, and the refusal names the image and
    //  says what to do about it. Documenting an error message in the usage text
    //  is documenting the wrong surface.
    //
    static constexpr const char *  kInUseRefusalText =
        "is open in another program. Close it and try again";

    //  The diagnostic for an image with no recognized filesystem. A test asserts
    //  on the wording a user reads rather than a paraphrase.
    static constexpr const char *  kNoFilesystemText =
        "does not have a recognized file system";

    //  The label of the detail line for an Apple /// disk with no file system,
    //  "none (SOS boot sector)".
    static constexpr const char *  kFileSystemLabel = "file system";

    //  Renders an edited sector buffer back into the container it came from and
    //  puts it where the old one was. One helper because the two orderings it
    //  imposes -- render first, then commit -- are what keep a refused write
    //  from ever reaching the target.
    //
    //  With an address volume, a .nib or .woz image's address fields are set
    //  to it too.
    HRESULT  SaveAndCommit (const OpenedImage          & opened,
                            const std::vector<Byte>    & editedSectors,
                            DiskCommandResult          & result,
                            const std::optional<Byte>  & addressVolume = std::nullopt);

    //
    //  Everything an image still says about itself once neither filesystem
    //  recognizes it.
    //
    //  A FUNCTIONAL, BOOTABLE DISK IS THE COMMON CASE HERE, not an exotic one.
    //  Most commercial Apple II software never used a filesystem at all: it
    //  booted its own loader off track 0 and read its data by track and sector.
    //  Answering only "no filesystem" describes twelve of fourteen real disks
    //  as though nothing could be learned from them, when the image is holding
    //  its title, its publisher, how much of its surface is formatted and
    //  whether it boots.
    //
    static std::string  DescribeUnrecognizedImage (const OpenedImage & opened);

    //  What the container itself records: for WOZ, the INFO and META chunks and
    //  how much of the surface the track map claims.
    static std::string  DescribeWozChunks (const std::vector<Byte> & fileBytes);
    static std::string  DescribeStamp     (const std::vector<Byte> & fileBytes);

    //  A 2IMG or Disk Copy 4.2 image's header, listed as the WOZ chunks are.
    static std::string  DescribeContainerHeader (const std::vector<Byte> & fileBytes);

    //  The heading of the keys the WOZ reference doesn't define, whose keys and
    //  values are listed exactly as the image has them.
    static constexpr const char *  kCustomHeading = "Custom";

    //  The heading of the standard META keys, whose values are listed as the
    //  image has them, except where a code is mapped to a name, as for the
    //  machines.
    static constexpr const char *  kMetaHeading   = "WOZ metadata";

    //  What the decoded surface shows: geometry, how the tracks read, and
    //  whether the first sector a boot reads has anything in it. A save
    //  disk's first sector is the save, not a boot, so with `bootSector`
    //  false that line is left out.
    static std::string  DescribeSurface (const OpenedImage & opened, bool bootSector = true);

    //  The games an Infocom save disk has saved, under their heading, or
    //  nothing for any other disk.
    static std::string  DescribeInfocomSaves (const OpenedImage & opened);

    //  One `  label   value` line, or nothing at all when the value is empty --
    //  so a caller can offer every field it knows about without also deciding
    //  which ones this image answered.
    static std::string  FormatDetailLine (const char * label, const std::string & value);

    //  A section's heading among those lines, at the left edge, ending in a colon.
    static std::string  FormatDetailHeading (const char * heading);

    //  An image's partitions, one line each with its number, file system,
    //  volume name, and size. Empty for an image without partitions.
    static std::string  DescribePartitions (const std::vector<Byte> & fileBytes, const std::string & imagePath);

    //  The path of the partition `partition` selects, by its number or by its
    //  volume name, as "drive.sider|#28.po". A name that more than one
    //  partition has is an error that lists them.
    static const char *  GetPartitionSystem (const PartitionEntry & entry);

    static HRESULT  ResolvePartition (const std::vector<Byte>  & fileBytes,
                                      const std::string        & imagePath,
                                      const std::string        & partition,
                                      std::string              & outPath,
                                      std::string              & outError);

    //  A WOZ requires_machine value, as 2|2e+, as the machines' names.
    static std::string  DescribeMachines (const std::string & codes);

    //  A WOZ META value with each of its |-separated values on a line, and
    //  its image_date in local time, then the file's text.
    static std::string  SplitMetaValues   (std::string value);
    static std::string  DescribeImageDate (const std::string & value);

    //  The local time zone's short name, as PDT, or its full name when the
    //  system has no ICU to supply one.
    static std::string  GetZoneName (const TIME_ZONE_INFORMATION & zone, bool daylight);

    //  Names the image and the reason, sets the no-output status, and returns
    //  nothing -- so a refusal path cannot report one without the other.
    static void  RefuseCommit (const std::string  & imagePath,
                               const std::string  & reason,
                               DiskCommandResult  & result);

    //  The same job for the atomic replace, which is where write protection
    //  enforced by the HOST file's read-only attribute finally surfaces -- the
    //  volume layer never sees it, because nothing about the image's contents
    //  says the file may not be written.
    static std::string  DescribeCommitFailure  (HRESULT hr, CommitPlan::Step step);
    static std::string  DescribeReplaceFailure (HRESULT hr);

    //  The same job for writing the temporary beside the image.
    static std::string  DescribeTemporaryWriteFailure (HRESULT hr);

private:
    IDiskFileIo &  m_fileIo;

    //  What separates this session's temporaries from any other
    //  invocation's, taken once at construction.
    uint64_t       m_invocationTag = CommitPlan::NextInvocationTag();
    VolumeKind     m_chosenKind    = VolumeKind {};
};
