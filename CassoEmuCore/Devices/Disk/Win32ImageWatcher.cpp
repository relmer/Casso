#include "Pch.h"
#include "Core/FolderChange.h"
#include "Core/LongPath.h"

#include "Core/ThreadName.h"
#include "Seams/Win32VolumeWatch.h"

#include "Win32ImageWatcher.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ImageWatcher::~Win32ImageWatcher
//
//  Every watch stops before the object goes.
//
////////////////////////////////////////////////////////////////////////////////

Win32ImageWatcher::~Win32ImageWatcher()
{
    std::lock_guard<std::mutex>  guard (m_mutex);



    for (auto & entry : m_watches)
    {
        CloseWatch (*entry.second);
    }

    m_watches.clear();

    while (!m_volumes.empty())
    {
        CloseVolume (m_volumes.begin()->first);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ImageWatcher::Watch
//
//  Begins reporting changes under a directory.
//
//  FALSE IS A STATE, NOT A FAILURE. A path that cannot be opened for
//  notification -- a share that does not support it, a folder that has gone --
//  leaves the caller unwatched and knowing it, and the check made before every
//  write is what carries the guarantee either way.
//
//  A DIRECTORY ALREADY WATCHED SUCCEEDS WITHOUT A SECOND THREAD. Two disks out
//  of one folder is ordinary, and it is one watch.
//
////////////////////////////////////////////////////////////////////////////////

bool Win32ImageWatcher::Watch (const std::string & directory, Callback callback)
{
    std::lock_guard<std::mutex>  guard (m_mutex);
    std::wstring                 wide  = LongPath::ToWin32 (directory);
    bool                         began = false;



    if (m_watches.find (directory) != m_watches.end())
    {
        return true;
    }

    if (TryWatchVolume (directory, callback))
    {
        return true;
    }

    {
        auto    watch  = std::make_unique<DirectoryWatch> ();
        HANDLE  opened = CreateFileW (wide.c_str(),
                                      FILE_LIST_DIRECTORY,
                                      FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                      nullptr,
                                      OPEN_EXISTING,
                                      FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
                                      nullptr);

        if (opened != INVALID_HANDLE_VALUE)
        {
            watch->directory = opened;
            watch->stop      = CreateEventW (nullptr, TRUE, FALSE, nullptr);
            watch->armed     = CreateEventW (nullptr, TRUE, FALSE, nullptr);
            watch->callback  = std::move (callback);

            if (watch->stop != nullptr && watch->armed != nullptr)
            {
                DirectoryWatch *  raw = watch.get();

                raw->worker = std::thread ([raw, directory] { HRESULT hrName = ThreadName::SetForCurrentThread (L"Casso disk image watcher"); IGNORE_RETURN_VALUE (hrName, S_OK); Win32ImageWatcher::RunWatch (raw, directory); });

                //  WAIT UNTIL IT IS ACTUALLY LISTENING. The platform reports
                //  what happens after ReadDirectoryChangesW is called, so
                //  returning the moment the thread exists leaves a window
                //  where a write goes unseen -- and a mount followed
                //  immediately by a build is exactly that window.
                began = (WaitForSingleObject (raw->armed, kArmTimeoutMs) == WAIT_OBJECT_0);

                if (began)
                {
                    m_watches[directory] = std::move (watch);
                }
                else
                {
                    //  Never armed. Stop the thread and report not-watching,
                    //  which the check before every write already covers.
                    CloseWatch (*watch);
                }
            }
            else
            {
                if (watch->stop != nullptr)
                {
                    CloseHandle (watch->stop);
                    watch->stop = nullptr;
                }

                CloseHandle (opened);
                watch->directory = INVALID_HANDLE_VALUE;
            }
        }
    }

    return began;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ImageWatcher::Unwatch
//
//  Stops reporting. A directory that was never watched is not an error.
//
////////////////////////////////////////////////////////////////////////////////

void Win32ImageWatcher::Unwatch (const std::string & directory)
{
    std::lock_guard<std::mutex>  guard (m_mutex);
    auto                         found = m_watches.find (directory);



    if (found != m_watches.end())
    {
        CloseWatch (*found->second);
        m_watches.erase (found);
    }

    CloseVolume (directory);

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ImageWatcher::TryWatchVolume
//
//  A directory whose drive went away is watched again, for one plugged in again.
//  Called with m_mutex locked.
//
////////////////////////////////////////////////////////////////////////////////

bool Win32ImageWatcher::TryWatchVolume (const std::string & directory, const Callback & callback)
{
    auto          found = m_volumes.find (directory);
    std::wstring  folder;
    std::wstring  root;
    VolumeEntry   entry;



    if (found != m_volumes.end() && found->second.volume->IsAlive())
    {
        return true;
    }

    CloseVolume (directory);

    if (!Win32VolumeWatch::TryFindRoot (LongPath::ToWin32 (directory), folder, root))
    {
        return false;
    }

    entry.volume = Win32VolumeWatch::Open (root);

    if (entry.volume == nullptr)
    {
        return false;
    }

    entry.id = entry.volume->Add (folder, [directory, callback] (const std::vector<FolderChange> & changes) { ReportChanges (directory, changes, callback); });
    m_volumes.emplace (directory, std::move (entry));

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ImageWatcher::CloseVolume
//
//  Returns once a callback for the directory that is already running is done.
//  Called with m_mutex locked.
//
////////////////////////////////////////////////////////////////////////////////

void Win32ImageWatcher::CloseVolume (const std::string & directory)
{
    auto         found = m_volumes.find (directory);
    VolumeEntry  entry;



    if (found == m_volumes.end())
    {
        return;
    }

    entry = std::move (found->second);
    m_volumes.erase (found);
    entry.volume->Remove (entry.id);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ImageWatcher::ReportChanges
//
////////////////////////////////////////////////////////////////////////////////

void Win32ImageWatcher::ReportChanges (
    const std::string                & directory,
    const std::vector<FolderChange>  & changes,
    const Callback                   & callback)
{
    fs::path         folder    = fs::path (directory);
    bool             isUnknown = false;
    std::error_code  error;



    if (!callback)
    {
        return;
    }

    for (const FolderChange & change : changes)
    {
        isUnknown = isUnknown || change.kind == FolderChange::Kind::Unknown;
    }

    if (isUnknown)
    {
        for (fs::directory_iterator it (LongPath::ToWin32 (directory), error), end; !error && it != end; it.increment (error))
        {
            callback ((folder / it->path().filename()).string());
        }

        return;
    }

    for (const FolderChange & change : changes)
    {
        if (!change.oldName.empty())
        {
            callback ((folder / change.oldName).string());
        }

        callback ((folder / change.name).string());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ImageWatcher::CloseWatch
//
//  Stops one watch and waits for its thread.
//
//  THE STOP EVENT IS SET BEFORE THE I/O IS CANCELLED, so the worker sees the
//  reason it woke rather than treating a cancelled read as a real change.
//
////////////////////////////////////////////////////////////////////////////////

void Win32ImageWatcher::CloseWatch (DirectoryWatch & watch)
{
    BOOL  cancelled = FALSE;



    if (watch.stop != nullptr)
    {
        SetEvent (watch.stop);
    }

    if (watch.directory != INVALID_HANDLE_VALUE)
    {
        //  A read that had already completed cancels as "nothing to cancel",
        //  which is the ordinary case rather than a failure: the stop event
        //  above is what actually ends the loop.
        cancelled = CancelIoEx (watch.directory, nullptr);
        IGNORE_RETURN_VALUE (cancelled, TRUE);
    }

    if (watch.worker.joinable())
    {
        watch.worker.join();
    }

    if (watch.directory != INVALID_HANDLE_VALUE)
    {
        CloseHandle (watch.directory);
        watch.directory = INVALID_HANDLE_VALUE;
    }

    if (watch.stop != nullptr)
    {
        CloseHandle (watch.stop);
        watch.stop = nullptr;
    }

    if (watch.armed != nullptr)
    {
        CloseHandle (watch.armed);
        watch.armed = nullptr;
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ImageWatcher::RunWatch
//
//  Reads change records until told to stop.
//
//  RENAMES ARE WATCHED ALONGSIDE WRITES, and that is the case that matters
//  rather than an extra. Both writers here commit by renaming a temporary over
//  the image, so the record that says the image changed is a rename record and
//  not a write one.
//
//  A RECORD IS REPORTED WITHOUT BEING JUDGED. Whether the named file is one
//  this session cares about, and whether its contents actually differ, are both
//  decided above -- here by the recorded identity, which is what stops the
//  emulator's own commit from coming back as somebody else's change.
//
////////////////////////////////////////////////////////////////////////////////

void Win32ImageWatcher::RunWatch (DirectoryWatch * watch, std::string directory)
{
    std::vector<Byte>  buffer (kChangeBufferBytes);
    OVERLAPPED         overlapped = {};
    HANDLE             waits[2]   = {};
    bool               running    = true;



    ThreadName::Set (L"Casso disk image watcher");

    overlapped.hEvent = CreateEventW (nullptr, TRUE, FALSE, nullptr);

    if (overlapped.hEvent == nullptr)
    {
        return;
    }

    waits[0] = watch->stop;
    waits[1] = overlapped.hEvent;

    while (running)
    {
        DWORD  transferred = 0;
        DWORD  waited      = 0;
        BOOL   queued      = FALSE;
        BOOL   ended       = FALSE;

        ResetEvent (overlapped.hEvent);

        queued = ReadDirectoryChangesW (watch->directory,
                                        buffer.data(),
                                        (DWORD) buffer.size(),
                                        FALSE,
                                        FILE_NOTIFY_CHANGE_FILE_NAME
                                            | FILE_NOTIFY_CHANGE_LAST_WRITE
                                            | FILE_NOTIFY_CHANGE_SIZE,
                                        nullptr,
                                        &overlapped,
                                        nullptr);

        if (!queued)
        {
            running = false;
            break;
        }

        //  Only now is the platform actually reporting. Whoever asked for this
        //  watch is waiting on exactly this.
        SetEvent (watch->armed);

        waited = WaitForMultipleObjects (2, waits, FALSE, INFINITE);

        if (waited != (WAIT_OBJECT_0 + 1))
        {
            //  THE READ IS PENDING HERE. When it ends, the kernel writes its
            //  status into `overlapped` and its change list into `buffer`.
            //  Cancel it and wait for that write before this frame returns, or
            //  the write lands on a dead stack.
            ended = CancelIoEx (watch->directory, &overlapped);
            IGNORE_RETURN_VALUE (ended, TRUE);

            ended = GetOverlappedResult (watch->directory, &overlapped, &transferred, TRUE);
            IGNORE_RETURN_VALUE (ended, FALSE);

            running = false;
            break;
        }

        if (!GetOverlappedResult (watch->directory, &overlapped, &transferred, FALSE))
        {
            running = false;
            break;
        }

        //  Zero bytes means the platform's buffer overflowed and records were
        //  dropped. Nothing is retried: the check before every write still
        //  holds, and the next record about the same file arrives anyway.
        {
            size_t  offset = 0;

            while (transferred > 0 && offset + sizeof (FILE_NOTIFY_INFORMATION) <= transferred)
            {
                const FILE_NOTIFY_INFORMATION *  record =
                    reinterpret_cast<const FILE_NOTIFY_INFORMATION *> (buffer.data() + offset);

                std::wstring  name (record->FileName,
                                    record->FileNameLength / sizeof (wchar_t));

                if (watch->callback)
                {
                    fs::path  full = fs::path (directory) / name;

                    watch->callback (full.string());
                }

                if (record->NextEntryOffset == 0)
                {
                    break;
                }

                offset += record->NextEntryOffset;
            }
        }
    }

    CloseHandle (overlapped.hEvent);

    return;
}
