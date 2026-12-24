#pragma once

#include "Pch.h"

#include "Devices/Disk/IDiskFileIo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ContainerDiskFileIo
//
//  An IDiskFileIo over another that reads and writes paths inside
//  containers, a ContainerPath's text such as `C:\Disks\games.zip|a.po`,
//  and passes every other path through. A write to a file that isn't in its
//  container yet is stored in memory, as a commit's temporary file, until a
//  rename or replace puts it at its target. Writing a nested file rebuilds
//  each container around it and commits the host file through a temporary
//  file beside it. The host file's size and time are the nested file's, so
//  a commit's check for a change made since the read applies to the host.
//
////////////////////////////////////////////////////////////////////////////////

class ContainerDiskFileIo : public IDiskFileIo
{
public:
    //  The last host read outside a batch is cached in memory and freed after
    //  it goes unread for the idle time.
    static constexpr std::chrono::milliseconds  s_kCacheIdle { 60'000 };

    explicit ContainerDiskFileIo (IDiskFileIo & inner, std::chrono::milliseconds cacheIdle = s_kCacheIdle) : m_inner (inner), m_cacheIdle (cacheIdle) {}

    HRESULT      ReadAllBytes           (const std::string & path, std::vector<Byte> & outBytes) override;
    HRESULT      WriteAllBytes          (const std::string & path, const std::vector<Byte> & bytes) override;
    HRESULT      WriteAt                (const std::string & path, uint64_t offset, std::span<const Byte> bytes) override;
    HRESULT      ReadAt                 (const std::string & path, uint64_t offset, std::span<Byte> outBytes) override;
    HRESULT      Stat                   (const std::string & path, FileStamp & outStamp) override;
    bool         Exists                 (const std::string & path) override;
    HRESULT      Remove                 (const std::string & path) override;
    HRESULT      ListFiles              (const std::string & folder, std::vector<std::string> & outNames) override;
    HRESULT      ListFolders            (const std::string & folder, std::vector<std::string> & outNames) override { return m_inner.ListFolders (folder, outNames); }
    bool         IsFolder               (const std::string & path) override                                         { return m_inner.IsFolder (path); }
    HRESULT      SetHidden              (const std::string & path, bool hidden) override;
    HRESULT      ReplaceAtomically      (const std::string & tempPath, const std::string & targetPath) override;
    HRESULT      FlushToStorage         (const std::string & path) override;
    HRESULT      CopyFileMetadata       (const std::string & fromPath, const std::string & toPath) override;
    HRESULT      RenameWithoutReplacing (const std::string & tempPath, const std::string & targetPath) override;
    bool         IsHeldByAnotherProcess (const std::string & path) override;
    std::string  GetWorkingDirectory    () const override { return m_inner.GetWorkingDirectory(); }

    HRESULT  WritePayloadToStandardOutput (const std::vector<Byte> & bytes) override;

    //  While a batch is open, writing a nested file rebuilds its host file in
    //  memory, a commit to a plain file is stored in memory, and reads and Stat
    //  return those copies. The end of the outermost batch commits each
    //  changed file once, unless the file on disk changed since it was read.
    void     BeginBatch () override;
    HRESULT  EndBatch   () override;

    //  Whether a path is inside a container. A storage card's partition, such
    //  as `\\.\PhysicalDrive5|#1.po`, is not: the inner file I/O reads and
    //  writes it by the block.
    static bool  IsNested (const std::string & path);

private:
    using SharedBytes = std::shared_ptr<const std::vector<Byte>>;

    //  A plain file, or a nested file's host, changed in memory during a batch.
    struct BatchedHost
    {
        SharedBytes  bytes;
        FileStamp    read;                // the file on disk when it was read
        FileStamp    current;             // what Stat returns; each change moves it on
        bool         isChanged = false;
    };

    //  The last host a nested file was read from outside a batch, and the
    //  nested files opened from it, reused while its stamp on disk matches.
    struct CachedHost
    {
        std::string                            path;
        FileStamp                              stamp;
        SharedBytes                            bytes;
        std::map<std::string, SharedBytes>     opened;
        size_t                                 totalBytes = 0;   // the host and every opened file
        std::chrono::steady_clock::time_point  used;   // the last read from it
    };

    HRESULT  ReadNested      (const std::string & path, std::vector<Byte> & outBytes);
    HRESULT  OpenNested      (const std::string & path, SharedBytes & outBytes);
    HRESULT  ReadHost        (const std::string & hostPath, SharedBytes & outBytes);
    HRESULT  CommitNested    (const std::string & path, std::span<const Byte> bytes);
    HRESULT  CommitHost      (const std::string & hostPath, const BatchedHost & host);
    bool     StoreBatched    (const std::string & hostPath, std::vector<Byte> & bytes);
    bool     FindBatched     (const std::string & hostPath, BatchedHost & outHost);
    bool     HoldReplacement (const std::string & path, const std::vector<Byte> & bytes);
    bool     IsPending       (const std::string & path);
    bool     TakePending     (const std::string & path, std::vector<Byte> & outBytes);
    void     ForgetCached    ();
    void     TouchCached     ();
    void     FreeIdleCache   (std::stop_token stop);

    IDiskFileIo                               & m_inner;
    std::mutex                                  m_mutex;
    std::map<std::string, std::vector<Byte>>    m_pending;
    int                                         m_batchDepth = 0;
    std::map<std::string, BatchedHost>          m_batched;
    std::map<std::string, SharedBytes>          m_opened;      // nested files opened in this batch
    CachedHost                                  m_cached;
    std::chrono::milliseconds                   m_cacheIdle;
    std::condition_variable_any                 m_cacheUsed;
    std::jthread                                m_cacheFreer;   // last, so it stops before the members it uses
};
