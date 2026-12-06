#pragma once

#include "Pch.h"

#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/VolumeTypes.h"
#include "Machines/Apple2/Common/VolumeIntegrityReport.h"

class BlockBuffer;





////////////////////////////////////////////////////////////////////////////////
//
//  IVolume
//
//  One filesystem on a flat sector buffer. Two implementations, deliberately
//  narrow: DOS 3.3 and ProDOS share almost no structure below this surface, so
//  a wider interface would only be one filesystem's shape imposed on the other.
//
//  NOTHING MUTATES IN PLACE. The volume holds its buffer as an immutable input
//  and every mutating call produces a COMPLETE new buffer, or fails and
//  produces nothing. That is what makes the all-or-nothing guarantee structural
//  rather than a discipline each operation has to remember -- there is no
//  half-written state to leave behind, because the only thing that can be
//  committed is a finished buffer.
//
//  It is also what makes replacement safe. Replace is delete plus write, and
//  performed in place a failure between the two frees the old file without
//  landing the new one -- losing it outright, which is worse than refusing.
//  Computed whole, that outcome cannot occur.
//
////////////////////////////////////////////////////////////////////////////////

class IVolume
{
public:
    virtual ~IVolume () = default;

    //  Every entry the catalog yields, plus free space and a description of
    //  whatever could not be read. Damage is reported, not thrown: a partial
    //  catalog is still worth having.
    virtual HRESULT  Enumerate (VolumeListing & outListing) const = 0;

    //  The entries of one directory, addressed by path from the volume
    //  directory. An empty path is the volume directory, the same as
    //  Enumerate; a filesystem with no subdirectories has nothing deeper.
    virtual HRESULT  EnumerateDirectory (const FilePath & directory, VolumeListing & outListing) const
    {
        return directory.IsEmpty() ? Enumerate (outListing) : HRESULT_FROM_WIN32 (ERROR_PATH_NOT_FOUND);
    }

    //  One file's contents, addressed by path.
    virtual HRESULT  Read (const FilePath & path, FilePayload & outPayload) const = 0;

    //  Creates the directory the path names, in the directory above it. DOS 3.3
    //  has no directories, so the default reports the capability as absent.
    virtual HRESULT  CreateDirectory (const FilePath & path, vector<Byte> & outBuffer) const
    {
        UNREFERENCED_PARAMETER (path);
        UNREFERENCED_PARAMETER (outBuffer);

        return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
    }

    //  What removing this directory would remove, in removal order, with the
    //  locked entries marked and the blocks totaled. Nothing is written.
    virtual HRESULT  BuildRemovalPlan (const FilePath & path, DirectoryRemovalPlan & outPlan) const
    {
        UNREFERENCED_PARAMETER (path);
        UNREFERENCED_PARAMETER (outPlan);

        return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
    }

    //  Removes the directory and everything below it, all of it or none.
    //  A locked entry is removed only with `force`, and refused without it.
    virtual HRESULT  RemoveDirectory (const FilePath  & path,
                                      bool              force,
                                      vector<Byte>    & outBuffer,
                                      DeleteOutcome   & outOutcome) const
    {
        UNREFERENCED_PARAMETER (path);
        UNREFERENCED_PARAMETER (force);
        UNREFERENCED_PARAMETER (outBuffer);
        UNREFERENCED_PARAMETER (outOutcome);

        return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
    }

    //  Adds or replaces. Produces the complete post-write buffer.
    virtual HRESULT  Write (const FilePath     & path,
                            const FilePayload  & payload,
                            std::vector<Byte>       & outBuffer) const = 0;

    //  Removes a file, returning only space it uniquely owns and reporting the
    //  rest as leaked. Remains available for a file whose chain is damaged, so
    //  a bad entry cannot strand the volume.
    virtual HRESULT  Delete (const FilePath & path, std::vector<Byte> & outBuffer) const = 0;

    //  The same removal, plus an account of what it freed, what it declined to
    //  free, and the conditions that bound the answer.
    //
    //  ON THE INTERFACE RATHER THAN ON EACH IMPLEMENTATION, because the account
    //  is what a caller reporting to a user needs and such a caller has only
    //  this reference. Leaving the pair concrete would force every one of them
    //  to re-derive which filesystem it holds and call the matching type
    //  directly -- reinstating the branch this seam exists to remove, once per
    //  consumer. The two-argument form stays for callers that genuinely do not
    //  care, since the leaked-space account is not information to force on one.
    virtual HRESULT  Delete (const FilePath     & path,
                             std::vector<Byte>  & outBuffer,
                             DeleteOutcome      & outOutcome) const = 0;

    //  What the catalog actually references. Consumed by delete, by listing,
    //  by allocation, and by the pre-commit check on every write.
    virtual HRESULT  BuildIntegrityReport (VolumeIntegrityReport & outReport) const = 0;

    //  Sets which program the volume runs after its operating system loads.
    //  The two filesystems do this by entirely different means and are
    //  deliberately NOT unified behind a shared helper.
    virtual HRESULT  SetStartupProgram (const FilePath & path, std::vector<Byte> & outBuffer) const = 0;

    //  Gives a file a new name, in place: the catalog record is rewritten and
    //  nothing else moves. Applies the filesystem's own name rules and refuses
    //  a name another entry already holds.
    virtual HRESULT  Rename (const FilePath     & from,
                             const std::string  & to,
                             std::vector<Byte>  & outBuffer) const = 0;

    //  Changes a file's type, aux type, access and dates in place, each only
    //  when its has flag is set. A locked file can be changed, since unlocking
    //  is one of the changes. A field the filesystem doesn't store fails with
    //  ERROR_NOT_SUPPORTED.
    virtual HRESULT  SetAttributes (const FilePath        & path,
                                    const FileAttributes  & attributes,
                                    std::vector<Byte>     & outBuffer) const = 0;

    //  Sets the name in the volume directory header, under the file system's
    //  name rules. Returns ERROR_NOT_SUPPORTED for a volume without a name.
    virtual HRESULT  SetVolumeName (const std::string & name, std::vector<Byte> & outBuffer) const
    {
        UNREFERENCED_PARAMETER (name);
        UNREFERENCED_PARAMETER (outBuffer);

        return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
    }

    //  Sets the volume number in the VTOC. Only DOS 3.3 has one. A nibble
    //  image's address fields are rewritten apart from this.
    virtual HRESULT  SetVolumeNumber (Byte number, std::vector<Byte> & outBuffer) const
    {
        UNREFERENCED_PARAMETER (number);
        UNREFERENCED_PARAMETER (outBuffer);

        return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
    }

    //  The same changes into a buffer of the blocks the change touches, which
    //  is all a change to a large volume over a store reads. ProDOS and HFS
    //  have them; any other volume fails with ERROR_NOT_SUPPORTED.
    virtual HRESULT  CreateDirectory (const FilePath &, BlockBuffer &) const                         { return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED); }
    virtual HRESULT  RemoveDirectory (const FilePath &, bool, BlockBuffer &, DeleteOutcome &) const  { return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED); }
    virtual HRESULT  Write           (const FilePath &, const FilePayload &, BlockBuffer &) const    { return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED); }
    virtual HRESULT  Delete          (const FilePath &, BlockBuffer &, DeleteOutcome &) const        { return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED); }
    virtual HRESULT  Rename          (const FilePath &, const std::string &, BlockBuffer &) const    { return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED); }
    virtual HRESULT  SetAttributes   (const FilePath &, const FileAttributes &, BlockBuffer &) const { return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED); }
    virtual HRESULT  SetVolumeName   (const std::string &, BlockBuffer &) const                      { return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  NullVolume
//
//  The volume of a buffer with no recognized file system: every operation
//  returns ERROR_UNRECOGNIZED_VOLUME.
//
////////////////////////////////////////////////////////////////////////////////

class NullVolume : public IVolume
{
public:
    HRESULT  Enumerate            (VolumeListing &) const override                                                  { return kResult; }
    HRESULT  Read                 (const FilePath &, FilePayload &) const override                                  { return kResult; }
    HRESULT  Write                (const FilePath &, const FilePayload &, std::vector<Byte> &) const override       { return kResult; }
    HRESULT  Delete               (const FilePath &, std::vector<Byte> &) const override                            { return kResult; }
    HRESULT  Delete               (const FilePath &, std::vector<Byte> &, DeleteOutcome &) const override           { return kResult; }
    HRESULT  BuildIntegrityReport (VolumeIntegrityReport &) const override                                          { return kResult; }
    HRESULT  SetStartupProgram    (const FilePath &, std::vector<Byte> &) const override                            { return kResult; }
    HRESULT  Rename               (const FilePath &, const std::string &, std::vector<Byte> &) const override       { return kResult; }
    HRESULT  SetAttributes        (const FilePath &, const FileAttributes &, std::vector<Byte> &) const override    { return kResult; }

private:
    static constexpr HRESULT  kResult = HRESULT_FROM_WIN32 (ERROR_UNRECOGNIZED_VOLUME);
};
