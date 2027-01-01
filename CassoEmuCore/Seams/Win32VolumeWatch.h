#pragma once

#include "Pch.h"

#include "Core/FolderChangeRouter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch
//
//  Changes in a few folders of one drive, read through a single handle on the
//  drive's root.
//
//  WHY THE ROOT. Windows fails a rename, move or delete of a folder with
//  "access denied" while any folder inside it is open, in any program, and a
//  watched folder is open for as long as it is watched. No folder is above a
//  drive's root, so an open root doesn't block a rename.
//
//  THE COST IS EVERY CHANGE ON THE DRIVE. The router discards the ones outside
//  the folders added. The thread reads at most every kCollectMs, with Windows
//  collecting changes in between, so a busy drive causes few wakeups.
//
//  EVERY WINDOW SHARES ONE. Open returns the watch that is already running on
//  a root, and the handle closes with the last reference.
//
//  Callbacks run on the watch's thread. Remove returns only once a callback
//  for that folder that is already running is done, so it can't be called from
//  a callback.
//
////////////////////////////////////////////////////////////////////////////////

class Win32VolumeWatch
{
public:

    using Callback = std::function<void (const std::vector<FolderChange> & changes)>;

    ~Win32VolumeWatch ();

    Win32VolumeWatch (const Win32VolumeWatch &) = delete;
    Win32VolumeWatch &  operator= (const Win32VolumeWatch &) = delete;

    //  The folder's path with links and substituted drives resolved, and the
    //  root of its drive, with a trailing separator. False for a folder on a
    //  network share and for one that can't be opened.
    static bool  TryFindRoot (const std::wstring & folder, std::wstring & outFolder, std::wstring & outRoot);

    //  Null where the root can't be opened or its file system doesn't report
    //  changes.
    static std::shared_ptr<Win32VolumeWatch>  Open (const std::wstring & root);

    //  `folder` is a path TryFindRoot returned for this watch's root. The id
    //  is never 0.
    uint64_t  Add     (const std::wstring & folder, Callback callback);
    void      Remove  (uint64_t id);

    //  False once the drive is gone. Every folder gets an unknown change then.
    bool      IsAlive () const { return m_isAlive; }

private:

    explicit Win32VolumeWatch (const std::wstring & root);

    using Record = FolderChangeRouter::Record;

    bool  Start            ();
    void  Run              ();
    void  ReadUntilStopped (OVERLAPPED & overlapped);
    void  Route            (const std::vector<Record> & records);
    void  RouteUnknown     ();
    void  Deliver          (const std::vector<FolderChangeRouter::Delivery> & deliveries);
    void  Parse            (DWORD bytes, std::vector<Record> & outRecords);

    //  The path of a record, with any 8.3 folder name in it made long. Windows
    //  reports the folder path that the other program used.
    std::wstring_view  GetLongRecordPath (std::wstring_view path);
    static bool        HasShortName      (std::wstring_view path);

    static constexpr DWORD   kCollectMs       = 100;
    static constexpr DWORD   kArmTimeoutMs    = 2000;
    static constexpr size_t  kBufferBytes     = 1024 * 1024;

    //  A read that fills this much of the buffer is followed by another right
    //  away.
    static constexpr size_t  kBusyBytes       = kBufferBytes / 8;

    static inline std::mutex                                               s_openLock;
    static inline std::map<std::wstring, std::weak_ptr<Win32VolumeWatch>>  s_open;

    std::wstring                                m_root;
    HANDLE                                      m_handle    = INVALID_HANDLE_VALUE;
    HANDLE                                      m_stop      = nullptr;
    HANDLE                                      m_armed     = nullptr;
    std::thread                                 m_thread;
    std::atomic<bool>                           m_isAlive   = false;

    //  Used on the thread alone. The long forms last for one read, since a
    //  folder can be renamed between two.
    std::vector<Byte>                           m_buffer;
    std::map<std::wstring, std::wstring>        m_longFolders;
    std::deque<std::wstring>                    m_longPaths;

    //  The old path of a rename whose new one wasn't in the same read.
    std::wstring                                m_renamedFrom;

    //  Guards the rest.
    std::mutex                                  m_lock;
    std::condition_variable                     m_called;
    FolderChangeRouter                          m_router;
    std::unordered_map<uint64_t, Callback>      m_callbacks;
    uint64_t                                    m_nextId    = 1;
    uint64_t                                    m_callingId = 0;
};
