#pragma once

#include "Pch.h"

#include "Devices/Disk/IDiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskFileIo
//
//  An in-memory stand-in for the platform, so the whole disk-command path can
//  be exercised without touching a real file. Test isolation is
//  non-negotiable here, and the commit path's guarantees -- image unchanged
//  after every documented failure, no temporary left behind -- are only
//  assertable against a file table something can inspect.
//
//  Every failure the real platform can produce is inducible on demand, because
//  a refusal path that is never exercised is a refusal path nobody has checked.
//
//  What it CANNOT model, and must not be trusted for: the platform's own
//  translation of binary output. That happens below this interface, so the
//  bytes recorded here are always the bytes handed in. The reason binary
//  payload is routed through the seam at all is to put the mode decision in one
//  real implementation -- not because a fake could catch getting it wrong.
//
////////////////////////////////////////////////////////////////////////////////

class FakeDiskFileIo : public IDiskFileIo
{
public:
    FakeDiskFileIo();
    ~FakeDiskFileIo() override;

    //  `/` and `\` are one separator in a path, as they are to Windows.
    static std::string  FoldSlashes (std::string path);

    struct PathHash
    {
        size_t  operator() (const std::string & path) const { return std::hash<std::string>() (FoldSlashes (path)); }
    };

    struct PathEqual
    {
        bool  operator() (const std::string & left, const std::string & right) const { return FoldSlashes (left) == FoldSlashes (right); }
    };

    template <typename T>
    using PathMap = std::unordered_map<std::string, T, PathHash, PathEqual>;

    //  The pretend filesystem. Public so a test can seed it and inspect it
    //  without a wrapper that would only restate what a map already says.
    PathMap<vector<Byte>>  files;
    PathMap<FileStamp>     stamps;

    //  What was written to the process's output, in order.
    vector<Byte>  standardOutput;

    //  Every path WriteAllBytes was asked to write, in order, whether or not
    //  the write was then made to fail. It is how a test learns the name a
    //  temporary was given without having to restate the derivation, which
    //  would make the test agree with the code by construction.
    vector<std::string>  writtenPaths;

    //  Induced failures. Each is off by default so a test opts into exactly the
    //  one it means to exercise.
    bool         failNextRead        = false;
    bool         failNextWrite       = false;
    bool         failNextReplace     = false;
    bool         failNextMetadata    = false;
    bool         failNextFlush       = false;
    bool         failNextRename      = false;
    bool         reportHeldByOther   = false;

    //  WHICH failure the replace reports, because the reason is not
    //  interchangeable. A read-only target denies access and a caller must be
    //  told the image is write-protected; anything else is a different problem
    //  with a different fix, and a fake that answered one code for all of them
    //  would let a message naming the wrong cause pass.
    HRESULT      nextReplaceError    = E_FAIL;

    //  WHICH failure the write reports, for the same reason.
    HRESULT      nextWriteError      = E_FAIL;

    //  Every write to a path that contains this fails with nextWriteError,
    //  for as long as it is set: a folder that does not accept one kind of
    //  file, write after write.
    std::string  failWritesContaining;

    //  Every ReadAt with this offset in it fails, as a bad sector's does.
    std::optional<uint64_t>  badOffset;

    //  Set to make Stat report something different from what was recorded at
    //  read time, which is how the staleness check is exercised without a
    //  second process.
    bool         mutateStampOnNextStat = false;

    //  Each WriteAt changes the file's time, as on a real file system.
    bool         isTimeChangedByWrites = false;

    int          writeCount    = 0;
    int          replaceCount  = 0;
    int          removeCount   = 0;
    int          metadataCount = 0;
    int          flushCount    = 0;
    int          renameCount   = 0;

    //  The paths flushed, in order, so a test can see the temporary was made
    //  durable before it became the target.
    vector<std::string>  flushedPaths;

    //  What is on the storage, as opposed to in the cache. A write sets the
    //  file's size there with zeros for its bytes, as NTFS logs a file's size
    //  before its data; a flush copies the bytes there. SimulatePowerLoss puts the files
    //  back to it.
    PathMap<vector<Byte>>  durable;

    //  A file's attributes and permissions. A write starts a file with none;
    //  CopyFileMetadata copies them; a replace or rename moves them.
    struct Metadata
    {
        uint32_t     attributes = 0;
        std::string  permissions;

        bool  operator== (const Metadata &) const = default;
    };

    PathMap<Metadata>  metadata;

    //  Every write, metadata copy, flush, replace and rename, in order.
    vector<std::string>  operations;

    //  The power goes off: every file is what the storage has.
    void  SimulatePowerLoss();

    //  A file as it is after a flush, so it survives a power loss.
    void  SeedDurable (const std::string & path, const vector<Byte> & bytes);

    //  Whole reads and ranged reads, so a test can see how much was read.
    int       wholeReads   = 0;
    uint64_t  bytesReadAt  = 0;

    HRESULT  ReadAllBytes (const std::string & path, vector<Byte> & outBytes) override;

    //  A FAILED WRITE LEAVES A PARTIAL FILE BEHIND, deliberately, because that
    //  is what the platform does. A stream that fails partway has already
    //  created the file and put some of the bytes in it, so a substitute that
    //  fails cleanly would let a commit path that never cleans up after a
    //  failed write pass every test written against it -- the one shape those
    //  tests exist to catch.
    HRESULT  WriteAllBytes (const std::string & path, const vector<Byte> & bytes) override;

    //  In place, as the platform's does: the file must be there and long
    //  enough, or nothing changes.
    HRESULT  WriteAt (const std::string & path, uint64_t offset, std::span<const Byte> bytes) override;

    HRESULT  ReadAt (const std::string & path, uint64_t offset, std::span<Byte> outBytes) override;

    HRESULT  Stat (const std::string & path, FileStamp & outStamp) override;

    bool  Exists (const std::string & path) override;

    HRESULT  ListFiles (const std::string & folder, std::vector<std::string> & outNames) override;

    HRESULT  ListFolders (const std::string & folder, std::vector<std::string> & outNames) override;

    bool  IsFolder (const std::string & path) override;

    HRESULT  Remove (const std::string & path) override;

    HRESULT  CreateFolder (const std::string & path) override { createdFolders.push_back (path); return S_OK; }

    std::vector<std::string>  createdFolders;     // the path of each CreateFolder call, in order

    HRESULT  ReplaceAtomically (const std::string & tempPath, const std::string & targetPath) override;

    HRESULT  FlushToStorage (const std::string & path) override;

    HRESULT  SetReadOnly (const std::string & path, bool readOnly) override;

    std::map<std::string, bool>  readOnlyFiles;   // each SetReadOnly, by path

    HRESULT  SetHidden (const std::string & path, bool hidden) override;

    std::map<std::string, bool>  hiddenFiles;     // each file's hidden attribute, by path
    std::vector<std::string>     setHiddenPaths;  // the path of each SetHidden call, in order

    HRESULT  CopyFileMetadata (const std::string & fromPath, const std::string & toPath) override;

    HRESULT  RenameWithoutReplacing (const std::string & tempPath, const std::string & targetPath) override;

    //  A replace or rename: the file's bytes, its storage copy and its metadata
    //  move to the target name together.
    void  Move (const std::string & tempPath, const std::string & targetPath);

    //  The working directory a relative path resolves against: synthetic, so
    //  no test reads the process's.
    std::string  workingDirectory = "C:\\work";

    std::string  GetWorkingDirectory() const override;

    bool  IsHeldByAnotherProcess (const std::string & path) override;

    uintptr_t  GetFileSystemId() const override;

    HRESULT  WritePayloadToStandardOutput (const vector<Byte> & bytes) override;

    //  Convenience for the assertion that matters most on a failed write: the
    //  target must be byte-for-byte what it was, and nothing may be left over.
    bool  HasNoTemporaryFiles() const;
};
