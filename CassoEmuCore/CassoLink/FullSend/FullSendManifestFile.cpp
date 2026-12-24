#include "Pch.h"

#include "CassoLink/FullSend/FullSendManifestFile.h"
#include "CassoLink/FullSend/FullSendFolder.h"
#include "Devices/Disk/DurableCommit.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::NoteRename
//
//  Each change is made under the folder's lock, as a session sending to the
//  folder reads the manifest again before each disk and writes it after.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::NoteRename (IDiskFileIo & fileIo, const std::string & folder, const std::string & oldName, const std::string & newName)
{
    HRESULT           hr      = S_OK;
    std::string       path    = folder + "\\" + FullSendManifest::kFileName;
    FullSendManifest  manifest;
    bool              exists  = false;
    bool              changed = false;
    std::lock_guard   lock (FullSendFolder::GetLock (folder));



    hr = Read (fileIo, path, manifest, exists);
    CHR (hr);
    BAIL_OUT_IF (!exists, S_OK);

    changed = manifest.RenameImage (oldName, newName);
    BAIL_OUT_IF (!changed, S_OK);

    hr = Write (fileIo, path, manifest);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::NoteBoot
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::NoteBoot (IDiskFileIo & fileIo, const std::string & folder, const std::string & name, const std::string & boot, const std::string & fsCheck, FullSendRow & outRow)
{
    HRESULT           hr      = S_OK;
    std::string       path    = folder + "\\" + FullSendManifest::kFileName;
    FullSendManifest  manifest;
    bool              exists  = false;
    bool              changed = false;
    std::lock_guard   lock (FullSendFolder::GetLock (folder));



    outRow = FullSendRow();

    hr = Read (fileIo, path, manifest, exists);
    CHR (hr);
    BAIL_OUT_IF (!exists, S_OK);

    for (const FullSendRow & row : manifest.GetRows())
    {
        outRow = _stricmp (row.file.c_str(), name.c_str()) == 0 ? row : outRow;
    }

    changed = manifest.SetBoot (name, boot, fsCheck);
    BAIL_OUT_IF (!changed, S_OK);

    hr = Write (fileIo, path, manifest);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::RenameCapture
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::RenameCapture (IDiskFileIo & fileIo, const std::string & folder, const std::string & oldName, const std::string & newName, bool & outRenamed)
{
    HRESULT           hr       = S_OK;
    std::string       path     = folder + "\\" + FullSendManifest::kFileName;
    std::string       oldPath  = folder + "\\" + oldName;
    std::string       newPath  = folder + "\\" + newName;
    FullSendManifest  manifest;
    bool              exists   = false;
    bool              isListed = false;
    std::lock_guard   lock (FullSendFolder::GetLock (folder));



    outRenamed = false;

    hr = Read (fileIo, path, manifest, exists);
    CHR (hr);
    BAIL_OUT_IF (!exists, S_OK);

    isListed = std::any_of (manifest.GetRows().begin(), manifest.GetRows().end(), [&oldName] (const FullSendRow & row)
    {
        return row.status == FullSendManifest::kStatusRawCapture && _stricmp (row.file.c_str(), oldName.c_str()) == 0;
    });

    BAIL_OUT_IF (!isListed || !fileIo.Exists (oldPath) || fileIo.Exists (newPath), S_OK);

    hr = fileIo.RenameWithoutReplacing (oldPath, newPath);
    CHR (hr);

    RenameReads (fileIo, oldPath, newPath);

    manifest.RenameImage (oldName, newName);

    hr = Write (fileIo, path, manifest);
    CHR (hr);

    outRenamed = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::RenameReads
//
//  A WOZ's reads file is renamed with it. A sector image has no reads, so
//  foo.dsk's rename doesn't touch foo.woz's. One with the old
//  foo.woz.reads name is renamed to the foo.reads form. A failed rename is
//  ignored, since the image is renamed already.
//
//  No image had the new name, so a reads file with that name is from a
//  capture whose image was deleted or moved. It is renamed first, even when
//  this image has no reads, so the image isn't beside another disk's reads.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendManifestFile::RenameReads (IDiskFileIo & fileIo, const std::string & oldImage, const std::string & newImage)
{
    HRESULT      hr       = S_OK;
    std::string  newReads = FullSendFolder::GetReadsName (newImage);
    std::string  oldReads = FullSendFolder::GetReadsName (oldImage);
    bool         isRaw    = FullSendFolder::IsRawCapture (oldImage);
    bool         isTaken  = false;



    BAIL_OUT_IF (!isRaw, S_OK);

    isTaken = FullSendFolder::IsRawCapture (newImage) && _stricmp (oldReads.c_str(), newReads.c_str()) != 0 && fileIo.Exists (newReads);

    if (isTaken)
    {
        hr = MoveReadsAside (fileIo, newImage);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (!fileIo.Exists (oldReads))
    {
        oldReads = FullSendFolder::GetOldReadsName (oldImage);
    }

    BAIL_OUT_IF (!fileIo.Exists (oldReads) || fileIo.Exists (newReads), S_OK);

    hr = fileIo.RenameWithoutReplacing (oldReads, newReads);
    IGNORE_RETURN_VALUE (hr, S_OK);

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::MoveReadsAside
//
//  foo.reads is renamed to foo (2).reads, or the first number that neither a
//  reads file nor a raw capture has.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::MoveReadsAside (IDiskFileIo & fileIo, const std::string & image)
{
    HRESULT      hr    = S_OK;
    std::string  reads = FullSendFolder::GetReadsName (image);
    std::string  stem  = reads.substr (0, reads.size() - strlen (FullSendFolder::kReadsExtension));
    std::string  free;



    for (int n = 2; free.empty() || fileIo.Exists (free + FullSendFolder::kReadsExtension) || fileIo.Exists (free + FullSendFolder::kRawExtension); n++)
    {
        free = std::format ("{} ({})", stem, n);
    }

    hr = fileIo.RenameWithoutReplacing (reads, free + FullSendFolder::kReadsExtension);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::NoteDelete
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::NoteDelete (IDiskFileIo & fileIo, const std::string & folder, const std::string & name, FullSendRemoval & outRemoval)
{
    HRESULT           hr      = S_OK;
    std::string       path    = folder + "\\" + FullSendManifest::kFileName;
    FullSendManifest  manifest;
    bool              exists  = false;
    std::lock_guard   lock (FullSendFolder::GetLock (folder));



    outRemoval = FullSendRemoval();

    hr = Read (fileIo, path, manifest, exists);
    CHR (hr);
    BAIL_OUT_IF (!exists, S_OK);

    outRemoval = manifest.RemoveImage (name);
    BAIL_OUT_IF (outRemoval.IsEmpty(), S_OK);

    hr = Write (fileIo, path, manifest);
    CHRF (hr, outRemoval = FullSendRemoval());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::NoteRestore
//
//  A folder whose manifest was deleted as well gets a new one with the rows.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::NoteRestore (IDiskFileIo & fileIo, const std::string & folder, const FullSendRemoval & removal)
{
    HRESULT           hr      = S_OK;
    std::string       path    = folder + "\\" + FullSendManifest::kFileName;
    FullSendManifest  manifest;
    bool              exists  = false;
    std::lock_guard   lock (FullSendFolder::GetLock (folder));



    BAIL_OUT_IF (removal.IsEmpty(), S_OK);

    hr = Read (fileIo, path, manifest, exists);
    CHR (hr);

    manifest.RestoreRows (removal);

    hr = Write (fileIo, path, manifest);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::NoteTransfer
//
//  The rows are added before they are removed, and each folder's lock is taken
//  alone. After a failure in between, both manifests have the rows.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::NoteTransfer (IDiskFileIo & fileIo, const std::string & fromFolder, const std::string & toFolder, const Names & names, bool isMove, bool * outIsCreated, bool * outIsReduced)
{
    HRESULT                   hr           = S_OK;
    bool                      isSameFolder = _stricmp (fromFolder.c_str(), toFolder.c_str()) == 0;
    bool                      isCreated    = false;
    bool                      isReduced    = false;
    std::vector<Transferred>  images;



    BAIL_OUT_IF (isMove && isSameFolder, S_OK);

    hr = ReadTransferred (fileIo, fromFolder, names, isSameFolder, images);
    CHR (hr);
    BAIL_OUT_IF (images.empty(), S_OK);

    hr = AddTransferred (fileIo, toFolder, images, isCreated);
    CHR (hr);
    BAIL_OUT_IF (!isMove, S_OK);

    hr = RemoveTransferred (fileIo, fromFolder, images, isReduced);
    CHR (hr);

Error:
    if (outIsCreated != nullptr)
    {
        *outIsCreated = isCreated;
    }

    if (outIsReduced != nullptr)
    {
        *outIsReduced = isReduced;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::ReadTransferred
//
//  In order of sequence, so an image is added before a duplicate of it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::ReadTransferred (IDiskFileIo & fileIo, const std::string & folder, const Names & names, bool isSameFolder, std::vector<Transferred> & outImages)
{
    HRESULT           hr     = S_OK;
    std::string       path   = folder + "\\" + FullSendManifest::kFileName;
    FullSendManifest  manifest;
    bool              exists = false;
    std::lock_guard   lock (FullSendFolder::GetLock (folder));



    outImages.clear();

    hr = Read (fileIo, path, manifest, exists);
    CHR (hr);
    BAIL_OUT_IF (!exists, S_OK);

    for (const auto & [from, to] : names)
    {
        Transferred  image = { from, to, manifest.GetImageRows (from) };

        //  A copy beside its original is one more file, not one more read of
        //  the disk.
        if (isSameFolder)
        {
            std::erase_if (image.image.rows, [] (const FullSendRow & row) { return row.file.empty(); });
        }

        if (!image.image.IsEmpty())
        {
            outImages.push_back (std::move (image));
        }
    }

    std::stable_sort (outImages.begin(), outImages.end(), [] (const Transferred & a, const Transferred & b)
    {
        return a.image.rows.front().sequence < b.image.rows.front().sequence;
    });

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::AddTransferred
//
//  A row there already for a different file with an image's new name, as for a
//  file that was replaced or deleted, gets a name with a number that no file
//  and no row has. The disk stays listed, and its row isn't taken for the new
//  image's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::AddTransferred (IDiskFileIo & fileIo, const std::string & folder, const std::vector<Transferred> & images, bool & outIsCreated)
{
    HRESULT           hr      = S_OK;
    std::string       path    = folder + "\\" + FullSendManifest::kFileName;
    FullSendManifest  manifest;
    bool              exists  = false;
    bool              changed = false;
    std::lock_guard   lock (FullSendFolder::GetLock (folder));



    outIsCreated = false;

    hr = Read (fileIo, path, manifest, exists);
    CHR (hr);

    for (const Transferred & added : images)
    {
        std::string  original;

        if (manifest.HasSameImageRow (added.to, added.image))
        {
            continue;
        }

        if (manifest.HasImageRow (added.to))
        {
            manifest.RenameImage (added.to, FindFreeName (fileIo, folder, manifest, added.to));
        }

        for (const FullSendRow & row : manifest.GetRows())
        {
            if (original.empty() && !row.file.empty() && !row.hash.empty() && row.hash == added.image.hash && fileIo.Exists (folder + "\\" + row.file))
            {
                original = row.file;
            }
        }

        manifest.AddImageRows (added.image, added.to, original);
        changed = true;
    }

    BAIL_OUT_IF (!changed, S_OK);

    hr = Write (fileIo, path, manifest);
    CHR (hr);

    outIsCreated = !exists;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::RemoveTransferred
//
//  A duplicate in the folder becomes the original when the image it repeats is
//  moved, as when that image is deleted.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::RemoveTransferred (IDiskFileIo & fileIo, const std::string & folder, const std::vector<Transferred> & images, bool & outIsReduced)
{
    HRESULT           hr      = S_OK;
    std::string       path    = folder + "\\" + FullSendManifest::kFileName;
    FullSendManifest  manifest;
    bool              exists  = false;
    bool              changed = false;
    std::lock_guard   lock (FullSendFolder::GetLock (folder));



    outIsReduced = false;

    hr = Read (fileIo, path, manifest, exists);
    CHR (hr);
    BAIL_OUT_IF (!exists, S_OK);

    for (const Transferred & moved : images)
    {
        if (manifest.HasSameImageRow (moved.from, moved.image))
        {
            manifest.RemoveImage (moved.from);
            changed = true;
        }
    }

    BAIL_OUT_IF (!changed, S_OK);

    hr = Write (fileIo, path, manifest);
    CHR (hr);

    outIsReduced = true;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::FindFreeName
//
//  0003 (2).dsk for 0003.dsk, or the first number that no file and no row has.
//
////////////////////////////////////////////////////////////////////////////////

std::string FullSendManifestFile::FindFreeName (IDiskFileIo & fileIo, const std::string & folder, const FullSendManifest & manifest, const std::string & name)
{
    std::filesystem::path  file (name);
    std::string            stem      = file.stem().string();
    std::string            extension = file.extension().string();
    std::string            free;



    for (int n = 2; free.empty() || fileIo.Exists (folder + "\\" + free) || manifest.HasImageRow (free); n++)
    {
        free = std::format ("{} ({}){}", stem, n, extension);
    }

    return free;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::ListImages
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::ListImages (IDiskFileIo & fileIo, const std::string & folder, std::vector<std::string> & outNames)
{
    HRESULT           hr     = S_OK;
    std::string       path   = folder + "\\" + FullSendManifest::kFileName;
    FullSendManifest  manifest;
    bool              exists = false;
    std::lock_guard   lock (FullSendFolder::GetLock (folder));



    outNames.clear();

    hr = Read (fileIo, path, manifest, exists);
    CHR (hr);

    for (const FullSendRow & row : manifest.GetRows())
    {
        if (!row.file.empty())
        {
            outNames.push_back (row.file);
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::HasEmptyManifest
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendManifestFile::HasEmptyManifest (IDiskFileIo & fileIo, const std::string & folder)
{
    HRESULT           hr      = S_OK;
    std::string       path    = folder + "\\" + FullSendManifest::kFileName;
    FullSendManifest  manifest;
    bool              exists  = false;
    bool              isEmpty = false;
    std::lock_guard   lock (FullSendFolder::GetLock (folder));



    hr = Read (fileIo, path, manifest, exists);
    CHR (hr);

    isEmpty = exists && manifest.GetRows().empty();

Error:
    return isEmpty;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::FindReads
//
////////////////////////////////////////////////////////////////////////////////

std::string FullSendManifestFile::FindReads (IDiskFileIo & fileIo, const std::string & image)
{
    std::string  reads = FullSendFolder::GetReadsName (image);
    std::string  older = FullSendFolder::GetOldReadsName (image);



    return (!fileIo.Exists (reads) && fileIo.Exists (older)) ? older : reads;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::TransferReads
//
//  A file can't be renamed to another drive, so there the reads are copied,
//  and then removed from where they were.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::TransferReads (IDiskFileIo & fileIo, const std::string & reads, const std::string & newImage, bool isMove, std::string & outReads)
{
    HRESULT      hr        = S_OK;
    std::string  newReads  = FullSendFolder::GetReadsName (newImage);
    bool         isRaw     = FullSendFolder::IsRawCapture (newImage);
    bool         hasReads  = fileIo.Exists (reads);
    bool         isTaken   = fileIo.Exists (newReads);
    bool         isInPlace = _stricmp (reads.c_str(), newReads.c_str()) == 0;
    bool         isCopied  = false;



    outReads.clear();

    BAIL_OUT_IF (!isRaw, S_OK);

    BAIL_OUT_IF (isInPlace, S_OK);

    isCopied = hasReads && isTaken && HasSameBytes (fileIo, reads, newReads);

    if (isTaken && !isCopied)
    {
        hr = MoveReadsAside (fileIo, newImage);
        CHR (hr);
    }

    BAIL_OUT_IF (!hasReads, S_OK);

    if (isMove && !isCopied)
    {
        hr = fileIo.RenameWithoutReplacing (reads, newReads);
        BAIL_OUT_IF (SUCCEEDED (hr), S_OK);
    }

    if (!isCopied)
    {
        hr = CopyReads (fileIo, reads, newReads);
        CHR (hr);
    }

    if (isMove)
    {
        hr = fileIo.Remove (reads);
        CHR (hr);
    }

Error:
    if (SUCCEEDED (hr) && isRaw && hasReads)
    {
        outReads = newReads;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::CopyReads
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::CopyReads (IDiskFileIo & fileIo, const std::string & from, const std::string & to)
{
    HRESULT               hr = S_OK;
    std::vector<Byte>     bytes;
    CommitPlan::Progress  progress;



    hr = fileIo.ReadAllBytes (from, bytes);
    CHR (hr);

    hr = DurableCommit::Commit (fileIo, to, bytes, GetTickCount64(), CommitMode::CreateNew, progress);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::HasSameBytes
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendManifestFile::HasSameBytes (IDiskFileIo & fileIo, const std::string & a, const std::string & b)
{
    HRESULT            hr     = S_OK;
    FileStamp          stampA;
    FileStamp          stampB;
    std::vector<Byte>  bytesA;
    std::vector<Byte>  bytesB;
    bool               isSame = false;



    hr = fileIo.Stat (a, stampA);
    CHR (hr);

    hr = fileIo.Stat (b, stampB);
    CHR (hr);
    BAIL_OUT_IF (stampA.sizeBytes != stampB.sizeBytes, S_OK);

    hr = fileIo.ReadAllBytes (a, bytesA);
    CHR (hr);

    hr = fileIo.ReadAllBytes (b, bytesB);
    CHR (hr);

    isSame = bytesA == bytesB;

Error:
    return isSame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::FindFingerprint
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::FindFingerprint (IDiskFileIo & fileIo, const std::string & folder, const std::string & name, std::string & outFingerprint, bool & outIsRawCapture)
{
    HRESULT           hr      = S_OK;
    std::string       path    = folder + "\\" + FullSendManifest::kFileName;
    FullSendManifest  manifest;
    bool              exists  = false;
    std::lock_guard   lock (FullSendFolder::GetLock (folder));



    outFingerprint.clear();
    outIsRawCapture = false;

    hr = Read (fileIo, path, manifest, exists);
    CHR (hr);
    BAIL_OUT_IF (!exists, S_OK);

    for (const FullSendRow & row : manifest.GetRows())
    {
        if (_stricmp (row.file.c_str(), name.c_str()) == 0)
        {
            outFingerprint  = row.fingerprint;
            outIsRawCapture = row.status == FullSendManifest::kStatusRawCapture;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::Read
//
//  A folder with no manifest reads as an empty one, with outExists false.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::Read (IDiskFileIo & fileIo, const std::string & path, FullSendManifest & outManifest, bool & outExists)
{
    HRESULT            hr    = S_OK;
    std::vector<Byte>  bytes;



    outExists = fileIo.Exists (path);
    BAIL_OUT_IF (!outExists, S_OK);

    hr = fileIo.ReadAllBytes (path, bytes);
    CHR (hr);

    hr = outManifest.Parse (bytes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::Write
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::Write (IDiskFileIo & fileIo, const std::string & path, const FullSendManifest & manifest)
{
    return Write (fileIo, path, manifest, GetTickCount64());
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendManifestFile::Write
//
//  Another process with the manifest open, such as a file indexer or a
//  second Casso, fails a write with access denied or a sharing violation
//  for a moment. Any other failure returns at once.
//
//  The manifest isn't meant to be edited, so a new one is hidden from the
//  folder's listing. A later write copies the attribute from the file it replaces, so a
//  manifest the user made visible stays visible.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT FullSendManifestFile::Write (IDiskFileIo & fileIo, const std::string & path, const FullSendManifest & manifest, uint64_t commitTag)
{
    HRESULT               hr      = S_OK;
    HRESULT               hideHr  = S_OK;
    std::vector<Byte>     bytes   = manifest.Format();
    bool                  isNew   = !fileIo.Exists (path);
    bool                  isBusy  = false;
    CommitPlan::Progress  progress;



    for (int attempt = 1; attempt <= s_kWriteTries; attempt++)
    {
        hr     = DurableCommit::Commit (fileIo, path, bytes, commitTag, CommitMode::Replace, progress);
        isBusy = hr == HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED) || hr == HRESULT_FROM_WIN32 (ERROR_SHARING_VIOLATION) || hr == HRESULT_FROM_WIN32 (ERROR_LOCK_VIOLATION);

        if (!isBusy || attempt == s_kWriteTries)
        {
            break;
        }

        s_sleep (s_kWriteRetryMs);
    }

    if (SUCCEEDED (hr) && isNew)
    {
        hideHr = fileIo.SetHidden (path, true);
        IGNORE_RETURN_VALUE (hideHr, S_OK);
    }

    return hr;
}