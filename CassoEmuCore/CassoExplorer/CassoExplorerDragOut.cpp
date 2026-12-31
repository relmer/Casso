#include "Pch.h"

#include "CassoExplorer/CassoExplorerDragOut.h"
#include "CassoExplorer/Model/CopyOutConversion.h"
#include "CassoExplorer/Model/BasicListingOutput.h"
#include "CassoExplorer/CassoExplorerActions.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Devices/Disk/IDiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::WriteToTempFolder
//
//  From the very formats a drag offers, so a file opened is the file a drag
//  would give: the descriptor names each, and its contents are read in turn.
//  A folder in the selection is left out; Explorer opens those as folders.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerDragOut::WriteToTempFolder (CassoExplorerBrowser & browser, HostFileNaming::Style style, std::vector<std::wstring> & outPaths)
{
    HRESULT                                    hr             = S_OK;
    std::vector<DxuiDragDropSource::Format>    formats        = BuildFormats (browser, style);
    CLIPFORMAT                                 descriptor     = (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILEDESCRIPTORW);
    CLIPFORMAT                                 contents       = (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILECONTENTS);
    const DxuiDragDropSource::Format         * names          = nullptr;
    const DxuiDragDropSource::Format         * bodies         = nullptr;
    std::vector<uint8_t>                       group;
    wchar_t                                    temp[MAX_PATH] = {};
    wchar_t                                    unique[64]     = {};
    GUID                                       id             = {};
    std::wstring                               folder;
    UINT                                       count          = 0;
    int                                        made           = 0;
    size_t                                     groupBytes     = 0;
    DWORD                                      tempChars      = 0;
    int                                        created        = 0;



    outPaths.clear();

    for (const DxuiDragDropSource::Format & format : formats)
    {
        names  = (format.format == descriptor) ? &format : names;
        bodies = (format.format == contents)   ? &format : bodies;
    }

    CBR (names != nullptr && bodies != nullptr);

    hr = names->render (0, group);
    CHR (hr);

    groupBytes = group.size();
    CBR (groupBytes >= sizeof (UINT));

    count = reinterpret_cast<const FILEGROUPDESCRIPTORW *> (group.data())->cItems;
    CBR (groupBytes >= sizeof (UINT) + (size_t) count * sizeof (FILEDESCRIPTORW));

    //  A folder of its own each time, so two files of one name never meet.
    hr = CoCreateGuid (&id);
    CHR (hr);

    made      = StringFromGUID2 (id, unique, (int) std::size (unique));
    tempChars = GetTempPathW (MAX_PATH, temp);
    CBR (made > 0 && tempChars > 0);

    folder  = std::wstring (temp) + L"Casso Explorer\\" + unique;
    created = SHCreateDirectoryExW (nullptr, folder.c_str(), nullptr);
    CBR (created == ERROR_SUCCESS);

    for (UINT index = 0; index < count; index++)
    {
        const FILEDESCRIPTORW &  file    = reinterpret_cast<const FILEGROUPDESCRIPTORW *> (group.data())->fgd[index];
        std::vector<uint8_t>     bytes;
        std::wstring             path    = folder + L"\\" + file.cFileName;
        HANDLE                   handle  = INVALID_HANDLE_VALUE;
        DWORD                    written = 0;
        BOOL                     wrote   = FALSE;
        size_t                   length  = 0;

        if ((file.dwFlags & FD_ATTRIBUTES) != 0 && (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0)
        {
            continue;
        }

        hr = bodies->render ((int) index, bytes);
        CHR (hr);

        length = bytes.size();

        handle = CreateFileW (path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        CBREx (handle != INVALID_HANDLE_VALUE, HRESULT_FROM_WIN32 (GetLastError()));

        wrote = WriteFile (handle, bytes.data(), (DWORD) length, &written, nullptr);
        CloseHandle (handle);
        CBREx (wrote && written == length, HRESULT_FROM_WIN32 (GetLastError()));

        outPaths.push_back (path);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::GetEncoding
//
////////////////////////////////////////////////////////////////////////////////

DiskOperations::Encoding CassoExplorerDragOut::GetEncoding (const DragPayload::Descriptor & descriptor)
{
    ParsedHostName  parsed;
    std::wstring    leaf  = descriptor.relativePath;
    size_t          slash = leaf.find_last_of (L"\\/");



    if (!descriptor.converted)
    {
        return DiskOperations::Encoding::Verbatim;
    }

    if (slash != std::wstring::npos)
    {
        leaf = leaf.substr (slash + 1);
    }

    if (HostFileNaming::Parse (leaf, parsed)
     && (parsed.converted == ParsedHostName::ConvertedKind::ApplesoftListing || parsed.converted == ParsedHostName::ConvertedKind::IntegerListing))
    {
        return DiskOperations::Encoding::Basic;
    }

    return DiskOperations::Encoding::Text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::CopyToClipboard
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerDragOut::CopyToClipboard (CassoExplorerBrowser & browser, HostFileNaming::Style style, std::wstring & outFailure,
                                               bool cut, std::function<void()> onMovePasted, bool raw)
{
    HRESULT                                         hr       = S_OK;
    std::shared_ptr<RenderLog>                      log      = std::make_shared<RenderLog>();
    std::vector<DxuiDragDropSource::Format>         formats;
    std::vector<DxuiDragDropSource::Format>         held;
    DxuiDragDropSource                            * source   = nullptr;
    bool                                            empty    = false;
    CLIPFORMAT                                      contents = (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILECONTENTS);
    std::vector<std::vector<std::vector<uint8_t>>>  rendered;
    std::vector<bool>                               skipped;
    std::vector<std::wstring>                       failures;
    HRESULT                                         failure  = S_OK;
    bool                                            anyKept  = false;
    HRESULT                                         batchHr  = S_OK;



    outFailure.clear();

    //  Every file is read from the image as one batch, so an image inside
    //  another file, such as a Sider partition, is read from disk once.
    browser.GetFileIo().BeginBatch();

    formats = BuildFormats (browser, style, log, raw);
    empty   = formats.empty();

    CBR (!empty);

    //  Everything the formats would render on demand, read now. A file that
    //  fails to convert is left out of a copy with its reason, and the rest
    //  are copied. A cut fails whole, since its originals are deleted once
    //  the paste is reported.
    for (DxuiDragDropSource::Format & format : formats)
    {
        std::vector<std::vector<uint8_t>>  bytes;

        for (int index = 0; index < (format.count > 0 ? format.count : 1); index++)
        {
            std::vector<uint8_t>  one;

            hr = format.render (index, one);

            if (FAILED (hr) && format.format == contents && !cut)
            {
                skipped.resize ((size_t) format.count, false);
                skipped[(size_t) index] = true;
                failures.push_back (log->GetFailure());
                failure = hr;
                hr      = S_OK;
            }

            CHR (hr);

            bytes.push_back (std::move (one));
        }

        rendered.push_back (std::move (bytes));
    }

    anyKept = skipped.empty() || std::find (skipped.begin(), skipped.end(), false) != skipped.end();
    CBREx (anyKept, failure);

    for (size_t i = 0; i < formats.size(); i++)
    {
        auto  bytes = std::make_shared<std::vector<std::vector<uint8_t>>> (std::move (rendered[i]));
        int   count = formats[i].count;

        if (!skipped.empty() && formats[i].format == contents)
        {
            DropSkipped (*bytes, skipped);
            count = (int) bytes->size();
        }
        else if (!skipped.empty() && formats[i].format == (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILEDESCRIPTORW))
        {
            (*bytes)[0] = DropSkippedDescriptors ((*bytes)[0], skipped);
        }

        held.push_back (DxuiDragDropSource::Format { formats[i].format, count,
                                                     [bytes] (int index, std::vector<uint8_t> & out)
                                                     {
                                                         size_t  at = (index >= 0 && (size_t) index < bytes->size()) ? (size_t) index : 0;

                                                         out = (*bytes)[at];
                                                         return S_OK;
                                                     } });
    }

    //  A cut offers the files to be moved. Having copied them, the target
    //  reports the paste, and the originals are deleted here.
    if (cut)
    {
        held.push_back (DxuiDragDropSource::Format { (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_PREFERREDDROPEFFECT), 1,
                                                     [] (int, std::vector<uint8_t> & out)
                                                     {
                                                         DWORD  effect = DROPEFFECT_MOVE;

                                                         out.assign ((const uint8_t *) &effect, (const uint8_t *) &effect + sizeof (effect));
                                                         return S_OK;
                                                     } });
    }

    hr = DxuiDragDropSource::Create (std::move (held), &source);
    CHR (hr);

    if (cut && onMovePasted)
    {
        auto  pasted = std::make_shared<bool> (false);

        source->SetOnStored ([pasted, onMovePasted] (CLIPFORMAT format, DWORD value)
        {
            bool  moved = value == DROPEFFECT_MOVE && (format == (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_PASTESUCCEEDED)
                                                    || format == (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_PERFORMEDDROPEFFECT));

            if (moved && !*pasted)
            {
                *pasted = true;
                onMovePasted();
            }
        });
    }

    hr = OleSetClipboard (source);
    CHR (hr);

Error:
    batchHr = browser.GetFileIo().EndBatch();
    IGNORE_RETURN_VALUE (batchHr, S_OK);

    if (source != nullptr)
    {
        source->Release();
    }

    if (FAILED (hr) && failures.empty())
    {
        outFailure = log->GetFailure();
    }

    for (const std::wstring & reason : failures)
    {
        outFailure += (outFailure.empty() ? L"" : L"\n") + reason;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::DropSkipped
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerDragOut::DropSkipped (std::vector<std::vector<uint8_t>> & ioFiles, const std::vector<bool> & skipped)
{
    std::vector<std::vector<uint8_t>>  kept;



    for (size_t i = 0; i < ioFiles.size(); i++)
    {
        if (i >= skipped.size() || !skipped[i])
        {
            kept.push_back (std::move (ioFiles[i]));
        }
    }

    ioFiles = std::move (kept);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::DropSkippedDescriptors
//
//  A FILEGROUPDESCRIPTORW without the files at the skipped positions.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint8_t> CassoExplorerDragOut::DropSkippedDescriptors (const std::vector<uint8_t> & group, const std::vector<bool> & skipped)
{
    const FILEGROUPDESCRIPTORW  * in      = (const FILEGROUPDESCRIPTORW *) group.data();
    UINT                          count   = group.size() >= sizeof (UINT) ? in->cItems : 0;
    UINT                          kept    = 0;
    std::vector<uint8_t>          out;
    FILEGROUPDESCRIPTORW        * trimmed = nullptr;



    for (UINT i = 0; i < count; i++)
    {
        kept += (i < skipped.size() && skipped[i]) ? 0 : 1;
    }

    out.assign (sizeof (FILEGROUPDESCRIPTORW) + (kept > 0 ? (kept - 1) * sizeof (FILEDESCRIPTORW) : 0), 0);
    trimmed         = (FILEGROUPDESCRIPTORW *) out.data();
    trimmed->cItems = kept;
    kept            = 0;

    for (UINT i = 0; i < count; i++)
    {
        if (i >= skipped.size() || !skipped[i])
        {
            trimmed->fgd[kept++] = in->fgd[i];
        }
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::DescribeCopyFailure
//
//  The clipboard cannot be opened while another program has it open, and
//  in a session that is locked.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerDragOut::DescribeCopyFailure (HRESULT hr)
{
    std::wstring  text;



    if (hr == CLIPBRD_E_CANT_OPEN || hr == CLIPBRD_E_CANT_EMPTY || hr == CLIPBRD_E_CANT_SET || hr == CLIPBRD_E_CANT_CLOSE)
    {
        text = L"the clipboard could not be opened. Another program may have it open, or Windows may be locked.";
    }
    else if (hr == HRESULT_FROM_WIN32 (ERROR_BROKEN_PIPE) || hr == HRESULT_FROM_WIN32 (ERROR_TIMEOUT))
    {
        text = L"the computer stopped answering while its files were read.";
    }
    else
    {
        text = TextEncoding::NarrowToWide (std::system_category().message ((int) hr));

        while (!text.empty() && (text.back() == L'.' || text.back() == L'\r' || text.back() == L'\n' || text.back() == L' '))
        {
            text.pop_back();
        }

        if (!text.empty())
        {
            text[0] = (wchar_t) towlower (text[0]);
        }

        text = text.empty() ? std::format (L"error 0x{:08X}.", (uint32_t) hr) : text + L".";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::MakeFileGroupDescriptor
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint8_t> CassoExplorerDragOut::MakeFileGroupDescriptor (const std::vector<DragPayload::Descriptor> & descriptors)
{
    size_t                 count = descriptors.size();
    size_t                 bytes = sizeof (FILEGROUPDESCRIPTORW) + (count > 0 ? (count - 1) * sizeof (FILEDESCRIPTORW) : 0);
    std::vector<uint8_t>   out (bytes, 0);
    FILEGROUPDESCRIPTORW * group = (FILEGROUPDESCRIPTORW *) out.data();
    size_t                 i     = 0;



    group->cItems = (UINT) count;

    for (i = 0; i < count; i++)
    {
        FILEDESCRIPTORW &  item = group->fgd[i];

        item.dwFlags          = FD_ATTRIBUTES | FD_PROGRESSUI;
        item.dwFileAttributes = descriptors[i].isDirectory ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL;

        wcsncpy_s (item.cFileName, ARRAYSIZE (item.cFileName), descriptors[i].relativePath.c_str(), _TRUNCATE);
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::MakeHDrop
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint8_t> CassoExplorerDragOut::MakeHDrop (const std::vector<std::wstring> & paths)
{
    size_t                  chars  = 1;
    std::vector<uint8_t>    out;
    DROPFILES             * header = nullptr;
    wchar_t               * cursor = nullptr;



    for (const std::wstring & path : paths)
    {
        chars += path.size() + 1;
    }

    out.assign (sizeof (DROPFILES) + chars * sizeof (wchar_t), 0);

    header         = (DROPFILES *) out.data();
    header->pFiles = sizeof (DROPFILES);
    header->fWide  = TRUE;

    cursor = (wchar_t *) (out.data() + sizeof (DROPFILES));

    for (const std::wstring & path : paths)
    {
        memcpy (cursor, path.c_str(), path.size() * sizeof (wchar_t));
        cursor += path.size() + 1;
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::BuildAppleDriveFormats
//
//  Files on a linked Apple's drive, with the host names of a copy out. A
//  drop requests each file's bytes and cannot complete without them, so each
//  is read over the link then, for up to kDropWaitMs. Folders are not
//  dragged from a drive.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiDragDropSource::Format> CassoExplorerDragOut::BuildAppleDriveFormats (CassoExplorerBrowser & browser, HostFileNaming::Style style)
{
    std::vector<DxuiDragDropSource::Format>                  formats;
    std::vector<FileEntry>                                   entries;
    std::vector<FileEntry>                                   files;
    DragPayload::Plan                                        plan;
    std::shared_ptr<std::vector<DragPayload::Descriptor>>    descriptors;
    std::shared_ptr<std::vector<uint8_t>>                    group;
    std::wstring                                             link;
    std::string                                              directory = browser.GetLocation().innerPath;
    int                                                      slot      = 0;
    int                                                      drive     = 0;
    CassoLinkConnections                                   * links     = browser.GetLinks();



    TreeModel::TryParseLinkId (browser.GetLocation().path, link, slot, drive);
    browser.GetSelection().GetSelectedEntries (entries);

    for (const FileEntry & entry : entries)
    {
        if (!entry.isDirectory)
        {
            files.push_back (entry);
        }
    }

    if (files.empty() || links == nullptr)
    {
        return formats;
    }

    plan = DragPayload::Build (DragPayload::SourceKind::CatalogEntries, std::string(), browser.GetVolumeKind(), files, style,
                               [] (const std::string &, VolumeListing &) { return E_NOTIMPL; }, {});

    descriptors = std::make_shared<std::vector<DragPayload::Descriptor>> (plan.descriptors);
    group       = std::make_shared<std::vector<uint8_t>> (MakeFileGroupDescriptor (plan.descriptors));

    formats.push_back (MakeFilesMarker());
    formats.push_back ({ (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILEDESCRIPTORW), 1,
                         [group] (int, std::vector<uint8_t> & out) { out = *group; return S_OK; } });

    formats.push_back ({ (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILECONTENTS), (int) descriptors->size(),
                         [links, link = TextEncoding::WideToNarrow (link), drive, directory, descriptors] (int index, std::vector<uint8_t> & out)
                         {
                             const DragPayload::Descriptor &  descriptor = (*descriptors)[(size_t) index];
                             std::string                      path       = directory.empty() ? descriptor.catalogPath : directory + "/" + descriptor.catalogPath;
                             FilePayload                      payload;
                             HRESULT                          hr         = links->WaitForFile (link, drive, path, kDropWaitMs, &CassoExplorerDragOut::PumpWhileWaiting, payload);

                             out.clear();

                             if (SUCCEEDED (hr))
                             {
                                 hr = ActionsAppleDrive::ToHostBytes (payload, GetEncoding (descriptor), descriptor.appleSingle, descriptor.single, out);
                             }

                             return hr;
                         } });

    return formats;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::BuildDiskFormats
//
//  The image's bytes are read on demand: the disk is read over the link into
//  a temporary file, and the drop waits for it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiDragDropSource::Format> CassoExplorerDragOut::BuildDiskFormats (CassoExplorerBrowser & browser, const std::wstring & driveId)
{
    std::vector<DxuiDragDropSource::Format>  formats;
    CassoLinkConnections                   * links   = browser.GetLinks();
    IDiskFileIo                            * fileIo  = &browser.GetOperations().GetFileIo();
    std::wstring                             link;
    int                                      slot    = 0;
    int                                      drive   = 0;
    DragPayload::Descriptor                  descriptor;
    std::vector<uint8_t>                     id ((driveId.size() + 1) * sizeof (wchar_t), 0);
    std::shared_ptr<std::vector<uint8_t>>    group;



    if (links == nullptr || !TreeModel::TryParseLinkId (driveId, link, slot, drive) || drive == 0)
    {
        return formats;
    }

    descriptor.relativePath = ActionsDriveImage::GetDriveImageName (links, TextEncoding::WideToNarrow (link), slot, drive);
    group                   = std::make_shared<std::vector<uint8_t>> (MakeFileGroupDescriptor ({ descriptor }));

    memcpy (id.data(), driveId.c_str(), driveId.size() * sizeof (wchar_t));

    formats.push_back ({ (CLIPFORMAT) RegisterClipboardFormatW (kDriveFormatName), 1,
                         [id] (int, std::vector<uint8_t> & out) { out = id; return S_OK; } });

    formats.push_back (MakeFilesMarker());
    formats.push_back ({ (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILEDESCRIPTORW), 1,
                         [group] (int, std::vector<uint8_t> & out) { out = *group; return S_OK; } });

    formats.push_back ({ (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILECONTENTS), 1,
                         [links, fileIo, link = TextEncoding::WideToNarrow (link), drive, name = descriptor.relativePath] (int, std::vector<uint8_t> & out)
                         {
                             HRESULT              hr             = S_OK;
                             wchar_t              temp[MAX_PATH] = {};
                             std::string          path;
                             CassoLinkSession   * session        = links->GetSession (link);
                             auto                 until          = std::chrono::steady_clock::now() + std::chrono::milliseconds (kDiskDropWaitMs);
                             std::vector<Byte>    bytes;

                             out.clear();

                             if (session == nullptr || GetTempPathW (MAX_PATH, temp) == 0)
                             {
                                 return HRESULT_FROM_WIN32 (ERROR_NOT_READY);
                             }

                             path = TextEncoding::WideToNarrow (std::wstring (temp) + L"casso-drive-" + name);

                             auto  operation = session->ReadDisk (drive, path, false);

                             while ((operation->state == LinkOperationState::Queued || operation->state == LinkOperationState::Running)
                                    && std::chrono::steady_clock::now() < until)
                             {
                                 PumpWhileWaiting (CassoLinkConnections::kWaitPollMs);
                             }

                             hr = operation->state == LinkOperationState::Done ? fileIo->ReadAllBytes (path, bytes) : HRESULT_FROM_WIN32 (ERROR_TIMEOUT);

                             if (SUCCEEDED (hr))
                             {
                                 out.assign (bytes.begin(), bytes.end());
                             }

                             if (fileIo->Exists (path))
                             {
                                 fileIo->Remove (path);
                             }

                             return hr;
                         } });

    return formats;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::TryGetDraggedDrive
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerDragOut::TryGetDraggedDrive (IDataObject * data, std::wstring & outDriveId)
{
    FORMATETC  format = { (CLIPFORMAT) RegisterClipboardFormatW (kDriveFormatName), nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL };
    STGMEDIUM  medium = {};
    bool       found  = false;
    HRESULT    hr     = (data != nullptr) ? data->GetData (&format, &medium) : E_POINTER;



    outDriveId.clear();

    if (SUCCEEDED (hr))
    {
        const wchar_t  * text = static_cast<const wchar_t *> (GlobalLock (medium.hGlobal));

        if (text != nullptr)
        {
            outDriveId = text;
            found      = !outDriveId.empty();
            GlobalUnlock (medium.hGlobal);
        }

        ReleaseStgMedium (&medium);
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::RenderLog::Reset
//
//  A directory has nothing to read, so it starts whole.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerDragOut::RenderLog::Reset (const std::vector<DragPayload::Descriptor> & descriptors)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    m_whole.assign (descriptors.size(), false);
    m_failure.clear();

    for (size_t i = 0; i < descriptors.size(); i++)
    {
        m_whole[i] = descriptors[i].isDirectory;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::RenderLog::SetWhole
//
//  A file read twice is whole only if its last read was.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerDragOut::RenderLog::SetWhole (size_t index, bool whole)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    if (index < m_whole.size())
    {
        m_whole[index] = whole;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::RenderLog::IsWhole
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerDragOut::RenderLog::IsWhole() const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return std::ranges::all_of (m_whole, [] (bool whole) { return whole; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::RenderLog::SetFailure
//
//  Only the first failure is stored: it is the file a copy stopped at.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerDragOut::RenderLog::SetFailure (const std::wstring & failure)
{
    std::lock_guard<std::mutex>  guard (m_lock);



    if (m_failure.empty())
    {
        m_failure = failure;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::RenderLog::GetFailure
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerDragOut::RenderLog::GetFailure() const
{
    std::lock_guard<std::mutex>  guard (m_lock);



    return m_failure;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::DescribeReadFailure
//
//  The file by its name on the Apple, the last part of its catalog path.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerDragOut::DescribeReadFailure (const DragPayload::Descriptor & descriptor, HRESULT hr, VolumeKind kind)
{
    size_t       slash  = descriptor.catalogPath.rfind ('/');
    std::string  name   = (slash == std::string::npos) ? descriptor.catalogPath : descriptor.catalogPath.substr (slash + 1);
    std::string  reason = (hr == E_FAIL) ? std::string ("it could not be read") : DiskOperations::DescribeVolumeRefusal (hr, kind);



    return TextEncoding::NarrowToWide (std::format ("Unable to copy {}: {}", name, reason));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::GetDropError
//
//  Every other failure is passed on as it is, except E_FAIL, whose text is
//  "Unspecified error": a read that fails for a reason the runner did not
//  record becomes ERROR_READ_FAULT, a read that failed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerDragOut::GetDropError (HRESULT hr)
{
    HRESULT  error = hr;



    if (hr == HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF))
    {
        error = HRESULT_FROM_WIN32 (ERROR_FILE_CORRUPT);
    }
    else if (hr == E_FAIL)
    {
        error = HRESULT_FROM_WIN32 (ERROR_READ_FAULT);
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::BuildFormats
//
//  The render callbacks hold what they need by value -- the image path and
//  the descriptors -- and the browser by reference, since the drag runs to
//  completion inside the window that owns both.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiDragDropSource::Format> CassoExplorerDragOut::BuildFormats (CassoExplorerBrowser & browser, HostFileNaming::Style style,
                                                                       std::shared_ptr<RenderLog> log, bool raw, bool offerRawCopy, bool offerHexDump)
{
    std::vector<DxuiDragDropSource::Format>                  formats;
    std::vector<FileEntry>                                   entries;
    std::vector<std::wstring>                                hostPaths;
    DragPayload::Plan                                        plan;
    std::string                                              image       = TextEncoding::WideToNarrow (browser.GetLocation().path);
    std::shared_ptr<std::vector<DragPayload::Descriptor>>    descriptors;
    std::shared_ptr<std::vector<uint8_t>>                    group;
    std::shared_ptr<std::string>                             privateData;
    std::shared_ptr<std::vector<uint8_t>>                    drop;
    std::vector<CassoExplorerBrowser::SearchMatch>           matches;
    std::shared_ptr<std::vector<std::string>>                images;
    std::shared_ptr<std::vector<VolumeKind>>                 kinds;
    std::shared_ptr<std::vector<DecodeOptions>>              options     = std::make_shared<std::vector<DecodeOptions>>();



    if (browser.IsAppleDriveLocation())
    {
        return BuildAppleDriveFormats (browser, style);
    }

    if (browser.IsImageLocation())
    {
        browser.GetSelection().GetSelectedEntries (entries);

        if (entries.empty())
        {
            return formats;
        }

        //  A folder's files are listed into the plan, so a drop gets them and
        //  not an empty folder, and a move takes away only what was copied.
        plan = DragPayload::Build (DragPayload::SourceKind::CatalogEntries, image, browser.GetVolumeKind(), entries, style,
                                   [&browser, image] (const std::string & directory, VolumeListing & outListing)
                                   {
                                       VolumeKind  listed = VolumeKind::Unknown;

                                       return browser.GetOperations().List (image, directory, outListing, listed).hr;
                                   },
                                   {}, browser.GetLocation().innerPath,
                                   [&browser, image, kind = browser.GetVolumeKind()] (const std::string & catalogPath, const FileEntry & entry)
                                   {
                                       return CopyOutConversion::Find (browser.GetOperations(), image, catalogPath, entry, kind,
                                                                       browser.GetPreviewer().GetViewState().GetDecodeOptions (browser.GetLocation().path, catalogPath));
                                   },
                                   raw);

        for (DragPayload::Descriptor & descriptor : plan.descriptors)
        {
            options->push_back (browser.GetPreviewer().GetViewState().GetDecodeOptions (browser.GetLocation().path, descriptor.catalogPath));

            if (descriptor.converted)
            {
                BasicListingOutput::RenameForOptions (descriptor.relativePath, options->back());
            }
        }

        descriptors = std::make_shared<std::vector<DragPayload::Descriptor>> (plan.descriptors);
        group       = std::make_shared<std::vector<uint8_t>> (MakeFileGroupDescriptor (plan.descriptors));
        privateData = std::make_shared<std::string> (plan.privateBytes);

        if (log)
        {
            log->Reset (plan.descriptors);
        }

        formats.push_back (MakeFilesMarker());

        //  A right-drag into File Explorer offers the raw copy beside its Copy
        //  here when a file has a conversion, through RawCopyDropHandler.
        if (offerRawCopy && !raw && std::any_of (plan.descriptors.begin(), plan.descriptors.end(), [] (const DragPayload::Descriptor & d) { return d.converted || d.format != FileFormat::None; }))
        {
            formats.push_back (MakeRawCopyMarker());
        }

        if (offerHexDump && std::any_of (plan.descriptors.begin(), plan.descriptors.end(), [] (const DragPayload::Descriptor & d) { return !d.isDirectory; }))
        {
            formats.push_back (MakeHexDumpMarker());
        }

        formats.push_back ({ (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILEDESCRIPTORW), 1,
                             [group] (int, std::vector<uint8_t> & out) { out = *group; return S_OK; } });

        formats.push_back ({ (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILECONTENTS), (int) descriptors->size(),
                             [&browser, image, kind = browser.GetVolumeKind(), descriptors, options, log] (int index, std::vector<uint8_t> & out)
                             {
                                 const DragPayload::Descriptor &  descriptor = (*descriptors)[(size_t) index];
                                 DiskOperations::Result           result;
                                 std::wstring                     decodeFailure;

                                 out.clear();

                                 if (descriptor.isDirectory)
                                 {
                                     return S_OK;
                                 }

                                 result = CopyOutConversion::Get (browser.GetOperations(), (*options)[(size_t) index], image, descriptor.catalogPath, descriptor.entry, kind,
                                                                  descriptor.format, GetEncoding (descriptor), decodeFailure);

                                 if (result.Succeeded() && descriptor.appleSingle)
                                 {
                                     AppleSingleFile  single = descriptor.single;

                                     single.data = std::move (result.payload);
                                     AppleSingleCodec::Encode (single, out);
                                 }
                                 else if (result.Succeeded())
                                 {
                                     out.assign (result.payload.begin(), result.payload.end());
                                 }

                                 //  The runner's result has complaints for a disk with sectors it could
                                 //  not decode, so the file may have zeros where data was.
                                 if (log)
                                 {
                                     log->SetWhole ((size_t) index, result.Succeeded() && result.exitStatus != DiskCommandResult::kWithComplaints);
                                 }

                                 if (log && FAILED (result.hr))
                                 {
                                     log->SetFailure (decodeFailure.empty() ? DescribeReadFailure (descriptor, result.hr, kind) : decodeFailure);
                                 }

                                 return GetDropError (result.hr);
                             } });

        formats.push_back ({ (CLIPFORMAT) RegisterClipboardFormatA (DragPayload::kPrivateFormatName), 1,
                             [privateData] (int, std::vector<uint8_t> & out) { out.assign (privateData->begin(), privateData->end()); return S_OK; } });

        return formats;
    }

    //  A search's matches inside disk images copy as they do from their
    //  images: each image's files planned as that image's, then put together.
    browser.GetSearchMatches().GetSelectedSearchMatches (matches);

    if (!matches.empty())
    {
        descriptors = std::make_shared<std::vector<DragPayload::Descriptor>>();
        images      = std::make_shared<std::vector<std::string>>();
        kinds       = std::make_shared<std::vector<VolumeKind>>();

        for (size_t first = 0; first < matches.size(); )
        {
            size_t       last = first;
            std::string  from = TextEncoding::WideToNarrow (matches[first].imagePath);

            entries.clear();

            while (last < matches.size() && matches[last].imagePath == matches[first].imagePath && matches[last].directory == matches[first].directory)
            {
                entries.push_back (matches[last].entry);
                last++;
            }

            plan = DragPayload::Build (DragPayload::SourceKind::CatalogEntries, from, matches[first].kind, entries, style,
                                       [&browser, from] (const std::string & directory, VolumeListing & outListing)
                                       {
                                           VolumeKind  listed = VolumeKind::Unknown;

                                           return browser.GetOperations().List (from, directory, outListing, listed).hr;
                                       },
                                       {}, matches[first].directory,
                                       [&browser, from, kind = matches[first].kind] (const std::string & catalogPath, const FileEntry & entry)
                                       {
                                           return CopyOutConversion::Find (browser.GetOperations(), from, catalogPath, entry, kind,
                                                                           browser.GetPreviewer().GetViewState().GetDecodeOptions (TextEncoding::NarrowToWide (from), catalogPath));
                                       },
                                       raw);

            for (DragPayload::Descriptor & descriptor : plan.descriptors)
            {
                options->push_back (browser.GetPreviewer().GetViewState().GetDecodeOptions (matches[first].imagePath, descriptor.catalogPath));
                descriptors->push_back (descriptor);
                images->push_back (from);
                kinds->push_back (matches[first].kind);
            }

            first = last;
        }

        group = std::make_shared<std::vector<uint8_t>> (MakeFileGroupDescriptor (*descriptors));

        formats.push_back (MakeFilesMarker());
        formats.push_back ({ (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILEDESCRIPTORW), 1,
                             [group] (int, std::vector<uint8_t> & out) { out = *group; return S_OK; } });

        formats.push_back ({ (CLIPFORMAT) RegisterClipboardFormatW (CFSTR_FILECONTENTS), (int) descriptors->size(),
                             [&browser, images, kinds, descriptors, options, log] (int index, std::vector<uint8_t> & out)
                             {
                                 const DragPayload::Descriptor &  descriptor = (*descriptors)[(size_t) index];
                                 DiskOperations::Result           result;
                                 std::wstring                     decodeFailure;

                                 out.clear();

                                 if (descriptor.isDirectory)
                                 {
                                     return S_OK;
                                 }

                                 result = CopyOutConversion::Get (browser.GetOperations(), (*options)[(size_t) index], (*images)[(size_t) index], descriptor.catalogPath, descriptor.entry,
                                                                  (*kinds)[(size_t) index], descriptor.format, GetEncoding (descriptor), decodeFailure);

                                 if (result.Succeeded() && descriptor.appleSingle)
                                 {
                                     AppleSingleFile  single = descriptor.single;

                                     single.data = std::move (result.payload);
                                     AppleSingleCodec::Encode (single, out);
                                 }
                                 else if (result.Succeeded())
                                 {
                                     out.assign (result.payload.begin(), result.payload.end());
                                 }

                                 if (log && FAILED (result.hr))
                                 {
                                     log->SetFailure (decodeFailure.empty() ? DescribeReadFailure (descriptor, result.hr, (*kinds)[(size_t) index]) : decodeFailure);
                                 }

                                 return GetDropError (result.hr);
                             } });

        return formats;
    }

    browser.GetSelection().GetSelectedHostPaths (hostPaths);

    if (hostPaths.empty())
    {
        return formats;
    }

    drop = std::make_shared<std::vector<uint8_t>> (MakeHDrop (hostPaths));

    formats.push_back ({ CF_HDROP, 1, [drop] (int, std::vector<uint8_t> & out) { out = *drop; return S_OK; } });

    return formats;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::MakeFilesMarker
//
////////////////////////////////////////////////////////////////////////////////

DxuiDragDropSource::Format CassoExplorerDragOut::MakeFilesMarker()
{
    return { (CLIPFORMAT) RegisterClipboardFormatW (kFilesFormatName), 1, [] (int, std::vector<uint8_t> & out)
    {
        out.assign (1, 0);
        return S_OK;
    } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::MakeRawCopyMarker
//
////////////////////////////////////////////////////////////////////////////////

DxuiDragDropSource::Format CassoExplorerDragOut::MakeRawCopyMarker()
{
    return { (CLIPFORMAT) RegisterClipboardFormatW (RawCopyDropHandler::kOfferedFormat), 1, [] (int, std::vector<uint8_t> & out)
    {
        out.assign (1, 0);
        return S_OK;
    } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::MakeHexDumpMarker
//
////////////////////////////////////////////////////////////////////////////////

DxuiDragDropSource::Format CassoExplorerDragOut::MakeHexDumpMarker()
{
    return { (CLIPFORMAT) RegisterClipboardFormatW (RawCopyDropHandler::kHexDumpOfferedFormat), 1, [] (int, std::vector<uint8_t> & out)
    {
        out.assign (1, 0);
        return S_OK;
    } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerDragOut::PumpWhileWaiting
//
//  Painting, sent messages and posted ones, timers among them, are taken;
//  input is not, so nothing the user does starts while the drop runs.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerDragOut::PumpWhileWaiting (DWORD ms)
{
    MSG    msg    = {};
    DWORD  waited = MsgWaitForMultipleObjectsEx (0, nullptr, ms, QS_PAINT | QS_POSTMESSAGE | QS_SENDMESSAGE | QS_TIMER, 0);



    IGNORE_RETURN_VALUE (waited, WAIT_OBJECT_0);

    while (PeekMessageW (&msg, nullptr, 0, 0, PM_REMOVE | PM_QS_PAINT | PM_QS_POSTMESSAGE | PM_QS_SENDMESSAGE))
    {
        //  A quit is left for the main loop.
        if (msg.message == WM_QUIT)
        {
            PostQuitMessage ((int) msg.wParam);
            break;
        }

        TranslateMessage (&msg);
        DispatchMessageW (&msg);
    }
}
