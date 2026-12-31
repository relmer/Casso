#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/BootQueue.h"
#include "DiskCheck/BootCheck.h"
#include "DiskCheck/ThumbnailStore.h"
#include "Devices/Disk/Inspector/FileMap/FileMap.h"

class GivenNames;
class IDiskFileIo;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerBootWorker
//
//  A thread that boots disk images one at a time, with no window, and
//  stores each one's thumbnail and boot result: a Full Send and Capture raw
//  disk queue each image they write, a list queues each image in view that
//  has no thumbnail, and FolderThumbnails queues the other images of the
//  folders it sweeps. BootQueue specifies the order. An image waits while the busy function is true,
//  as a boot takes a core that a link reading a disk is using.
//
//  A result is written to the thumbnail store, to the row of the image in
//  its folder's Full Send manifest when it has one, and then passed to the
//  done function, on the worker's thread.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerBootWorker
{
public:
    struct Result
    {
        std::wstring              path;         // the image, under its new name when the boot renamed it
        std::string               renamedFrom;  // the file's name before, when the boot renamed it
        std::string               source;       // as given to Queue
        bool                      hasReport  = false;
        bool                      isComplete = true;    // false for a Full Send image that didn't boot, with unreadable sectors or a bad file system
        BootVerdict               verdict    = BootVerdict::Unclear;
        std::string               reason;
        std::string               machine;      // the machine it was booted on; with no report, the first that couldn't be built
        std::vector<std::string>  missing;      // each machine that couldn't be built, with why
        std::string               fsCheck;      // the file-system verdict, as the manifest's column has it; empty when unchecked
        std::string               fsFinding;    // the verdict's first finding, for Bad and Suspect
    };

    using DoneFn  = std::function<void (const Result &)>;
    using BusyFn  = std::function<bool()>;
    using CountFn = std::function<void()>;

    ExplorerBootWorker (ThumbnailStore & store, BootCheck::MachineFn build);
    ~ExplorerBootWorker ();

    ExplorerBootWorker (const ExplorerBootWorker &)             = delete;
    ExplorerBootWorker & operator= (const ExplorerBootWorker &) = delete;

    void    SetDone       (DoneFn done);
    void    SetBusy       (BusyFn isBusy);

    //  Called on the thread that queued an image, and on the worker's after
    //  each image, when the count GetPending returns changes.
    void    SetOnCount    (CountFn onCount);

    //  Reads the images, and updates each one's row in its folder's Full Send
    //  manifest. With none set, the images are read from the host's drives and
    //  no manifest is updated.
    void    SetManifestIo (IDiskFileIo * fileIo);
    void    SetLimits     (const BootProbe::Limits & limits);

    //  The user's name for each fingerprint: a numbered raw capture whose
    //  disk has one is renamed to its number and that name.
    void    SetGivenNames (GivenNames * given);

    //  An image by its path, and the model of Apple it was captured from,
    //  empty when that isn't known. The source is returned with the result,
    //  as the connection the image came through. A path already waiting
    //  isn't added.
    void    Queue         (const std::wstring & path, const std::string & model, const std::string & source = std::string());

    //  An image of a folder swept for thumbnails, booted after the images
    //  queued by Queue, in the order of its folder's rank.
    void    QueueFolderImage   (const std::wstring & path);
    void    RemoveFolderImages ();
    void    SetRank            (BootQueue::RankFn rank);

    //  Each waiting image's level by the tabs, found again before each boot.
    void    SetLevel           (BootQueue::LevelFn level);

    size_t        GetPending    () const;
    std::wstring  GetCurrent    () const;

    //  Whether the image is waiting or being booted.
    bool    IsPending     (const std::wstring & path) const;

    //  Moves a waiting image ahead of the others of its level.
    void    BootFirst     (const std::wstring & path);

    //  Returns once nothing is waiting or being booted.
    void    WaitUntilIdle ();

    //  One image: read, booted, stored. The thread's body, and a test's.
    Result  Check         (const std::wstring & path, const std::string & model);

    //  A numbered image's name with its title after the number, as
    //  BootTitle::ToName has it: 0019 Archon.woz from 0019.woz; empty for a name that isn't
    //  digits alone, or a title with nothing a file name can have.
    static std::string  MakeTitledName (const std::string & name, const std::string & title);

    //  A numbered image's name with a name after the number, as the user
    //  wrote it: 0031 Archon.woz from 0031.woz and Archon.
    static std::string  MakeNumberedName (const std::string & name, const std::string & given);

    //  A result as a line for an activity list.
    static std::string  Describe (const Result & result);

    //  A disk image's saved game drawn on a text screen of a machine `build`
    //  makes, in place of the report's frame (SaveSummary). False, with the
    //  frame as it was, for a disk with no save.
    static bool         DrawSave      (const std::vector<Byte> & bytes, const std::string & path, const BootCheck::MachineFn & build, BootReport & ioReport);
    static bool         IsCpmDataDisk (const std::vector<Byte> & bytes, const std::string & path);

    //  A file-system verdict as the manifest's fscheck column has it.
    static std::string  GetCheckName (FileSystemVerdict verdict);

private:
    void         Run              ();
    void         Add              (BootQueue::Item item);
    std::string  FindEarlierModel (const std::filesystem::path & file);

    static std::string  FindGivenName   (IDiskFileIo & fileIo, GivenNames * given, const std::string & folder, const std::string & name);
    static std::string  DescribeCheck   (const Result & result);
    static void         CheckFileSystem (const std::vector<Byte> & bytes, const std::wstring & path, Result & ioResult);

    static constexpr DWORD   s_kBusyPollMs    = 250;

    //  The text page, the bytes between its rows of one third and between its
    //  thirds, and the high bit of a normal character (DrawSave).
    static constexpr Word    s_kTextPage      = 0x0400;
    static constexpr Word    s_kRowStride     = 0x80;
    static constexpr Word    s_kThirdStride   = 40;
    static constexpr Byte    s_kNormal        = 0x80;
    static constexpr size_t  s_kMaxTitleChars = 60;

    ThumbnailStore           & m_store;
    BootCheck::MachineFn       m_build;
    DoneFn                     m_done;
    BusyFn                     m_isBusy;
    CountFn                    m_onCount;
    IDiskFileIo              * m_fileIo    = nullptr;
    GivenNames               * m_given     = nullptr;
    BootProbe::Limits          m_limits;
    mutable std::mutex         m_lock;
    std::condition_variable    m_wake;
    std::condition_variable    m_idle;
    BootQueue                  m_queue;
    BootQueue::RankFn          m_rank;
    BootQueue::LevelFn         m_level;
    std::wstring               m_current;   // the image being booted
    bool                       m_working   = false;
    bool                       m_reporting = false;
    bool                       m_stop      = false;
    std::thread                m_thread;
};
