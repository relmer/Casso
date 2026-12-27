#pragma once

#include "Pch.h"

#include "Devices/Disk/DurableCommit.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Devices/Disk/MountedImageState.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskFileOps
//
//  The disk store's file work, as a value a job copies to the I/O thread:
//  the seams a test can set (a write sink, a read function, an identity
//  function and the file interface) and the operations over them. It reads
//  and writes files only, never a bay, so a job can run it on any thread.
//
//  A seam's function runs on the thread the job runs on. The functions tests
//  set capture the test's buffers, which suits the inline queue only.
//
////////////////////////////////////////////////////////////////////////////////

class DiskFileOps
{
public:
    using FlushSink      = std::function<HRESULT (const std::string &, const std::vector<Byte> &)>;
    using ImageReader    = std::function<HRESULT (const std::string &, std::vector<Byte> &)>;
    using IdentityReader = std::function<ImageIdentity (const std::string &)>;

    FlushSink        flushSink;
    ImageReader      imageReader;
    IdentityReader   identityReader;
    IDiskFileIo    * fileIo = nullptr;
    std::string      copyFolder;

    //  Puts bytes at a path: through the flush sink when one is set, and
    //  otherwise through DurableCommit over the file interface, or over a
    //  local Win32DiskFileIo when none is set.
    HRESULT        Commit        (const std::string & path, const std::vector<Byte> & bytes, CommitMode mode) const;

    //  The whole file, through the read function when one is set.
    HRESULT        Read          (const std::string & path, std::vector<Byte> & outBytes) const;

    //  The identity `path` has now, through the identity function when one is
    //  set.
    ImageIdentity  ReadIdentity  (const std::string & path) const;

    //  Whether something is at `path`, through the file interface when one is
    //  set.
    bool           Exists        (const std::string & path) const;

    //  `path` in full and normalized, the form of the path in the command
    //  line's change messages: resolved against the file interface's working
    //  directory, or the process's when none is set. An empty path is
    //  returned empty.
    std::string    GetFullPath   (const std::string & path) const;

    //  The first preserved-copy name beside imagePath, for `stamp`, that
    //  nothing is at.
    HRESULT        FindFreePreservedPath (const std::string & imagePath, const std::string & stamp, std::string & outPath) const;

    //  Whether the copy at `path` is as it was written: its identity is the
    //  one read after the write. A copy with no identity, from a write sink with
    //  no file to stat, is.
    bool           IsCopyIntact  (const std::string & path, const ImageIdentity & written) const;

    //  A new preserved copy at outPath, or at the first free preserved-copy
    //  name beside imagePath when outPath is empty or a file is there. When
    //  that can't be written, the copy goes to copyFolder.
    HRESULT        WriteNewPreservedCopy (const std::string & imagePath, const std::string & stamp, const std::vector<Byte> & bytes, std::string & outPath) const;

    //  A new recovery copy at the first free recovery name beside imagePath.
    //  With isNameFixed, the first name is used whatever is there, for a test
    //  whose sink captures every write. When it can't be written, the copy
    //  goes to copyFolder.
    HRESULT        WriteNewRecoveryImage (const std::string & imagePath, const std::vector<Byte> & wozBytes, bool isNameFixed, std::string & outPath) const;

    //  A WOZ copy at the path the user chose with its extension changed to
    //  .woz. Only the chosen file itself is replaced: when another file is at
    //  the .woz name, the copy takes the first free recovery name instead.
    HRESULT        CommitWozCopy (const std::string & chosen, const std::vector<Byte> & wozBytes, std::string & outPath) const;

    //  Whether the host file can be written back to: its read-only attribute,
    //  or, when that is clear, a denied or locked read-write open. A missing
    //  or empty path is writable -- there is nothing to protect.
    static void    ProbeWritability (const std::string & path, bool & outReadOnly, bool & outNoPermission);

    //  Whether two paths are one file, after `..` and `.\` are resolved.
    static bool    IsSameFile       (const std::string & left, const std::string & right);

private:
    using WriteCopyFn = std::function<HRESULT (const std::string & imagePath, std::string & outPath)>;

    //  `write` for imagePath, and after a failure for the same file in
    //  copyFolder. When both fail, the error and outPath are the first one's.
    HRESULT        WriteOrUseCopyFolder    (const std::string & imagePath, const WriteCopyFn & write, std::string & outPath) const;

    HRESULT        WritePreservedCopyAt    (const std::string & imagePath, const std::string & stamp, const std::vector<Byte> & bytes, std::string & outPath) const;
    HRESULT        WriteRecoveryImageAt    (const std::string & imagePath, const std::vector<Byte> & wozBytes, bool isNameFixed, std::string & outPath) const;
};
