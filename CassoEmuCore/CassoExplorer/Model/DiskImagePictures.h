#pragma once

#include "Pch.h"

#include "Devices/Printer/RgbaImage.h"
#include "DiskCheck/ThumbnailStore.h"
#include "Seams/IDiskPictures.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures
//
//  IDiskPictures from the thumbnail store. An image with no thumbnail is
//  passed to the queue function once, to be booted, and has no picture
//  until NotifyReady is called after its boot.
//
////////////////////////////////////////////////////////////////////////////////

class DiskImagePictures : public IDiskPictures
{
public:
    using QueueFn = std::function<void (const std::wstring & path)>;

    DiskImagePictures (ThumbnailStore & store, QueueFn queue);

    std::shared_ptr<DxuiIconImage>  Load (const std::wstring & path, int sizePx) override;
    bool                            Find (const std::wstring & path, std::shared_ptr<const DxuiIconImage> & outPicture, std::wstring & outResult) override;

    void  AddTarget    (HWND hwnd, UINT message) override;
    void  RemoveTarget (HWND hwnd) override;

    //  The count GetQueued returns comes from the function set here; 0 with
    //  none set.
    using CountFn = std::function<size_t()>;

    void    SetQueuedCount (CountFn count) { m_count = std::move (count); }
    size_t  GetQueued      () override     { return m_count ? m_count() : 0; }

    //  GetCurrent returns what the function set here returns; empty with none
    //  set.
    using CurrentFn = std::function<std::wstring()>;

    void          SetCurrent (CurrentFn current) { m_current = std::move (current); }
    std::wstring  GetCurrent () override         { return m_current ? m_current() : std::wstring(); }

    //  IsBooting returns what the function set here returns; false with none
    //  set.
    using PendingFn = std::function<bool (const std::wstring & path)>;

    void    SetPendingCheck (PendingFn isPending)        { m_isPending = std::move (isPending); }
    bool    IsBooting       (const std::wstring & path) override { return m_isPending ? m_isPending (path) : false; }

    //  BootFirst calls the function set here; nothing happens with none set.
    using BootFirstFn = std::function<void (const std::wstring & path)>;

    void    SetBootFirst (BootFirstFn bootFirst)       { m_bootFirst = std::move (bootFirst); }
    void    BootFirst    (const std::wstring & path) override { if (m_bootFirst) { m_bootFirst (path); } }

    bool                      HasThumbnail    (const std::wstring & path) override;
    HRESULT                   RemoveThumbnail (const std::wstring & path) override;
    HRESULT                   SetThumbnail    (const std::wstring & path, std::span<const Byte> png) override;
    std::vector<std::string>  GetKeys         (const std::vector<std::wstring> & paths) override;
    void                      RemoveDeleted   (const std::vector<std::string> & keys) override;
    int                       CountUserSet    () override;
    HRESULT                   Clear           (bool includeUserSet) override;

    //  Whether the image has a thumbnail, or a record with no thumbnail, as
    //  a disk the boot check didn't test has, so a folder sweep passes over
    //  it.
    bool  IsChecked    (const std::wstring & path);

    //  Posts each target its message.
    void  NotifyReady  (WPARAM wParam = 0);


    //  Every image queued before can be queued again, as after ROMs are
    //  installed.
    void  ForgetQueued ();

    //  False for an image passed to the queue function before at its size and
    //  time; otherwise the image is marked as passed.
    bool  TryMarkQueued (const std::wstring & path, uint64_t bytes, int64_t time);

    //  The picture scaled to sizePx wide and three quarters as tall, the
    //  proportions of an Apple's screen, centered in a square of sizePx with
    //  the rest clear.
    static std::shared_ptr<DxuiIconImage>  Scale (const RgbaImage & picture, int sizePx);

    //  A thumbnail's record as a line for the user.
    static std::wstring  DescribeRecord (const ThumbnailRecord & record, bool isUserSet);

    //  Whether a file of the size can be the image of a floppy, 5.25" or
    //  3.5", or of a ProDOS hard disk. BootImage::GetDisk checks whether it
    //  is one.
    static bool  IsBootableSize (const std::wstring & extension, uint64_t bytes);

private:
    //  The image's thumbnail, decoded. False with none, once the image has
    //  been passed to the queue function.
    bool  Read (const std::wstring & path, RgbaImage & outPicture, ThumbnailRecord & outRecord, bool & outIsUserSet);

    static bool  IsCandidate (const std::filesystem::path & file);

    struct Target
    {
        HWND  hwnd    = nullptr;
        UINT  message = 0;
    };

    static constexpr uint64_t  s_kMaxSectorBytes = 32 * 1024 * 1024;     // a 65535-block ProDOS volume with a 2IMG header
    static constexpr uint64_t  s_kMaxWozBytes    = 4 * 1024 * 1024;

    ThumbnailStore          & m_store;
    QueueFn                   m_queue;
    CountFn                   m_count;
    CurrentFn                 m_current;
    PendingFn                 m_isPending;
    BootFirstFn               m_bootFirst;
    std::mutex                m_lock;
    std::vector<Target>       m_targets;
    std::set<std::wstring>    m_queued;      // each image passed to the queue function, by path, size and time
};
