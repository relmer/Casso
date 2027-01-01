#include "Pch.h"

#include "Core/LongPath.h"
#include "Core/PathResolver.h"
#include "Core/ThreadName.h"

#include "Seams/Win32VolumeWatch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::Win32VolumeWatch
//
////////////////////////////////////////////////////////////////////////////////

Win32VolumeWatch::Win32VolumeWatch (const std::wstring & root)
    : m_root (root)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::~Win32VolumeWatch
//
////////////////////////////////////////////////////////////////////////////////

Win32VolumeWatch::~Win32VolumeWatch()
{
    if (m_stop != nullptr)
    {
        SetEvent (m_stop);
    }

    if (m_thread.joinable())
    {
        m_thread.join();
    }

    if (m_handle != INVALID_HANDLE_VALUE)
    {
        CloseHandle (m_handle);
    }

    if (m_stop != nullptr)
    {
        CloseHandle (m_stop);
    }

    if (m_armed != nullptr)
    {
        CloseHandle (m_armed);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::TryFindRoot
//
//  The folder is open only while its path is read.
//
////////////////////////////////////////////////////////////////////////////////

bool Win32VolumeWatch::TryFindRoot (const std::wstring & folder, std::wstring & outFolder, std::wstring & outRoot)
{
    HRESULT       hr        = S_OK;
    HANDLE        handle    = INVALID_HANDLE_VALUE;
    DWORD         length    = 0;
    BOOL          found     = FALSE;
    std::wstring  win32     = LongPath::ToWin32 (folder);
    std::wstring  real;
    std::wstring  root;
    bool          isNetwork = false;
    bool          isRead    = false;



    handle = CreateFileW (win32.c_str(),
                          FILE_READ_ATTRIBUTES,
                          FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                          nullptr,
                          OPEN_EXISTING,
                          FILE_FLAG_BACKUP_SEMANTICS,
                          nullptr);
    CWR (handle != INVALID_HANDLE_VALUE);

    length = GetFinalPathNameByHandleW (handle, nullptr, 0, FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    CWR (length != 0);

    real.resize (length);
    length = GetFinalPathNameByHandleW (handle, real.data(), (DWORD) real.size(), FILE_NAME_NORMALIZED | VOLUME_NAME_DOS);
    isRead = length != 0 && length < real.size();
    CWR (isRead);

    real.resize (length);
    real      = LongPath::FromWin32 (real);
    isNetwork = PathResolver::IsNetworkPath (real);
    CBR (!isNetwork);

    //  The root is never longer than the path, apart from a separator.
    root.resize (real.size() + 2);
    found = GetVolumePathNameW (real.c_str(), root.data(), (DWORD) root.size());
    CWR (found);

    root.resize (wcslen (root.c_str()));

    outFolder = std::move (real);
    outRoot   = std::move (root);

Error:
    if (handle != INVALID_HANDLE_VALUE)
    {
        CloseHandle (handle);
    }

    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::Open
//
//  A watch whose drive went away is replaced, so a drive plugged in again is
//  watched again.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<Win32VolumeWatch> Win32VolumeWatch::Open (const std::wstring & root)
{
    std::lock_guard<std::mutex>        guard (s_openLock);
    std::shared_ptr<Win32VolumeWatch>  watch = s_open[root].lock();



    if (watch != nullptr && watch->IsAlive())
    {
        return watch;
    }

    watch.reset (new Win32VolumeWatch (root));

    if (!watch->Start())
    {
        s_open.erase (root);
        return nullptr;
    }

    s_open[root] = watch;

    return watch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::Start
//
//  Waits for the first read to be queued, since Windows reports only what
//  happens after it. The thread queues it, because a read ends when the thread
//  that queued it does.
//
////////////////////////////////////////////////////////////////////////////////

bool Win32VolumeWatch::Start()
{
    HRESULT  hr      = S_OK;
    HANDLE   ends[2] = {};
    DWORD    waited  = 0;



    m_handle = CreateFileW (m_root.c_str(),
                            FILE_LIST_DIRECTORY,
                            FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                            nullptr,
                            OPEN_EXISTING,
                            FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OVERLAPPED,
                            nullptr);
    CWR (m_handle != INVALID_HANDLE_VALUE);

    m_stop = CreateEventW (nullptr, TRUE, FALSE, nullptr);
    CWRA (m_stop);

    m_armed = CreateEventW (nullptr, TRUE, FALSE, nullptr);
    CWRA (m_armed);

    m_thread = std::thread ([this]
    {
        ThreadName::Set (L"Casso drive watcher");
        Run();
    });

    //  The thread ends without the event when Windows can't watch the root.
    ends[0] = m_armed;
    ends[1] = m_thread.native_handle();
    waited  = WaitForMultipleObjects (ARRAYSIZE (ends), ends, FALSE, kArmTimeoutMs);
    CBR (waited == WAIT_OBJECT_0);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::Add
//
////////////////////////////////////////////////////////////////////////////////

uint64_t Win32VolumeWatch::Add (const std::wstring & folder, Callback callback)
{
    std::lock_guard<std::mutex>  guard    (m_lock);
    std::wstring                 relative = folder.size() > m_root.size() ? folder.substr (m_root.size()) : std::wstring();
    uint64_t                     id       = m_nextId++;



    m_router.Add (id, relative);
    m_callbacks.emplace (id, std::move (callback));

    return id;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::Remove
//
////////////////////////////////////////////////////////////////////////////////

void Win32VolumeWatch::Remove (uint64_t id)
{
    std::unique_lock<std::mutex>  held (m_lock);



    m_router.Remove (id);
    m_callbacks.erase (id);
    m_called.wait (held, [this, id] { return m_callingId != id; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::Run
//
////////////////////////////////////////////////////////////////////////////////

void Win32VolumeWatch::Run()
{
    HRESULT     hr         = S_OK;
    OVERLAPPED  overlapped = {};
    bool        isStopping = false;



    overlapped.hEvent = CreateEventW (nullptr, TRUE, FALSE, nullptr);
    CWRA (overlapped.hEvent);

    m_buffer.resize (kBufferBytes);
    ReadUntilStopped (overlapped);

    //  A watch that stopped by itself has lost its drive.
    isStopping = WaitForSingleObject (m_stop, 0) == WAIT_OBJECT_0;
    m_isAlive  = false;

    if (!isStopping)
    {
        RouteUnknown();
    }

Error:
    if (overlapped.hEvent != nullptr)
    {
        CloseHandle (overlapped.hEvent);
    }

    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::ReadUntilStopped
//
//  Windows collects changes between two reads, in a buffer as large as the
//  first read's. A read that succeeds with zero bytes indicates that the buffer
//  overflowed and the changes in it are lost.
//
//  Windows reports a rename in two parts, and a read already waiting ends at the
//  first. The next read has the second, so it starts at once. A first part with
//  no second after kCollectMs is routed by itself.
//
////////////////////////////////////////////////////////////////////////////////

void Win32VolumeWatch::ReadUntilStopped (OVERLAPPED & overlapped)
{
    HRESULT              hr       = S_OK;
    constexpr DWORD      kFilter  = FILE_NOTIFY_CHANGE_FILE_NAME | FILE_NOTIFY_CHANGE_DIR_NAME | FILE_NOTIFY_CHANGE_LAST_WRITE | FILE_NOTIFY_CHANGE_SIZE;
    HANDLE               waits[2] = { m_stop, overlapped.hEvent };
    std::vector<Record>  records;



    for (;;)
    {
        DWORD         bytes       = 0;
        DWORD         waited      = 0;
        DWORD         error       = ERROR_SUCCESS;
        BOOL          succeeded   = FALSE;
        bool          isLost      = false;
        std::wstring  renamedFrom = std::move (m_renamedFrom);

        m_renamedFrom.clear();

        succeeded = ReadDirectoryChangesW (m_handle, m_buffer.data(), (DWORD) m_buffer.size(), TRUE, kFilter, nullptr, &overlapped, nullptr);
        CWR (succeeded);

        m_isAlive = true;
        SetEvent (m_armed);

        waited = WaitForMultipleObjects (ARRAYSIZE (waits), waits, FALSE, renamedFrom.empty() ? INFINITE : kCollectMs);

        if (waited == WAIT_TIMEOUT)
        {
            Route ({ Record { FolderChangeRouter::Action::RenamedFrom, renamedFrom } });
            renamedFrom.clear();

            waited = WaitForMultipleObjects (ARRAYSIZE (waits), waits, FALSE, INFINITE);
        }

        //  The kernel writes into the buffer and `overlapped` until the read
        //  ends, so a canceled one is waited for.
        if (waited != WAIT_OBJECT_0 + 1)
        {
            succeeded = CancelIoEx (m_handle, &overlapped);
            IGNORE_RETURN_VALUE (succeeded, TRUE);

            succeeded = GetOverlappedResult (m_handle, &overlapped, &bytes, TRUE);
            IGNORE_RETURN_VALUE (succeeded, TRUE);
            break;
        }

        succeeded = GetOverlappedResult (m_handle, &overlapped, &bytes, FALSE);
        error     = succeeded ? ERROR_SUCCESS : GetLastError();
        isLost    = error == ERROR_NOTIFY_ENUM_DIR || (succeeded && bytes == 0);
        CBREx (succeeded || isLost, HRESULT_FROM_WIN32 (error));

        Parse (isLost ? 0 : bytes, records);

        if (isLost)
        {
            RouteUnknown();
        }
        else
        {
            if (!renamedFrom.empty())
            {
                records.insert (records.begin(), Record { FolderChangeRouter::Action::RenamedFrom, renamedFrom });
            }

            if (!records.empty() && records.back().action == FolderChangeRouter::Action::RenamedFrom)
            {
                m_renamedFrom = records.back().path;
                records.pop_back();
            }

            Route (records);
        }

        waited = WaitForSingleObject (m_stop, bytes < kBusyBytes && m_renamedFrom.empty() ? kCollectMs : 0);

        if (waited == WAIT_OBJECT_0)
        {
            break;
        }
    }

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::Route
//
////////////////////////////////////////////////////////////////////////////////

void Win32VolumeWatch::Route (const std::vector<Record> & records)
{
    std::vector<FolderChangeRouter::Delivery>  deliveries;



    {
        std::lock_guard<std::mutex>  guard (m_lock);

        deliveries = m_router.Route (records);
    }

    Deliver (deliveries);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::RouteUnknown
//
////////////////////////////////////////////////////////////////////////////////

void Win32VolumeWatch::RouteUnknown()
{
    std::vector<FolderChangeRouter::Delivery>  deliveries;



    {
        std::lock_guard<std::mutex>  guard (m_lock);

        deliveries = m_router.RouteUnknown();
    }

    Deliver (deliveries);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::Parse
//
//  The records point into the buffer, or into m_longPaths.
//
////////////////////////////////////////////////////////////////////////////////

void Win32VolumeWatch::Parse (DWORD bytes, std::vector<Record> & outRecords)
{
    size_t  offset = 0;
    bool    isMore = bytes >= offsetof (FILE_NOTIFY_INFORMATION, FileName);



    outRecords.clear();
    m_longFolders.clear();
    m_longPaths.clear();

    while (isMore)
    {
        const FILE_NOTIFY_INFORMATION *  info   = reinterpret_cast<const FILE_NOTIFY_INFORMATION *> (m_buffer.data() + offset);
        Record                           record;

        record.path = GetLongRecordPath (std::wstring_view (info->FileName, info->FileNameLength / sizeof (wchar_t)));

        switch (info->Action)
        {
            case FILE_ACTION_ADDED:             record.action = FolderChangeRouter::Action::Added;        break;
            case FILE_ACTION_REMOVED:           record.action = FolderChangeRouter::Action::Removed;      break;
            case FILE_ACTION_RENAMED_OLD_NAME:  record.action = FolderChangeRouter::Action::RenamedFrom;  break;
            case FILE_ACTION_RENAMED_NEW_NAME:  record.action = FolderChangeRouter::Action::RenamedTo;    break;
            default:                            record.action = FolderChangeRouter::Action::Modified;     break;
        }

        outRecords.push_back (record);

        isMore  = info->NextEntryOffset != 0;
        offset += info->NextEntryOffset;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::HasShortName
//
//  Whether a path can contain an 8.3 name, which has a tilde and a digit.
//
////////////////////////////////////////////////////////////////////////////////

bool Win32VolumeWatch::HasShortName (std::wstring_view path)
{
    size_t  tilde = path.find (L'~');



    while (tilde != std::wstring_view::npos)
    {
        if (tilde + 1 < path.size() && path[tilde + 1] >= L'0' && path[tilde + 1] <= L'9')
        {
            return true;
        }

        tilde = path.find (L'~', tilde + 1);
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::GetLongRecordPath
//
//  Only the folder part needs this. Windows always reports the long name of
//  the entry itself.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring_view Win32VolumeWatch::GetLongRecordPath (std::wstring_view path)
{
    size_t             slash  = path.rfind (L'\\');
    std::wstring_view  folder = (slash == std::wstring_view::npos) ? std::wstring_view() : path.substr (0, slash);
    std::wstring       key    = std::wstring (folder);
    std::wstring       expanded;
    auto               found  = m_longFolders.end();



    if (!HasShortName (folder))
    {
        return path;
    }

    found = m_longFolders.find (key);

    if (found == m_longFolders.end())
    {
        expanded = LongPath::ExpandShortNames (m_root + key);
        found    = m_longFolders.emplace (key, expanded.size() > m_root.size() ? expanded.substr (m_root.size()) : key).first;
    }

    m_longPaths.push_back (found->second + std::wstring (path.substr (slash)));

    return m_longPaths.back();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Win32VolumeWatch::Deliver
//
//  Each callback runs without the lock. m_callingId is set while one runs, so
//  that Remove can wait until it is done.
//
////////////////////////////////////////////////////////////////////////////////

void Win32VolumeWatch::Deliver (const std::vector<FolderChangeRouter::Delivery> & deliveries)
{
    for (const FolderChangeRouter::Delivery & delivery : deliveries)
    {
        Callback  callback;

        {
            std::lock_guard<std::mutex>  guard (m_lock);
            auto                         found = m_callbacks.find (delivery.id);

            if (found == m_callbacks.end())
            {
                continue;
            }

            callback    = found->second;
            m_callingId = delivery.id;
        }

        callback (delivery.changes);

        {
            std::lock_guard<std::mutex>  guard (m_lock);

            m_callingId = 0;
        }

        m_called.notify_all();
    }
}
