#pragma once

#include "Pch.h"

#include "CassoLink/FullSend/FullSendManifest.h"
#include "Devices/Disk/IDiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile
//
//  A Full Send folder's manifest.fullsend, updated for renames, moves and
//  copies made in Casso Explorer, so the manifest lists each image in the
//  folder by its current name.
//
////////////////////////////////////////////////////////////////////////////////

class FullSendManifestFile
{
public:
    //  Each image's name in the folder it came from and in the one it is in.
    using Names = std::vector<std::pair<std::string, std::string>>;

    //  A file in `folder` renamed from oldName to newName. A folder with no
    //  manifest, or a manifest with no row for the old name, is left as it
    //  is. A manifest that can't be parsed fails with ERROR_INVALID_DATA and
    //  is not written.
    static HRESULT  NoteRename  (IDiskFileIo & fileIo, const std::string & folder, const std::string & oldName, const std::string & newName);

    //  The boot result and file-system verdict of a file in `folder`,
    //  written to its row, and the row returned in outRow as it was before.
    //  A folder with no manifest, or no row for the file, is left as it is,
    //  and outRow has no file.
    static HRESULT  NoteBoot    (IDiskFileIo & fileIo, const std::string & folder, const std::string & name, const std::string & boot, const std::string & fsCheck, FullSendRow & outRow);

    //  A raw capture in `folder` whose manifest row has it under oldName,
    //  renamed to newName in the folder and the manifest, and its reads
    //  beside it when it has them. outRenamed is false, and nothing changes,
    //  for a file with no raw capture's row, or when newName exists.
    static HRESULT  RenameCapture (IDiskFileIo & fileIo, const std::string & folder, const std::string & oldName, const std::string & newName, bool & outRenamed);

    //  A raw capture's reads file, foo.reads or the older foo.woz.reads,
    //  renamed to follow its image, which is renamed already. Another
    //  capture's reads with the new name are renamed out of the way.
    static void     RenameReads (IDiskFileIo & fileIo, const std::string & oldImage, const std::string & newImage);

    //  A file in `folder` deleted: what NoteDelete removed and changed is
    //  returned, for NoteRestore when the file is restored. Each writes the
    //  manifest only when it changes it.
    static HRESULT  NoteDelete  (IDiskFileIo & fileIo, const std::string & folder, const std::string & name, FullSendRemoval & outRemoval);
    static HRESULT  NoteRestore (IDiskFileIo & fileIo, const std::string & folder, const FullSendRemoval & removal);

    //  Images moved or copied from one folder to another: their rows are
    //  added to toFolder's manifest, which is created if missing, and after a
    //  move are removed from fromFolder's. With no row for any of the
    //  images, neither manifest is written. outIsCreated is whether toFolder's
    //  was created, even when the call fails after that. outIsReduced is
    //  whether rows were removed from fromFolder's.
    static HRESULT  NoteTransfer (IDiskFileIo & fileIo, const std::string & fromFolder, const std::string & toFolder, const Names & names, bool isMove, bool * outIsCreated = nullptr, bool * outIsReduced = nullptr);

    //  Whether a folder has a manifest with no rows. False for one that can't
    //  be read.
    static bool     HasEmptyManifest (IDiskFileIo & fileIo, const std::string & folder);

    //  The files that a folder's manifest has rows for.
    static HRESULT  ListImages (IDiskFileIo & fileIo, const std::string & folder, std::vector<std::string> & outNames);

    //  The reads file of a raw capture that has been moved or copied to
    //  newImage, moved or copied beside it. Another capture's reads with the
    //  new name are renamed out of the way, even when `reads` doesn't exist.
    //  outReads is the file beside newImage, or empty with none.
    static HRESULT  TransferReads (IDiskFileIo & fileIo, const std::string & reads, const std::string & newImage, bool isMove, std::string & outReads);

    //  The path of a raw capture's reads file, in the older form when only
    //  that one exists.
    static std::string  FindReads (IDiskFileIo & fileIo, const std::string & image);

    //  The fingerprint of the row of a file in `folder`, and whether the row
    //  is a raw capture's. Empty with no manifest or no row for the file.
    static HRESULT  FindFingerprint (IDiskFileIo & fileIo, const std::string & folder, const std::string & name, std::string & outFingerprint, bool & outIsRawCapture);

    //  The manifest written to path, and hidden when the file is new. A write
    //  that fails because another process has the file open is repeated after
    //  a short sleep, up to s_kWriteTries writes in all.
    static HRESULT  Write (IDiskFileIo & fileIo, const std::string & path, const FullSendManifest & manifest, uint64_t commitTag);

    static constexpr int    s_kWriteTries   = 5;
    static constexpr DWORD  s_kWriteRetryMs = 200;

    //  The sleep between writes; a test replaces it to run without one.
    static inline std::function<void (DWORD)>  s_sleep = [] (DWORD ms) { Sleep (ms); };

private:
    //  An image moved or copied, with its rows from the first folder.
    struct Transferred
    {
        std::string        from;
        std::string        to;
        FullSendImageRows  image;
    };

    static HRESULT      MoveReadsAside    (IDiskFileIo & fileIo, const std::string & image);
    static HRESULT      CopyReads         (IDiskFileIo & fileIo, const std::string & from, const std::string & to);
    static bool         HasSameBytes      (IDiskFileIo & fileIo, const std::string & a, const std::string & b);
    static HRESULT      ReadTransferred   (IDiskFileIo & fileIo, const std::string & folder, const Names & names, bool isSameFolder, std::vector<Transferred> & outImages);
    static HRESULT      AddTransferred    (IDiskFileIo & fileIo, const std::string & folder, const std::vector<Transferred> & images, bool & outIsCreated);
    static HRESULT      RemoveTransferred (IDiskFileIo & fileIo, const std::string & folder, const std::vector<Transferred> & images, bool & outIsReduced);
    static std::string  FindFreeName      (IDiskFileIo & fileIo, const std::string & folder, const FullSendManifest & manifest, const std::string & name);
    static HRESULT      Read              (IDiskFileIo & fileIo, const std::string & path, FullSendManifest & outManifest, bool & outExists);
    static HRESULT      Write             (IDiskFileIo & fileIo, const std::string & path, const FullSendManifest & manifest);
};