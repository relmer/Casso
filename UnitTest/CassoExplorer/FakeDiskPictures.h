#pragma once

#include "Pch.h"
#include "Seams/IDiskPictures.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeDiskPictures
//
//  Every disk image has one picture of one color and one result line, and
//  each path and size passed to Load is added to a list. Load is called on
//  an icon loader's thread, so the list is under a lock.
//
////////////////////////////////////////////////////////////////////////////////

class FakeDiskPictures : public IDiskPictures
{
public:
    static constexpr uint32_t  kColor  = 0xFF336699;
    static constexpr int       kWidth  = 560;
    static constexpr int       kHeight = 384;

    std::wstring  resultLine = L"Boots on the Apple //e.";
    bool          hasPicture = true;



    std::shared_ptr<DxuiIconImage>  Load (const std::wstring & path, int sizePx) override
    {
        std::shared_ptr<DxuiIconImage>  image = std::make_shared<DxuiIconImage>();
        std::lock_guard                 lock (m_lock);



        image->width  = sizePx;
        image->height = sizePx;
        image->bgraPremul.assign ((size_t) sizePx * sizePx, kColor);

        m_loaded.push_back ({ path, sizePx });

        return image;
    }



    bool  Find (const std::wstring & path, std::shared_ptr<const DxuiIconImage> & outPicture, std::wstring & outResult) override
    {
        std::shared_ptr<DxuiIconImage>  image = std::make_shared<DxuiIconImage>();



        (void) path;

        //  As the real store does, an image with a result and no picture
        //  returns the result line.
        if (!hasPicture)
        {
            outResult = isBooting ? L"" : resultLine;

            return false;
        }

        image->width  = kWidth;
        image->height = kHeight;
        image->bgraPremul.assign ((size_t) kWidth * kHeight, kColor);

        outPicture = image;
        outResult  = resultLine;

        return true;
    }



    std::vector<std::pair<std::wstring, int>>  GetLoaded()
    {
        std::lock_guard  lock (m_lock);



        return m_loaded;
    }



    void                      AddTarget       (HWND, UINT) override                        {}
    void                      RemoveTarget    (HWND) override                              {}
    bool                      HasThumbnail    (const std::wstring &) override              { return false; }
    HRESULT                   RemoveThumbnail (const std::wstring &) override              { return S_OK; }
    HRESULT                   SetThumbnail    (const std::wstring &, std::span<const Byte>) override { return S_OK; }
    std::vector<std::string>  GetKeys         (const std::vector<std::wstring> &) override { return {}; }
    void                      RemoveDeleted   (const std::vector<std::string> &) override  {}
    int                       CountUserSet    () override                                  { return 0; }
    HRESULT                   Clear           (bool) override                              { return S_OK; }
    size_t                    GetQueued       () override                                  { return queued; }
    std::wstring              GetCurrent      () override                                  { return current; }
    bool                      IsBooting       (const std::wstring &) override              { return isBooting; }
    void                      BootFirst       (const std::wstring & path) override         { bootedFirst.push_back (path); }

    std::vector<std::wstring>  bootedFirst;

    std::wstring  current;

    size_t  queued    = 0;
    bool    isBooting = false;

private:
    std::mutex                                 m_lock;
    std::vector<std::pair<std::wstring, int>>  m_loaded;
};
