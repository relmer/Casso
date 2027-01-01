#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/FolderWatch.h"
#include "CassoExplorer/Model/RemovableMediaWatch.h"
#include "Seams/Win32DeviceChangeWatch.h"


struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerFolderSync
//
//  What changes outside the window: the host folders watched and read
//  again once a burst of changes settles, the known folders, Quick
//  access, and drives attached or removed.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerFolderSync
{
public:
    explicit ExplorerFolderSync (ExplorerContext & context);

    //  How often the drive letters are compared for one attached or removed,
    //  and the media watch checks for a card put in or taken out. Windows
    //  sends a notification for a card or a reader attached or removed, and
    //  the cards are listed again kDeviceSoonMs and kDeviceLateMs after it,
    //  since a device just attached may not be readable yet.
    static constexpr UINT  kDrivePollMs   = 2000;
    static constexpr UINT  kDeviceSoonMs  = 500;
    static constexpr UINT  kDeviceLateMs  = 3000;

    //  File Explorer's Quick access, pinned and frequent folders alike, is the
    //  jump list of this application id, in the Recent folder's
    //  AutomaticDestinations.
    static constexpr const wchar_t *  kQuickAccessFile = L"f01b4d95cf55d32a.automaticDestinations-ms";
    static constexpr const wchar_t *  kRecentItemsFile = L"5f7b5f1e01b83767.automaticDestinations-ms";

    void            StartWatch                  ();
    void            StartPolling                ();
    bool            IsWatching                  () const { return m_folderWatch != nullptr; }
    bool            HasCheckedMedia             () const { return m_mediaWatch.HasLooked(); }
    void            UpdateWatchedFolders        ();
    void            RefreshChangedFolders       ();
    void            UpdateList                  (const FolderChanges & changes);

    //  The changes in the folder the list shows, or null. Inside a disk image,
    //  they are the ones in the image's folder, when the image changed.
    const FolderChanges  * FindShownChanges            (const std::vector<FolderChanges> & changes) const;
    bool                   RefreshOpenTreeFolders      (const std::vector<FolderChanges> & changes);
    bool                   FollowRenames               (std::vector<FolderChanges> & inOutChanges);
    static bool            IsSameFolder                (const std::wstring & a, const std::wstring & b);
    void                   RefreshAfterHostChange      (const std::wstring & select = std::wstring());
    void                   RefreshTreeFolder           (const std::wstring & folder);
    void                   ReloadKnownFolders          ();
    void                   ReloadKnownFoldersIfChanged ();
    void                   RefreshQuickAccessIfChanged ();
    static int64_t         GetQuickAccessStamp         (const std::wstring & directory);
    static int64_t         GetFileStamp                (const std::wstring & path);
    void                   CheckDrives                 ();

    //  The timer's look: the drives and cards listed again only when the
    //  drive letters changed. And a device attached or removed, which lists
    //  them again shortly after.
    void            PollDrives                  ();
    void            HandleDeviceChange          ();
    void            HandleDeviceTimer           (UINT_PTR timerId);

    //  For a list just filled: a storage card that opened for it has its
    //  partitions listed in the tree at once, rather than at the next poll.
    void            CheckOpenedCard             ();

    //  The tabs' host folders, for thumbnails of whole folders. A list just
    //  filled has its folder swept again. With the Casso node in the active
    //  tab after any input in the window, the node's folders start at once.
    void            UpdateThumbnailFolders      (bool listed);
    void            ChangeKnownFolder           (const std::wstring & folder, bool add);

    void  HandleFolderChanged ();
    void  HandleSettleTimer   ();

private:
    bool                       UpdateStorageCards     ();
    void                       LeaveDriveWithoutMedia (DWORD media);
    std::vector<std::wstring>  GetCassoFolders        ();
    std::vector<std::wstring>  GetCassoImages         ();

    ExplorerContext               & m_context;
    std::unique_ptr<FolderWatch>    m_folderWatch;
    Win32DeviceChangeWatch          m_deviceWatch;
    RemovableMediaWatch             m_mediaWatch;
    ULONGLONG                       m_firstChangeMs    = 0;   // 0: no change waiting
    DWORD                           m_driveMask        = 0;   // GetLogicalDrives at the last look
    DWORD                           m_mediaMask        = 0;   // the removable drives with media in them at the last look
    std::wstring                    m_quickAccessDir;   // where File Explorer keeps Quick access
    int64_t                         m_quickAccessStamp = 0;   // its file's last write at the last look
    int64_t                         m_recentStamp      = 0;
    std::string                     m_knownFoldersText;   // KnownFolders.json as last read
    std::wstring                    m_storageCardKey;     // the storage cards at the last look, as text
    std::vector<int>                m_storageCardDrives;  // their drive numbers
    std::vector<int>                m_openCardDrives;     // the cards open at the last look
    std::vector<std::wstring>       m_expandIds;          // card nodes to open once the tree has them
};
