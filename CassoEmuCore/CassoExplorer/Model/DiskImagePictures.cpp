#include "Pch.h"

#include "CassoExplorer/Model/DiskImagePictures.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Store/DiskSourceFormat.h"
#include "Devices/Printer/PngCodec.h"
#include "DiskCheck/BootCheck.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::DiskImagePictures
//
////////////////////////////////////////////////////////////////////////////////

DiskImagePictures::DiskImagePictures (ThumbnailStore & store, QueueFn queue) :
    m_store (store),
    m_queue (std::move (queue))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::Load
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<DxuiIconImage> DiskImagePictures::Load (const std::wstring & path, int sizePx)
{
    RgbaImage        picture;
    ThumbnailRecord  record;
    bool             isUserSet = false;



    return Read (path, picture, record, isUserSet) ? Scale (picture, sizePx) : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::Find
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePictures::Find (const std::wstring & path, std::shared_ptr<const DxuiIconImage> & outPicture, std::wstring & outResult)
{
    RgbaImage                       picture;
    ThumbnailRecord                 record;
    bool                            isUserSet = false;
    bool                            found     = Read (path, picture, record, isUserSet);
    std::shared_ptr<DxuiIconImage>  image;



    outPicture.reset();
    outResult = DescribeRecord (record, isUserSet);

    if (found)
    {
        image         = std::make_shared<DxuiIconImage>();
        image->width  = picture.width;
        image->height = picture.height;
        image->bgraPremul.resize ((size_t) picture.width * picture.height);

        for (size_t i = 0; i < image->bgraPremul.size(); i++)
        {
            image->bgraPremul[i] = 0xFF000000u | ((uint32_t) picture.rgba[i * 4] << 16) | ((uint32_t) picture.rgba[i * 4 + 1] << 8) | picture.rgba[i * 4 + 2];
        }

        outPicture = image;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::DescribeRecord
//
////////////////////////////////////////////////////////////////////////////////

std::wstring DiskImagePictures::DescribeRecord (const ThumbnailRecord & record, bool isUserSet)
{
    std::string  machine = BootCheck::GetMachineName (record.machine);
    std::string  verdict = isUserSet ? std::string() : record.verdict;
    std::string  text;



    //  A picture the user set has no boot result.
    if (verdict == BootProbe::GetVerdictName (BootVerdict::Booted))
    {
        text = std::format ("Boots on the {}.", machine);
    }
    else if (verdict == BootProbe::GetVerdictName (BootVerdict::DidNotBoot))
    {
        text = std::format ("Did not boot on the {}. {}", machine, record.reason);
    }
    else if (verdict == BootProbe::GetVerdictName (BootVerdict::NotBootable))
    {
        text = std::format ("Not a bootable disk. {}", record.reason);
    }
    else if (verdict == BootProbe::GetVerdictName (BootVerdict::NotTested))
    {
        text = std::format ("Not tested ({}).", record.reason);
    }
    else if (!verdict.empty())
    {
        text = std::format ("It is unclear whether it boots on the {}. {}", machine, record.reason);
    }

    return TextEncoding::NarrowToWide (text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::Read
//
//  An image is queued once for each size and time its file has, so an image
//  that can't be booted isn't booted again each time its folder is drawn.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePictures::Read (const std::wstring & path, RgbaImage & outPicture, ThumbnailRecord & outRecord, bool & outIsUserSet)
{
    HRESULT                hr       = S_OK;
    std::filesystem::path  file     = path;
    std::error_code        failed;
    uint64_t               bytes    = std::filesystem::file_size (file, failed);
    bool                   isSized  = !failed && IsBootableSize (file.extension().wstring(), bytes);
    int64_t                time     = 0;
    std::vector<Byte>      png;
    bool                   isNew    = false;
    bool                   isSwept  = false;
    bool                   found    = false;



    BAIL_OUT_IF (!isSized, S_OK);

    hr = m_store.Find (file, png, outRecord, outIsUserSet);
    CHR (hr);

    //  A disk the boot check didn't test has a record and no picture, and
    //  isn't queued again.
    BAIL_OUT_IF (png.empty() && !outRecord.verdict.empty(), S_OK);

    if (png.empty())
    {
        time  = (int64_t) std::filesystem::last_write_time (file, failed).time_since_epoch().count();
        isNew = TryMarkQueued (path, bytes, time);

        //  An image a folder sweep queued is queued again, to be booted ahead
        //  of the sweep's other images, now that it's in view.
        isSwept = !isNew && m_isPending && m_isPending (path);

        if ((isNew || isSwept) && m_queue)
        {
            m_queue (path);
        }

        BAIL_OUT_IF (true, S_OK);
    }

    hr = PngCodec::DecodeRgba (png, outPicture);
    CHR (hr);

    found = true;

Error:
    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::TryMarkQueued
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePictures::TryMarkQueued (const std::wstring & path, uint64_t bytes, int64_t time)
{
    std::lock_guard  lock (m_lock);



    return m_queued.insert (std::format (L"{}|{}|{}", path, bytes, time)).second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::AddTarget
//
////////////////////////////////////////////////////////////////////////////////

void DiskImagePictures::AddTarget (HWND hwnd, UINT message)
{
    std::lock_guard  lock (m_lock);



    std::erase_if (m_targets, [hwnd] (const Target & each) { return each.hwnd == hwnd; });
    m_targets.push_back ({ hwnd, message });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::RemoveTarget
//
////////////////////////////////////////////////////////////////////////////////

void DiskImagePictures::RemoveTarget (HWND hwnd)
{
    std::lock_guard  lock (m_lock);



    std::erase_if (m_targets, [hwnd] (const Target & each) { return each.hwnd == hwnd; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::NotifyReady
//
////////////////////////////////////////////////////////////////////////////////

void DiskImagePictures::NotifyReady (WPARAM wParam)
{
    std::lock_guard  lock (m_lock);



    for (const Target & target : m_targets)
    {
        PostMessageW (target.hwnd, target.message, wParam, 0);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::ForgetQueued
//
////////////////////////////////////////////////////////////////////////////////

void DiskImagePictures::ForgetQueued()
{
    std::lock_guard  lock (m_lock);



    m_queued.clear();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::IsCandidate
//
//  A file that can have a thumbnail, so a large file isn't read for a hash.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePictures::IsCandidate (const std::filesystem::path & file)
{
    std::error_code  failed;
    uint64_t         bytes = std::filesystem::file_size (file, failed);



    return !failed && IsBootableSize (file.extension().wstring(), bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::HasThumbnail
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePictures::HasThumbnail (const std::wstring & path)
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  png;
    ThumbnailRecord    record;
    bool               isUserSet = false;
    bool               isImage   = IsCandidate (path);



    BAIL_OUT_IF (!isImage, S_OK);

    hr = m_store.Find (path, png, record, isUserSet);
    CHR (hr);

Error:
    return SUCCEEDED (hr) && !png.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::IsChecked
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePictures::IsChecked (const std::wstring & path)
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  png;
    ThumbnailRecord    record;
    bool               isUserSet = false;
    bool               isImage   = IsCandidate (path);



    BAIL_OUT_IF (!isImage, S_OK);

    hr = m_store.Find (path, png, record, isUserSet);
    CHR (hr);

Error:
    return SUCCEEDED (hr) && (!png.empty() || !record.verdict.empty());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::RemoveThumbnail
//
//  The thumbnail the user set, or with none set, the one made by booting, as
//  CassoCli's disk remove-thumbnail removes it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImagePictures::RemoveThumbnail (const std::wstring & path)
{
    HRESULT            hr        = S_OK;
    std::vector<Byte>  png;
    ThumbnailRecord    record;
    bool               isUserSet = false;



    hr = m_store.Find (path, png, record, isUserSet);
    CHR (hr);

    hr = isUserSet ? m_store.Remove (path) : m_store.RemoveAll (path);
    CHR (hr);

    NotifyReady (kPicturesChanged);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::SetThumbnail
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImagePictures::SetThumbnail (const std::wstring & path, std::span<const Byte> png)
{
    HRESULT  hr = S_OK;



    hr = m_store.SetByUser (path, png);
    CHR (hr);

    NotifyReady (kPicturesChanged);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::GetKeys
//
//  A file that can't be read, or isn't a disk image, has no key. A folder's
//  keys are those of the disk images anywhere under it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DiskImagePictures::GetKeys (const std::vector<std::wstring> & paths)
{
    std::vector<std::string>   keys;
    std::vector<std::wstring>  files;
    std::string                hash;
    std::error_code            error;
    DiskFormat                 format = {};
    HRESULT                    hr     = S_OK;



    for (const std::wstring & path : paths)
    {
        if (!std::filesystem::is_directory (path, error))
        {
            files.push_back (path);
            continue;
        }

        for (const std::filesystem::directory_entry & entry : std::filesystem::recursive_directory_iterator (path, std::filesystem::directory_options::skip_permission_denied, error))
        {
            HRESULT  hrFormat = entry.is_regular_file (error) ? DiskSourceFormat::GetSourceFormatByExtension (TextEncoding::WideToNarrow (entry.path().wstring()), format) : E_FAIL;

            if (SUCCEEDED (hrFormat))
            {
                files.push_back (entry.path().wstring());
            }
        }
    }

    for (const std::wstring & file : files)
    {
        if (!IsCandidate (file))
        {
            continue;
        }

        hr = m_store.GetHash (file, hash);

        if (SUCCEEDED (hr))
        {
            keys.push_back (hash);
        }
    }

    return keys;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::RemoveDeleted
//
////////////////////////////////////////////////////////////////////////////////

void DiskImagePictures::RemoveDeleted (const std::vector<std::string> & keys)
{
    HRESULT  hr = S_OK;



    for (const std::string & key : keys)
    {
        hr = m_store.RemoveForDeleted (key);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::CountUserSet
//
////////////////////////////////////////////////////////////////////////////////

int DiskImagePictures::CountUserSet()
{
    return m_store.CountUserSet();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::Clear
//
//  An image in view is queued again for a boot.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT DiskImagePictures::Clear (bool includeUserSet)
{
    HRESULT  hr      = S_OK;
    int      userSet = 0;



    hr = m_store.Clear (includeUserSet, userSet);
    CHR (hr);

    ForgetQueued();
    NotifyReady (kPicturesChanged);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::IsBootableSize
//
//  A sector, nibble, 2IMG or Disk Copy 4.2 image is at most a 65535-block
//  ProDOS volume and its header; a WOZ with flux tracks is at most 4 MB.
//
////////////////////////////////////////////////////////////////////////////////

bool DiskImagePictures::IsBootableSize (const std::wstring & extension, uint64_t bytes)
{
    bool  isWoz = _wcsicmp (extension.c_str(), L".woz") == 0;



    return bytes > 0 && bytes <= (isWoz ? s_kMaxWozBytes : s_kMaxSectorBytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImagePictures::Scale
//
//  Each pixel is the average of the picture's pixels under it.
//
////////////////////////////////////////////////////////////////////////////////

std::shared_ptr<DxuiIconImage> DiskImagePictures::Scale (const RgbaImage & picture, int sizePx)
{
    std::shared_ptr<DxuiIconImage>  image;
    int                             width   = sizePx;
    int                             height  = sizePx * 3 / 4;
    int                             top     = (sizePx - height) / 2;
    bool                            isValid = sizePx > 0 && picture.width > 0 && picture.height > 0
                                              && picture.rgba.size() == (size_t) picture.width * picture.height * 4;



    if (!isValid)
    {
        return nullptr;
    }

    image         = std::make_shared<DxuiIconImage>();
    image->width  = sizePx;
    image->height = sizePx;
    image->bgraPremul.assign ((size_t) sizePx * sizePx, 0);

    for (int y = 0; y < height; y++)
    {
        int  firstRow = y * picture.height / height;
        int  lastRow  = std::max (firstRow + 1, (y + 1) * picture.height / height);

        for (int x = 0; x < width; x++)
        {
            int       firstColumn = x * picture.width / width;
            int       lastColumn  = std::max (firstColumn + 1, (x + 1) * picture.width / width);
            uint32_t  red         = 0;
            uint32_t  green       = 0;
            uint32_t  blue        = 0;
            uint32_t  count       = (uint32_t) ((lastRow - firstRow) * (lastColumn - firstColumn));

            for (int row = firstRow; row < lastRow; row++)
            {
                const Byte  * pixel = &picture.rgba[((size_t) row * picture.width + firstColumn) * 4];

                for (int column = firstColumn; column < lastColumn; column++, pixel += 4)
                {
                    red   += pixel[0];
                    green += pixel[1];
                    blue  += pixel[2];
                }
            }

            image->bgraPremul[(size_t) (top + y) * sizePx + x] = 0xFF000000u | ((red / count) << 16) | ((green / count) << 8) | (blue / count);
        }
    }

    return image;
}
