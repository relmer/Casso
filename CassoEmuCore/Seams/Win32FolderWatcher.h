#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/IFolderWatcher.h"





class Win32VolumeWatch;





////////////////////////////////////////////////////////////////////////////////
//
//  Win32FolderWatcher
//
//  A LOCAL FOLDER IS WATCHED THROUGH ITS DRIVE, by Win32VolumeWatch, which
//  reports each change and has no open handle on the folder.
//
//  A NETWORK FOLDER IS WATCHED BY ITSELF, and so does a local one whose
//  drive can't be watched. Watching a whole share would send every change
//  anybody makes there over the network. These use FindFirstChangeNotification,
//  which reports only that the folder changed, and which one thread can wait
//  on for every folder at once.
//
//  THE LIMIT ON THOSE IS THE WAIT'S. WaitForMultipleObjects takes 64 handles,
//  two of which are for stopping and for waking the thread when the set
//  changes.
//
//  EVERY CALLBACK ARRIVES ON THE SERVICE THREAD, so a handler does no more
//  than record. The re-read happens on the thread that owns the window.
//
//  A NETWORK FOLDER IS OPENED ON A THREAD OF ITS OWN. Opening one waits on
//  the share until the network times out on an unreachable one,
//  so Watch returns at once and the folder joins the set when its handle
//  arrives. That thread shares only the state below, so it can outlive the
//  watcher and close its handle itself.
//
////////////////////////////////////////////////////////////////////////////////

class Win32FolderWatcher : public IFolderWatcher
{
public:

    Win32FolderWatcher () = default;
    ~Win32FolderWatcher () override;

    bool  Watch   (const std::wstring & directory, Callback callback) override;
    void  Unwatch (const std::wstring & directory) override;

    bool  HasOpenHandle (const std::wstring & directory) const override;

    //  Folders watched by themselves: the wait's 64, less the stop and wake
    //  handles.
    static constexpr size_t  kMaxFolders = MAXIMUM_WAIT_OBJECTS - 2;

private:

    struct FolderEntry
    {
        HANDLE    notification = INVALID_HANDLE_VALUE;
        Callback  callback;
    };

    //  A folder watched through its drive.
    struct VolumeEntry
    {
        std::shared_ptr<Win32VolumeWatch>  volume;
        uint64_t                           id = 0;
    };

    bool  TryWatchVolume (const std::wstring & directory, const Callback & callback);

    //  Waits on every notification at once, re-arming whichever fired. Runs on
    //  the one service thread.
    void  RunService ();

    //  Starts the service thread if it is not already running. Called with the
    //  lock held.
    void  EnsureService ();
    void  DropUnusable  (const std::vector<std::wstring> & directories);

    //  Adds a folder whose handle is open, closing the handle instead when the
    //  folder is already watched or the set is full.
    bool  AddFolder (const std::wstring & directory, HANDLE notification, Callback callback);

    void  Stop ();

    //  Network folders being opened, and whether the watcher is there to
    //  receive them.
    struct NetworkOpens
    {
        std::mutex              lock;
        bool                    alive = true;
        std::set<std::wstring>  pending;
    };

    mutable std::mutex                             m_lock;
    std::map<std::wstring, FolderEntry>            m_folders;
    std::map<std::wstring, VolumeEntry>            m_volumes;
    std::wstring                                   m_calling;   // the folder whose callback is running
    std::condition_variable                        m_called;
    std::thread                                    m_service;
    HANDLE                                         m_stop    = nullptr;
    HANDLE                                         m_wake    = nullptr;
    std::shared_ptr<NetworkOpens>                  m_network = std::make_shared<NetworkOpens>();
};
