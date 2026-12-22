#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerManifestSync.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/FullSend/FullSendManifestFile.h"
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
//  Windows' confirmation.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerManifestSync::NoteDeletes (const std::vector<std::wstring> & paths)
{
    IDiskFileIo  & io = m_context.browser.GetOperations().GetFileIo();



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
            m_removedRows[key] = std::move (removed);
        }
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
