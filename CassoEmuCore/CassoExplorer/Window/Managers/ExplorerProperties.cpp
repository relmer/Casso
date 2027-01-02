#include "Pch.h"

#include "CassoExplorer/Window/Managers/ExplorerProperties.h"
#include "CassoExplorer/Window/ExplorerContext.h"
#include "CassoExplorer/Window/IExplorerWindow.h"
#include "CassoExplorer/CassoExplorerBrowser.h"
#include "CassoExplorer/Window/Managers/ExplorerPreviewManager.h"
#include "CassoExplorer/Window/Managers/ExplorerCommandManager.h"
#include "CassoExplorer/AppleFilePropertiesDialog.h"
#include "CassoExplorer/CassoExplorerPromptDialog.h"
#include "CassoExplorer/CassoExplorerProperties.h"
#include "CassoExplorer/WozPropertiesDialog.h"
#include "CassoExplorer/UltimaCharacterDialog.h"
#include "CassoExplorer/WizardryCharacterDialog.h"
#include "CassoExplorer/WizardrySlotDialog.h"
#include "CassoExplorer/Model/ImageSectorsTarget.h"
#include "CassoExplorer/Model/IRosterWriteTarget.h"
#include "CassoExplorer/Model/WizardrySlotSession.h"
#include "CassoExplorer/Model/DiskImageBackup.h"
#include "CassoExplorer/Model/DiskOperations.h"
#include "CassoExplorer/Model/HostAppleFile.h"
#include "CassoExplorer/Model/WozProperties.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Machines/Apple2/Common/TrackstarImageCodec.h"
#include "CassoExplorer/Window/Managers/ExplorerFolderSync.h"
#include "CassoExplorer/Window/Panes/ExplorerListPane.h"
#include "CassoExplorer/Browser/BrowserRowPaths.h"
#include "FileTypes/WizardryMaze.h"
#include "Machines/Apple2/Common/UltimaGameTables.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ExplorerProperties
//
////////////////////////////////////////////////////////////////////////////////

ExplorerProperties::ExplorerProperties (ExplorerContext & context)
    : m_context (context)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ShowRowProperties
//
//  A host item, a drive among them, has Windows' own Properties sheet. An
//  entry inside an image has none, so its catalog details are shown instead.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::ShowRowProperties (int row)
{
    Location                           location = m_context.browser.GetLocation();
    std::vector<DxuiListView::Column>  columns  = BrowserCells::GetColumns();
    std::vector<DxuiListView::Cell>    cells;
    std::wstring                       path;
    std::wstring                       text;
    size_t                             i        = 0;
    FileEntry                          entry;
    CassoExplorerBrowser::SearchMatch  match;
    std::wstring                       error;



    //  An entry inside an image or on a linked drive: its Apple properties,
    //  editable.
    if (m_context.browser.IsVolumeLocation() && m_context.browser.GetLoader().TryGetRowEntry (row, entry))
    {
        ShowAppleProperties();
        return;
    }

    if (!BrowserRowPaths::TryGetRowPath (m_context.browser.GetRowListing(), row, path))
    {
        return;
    }

    //  Anything on the disk, a search's result among them, has Windows' sheet.
    if (location.kind == Location::Kind::HostFolder || location.kind == Location::Kind::Root || GetFileAttributesW (path.c_str()) != INVALID_FILE_ATTRIBUTES)
    {
        ShowHostProperties (path);
        return;
    }

    //  A search's match inside an image has the sheet it has in its image.
    if (m_context.browser.GetSearchMatches().TryFindSearchMatch (m_context.browser.GetRows()[(size_t) row], match, error))
    {
        CassoExplorerPropertiesDialog::Show (m_context.window.GetHwnd(), m_context.theme, m_context.browser.GetRows()[(size_t) row].name,
                                            CassoExplorerProperties::DescribeEntry (match.entry, match.kind,
                                                BrowserModel::FormatAddress (match.directory.empty() ? Location::MakeDiskImage (match.imagePath)
                                                                                                     : Location::MakeDiskDirectory (match.imagePath, match.directory))));
        return;
    }

    cells = BrowserCells::ToCells (m_context.browser.GetRows()[(size_t) row], location);
    text  = path + L"\n\n";

    for (i = 0; i < columns.size() && i < cells.size(); i++)
    {
        if (!cells[i].text.empty() && !columns[i].title.empty())
        {
            text += columns[i].title + L": " + cells[i].text + L"\n";
        }
    }

    m_context.window.ShowMessage (text, MB_ICONINFORMATION);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ShowAppleProperties
//
//  The selected entries of the open disk, in the Apple file properties
//  dialog. Its edits are written as it applies them, and the list is filled
//  again after each.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::ShowAppleProperties()
{
    std::vector<FileEntry>  entries;
    bool                    readOnly = m_context.browser.IsImageLocation() && m_context.browser.IsWriteProtected();



    m_context.browser.GetSelection().GetSelectedEntries (entries);

    AppleFilePropertiesDialog::Show (m_context.window.GetHwnd(), m_context.theme, entries, m_context.browser.GetVolumeKind(), readOnly,
                                     [this] (const AppleFileProperties::Edits & edits, std::vector<FileEntry> & inOutEntries) -> std::wstring
    {
        CassoExplorerActions::Outcome  outcome = m_context.actions.ApplyProperties (inOutEntries, edits);

        m_context.listPane.FillList();

        //  The dialog's files as the list has them now, so the next Apply
        //  starts from what this one wrote. The list's selection doesn't
        //  survive the refill, so the files go by name.
        for (FileEntry & entry : inOutEntries)
        {
            std::string  name = (edits.nameEdited && inOutEntries.size() == 1) ? TextEncoding::WideToNarrow (edits.name) : entry.name;
            FileEntry    fresh;

            for (int row = 0; row < (int) m_context.browser.GetRows().size(); row++)
            {
                if (m_context.browser.GetLoader().TryGetRowEntry (row, fresh) && _stricmp (fresh.name.c_str(), name.c_str()) == 0)
                {
                    entry = fresh;
                    break;
                }
            }
        }

        return outcome.Succeeded() ? std::wstring() : (outcome.message.empty() ? std::wstring (L"The changes weren't written.") : outcome.message);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ImageRosterTarget
//
//  A roster file on the disk image the browser has open: compared against a
//  fresh read before the write, and written into its blocks in place.
//
////////////////////////////////////////////////////////////////////////////////

class ImageRosterTarget : public IRosterWriteTarget
{
public:
    ImageRosterTarget (DiskOperations & operations, std::string image, std::string name, size_t catalogIndex) :
        m_operations   (operations),
        m_image        (std::move (image)),
        m_name         (std::move (name)),
        m_catalogIndex (catalogIndex)
    {
    }

    bool  IsSameFile (std::span<const Byte> bytes) override
    {
        FilePayload             payload;
        DiskOperations::Result  result = m_operations.Read (m_image, m_name, payload, m_catalogIndex);

        return SUCCEEDED (result.hr)
            && std::equal (payload.bytes.begin(), payload.bytes.end(), bytes.begin(), bytes.end());
    }

    //  The image is copied beside itself before its first write, so the
    //  edits can be undone by hand.
    Outcome  Write (std::span<const Byte> bytes) override
    {
        DiskOperations::Result  result;
        Outcome                 outcome;
        HRESULT                 hr      = S_OK;



        if (!m_backedUp)
        {
            hr = DiskImageBackup::Save (m_operations.GetFileIo(), m_image, std::chrono::current_zone()->to_local (std::chrono::floor<std::chrono::seconds> (std::chrono::system_clock::now())));

            if (FAILED (hr))
            {
                outcome.message = std::format (L"The disk wasn't changed: a backup copy of it couldn't be saved ({:#010x}).", (unsigned) hr);
                return outcome;
            }

            m_backedUp = true;
        }

        result            = m_operations.RewriteFile (m_image, m_name, bytes);
        outcome.succeeded = SUCCEEDED (result.hr);
        outcome.message   = TextEncoding::NarrowToWide (result.message);

        return outcome;
    }

private:
    DiskOperations  & m_operations;
    std::string       m_image;
    std::string       m_name;
    size_t            m_catalogIndex = 0;
    bool              m_backedUp     = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ShowCharacters
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::ShowCharacters()
{
    if (m_context.browser.GetPreviewer().GetPreview().ultimaGame.has_value())
    {
        ShowUltimaCharacters();
    }
    else
    {
        ShowWizardryCharacters();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::GetLocalTime
//
////////////////////////////////////////////////////////////////////////////////

std::chrono::local_seconds ExplorerProperties::GetLocalTime()
{
    return std::chrono::current_zone()->to_local (std::chrono::floor<std::chrono::seconds> (std::chrono::system_clock::now()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ShowUltimaCharacters
//
//  The character editor for the previewed Ultima disk image. It opens only
//  when the image can be written.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::ShowUltimaCharacters()
{
    CassoExplorerBrowser    & browser   = m_context.browser;
    HRESULT                   hr        = S_OK;
    std::wstring              path      = browser.GetPreviewer().GetPreview().ultimaImage;
    std::wstring              fileName  = std::filesystem::path (path).filename().wstring();
    std::string               image     = TextEncoding::WideToNarrow (path);
    std::wstring              reason    = m_context.commandManager.GetEditCharactersBlock();
    std::wstring              title     = std::format (L"Characters on {}", fileName);
    UltimaGameTables          tables;
    UltimaEditSession         session (tables);
    std::vector<Byte>         sectors;
    DiskOperations::Result    result;
    ImageSectorsTarget        target (browser.GetOperations(), image, &ExplorerProperties::GetLocalTime);



    BAIL_OUT_IF (!reason.empty(), S_OK);

    result = browser.GetOperations().ReadRawSectors (image, sectors);
    hr     = result.hr;
    CHR (hr);

    hr = session.Open (sectors, fileName);
    CHR (hr);

    UltimaCharacterDialog::Show (m_context.window.GetHwnd(), m_context.theme, title, session, target, [this]() { RefreshAfterEdit(); });

Error:
    if (FAILED (hr))
    {
        DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, std::format (L"{} can't be read as an Ultima saved game.", fileName).c_str(), L"Edit characters", MB_OK | MB_ICONWARNING);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ShowWizardryCharacters
//
//  The character editor for the selected roster, or the saved game editor for
//  Wizardry IV's save slots. Each opens only when the disk can be written.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::ShowWizardryCharacters()
{
    CassoExplorerBrowser            & browser    = m_context.browser;
    std::vector<FileEntry>            entries;
    const PreviewContent            & preview    = browser.GetPreviewer().GetPreview();
    std::string                       image      = TextEncoding::WideToNarrow (browser.GetLocation().path);
    std::string                       volume     = browser.GetListing().volumeName;
    std::string                       entryPath;
    std::wstring                      fileName;
    std::wstring                      reason;
    FilePayload                       payload;
    RosterEditSession                 session;
    WizardrySlotSession               slots;
    WizardryMessages                  messages;
    DiskOperations::Result            result;
    DiskOperations::Result            disk;
    std::vector<Byte>                 sectors;
    std::vector<std::vector<Byte>>    mazeSides;
    bool                              isSlots    = false;
    HRESULT                           hr         = S_OK;



    reason = m_context.commandManager.GetEditCharactersBlock();

    //  A disk image previewed from its folder has its roster file in the
    //  preview; a file in the list is the selected one.
    if (!preview.rosterImage.empty())
    {
        image  = TextEncoding::WideToNarrow (preview.rosterImage);
        volume = preview.rosterVolume;
        entries.emplace_back();
        entries[0].name         = preview.rosterFile;
        entries[0].catalogIndex = preview.rosterCatalogIndex;
    }
    else
    {
        browser.GetSelection().GetSelectedEntries (entries);
    }

    if (entries.size() != 1 || !reason.empty())
    {
        return;
    }

    entryPath = preview.rosterImage.empty() ? BrowserRowPaths::GetEntryPath (browser.GetLocation(), entries[0]) : entries[0].name;
    fileName  = TextEncoding::NarrowToWide (entries[0].name);
    result    = browser.GetOperations().Read (image, entryPath, payload, entries[0].catalogIndex);

    isSlots = _wcsicmp (fileName.c_str(), L"WERDNA.DATA") == 0;

    //  Wizardry V's experience table is in another file of the disk. Without
    //  it the editor opens with the Level dialog disabled. Wizardry IV's
    //  monster and item names are too, and without them the items are listed
    //  by number.
    if (SUCCEEDED (result.hr) && (isSlots || _wcsicmp (fileName.c_str(), L"PLAYER.DATA") == 0))
    {
        disk = browser.GetOperations().ReadSectors (image, sectors);
        IGNORE_RETURN_VALUE (disk.hr, S_OK);
    }

    if (isSlots)
    {
        hr = messages.OpenDisk (sectors);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    hr = result.hr;

    if (SUCCEEDED (hr))
    {
        hr = isSlots ? slots.Open (payload.bytes, fileName, messages) : session.Open (payload.bytes, fileName, sectors);
    }

    if (FAILED (hr))
    {
        DxuiMessageBox (m_context.window.GetHwnd(), m_context.theme, std::format (L"{} can't be read as a Wizardry roster.", fileName).c_str(), isSlots ? L"Edit saved games" : L"Edit characters", MB_OK | MB_ICONWARNING);
        return;
    }

    //  Wizardry V's maps are on the other disk sides, which are read only for
    //  a roster with a party in the maze.
    if (!isSlots && session.GetGame() == WizardryCharacter::Game::Wizardry5 && !session.GetOutMembers().empty())
    {
        WizardryMaze::FindSides (browser.GetOperations().GetFileIo(), image, mazeSides);
        session.SetMazeSides (mazeSides);
    }

    {
        ImageRosterTarget  target (browser.GetOperations(), image, entryPath, entries[0].catalogIndex);
        std::wstring       title = std::format (L"{} on {}:{}", isSlots ? L"Saved games" : L"Characters", TextEncoding::NarrowToWide (volume), fileName);

        if (isSlots)
        {
            WizardrySlotDialog::Show (m_context.window.GetHwnd(), m_context.theme, title, slots, target, [this]() { RefreshAfterEdit(); });
        }
        else
        {
            WizardryCharacterDialog::Show (m_context.window.GetHwnd(), m_context.theme, title, session, target, [this]() { RefreshAfterEdit(); });
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::RefreshAfterEdit
//
//  Reads the folder and the preview again after a character editor's write.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::RefreshAfterEdit()
{
    m_context.browser.RefreshKeepingSelection();
    m_context.listPane.FillList();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::IsHostAppleFile
//
//  A file on the PC whose name is in the Descriptive or CiderPress form, or
//  an AppleSingle container, known here by its .as name; opening the dialog
//  reads it to be sure.
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerProperties::IsHostAppleFile (const std::wstring & path)
{
    std::wstring    leaf   = std::filesystem::path (path).filename().wstring();
    ParsedHostName  parsed;



    if (_wcsicmp (std::filesystem::path (path).extension().wstring().c_str(), L".as") == 0)
    {
        return true;
    }

    return HostFileNaming::Parse (leaf, parsed) && parsed.hasType && parsed.converted == ParsedHostName::ConvertedKind::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::IsWozImage
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerProperties::IsWozImage (const std::wstring & path)
{
    return _wcsicmp (std::filesystem::path (path).extension().wstring().c_str(), L".woz") == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ShowWozProperties
//
//  A WOZ image's INFO and META in Disk properties. Each Apply reads the file
//  again, makes the edits in its bytes and writes it, then previews it again.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::ShowWozProperties (const std::wstring & path, int tab)
{
    IDiskFileIo             & io    = m_context.browser.GetOperations().GetFileIo();
    std::string               file  = TextEncoding::WideToNarrow (path);
    std::wstring              leaf  = std::filesystem::path (path).filename().wstring();
    std::vector<Byte>         bytes;
    WozLoader::Description    woz;
    HRESULT                   hr    = S_OK;



    hr = io.ReadAllBytes (file, bytes);

    if (SUCCEEDED (hr))
    {
        WozLoader::Describe (bytes, woz);
    }

    if (!woz.isWoz)
    {
        m_context.window.ShowMessage (leaf + L" can't be read as a WOZ image.", MB_ICONINFORMATION);
        return;
    }

    WozPropertiesDialog::Show (m_context.window.GetHwnd(), m_context.theme, leaf, woz, tab, [this, &io, file] (const WozLoader::Edits & edits) -> std::wstring
    {
        std::vector<Byte>  fresh;
        HRESULT            result = io.ReadAllBytes (file, fresh);

        if (SUCCEEDED (result))
        {
            result = WozLoader::ApplyEdits (fresh, edits);
        }

        if (SUCCEEDED (result))
        {
            result = io.WriteAllBytes (file, fresh);
        }

        if (SUCCEEDED (result))
        {
            m_context.browser.GetPreviewer().UpdatePreview();
            m_context.preview.FillPreview();
        }

        return SUCCEEDED (result) ? std::wstring() : WozProperties::FormatEditError (result);
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::IsTrackstarImage
//
////////////////////////////////////////////////////////////////////////////////

bool ExplorerProperties::IsTrackstarImage (const std::wstring & path)
{
    return _wcsicmp (std::filesystem::path (path).extension().wstring().c_str(), L".app") == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ShowTrackstarProperties
//
//  A Trackstar image's description, the one field the format has. On OK, the
//  file is read again, the description is set on every track, and the file is
//  written.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::ShowTrackstarProperties (const std::wstring & path)
{
    IDiskFileIo        & io          = m_context.browser.GetOperations().GetFileIo();
    std::string          file        = TextEncoding::WideToNarrow (path);
    std::wstring         leaf        = std::filesystem::path (path).filename().wstring();
    std::wstring         description;
    std::vector<Byte>    bytes;
    HRESULT              hr          = S_OK;
    bool                 isTrackstar = false;
    bool                 confirmed   = false;



    hr = io.ReadAllBytes (file, bytes);

    isTrackstar = SUCCEEDED (hr) && TrackstarImageCodec::IsTrackstarImage (bytes);

    if (!isTrackstar)
    {
        m_context.window.ShowMessage (leaf + L" can't be read as a Trackstar image.", MB_ICONINFORMATION);
        return;
    }

    description = TextEncoding::NarrowToWide (TrackstarImageCodec::GetDescription (bytes));
    confirmed   = CassoExplorerPromptDialog::Ask (m_context.window.GetHwnd(), m_context.theme, L"Disk properties - " + leaf,
                                                  L"Description:", description, TrackstarImageCodec::kDescriptionSize, description);

    if (!confirmed)
    {
        return;
    }

    hr = io.ReadAllBytes (file, bytes);

    if (SUCCEEDED (hr))
    {
        hr = TrackstarImageCodec::SetDescription (TextEncoding::WideToNarrow (description), bytes);
    }

    if (SUCCEEDED (hr))
    {
        hr = io.WriteAllBytes (file, bytes);
    }

    if (hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA))
    {
        m_context.window.ShowMessage (L"A Trackstar description can contain only letters, digits, spaces, and ASCII punctuation.", MB_ICONINFORMATION);
    }
    else if (FAILED (hr))
    {
        m_context.window.ShowMessage (L"The description couldn't be saved to " + leaf + L".", MB_ICONWARNING);
    }
    else
    {
        m_context.browser.GetPreviewer().UpdatePreview();
        m_context.preview.FillPreview();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ShowHostAppleProperties
//
//  An Apple file on the PC in the Apple file properties dialog, in ProDOS's
//  vocabulary. Each Apply rewrites an AppleSingle file and renames the file
//  for its form, then reads it again for the next.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::ShowHostAppleProperties (const std::wstring & path)
{
    IDiskFileIo                             & io      = m_context.browser.GetOperations().GetFileIo();
    std::vector<Byte>                         bytes;
    HostAppleFile                             file;
    AppleFilePropertiesDialog::HostOptions    options;
    std::wstring                              current = path;
    HRESULT                                   hr      = S_OK;



    hr = io.ReadAllBytes (TextEncoding::WideToNarrow (path), bytes);

    if (SUCCEEDED (hr))
    {
        file = HostAppleFile::Read (std::filesystem::path (path).filename().wstring(), bytes);
    }

    if (file.form == HostAppleFile::Form::None)
    {
        m_context.window.ShowMessage (std::filesystem::path (path).filename().wstring() + L" isn't an Apple file: its name doesn't record a type, and it isn't AppleSingle.",
                                      MB_ICONINFORMATION);
        return;
    }

    options.showAccess  = file.form == HostAppleFile::Form::AppleSingle;
    options.showDates   = file.form == HostAppleFile::Form::AppleSingle;
    options.offerRename = file.form == HostAppleFile::Form::AppleSingle;
    options.nameKind    = VolumeKind::Dos33;
    options.leafName    = file.leafName;
    options.isTaken     = [folder = std::filesystem::path (path).parent_path()] (const std::wstring & leaf)
    {
        return GetFileAttributesW ((folder / leaf).c_str()) != INVALID_FILE_ATTRIBUTES;
    };

    AppleFilePropertiesDialog::Show (m_context.window.GetHwnd(), m_context.theme, { file.entry }, VolumeKind::ProDos, false,
                                     [this, &io, &file, &current] (const AppleFileProperties::Edits & edits, std::vector<FileEntry> & inOutEntries) -> std::wstring
    {
        HostAppleFile::Change  change;
        std::wstring           target;
        std::vector<Byte>      fresh;
        HRESULT                result = file.Apply (edits, edits.renameHostFile, change);

        if (result == HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED))
        {
            return L"This AppleSingle file has parts, such as a resource fork, that rewriting it would drop, so it can't be changed here.";
        }

        if (SUCCEEDED (result) && !change.bytes.empty())
        {
            result = io.WriteAllBytes (TextEncoding::WideToNarrow (current), change.bytes);
        }

        target = (std::filesystem::path (current).parent_path() / change.leafName).wstring();

        if (SUCCEEDED (result) && _wcsicmp (target.c_str(), current.c_str()) != 0)
        {
            result = MoveFileExW (current.c_str(), target.c_str(), 0) ? S_OK : HRESULT_FROM_WIN32 (GetLastError());

            if (SUCCEEDED (result))
            {
                current = target;
            }
        }

        m_context.folderSync.RefreshAfterHostChange();

        if (FAILED (result))
        {
            return L"The changes weren't written: " + TextEncoding::NarrowToWide (std::system_category().message (HRESULT_CODE (result)));
        }

        result = io.ReadAllBytes (TextEncoding::WideToNarrow (current), fresh);

        if (SUCCEEDED (result))
        {
            file         = HostAppleFile::Read (std::filesystem::path (current).filename().wstring(), fresh);
            inOutEntries = { file.entry };
        }

        return std::wstring();
    }, &options);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ShowLocationProperties
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::ShowLocationProperties (const Location & location)
{
    //  Home and the roots have no host path to show properties for.
    if (location.kind == Location::Kind::None || location.kind == Location::Kind::Root)
    {
        return;
    }

    if (location.kind == Location::Kind::DiskDirectory)
    {
        m_context.window.ShowMessage (BrowserModel::FormatAddress (location), MB_ICONINFORMATION);
        return;
    }

    ShowHostProperties (location.path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ShowHostProperties
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::ShowHostProperties (const std::wstring & path)
{
    BOOL  shown = SHObjectProperties (m_context.window.GetHwnd(), SHOP_FILEPATH, path.c_str(), nullptr);



    IGNORE_RETURN_VALUE (shown, TRUE);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerProperties::ShowHostProperties
//
//  Open Windows' single Properties sheet for several items, as File Explorer
//  does for a selection.
//
////////////////////////////////////////////////////////////////////////////////

void ExplorerProperties::ShowHostProperties (const std::vector<std::wstring> & paths)
{
    HRESULT                            hr = S_OK;
    std::vector<PIDLIST_ABSOLUTE>      ids;
    ComPtr<IShellItemArray>            items;
    ComPtr<IDataObject>                data;



    for (const std::wstring & path : paths)
    {
        PIDLIST_ABSOLUTE  id = nullptr;

        hr = SHParseDisplayName (path.c_str(), nullptr, &id, 0, nullptr);
        CHR (hr);

        ids.push_back (id);
    }

    hr = SHCreateShellItemArrayFromIDLists ((UINT) ids.size(), (PCIDLIST_ABSOLUTE_ARRAY) ids.data(), &items);
    CHR (hr);

    hr = items->BindToHandler (nullptr, BHID_DataObject, IID_PPV_ARGS (&data));
    CHR (hr);

    hr = SHMultiFileProperties (data.Get(), 0);
    CHR (hr);

Error:
    for (PIDLIST_ABSOLUTE id : ids)
    {
        CoTaskMemFree (id);
    }

    IGNORE_RETURN_VALUE (hr, S_OK);
}
