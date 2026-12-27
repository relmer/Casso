#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerManifestSync.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/FullSend/FullSendDisk.h"
#include "CassoLink/FullSend/FullSendFolder.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "DiskCheck/GivenNames.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::ExplorerManifestSync
//
////////////////////////////////////////////////////////////////////////////////

ExplorerManifestSync::ExplorerManifestSync (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::NoteRename
//
//  An image's reads file is renamed with it, in any folder. An image renamed
//  in a Full Send folder is renamed in its manifest as well, and the name is stored for its disk's fingerprint, for a later
//  capture of the disk, and in each Full Send window, at once. A manifest
//  that can't be updated doesn't undo the rename.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerManifestSync::NoteRename (const std::wstring & oldPath, const std::wstring & newName)
{
    std::filesystem::path    old (oldPath);
    IDiskFileIo            & io          = m_context.browser.GetOperations().GetFileIo();
    std::string              folder      = TextEncoding::WideToNarrow (old.parent_path().wstring());
    std::string              name        = TextEncoding::WideToNarrow (newName);
    std::string              fingerprint;
    bool                     isRaw       = false;
    HRESULT                  hr          = FullSendManifestFile::NoteRename (io, folder, TextEncoding::WideToNarrow (old.filename().wstring()), name);



    IGNORE_RETURN_VALUE (hr, S_OK);

    FullSendManifestFile::RenameReads (io, TextEncoding::WideToNarrow (oldPath), TextEncoding::WideToNarrow ((old.parent_path() / newName).wstring()));

    hr = FullSendManifestFile::FindFingerprint (io, folder, name, fingerprint, isRaw);

    if (SUCCEEDED (hr) && !fingerprint.empty() && m_context.app.givenNames != nullptr)
    {
        hr = m_context.app.givenNames->Set (fingerprint, GivenNames::GetGivenPart (name));
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    if (SUCCEEDED (hr) && !fingerprint.empty() && m_context.app.links != nullptr)
    {
        RenameInFullSend (TextEncoding::WideToNarrow (old.filename().wstring()), name);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::RenameInFullSend
//
//  Each connection's Full Send window, running or ended, takes the new name.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerManifestSync::RenameInFullSend (const std::string & oldName, const std::string & newName)
{
    for (const LinkTreeEntry & entry : m_context.app.links->BuildTreeEntries())
    {
        CassoLinkSession  * session = m_context.app.links->GetSession (TextEncoding::WideToNarrow (entry.name));

        if (session != nullptr)
        {
            session->RenameFullSendFile (oldName, newName);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::NoteDeletes
//
//  A path whose file exists was not deleted, as when the user canceled
//  Windows' confirmation. After an undo, a manifest with no rows is left in
//  the folder, since the folder may have had one before the operation.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerManifestSync::NoteDeletes (const std::vector<std::wstring> & paths, bool isUndo)
{
    IDiskFileIo                & io      = m_context.browser.GetOperations().GetFileIo();
    std::vector<std::wstring>    reduced;



    for (const std::wstring & path : paths)
    {
        std::filesystem::path  file (path);
        RemovedRows            removed;
        std::wstring           key  = path;
        HRESULT                hr   = S_OK;

        if (io.Exists (TextEncoding::WideToNarrow (path)))
        {
            continue;
        }

        removed.folder = TextEncoding::WideToNarrow (file.parent_path().wstring());

        hr = FullSendManifestFile::NoteDelete (io, removed.folder, TextEncoding::WideToNarrow (file.filename().wstring()), removed.removal);
        IGNORE_RETURN_VALUE (hr, S_OK);

        std::transform (key.begin(), key.end(), key.begin(), towlower);

        if (!removed.removal.IsEmpty())
        {
            reduced.push_back (GetManifestPath (removed.folder));
            m_removedRows[key] = std::move (removed);
        }
    }

    if (!isUndo)
    {
        RecycleEmpty (reduced);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::NoteRestores
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerManifestSync::NoteRestores (const std::vector<std::wstring> & paths)
{
    IDiskFileIo  & io = m_context.browser.GetOperations().GetFileIo();



    for (const std::wstring & path : paths)
    {
        std::wstring  key   = path;
        HRESULT       hr    = S_OK;

        std::transform (key.begin(), key.end(), key.begin(), towlower);

        auto  found = m_removedRows.find (key);

        if (found == m_removedRows.end())
        {
            continue;
        }

        hr = FullSendManifestFile::NoteRestore (io, found->second.folder, found->second.removal);
        IGNORE_RETURN_VALUE (hr, S_OK);

        m_removedRows.erase (found);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::NoteTransfers
//
//  After an undo, a manifest with no rows is left in the folder, as in
//  NoteDeletes.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> ExplorerManifestSync::NoteTransfers (IShellItemVerbs::PasteResult & ioPasted, bool isUndo)
{
    std::vector<std::wstring>  reduced;
    std::vector<std::wstring>  created = UpdateManifests (ioPasted, reduced);



    if (!isUndo)
    {
        RecycleEmpty (reduced);
    }

    return created;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::UpdateManifests
//
//  Only a file that is at its new path, and after a move no longer at its old
//  one, has been transferred. A folder's contents aren't in the result, so its
//  manifest moves with it as any other file does.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> ExplorerManifestSync::UpdateManifests (IShellItemVerbs::PasteResult & ioPasted, std::vector<std::wstring> & ioReduced)
{
    IDiskFileIo                                                                 & io      = m_context.browser.GetOperations().GetFileIo();
    size_t                                                                        count   = (std::min) (ioPasted.sources.size(), ioPasted.created.size());
    std::map<std::pair<std::string, std::string>, FullSendManifestFile::Names>    folders;
    std::vector<std::wstring>                                                     created;



    for (size_t i = 0; i < count; i++)
    {
        std::string  from = TextEncoding::WideToNarrow (ioPasted.sources[i]);
        std::string  to   = TextEncoding::WideToNarrow (ioPasted.created[i]);

        if (from.empty() || IsSamePath (from, to) || !io.Exists (to) || (ioPasted.moved && io.Exists (from)))
        {
            continue;
        }

        folders[{ GetFolder (from), GetFolder (to) }].emplace_back (GetName (from), GetName (to));

        if (FullSendFolder::IsRawCapture (from))
        {
            TransferReads (ioPasted, i);
        }
    }

    for (const auto & [folder, names] : folders)
    {
        bool     isCreated = false;
        bool     isReduced = false;
        HRESULT  hr        = FullSendManifestFile::NoteTransfer (io, folder.first, folder.second, names, ioPasted.moved, &isCreated, &isReduced);

        IGNORE_RETURN_VALUE (hr, S_OK);

        if (isCreated)
        {
            created.push_back (GetManifestPath (folder.second));
        }

        if (isReduced)
        {
            ioReduced.push_back (GetManifestPath (folder.first));
        }
    }

    return created;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::RecycleEmpty
//
//  A failure is ignored, since the files are moved or deleted already.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerManifestSync::RecycleEmpty (const std::vector<std::wstring> & manifests)
{
    HRESULT                      hr    = S_OK;
    IDiskFileIo                & io    = m_context.browser.GetOperations().GetFileIo();
    std::vector<std::wstring>    empty;



    for (const std::wstring & path : manifests)
    {
        bool  isListed = std::find (empty.begin(), empty.end(), path) != empty.end();

        if (!isListed && FullSendManifestFile::HasEmptyManifest (io, GetFolder (TextEncoding::WideToNarrow (path))))
        {
            empty.push_back (path);
        }
    }

    if (!empty.empty())
    {
        hr = m_context.shellVerbs.RecycleCopies (m_context.window.GetHwnd(), empty);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::TransferReads
//
//  A reads file that was moved or copied by the same operation is at its new
//  path already, and is only renamed, when the image arrived under another
//  name.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerManifestSync::TransferReads (IShellItemVerbs::PasteResult & ioPasted, size_t image)
{
    HRESULT        hr       = S_OK;
    IDiskFileIo  & io       = m_context.browser.GetOperations().GetFileIo();
    std::string    from     = TextEncoding::WideToNarrow (ioPasted.sources[image]);
    std::string    to       = TextEncoding::WideToNarrow (ioPasted.created[image]);
    std::string    reads    = FullSendManifestFile::FindReads (io, from);
    std::string    newReads;
    size_t         count    = (std::min) (ioPasted.sources.size(), ioPasted.created.size());
    size_t         pasted   = count;



    for (size_t i = 0; i < count; i++)
    {
        std::string  source  = TextEncoding::WideToNarrow (ioPasted.sources[i]);
        bool         isReads = IsSamePath (source, FullSendFolder::GetReadsName (from)) || IsSamePath (source, FullSendFolder::GetOldReadsName (from));

        if (isReads && io.Exists (TextEncoding::WideToNarrow (ioPasted.created[i])))
        {
            pasted = i;
        }
    }

    if (pasted < count)
    {
        hr = FullSendManifestFile::TransferReads (io, TextEncoding::WideToNarrow (ioPasted.created[pasted]), to, true, newReads);

        if (SUCCEEDED (hr) && !newReads.empty())
        {
            ioPasted.created[pasted] = TextEncoding::NarrowToWide (newReads);
        }

        return;
    }

    hr = FullSendManifestFile::TransferReads (io, reads, to, ioPasted.moved, newReads);

    if (SUCCEEDED (hr) && !newReads.empty())
    {
        ioPasted.sources.push_back (TextEncoding::NarrowToWide (reads));
        ioPasted.created.push_back (TextEncoding::NarrowToWide (newReads));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::ExpectTransfers
//
//  Only an image in its folder's manifest is added, or a raw capture, whose
//  reads file is moved with it. Its bytes are hashed here, since after a move
//  they can only be read at the path being looked for.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerManifestSync::ExpectTransfers (const std::vector<std::wstring> & sources, const std::wstring & folder, uint64_t nowMs)
{
    HRESULT                           hr     = S_OK;
    IDiskFileIo                     & io     = m_context.browser.GetOperations().GetFileIo();
    std::string                       target = TextEncoding::WideToNarrow (folder);
    std::vector<std::string>          names;
    std::map<std::string, FileStamp>  before;



    //  Only a folder's files can be listed, so a drop on the Recycle Bin, a
    //  ZIP file or a program is passed over.
    hr = io.ListFiles (target, names);

    if (FAILED (hr))
    {
        return;
    }

    for (const std::string & name : names)
    {
        hr = io.Stat (target + "\\" + name, before[MakeLowercase (name)]);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    for (const std::wstring & path : sources)
    {
        ExpectedTransfer   expected;
        std::vector<Byte>  bytes;

        expected.source   = TextEncoding::WideToNarrow (path);
        expected.folder   = target;
        expected.before   = before;
        expected.untilMs  = nowMs + kExpectedMs;
        expected.isListed = IsListed (expected.source);

        if (IsSamePath (GetFolder (expected.source), target) || (!expected.isListed && !FullSendFolder::IsRawCapture (expected.source)))
        {
            continue;
        }

        for (const std::wstring & other : sources)
        {
            std::string  dropped = TextEncoding::WideToNarrow (other);

            expected.hasReads = expected.hasReads || IsSamePath (dropped, FullSendFolder::GetReadsName (expected.source)) || IsSamePath (dropped, FullSendFolder::GetOldReadsName (expected.source));
        }

        hr = io.ReadAllBytes (expected.source, bytes);

        if (SUCCEEDED (hr))
        {
            hr = FullSendDisk::ComputeHash (bytes, expected.hash);
        }

        if (SUCCEEDED (hr))
        {
            m_expected.push_back (std::move (expected));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::ResolveTransfers
//
//  The recycling is last, since Windows can run this window's timers during
//  it, and this is called from one.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerManifestSync::ResolveTransfers (uint64_t nowMs)
{
    std::vector<std::wstring>  reduced;



    for (ExpectedTransfer & expected : m_expected)
    {
        if (ResolveTransfer (expected, reduced))
        {
            expected.untilMs = 0;
        }
    }

    std::erase_if (m_expected, [nowMs] (const ExpectedTransfer & expected) { return nowMs >= expected.untilMs; });

    RecycleEmpty (reduced);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::ResolveTransfer
//
//  True when nothing more can happen to the file. One that arrives while its
//  source is there is noted as a copy. When the source is gone later and is
//  in its folder's manifest, it was a move, since a deletion or a rename made
//  in Casso Explorer updates that manifest itself.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerManifestSync::ResolveTransfer (ExpectedTransfer & expected, std::vector<std::wstring> & ioReduced)
{
    HRESULT                       hr        = S_OK;
    IDiskFileIo                 & io        = m_context.browser.GetOperations().GetFileIo();
    IShellItemVerbs::PasteResult  pasted;
    bool                          isMoved   = !io.Exists (expected.source);
    bool                          wasCopied = !expected.arrived.empty();
    bool                          isReduced = false;



    if (wasCopied && !isMoved)
    {
        return false;
    }

    if (wasCopied && !IsListed (expected.source))
    {
        return true;
    }

    if (!wasCopied)
    {
        expected.arrived = FindArrival (expected);
    }

    if (expected.arrived.empty())
    {
        return false;
    }

    //  Windows moves or copies a reads file that was dropped too.
    if (expected.hasReads)
    {
        hr = FullSendManifestFile::NoteTransfer (io, GetFolder (expected.source), expected.folder, { { GetName (expected.source), GetName (expected.arrived) } }, isMoved, nullptr, &isReduced);
        IGNORE_RETURN_VALUE (hr, S_OK);

        if (isReduced)
        {
            ioReduced.push_back (GetManifestPath (GetFolder (expected.source)));
        }

        return isMoved;
    }

    pasted.moved   = isMoved;
    pasted.sources = { TextEncoding::NarrowToWide (expected.source) };
    pasted.created = { TextEncoding::NarrowToWide (expected.arrived) };

    UpdateManifests (pasted, ioReduced);

    return isMoved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::FindArrival
//
//  A file in the folder with the source's bytes that wasn't there at the drop,
//  or has changed since. Its name is the source's, or starts with it, as in
//  0003 (2).dsk, and isn't that of another dropped file. A file that had the
//  source's name and the same bytes was replaced when the source is gone.
//
////////////////////////////////////////////////////////////////////////////////

std::string ExplorerManifestSync::FindArrival (const ExpectedTransfer & expected)
{
    IDiskFileIo               & io        = m_context.browser.GetOperations().GetFileIo();
    std::filesystem::path       source      (MakeLowercase (GetName (expected.source)));
    bool                        isGone    = !io.Exists (expected.source);
    std::string                 found;
    std::vector<std::string>    names;
    HRESULT                     hr        = io.ListFiles (expected.folder, names);



    IGNORE_RETURN_VALUE (hr, S_OK);

    for (const std::string & name : names)
    {
        std::string            path    = expected.folder + "\\" + name;
        std::filesystem::path  file      (MakeLowercase (name));
        auto                   old     = expected.before.find (file.string());
        bool                   isExact = file == source;
        bool                   isOther = false;
        FileStamp              stamp;
        std::vector<Byte>      bytes;
        std::string            hash;

        if (file.extension() != source.extension() || !file.stem().string().starts_with (source.stem().string()))
        {
            continue;
        }

        for (const ExpectedTransfer & other : m_expected)
        {
            isOther = isOther || (&other != &expected && (IsSamePath (other.arrived, path) || (!isExact && IsSamePath (GetName (other.source), name))));
        }

        hr = io.Stat (path, stamp);

        if (isOther || FAILED (hr))
        {
            continue;
        }

        if (old != expected.before.end() && old->second.sizeBytes == stamp.sizeBytes && old->second.modifiedUnix == stamp.modifiedUnix && !(isExact && isGone))
        {
            continue;
        }

        hr = io.ReadAllBytes (path, bytes);

        if (SUCCEEDED (hr))
        {
            hr = FullSendDisk::ComputeHash (bytes, hash);
        }

        if (SUCCEEDED (hr) && hash == expected.hash && (found.empty() || isExact))
        {
            found = path;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::IsListed
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerManifestSync::IsListed (const std::string & path)
{
    std::vector<std::string>  names;
    std::string               name = GetName (path);
    HRESULT                   hr   = FullSendManifestFile::ListImages (m_context.browser.GetOperations().GetFileIo(), GetFolder (path), names);



    IGNORE_RETURN_VALUE (hr, S_OK);

    return std::any_of (names.begin(), names.end(), [&name] (const std::string & listed) { return IsSamePath (listed, name); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::MakeLowercase
//
////////////////////////////////////////////////////////////////////////////////

std::string ExplorerManifestSync::MakeLowercase (std::string text)
{
    std::transform (text.begin(), text.end(), text.begin(), [] (unsigned char ch) { return (char) tolower (ch); });

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync::GetManifestPath
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ExplorerManifestSync::GetManifestPath (const std::string & folder)
{
    return TextEncoding::NarrowToWide (folder + "\\" + FullSendManifest::kFileName);
}