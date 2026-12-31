#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FileStamp
//
//  What the staleness check compares. Recorded when an image is read and
//  re-verified immediately before a write commits, so a change that landed in
//  between is refused rather than overwritten.
//
////////////////////////////////////////////////////////////////////////////////

struct FileStamp
{
    uint64_t  sizeBytes    = 0;
    int64_t   modifiedUnix = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  IDiskFileIo
//
//  Everything the disk commands need from the platform, and nothing else.
//
//  The point of the seam is that every DECISION sits above it -- which file to
//  read, what to compute, whether the result is safe to commit, what to say
//  when it is not -- while only the syscalls sit below. That is what lets the
//  whole command path be exercised by tests, since the project's test assembly
//  does not link the console executable at all.
//
//  WRITING BINARY PAYLOAD TO THE PROCESS'S OWN OUTPUT IS PART OF THIS SEAM, and
//  that is deliberate rather than tidy-minded. On this platform a process's
//  standard output is opened in TEXT mode, so the runtime rewrites every 0x0A
//  byte on its way out as 0x0D 0x0A. Extracting a binary that happens to
//  contain 0x0A would then produce a file one byte longer per occurrence, with
//  bytes injected that were never on the disk -- reporting success while
//  handing back something different from what was asked for.
//
//  A test seam cannot catch that on its own: the substitute records the correct
//  bytes in memory and passes, because the corruption happens in the runtime
//  BELOW the seam and only in real use. So the mode decision is made in ONE
//  place -- the platform implementation of this interface -- rather than at each
//  call site, where the second one would eventually be written without it.
//
//  Diagnostics and listings deliberately do NOT come through here. They are
//  text, they WANT the platform's line-ending translation, and routing them
//  through a binary sink would strip the very translation that makes them read
//  correctly in a terminal.
//
////////////////////////////////////////////////////////////////////////////////

class IDiskFileIo
{
public:
    virtual ~IDiskFileIo () = default;

    virtual HRESULT  ReadAllBytes  (const std::string & path, std::vector<Byte> & outBytes) = 0;
    virtual HRESULT  WriteAllBytes (const std::string & path, const std::vector<Byte> & bytes) = 0;

    //  The bytes written over the file's at offset, in place, in a file that is
    //  there already and long enough to have them; for a drive served a block
    //  at a time, where rewriting the whole image for each block is too slow.
    virtual HRESULT  WriteAt       (const std::string & path, uint64_t offset, std::span<const Byte> bytes) = 0;
    virtual HRESULT  ReadAt        (const std::string & path, uint64_t offset, std::span<Byte> outBytes) = 0;

    //  Size and modification time, for the read-then-commit staleness check.
    virtual HRESULT  Stat          (const std::string & path, FileStamp & outStamp) = 0;

    virtual bool     Exists        (const std::string & path) = 0;
    virtual HRESULT  Remove        (const std::string & path) = 0;

    //  Makes a folder and the ones above it. A folder that exists is a
    //  success, and so is any folder on a store with none.
    virtual HRESULT  CreateFolder  (const std::string & path) { (void) path; return S_OK; }

    //  The names of the files in a folder, without its subfolders.
    virtual HRESULT  ListFiles     (const std::string & folder, std::vector<std::string> & outNames) = 0;

    //  The names of a folder's subfolders.
    virtual HRESULT  ListFolders   (const std::string & folder, std::vector<std::string> & outNames) { (void) folder; outNames.clear(); return S_OK; }
    virtual bool     IsFolder      (const std::string & path) { (void) path; return false; }

    //  The file's read-only attribute, which Casso reads as a write-protected
    //  disk; a store with no attributes takes it as done.
    virtual HRESULT  SetReadOnly   (const std::string & path, bool readOnly) { (void) path; (void) readOnly; return S_OK; }

    //  The file's hidden attribute; a store with no attributes takes it as done.
    virtual HRESULT  SetHidden     (const std::string & path, bool hidden) { (void) path; (void) hidden; return S_OK; }

    //  Replaces the target with the temporary in one step, so the target is
    //  either the old file or the new one. DurableCommit flushes the temporary
    //  first, so the new one's bytes survive a power cut.
    virtual HRESULT  ReplaceAtomically (const std::string & tempPath,
                                        const std::string & targetPath) = 0;

    //  Makes a written file's contents durable: they are on the storage, not
    //  only in the system's cache, when this returns.
    virtual HRESULT  FlushToStorage         (const std::string & path) = 0;

    //  Gives the new file what the old one had beyond its bytes: the hidden,
    //  system and not-content-indexed attributes, the creation time, and the
    //  access control list when it is protected or has entries of its own.
    virtual HRESULT  CopyFileMetadata       (const std::string & fromPath, const std::string & toPath) = 0;

    //  Moves the temporary to the target name only if nothing is there yet,
    //  failing with ERROR_ALREADY_EXISTS otherwise.
    virtual HRESULT  RenameWithoutReplacing (const std::string & tempPath, const std::string & targetPath) = 0;

    //  Opens the target for exclusive access and reports whether anything else
    //  already holds it. Best-effort by nature: it catches another TOOL, and
    //  cannot catch this emulator, which holds no handle on a mounted image.
    virtual bool     IsHeldByAnotherProcess (const std::string & path) = 0;

    //  The process's working directory, which a relative path on the command
    //  line is resolved against.
    virtual std::string  GetWorkingDirectory () const = 0;

    //  Open and close a batch of changes, such as a copy of many files. While
    //  a batch is open, a store that rebuilds a large file for each change
    //  can cache the changed file in memory and write it at the end of the
    //  outermost batch. For a store that writes each change through, both
    //  calls do nothing.
    virtual void     BeginBatch () {}
    virtual HRESULT  EndBatch   () { return S_OK; }

    //  Payload bytes to the process's own output, byte-for-byte. See the note
    //  above on why this belongs to the seam rather than to the caller.
    virtual HRESULT  WritePayloadToStandardOutput (const std::vector<Byte> & bytes) = 0;

    //  The file system the paths are on, so a path is attached to one drive
    //  at a time on each file system: zero for the host's, which every
    //  instance shares. Each file system in memory is a different one.
    virtual uintptr_t  GetFileSystemId () const { return 0; }
};
