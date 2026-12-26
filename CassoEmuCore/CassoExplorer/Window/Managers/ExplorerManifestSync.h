#pragma once

#include "Pch.h"

#include "CassoLink/FullSend/FullSendManifestFile.h"
#include "Devices/Disk/IDiskFileIo.h"
#include "Seams/IShellItemVerbs.h"

struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerManifestSync
//
//  A Full Send folder's manifest updated for what Casso Explorer does to its
//  images: a rename renames the image's rows, a deletion removes them, and a
//  restore, by Undo or from the Recycle Bin while this window is open, puts
//  them back. A move or a copy to another folder adds the rows to that
//  folder's manifest, and a move removes them from the first. A manifest whose
//  last row a deletion or a move removes goes to the Recycle Bin.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerManifestSync
{
public:
    explicit ExplorerManifestSync (ExplorerContext & context);

    void  NoteRename   (const std::wstring & oldPath, const std::wstring & newName);
    void  NoteDeletes  (const std::vector<std::wstring> & paths, bool isUndo = false);
    void  NoteRestores (const std::vector<std::wstring> & paths);

    //  Files moved or copied to another folder. A raw capture's reads file is
    //  moved or copied with it, and is added to the result, so that an undo
    //  of the step includes it. Returns the paths of the manifests this
    //  created.
    std::vector<std::wstring>  NoteTransfers (IShellItemVerbs::PasteResult & ioPasted, bool isUndo = false);

    //  Those of the manifests that have no rows go to the Recycle Bin. An undo
    //  passes the ones its step created.
    void  RecycleEmpty (const std::vector<std::wstring> & manifests);

    //  Files about to be dropped on a folder's drop target, which may write
    //  them after the drop returns and rename them, and which doesn't report
    //  whether it moved them. ResolveTransfers notes each one that has
    //  arrived, until kExpectedMs after the drop.
    void  ExpectTransfers  (const std::vector<std::wstring> & sources, const std::wstring & folder, uint64_t nowMs);
    void  ResolveTransfers (uint64_t nowMs);

    static constexpr uint64_t  kExpectedMs = 120'000;

private:
    //  A dropped file that hasn't arrived, or that has while its source is
    //  there, as in a copy or in a move that isn't finished.
    struct ExpectedTransfer
    {
        std::string                       source;
        std::string                       folder;
        std::string                       hash;             // of the whole file
        std::map<std::string, FileStamp>  before;           // the folder's files at the drop, by name in lowercase
        std::string                       arrived;          // empty until it has
        uint64_t                          untilMs   = 0;
        bool                              isListed  = false;
        bool                              hasReads  = false;   // its reads file was dropped with it
    };

    //  NoteTransfers without the recycling. The manifests a move removed rows
    //  from are added to ioReduced.
    std::vector<std::wstring>  UpdateManifests (IShellItemVerbs::PasteResult & ioPasted, std::vector<std::wstring> & ioReduced);

    void         RenameInFullSend (const std::string & oldName, const std::string & newName);
    void         TransferReads    (IShellItemVerbs::PasteResult & ioPasted, size_t image);
    bool         ResolveTransfer  (ExpectedTransfer & expected, std::vector<std::wstring> & ioReduced);
    std::string  FindArrival      (const ExpectedTransfer & expected);
    bool         IsListed         (const std::string & path);

    static bool         IsSamePath    (const std::string & a, const std::string & b) { return _stricmp (a.c_str(), b.c_str()) == 0; }
    static std::string  GetFolder     (const std::string & path)                     { return std::filesystem::path (path).parent_path().string(); }
    static std::string  GetName       (const std::string & path)                     { return std::filesystem::path (path).filename().string(); }
    static std::string  MakeLowercase (std::string text);

    static std::wstring  GetManifestPath (const std::string & folder);

    //  What a deleted image's deletion removed and changed in the manifest,
    //  and the folder as it was deleted from.
    struct RemovedRows
    {
        std::string      folder;
        FullSendRemoval  removal;
    };

    ExplorerContext                      & m_context;
    std::map<std::wstring, RemovedRows>    m_removedRows;   // by the image's path in lowercase
    std::vector<ExpectedTransfer>          m_expected;
};