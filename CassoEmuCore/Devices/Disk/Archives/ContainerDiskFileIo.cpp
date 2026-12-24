#include "Pch.h"

#include "Devices/Disk/Archives/ContainerDiskFileIo.h"
#include "Devices/Disk/Archives/ContainerPath.h"
#include "Devices/Disk/DurableCommit.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::IsNested
//
////////////////////////////////////////////////////////////////////////////////

bool ContainerDiskFileIo::IsNested (const std::string & path)
{
    int  drive     = 0;
    int  partition = 0;



    return ContainerPath::IsNested (path) && PhysicalCards::ParsePath (path, drive, partition) != PhysicalCards::PathKind::Partition;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::ReadAllBytes
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::ReadAllBytes (const std::string & path, std::vector<Byte> & outBytes)
{
    BatchedHost  batched;



    if (IsNested (path))
    {
        return ReadNested (path, outBytes);
    }

    if (FindBatched (path, batched))
    {
        outBytes = *batched.bytes;
        return S_OK;
    }

    return m_inner.ReadAllBytes (path, outBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::WriteAllBytes
//
//  A nested file that is in its container is replaced there; any other is
//  stored in memory until a rename or replace. In a batch, so is a commit's
//  temporary file for a plain file that is there already.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::WriteAllBytes (const std::string & path, const std::vector<Byte> & bytes)
{
    HRESULT  hr = S_OK;



    ForgetCached();

    if (!IsNested (path))
    {
        return HoldReplacement (path, bytes) ? S_OK : m_inner.WriteAllBytes (path, bytes);
    }

    if (Exists (path))
    {
        hr = CommitNested (path, bytes);
    }
    else
    {
        std::lock_guard<std::mutex>  lock (m_mutex);

        m_pending[path] = bytes;
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::WriteAt
//
//  A nested file is written whole, never in place. A plain file changed in
//  the open batch is changed in memory.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::WriteAt (const std::string & path, uint64_t offset, std::span<const Byte> bytes)
{
    HRESULT            hr      = S_OK;
    BatchedHost        batched;
    std::vector<Byte>  changed;
    bool               inside  = false;



    ForgetCached();

    if (IsNested (path))
    {
        return HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
    }

    if (!FindBatched (path, batched))
    {
        return m_inner.WriteAt (path, offset, bytes);
    }

    changed = *batched.bytes;
    inside  = offset <= changed.size() && bytes.size() <= changed.size() - offset;
    CBREx (inside, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));

    std::copy (bytes.begin(), bytes.end(), changed.begin() + (ptrdiff_t) offset);

    if (!StoreBatched (path, changed))
    {
        hr = m_inner.WriteAt (path, offset, bytes);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::ReadAt
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::ReadAt (const std::string & path, uint64_t offset, std::span<Byte> outBytes)
{
    HRESULT      hr      = S_OK;
    bool         inside  = false;
    BatchedHost  batched;
    SharedBytes  bytes;



    if (!IsNested (path) && !FindBatched (path, batched))
    {
        return m_inner.ReadAt (path, offset, outBytes);
    }

    if (batched.bytes != nullptr)
    {
        bytes = batched.bytes;
    }
    else
    {
        hr = OpenNested (path, bytes);
        CHR (hr);
    }

    inside = offset <= bytes->size() && outBytes.size() <= bytes->size() - offset;
    CBREx (inside, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));

    std::copy_n (bytes->begin() + (ptrdiff_t) offset, outBytes.size(), outBytes.begin());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::Stat
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::Stat (const std::string & path, FileStamp & outStamp)
{
    std::string  hostPath = IsNested (path) ? ContainerPath::Parse (path).GetHost() : path;
    BatchedHost  batched;



    if (FindBatched (hostPath, batched))
    {
        outStamp = batched.current;
        return S_OK;
    }

    return m_inner.Stat (hostPath, outStamp);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::Exists
//
//  A nested file exists when it is stored in memory or opens.
//
////////////////////////////////////////////////////////////////////////////////

bool ContainerDiskFileIo::Exists (const std::string & path)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  bytes;



    if (!IsNested (path))
    {
        return IsPending (path) || m_inner.Exists (path);
    }

    hr = ReadNested (path, bytes);

    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::Remove
//
//  Only a nested file stored in memory is removed; a file in a container is
//  deleted through the container's volume. A plain file stored in memory is
//  forgotten.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::Remove (const std::string & path)
{
    std::vector<Byte>  bytes;
    bool               taken = false;



    ForgetCached();

    taken = TakePending (path, bytes);

    if (!IsNested (path))
    {
        return taken ? S_OK : m_inner.Remove (path);
    }


    return taken ? S_OK : HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::ListFiles
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::ListFiles (const std::string & folder, std::vector<std::string> & outNames)
{
    return m_inner.ListFiles (folder, outNames);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::ReplaceAtomically
//
//  A plain file's temporary stored in memory goes into the open batch, or,
//  if the batch ended since, is committed now.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::ReplaceAtomically (const std::string & tempPath, const std::string & targetPath)
{
    HRESULT               hr    = S_OK;
    bool                  taken = false;
    std::vector<Byte>     bytes;
    CommitPlan::Progress  progress;



    ForgetCached();

    taken = TakePending (tempPath, bytes);

    if (!IsNested (targetPath) && !taken)
    {
        return m_inner.ReplaceAtomically (tempPath, targetPath);
    }

    if (!IsNested (targetPath))
    {
        BAIL_OUT_IF (StoreBatched (targetPath, bytes), S_OK);

        hr = DurableCommit::Commit (m_inner, targetPath, bytes, CommitPlan::NextInvocationTag(), CommitMode::Replace, progress);
        CHR (hr);
    }
    else
    {
        CBREx (taken, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

        hr = CommitNested (targetPath, bytes);
        CHR (hr);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::FlushToStorage
//
//  A nested file is flushed when its host file is committed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::FlushToStorage (const std::string & path)
{
    return (IsNested (path) || IsPending (path)) ? S_OK : m_inner.FlushToStorage (path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::CopyFileMetadata
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::CopyFileMetadata (const std::string & fromPath, const std::string & toPath)
{
    bool  inMemory = IsNested (fromPath) || IsNested (toPath) || IsPending (toPath);



    return inMemory ? S_OK : m_inner.CopyFileMetadata (fromPath, toPath);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::SetHidden
//
//  A file in a container, or stored in memory, has no attributes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::SetHidden (const std::string & path, bool hidden)
{
    bool  inMemory = IsNested (path) || IsPending (path);



    return inMemory ? S_OK : m_inner.SetHidden (path, hidden);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::RenameWithoutReplacing
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::RenameWithoutReplacing (const std::string & tempPath, const std::string & targetPath)
{
    HRESULT            hr     = S_OK;
    bool               taken  = false;
    bool               exists = false;
    std::vector<Byte>  bytes;



    ForgetCached();

    if (!IsNested (targetPath))
    {
        return m_inner.RenameWithoutReplacing (tempPath, targetPath);
    }

    exists = Exists (targetPath);
    CBREx (!exists, HRESULT_FROM_WIN32 (ERROR_ALREADY_EXISTS));

    taken = TakePending (tempPath, bytes);
    CBREx (taken, HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND));

    hr = CommitNested (targetPath, bytes);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::IsHeldByAnotherProcess
//
////////////////////////////////////////////////////////////////////////////////

bool ContainerDiskFileIo::IsHeldByAnotherProcess (const std::string & path)
{
    return m_inner.IsHeldByAnotherProcess (IsNested (path) ? ContainerPath::Parse (path).GetHost() : path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::WritePayloadToStandardOutput
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::WritePayloadToStandardOutput (const std::vector<Byte> & bytes)
{
    return m_inner.WritePayloadToStandardOutput (bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::ReadNested
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::ReadNested (const std::string & path, std::vector<Byte> & outBytes)
{
    HRESULT      hr = S_OK;
    SharedBytes  opened;



    outBytes.clear();

    hr = OpenNested (path, opened);
    CHR (hr);

    outBytes = *opened;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::OpenNested
//
//  A nested file is opened from its host once and reused. In a batch the
//  opened file is cached until the host changes. Outside one, the last host
//  read and the files opened from it are cached while the host's stamp on
//  disk matches. A host modified in the last few seconds isn't cached:
//  after a write in the same second as the read, the stamp would match the
//  one read. The cache is limited to 64 MB, counting the host and the files
//  opened from it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::OpenNested (const std::string & path, SharedBytes & outBytes)
{
    static constexpr int64_t  s_kSettledSeconds  = 2;
    static constexpr size_t   s_kCacheLimitBytes = 64 * 1024 * 1024;
    HRESULT                   hr                 = S_OK;
    ContainerPath             parsed             = ContainerPath::Parse (path);
    std::string               hostPath           = parsed.GetHost();
    SharedBytes               host;
    OpenedContainer           opened;
    std::string               error;
    FileStamp                 stamp;
    bool                      inBatch            = false;
    bool                      settled            = false;



    outBytes.reset();

    {
        std::lock_guard<std::mutex>  lock    (m_mutex);
        auto                         pending = m_pending.find (path);
        auto                         batched = m_opened.find (path);

        if (pending != m_pending.end())
        {
            outBytes = std::make_shared<const std::vector<Byte>> (pending->second);
            return S_OK;
        }

        if (batched != m_opened.end())
        {
            outBytes = batched->second;
            return S_OK;
        }

        inBatch = m_batchDepth > 0;
    }

    if (!inBatch)
    {
        hr = m_inner.Stat (hostPath, stamp);
        CHR (hr);

        settled = stamp.modifiedUnix < (int64_t) time (nullptr) - s_kSettledSeconds;

        std::lock_guard<std::mutex>  lock (m_mutex);

        if (settled
         && m_cached.path == hostPath
         && m_cached.stamp.sizeBytes == stamp.sizeBytes
         && m_cached.stamp.modifiedUnix == stamp.modifiedUnix)
        {
            auto  it = m_cached.opened.find (path);

            if (it != m_cached.opened.end())
            {
                outBytes = it->second;
                TouchCached();
                return S_OK;
            }

            host = m_cached.bytes;
        }
    }

    if (host == nullptr)
    {
        hr = ReadHost (hostPath, host);
        CHR (hr);
    }

    hr = ContainerPath::OpenBytes (parsed, *host, opened, error);
    CHR (hr);

    outBytes = std::make_shared<const std::vector<Byte>> (std::move (opened.bytes));

    {
        std::lock_guard<std::mutex>  lock (m_mutex);

        if (m_batchDepth > 0)
        {
            m_opened[path] = outBytes;
        }
        else if (!inBatch && settled && host->size() <= s_kCacheLimitBytes)
        {
            if (m_cached.path != hostPath || m_cached.bytes != host)
            {
                m_cached            = {};
                m_cached.path       = hostPath;
                m_cached.stamp      = stamp;
                m_cached.bytes      = host;
                m_cached.totalBytes = host->size();
            }

            if (m_cached.totalBytes + outBytes->size() <= s_kCacheLimitBytes)
            {
                m_cached.opened[path]  = outBytes;
                m_cached.totalBytes   += outBytes->size();
            }

            TouchCached();
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::CommitNested
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::CommitNested (const std::string & path, std::span<const Byte> bytes)
{
    HRESULT               hr     = S_OK;
    ContainerPath         parsed = ContainerPath::Parse (path);
    SharedBytes           host;
    std::vector<Byte>     rebuilt;
    std::string           error;
    CommitPlan::Progress  progress;



    ForgetCached();

    hr = ReadHost (parsed.GetHost(), host);
    CHR (hr);

    hr = ContainerPath::ReplaceBytes (parsed, *host, bytes, rebuilt, error);
    CHR (hr);

    BAIL_OUT_IF (StoreBatched (parsed.GetHost(), rebuilt), S_OK);

    hr = DurableCommit::Commit (m_inner, parsed.GetHost(), rebuilt, CommitPlan::NextInvocationTag(), CommitMode::Replace, progress);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::BeginBatch
//
////////////////////////////////////////////////////////////////////////////////

void ContainerDiskFileIo::BeginBatch()
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    m_batchDepth++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::EndBatch
//
//  Each changed host file is committed before the batch's copy is
//  discarded, so reads never return the file from before the batch. If a
//  commit fails, the other files are committed anyway, and the first
//  failure is returned.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::EndBatch()
{
    HRESULT                                           hr      = S_OK;
    HRESULT                                           hostHr  = S_OK;
    std::vector<std::pair<std::string, BatchedHost>>  changed;



    {
        std::lock_guard<std::mutex>  lock (m_mutex);

        CBREx (m_batchDepth > 0, E_UNEXPECTED);

        if (m_batchDepth > 1)
        {
            m_batchDepth--;
            return S_OK;
        }

        for (const auto & [hostPath, host] : m_batched)
        {
            if (host.isChanged)
            {
                changed.emplace_back (hostPath, host);
            }
        }
    }

    for (const auto & [hostPath, host] : changed)
    {
        hostHr = CommitHost (hostPath, host);

        if (FAILED (hostHr) && SUCCEEDED (hr))
        {
            hr = hostHr;
        }
    }

    {
        std::lock_guard<std::mutex>  lock (m_mutex);

        m_batchDepth--;
        m_batched.clear();
        m_opened.clear();
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::ReadHost
//
//  The host file's bytes, read from disk outside a batch. In a batch, the
//  bytes from the first read are cached with the file's stamp, and later
//  reads return the cached copy.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::ReadHost (const std::string & hostPath, SharedBytes & outBytes)
{
    HRESULT            hr = S_OK;
    BatchedHost        batched;
    std::vector<Byte>  bytes;



    {
        std::lock_guard<std::mutex>  lock (m_mutex);

        if (m_batchDepth > 0)
        {
            auto  it = m_batched.find (hostPath);

            if (it == m_batched.end())
            {
                hr = m_inner.Stat (hostPath, batched.read);
                CHR (hr);

                hr = m_inner.ReadAllBytes (hostPath, bytes);
                CHR (hr);

                batched.bytes   = std::make_shared<const std::vector<Byte>> (std::move (bytes));
                batched.current = batched.read;
                it              = m_batched.emplace (hostPath, std::move (batched)).first;
            }

            outBytes = it->second.bytes;
            return S_OK;
        }
    }

    hr = m_inner.ReadAllBytes (hostPath, bytes);
    CHR (hr);

    outBytes = std::make_shared<const std::vector<Byte>> (std::move (bytes));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::CommitHost
//
//  Writes a host file changed in a batch, unless the file on disk changed
//  since the batch read it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ContainerDiskFileIo::CommitHost (const std::string & hostPath, const BatchedHost & host)
{
    HRESULT               hr       = S_OK;
    FileStamp             observed;
    bool                  stale    = false;
    CommitPlan::Progress  progress;



    hr = m_inner.Stat (hostPath, observed);
    CHR (hr);

    stale = CommitPlan::IsStale (host.read.sizeBytes, host.read.modifiedUnix, observed.sizeBytes, observed.modifiedUnix);
    CBREx (!stale, STG_E_NOTCURRENT);

    hr = DurableCommit::Commit (m_inner, hostPath, *host.bytes, CommitPlan::NextInvocationTag(), CommitMode::Replace, progress);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::StoreBatched
//
//  Store a rebuilt host file in the open batch and move its stamp on, so it
//  differs from any stamp read before this change. A file not yet read in
//  the batch is added with its stamp on disk. `bytes` is moved into the
//  batch only when this returns true. Returns false outside a batch.
//
////////////////////////////////////////////////////////////////////////////////

bool ContainerDiskFileIo::StoreBatched (const std::string & hostPath, std::vector<Byte> & bytes)
{
    std::lock_guard<std::mutex>  lock    (m_mutex);
    auto                         it      = m_batched.find (hostPath);
    BatchedHost                  added;
    HRESULT                      statHr  = S_OK;



    if (m_batchDepth == 0)
    {
        return false;
    }

    if (it == m_batched.end())
    {
        statHr = m_inner.Stat (hostPath, added.read);

        if (FAILED (statHr))
        {
            return false;
        }

        added.current = added.read;
        it            = m_batched.emplace (hostPath, std::move (added)).first;
    }

    it->second.current.sizeBytes = bytes.size();
    it->second.current.modifiedUnix++;
    it->second.bytes             = std::make_shared<const std::vector<Byte>> (std::move (bytes));
    it->second.isChanged         = true;

    m_opened.clear();
    m_cached = {};

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::FindBatched
//
////////////////////////////////////////////////////////////////////////////////

bool ContainerDiskFileIo::FindBatched (const std::string & hostPath, BatchedHost & outHost)
{
    std::lock_guard<std::mutex>  lock  (m_mutex);
    auto                         it    = m_batched.find (hostPath);
    bool                         found = it != m_batched.end();



    if (found)
    {
        outHost = it->second;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::HoldReplacement
//
//  Stores a commit's temporary file in memory, in a batch, when it replaces
//  a plain file that is there already. False otherwise, for the inner file
//  I/O to write it.
//
////////////////////////////////////////////////////////////////////////////////

bool ContainerDiskFileIo::HoldReplacement (const std::string & path, const std::vector<Byte> & bytes)
{
    std::string  target;
    size_t       marker = path.rfind (CommitPlan::kMarker);
    bool         isTemp = marker != std::string::npos && path.ends_with (CommitPlan::kSuffix);



    if (!isTemp)
    {
        return false;
    }

    target = path.substr (0, marker);

    {
        std::lock_guard<std::mutex>  lock (m_mutex);

        if (m_batchDepth == 0)
        {
            return false;
        }
    }

    if (!m_inner.Exists (target))
    {
        return false;
    }

    {
        std::lock_guard<std::mutex>  lock (m_mutex);

        m_pending[path] = bytes;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::IsPending
//
////////////////////////////////////////////////////////////////////////////////

bool ContainerDiskFileIo::IsPending (const std::string & path)
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    return m_pending.contains (path);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::TakePending
//
////////////////////////////////////////////////////////////////////////////////

bool ContainerDiskFileIo::TakePending (const std::string & path, std::vector<Byte> & outBytes)
{
    std::lock_guard<std::mutex>  lock  (m_mutex);
    auto                         it    = m_pending.find (path);
    bool                         found = it != m_pending.end();



    if (found)
    {
        outBytes = std::move (it->second);
        m_pending.erase (it);
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::ForgetCached
//
//  Called by every write, so a nested file read after it is opened again.
//
////////////////////////////////////////////////////////////////////////////////

void ContainerDiskFileIo::ForgetCached()
{
    std::lock_guard<std::mutex>  lock (m_mutex);



    m_cached = {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::TouchCached
//
//  Marks the cached host as read now, and starts the thread that frees it
//  when it goes unread. Called with m_mutex locked.
//
////////////////////////////////////////////////////////////////////////////////

void ContainerDiskFileIo::TouchCached()
{
    m_cached.used = std::chrono::steady_clock::now();

    if (!m_cacheFreer.joinable())
    {
        m_cacheFreer = std::jthread ([this] (std::stop_token stop) { FreeIdleCache (stop); });
    }

    m_cacheUsed.notify_all();
}





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo::FreeIdleCache
//
//  Waits for a cached host, then frees it once it goes unread for the idle
//  time. A read meanwhile moves the time it's due.
//
////////////////////////////////////////////////////////////////////////////////

void ContainerDiskFileIo::FreeIdleCache (std::stop_token stop)
{
    std::unique_lock<std::mutex>  lock (m_mutex);



    while (!stop.stop_requested())
    {
        if (m_cached.bytes == nullptr)
        {
            m_cacheUsed.wait (lock, stop, [this] { return m_cached.bytes != nullptr; });
            continue;
        }

        if (std::chrono::steady_clock::now() >= m_cached.used + m_cacheIdle)
        {
            m_cached = {};
            continue;
        }

        m_cacheUsed.wait_until (lock, stop, m_cached.used + m_cacheIdle, [] { return false; });
    }
}
