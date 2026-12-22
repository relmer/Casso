#pragma once

#include "Pch.h"

struct DxuiIconImage;





////////////////////////////////////////////////////////////////////////////////
//
//  IDiskPictures
//
//  The picture of a disk image's screen once booted, drawn in place of the
//  floppy icon where a list draws thumbnails.
//
////////////////////////////////////////////////////////////////////////////////

class IDiskPictures
{
public:
    virtual ~IDiskPictures () = default;

    //  The picture in a square of sizePx, centered, or null with no picture
    //  yet. Called on an icon loader's thread.
    virtual std::shared_ptr<DxuiIconImage>  Load (const std::wstring & path, int sizePx) = 0;

    //  The picture at the size it was made, and a line with the image's boot
    //  result. False with no picture yet. Called on a window's thread.
    virtual bool  Find (const std::wstring & path, std::shared_ptr<const DxuiIconImage> & outPicture, std::wstring & outResult) = 0;

    //  A window that is posted `message` when a picture that was missing
    //  has been made, until it is removed. The message's wParam is
    //  kPicturesChanged when pictures already drawn were changed or removed,
    //  and kQueueChanged when the count of images waiting to be booted for a
    //  picture changed.
    virtual void  AddTarget    (HWND hwnd, UINT message) = 0;
    virtual void  RemoveTarget (HWND hwnd)               = 0;

    static constexpr WPARAM  kPicturesChanged = 1;
    static constexpr WPARAM  kQueueChanged    = 2;

    //  The count of images waiting to be booted for a picture, the one being
    //  booted included.
    virtual size_t  GetQueued () = 0;

    //  The path of the image being booted for its picture, empty with none.
    virtual std::wstring  GetCurrent () = 0;

    //  Whether the image is waiting or being booted for its picture.
    virtual bool    IsBooting (const std::wstring & path) = 0;

    //  Moves a waiting image ahead of every other waiting image but one a
    //  connection wrote, as the preview does for the image it shows.
    virtual void    BootFirst (const std::wstring & path) = 0;

    //  Whether the image has a thumbnail, and its removal: the one the user
    //  set, after which the thumbnail made by booting is drawn, or with none
    //  set, the one made by booting.
    virtual bool     HasThumbnail    (const std::wstring & path) = 0;
    virtual HRESULT  RemoveThumbnail (const std::wstring & path) = 0;

    //  The PNG becomes the thumbnail the user set for the image.
    virtual HRESULT  SetThumbnail (const std::wstring & path, std::span<const Byte> png) = 0;

    //  The keys of the thumbnails of files to be deleted, and the removal of
    //  those thumbnails once the files are gone.
    virtual std::vector<std::string>  GetKeys       (const std::vector<std::wstring> & paths) = 0;
    virtual void                      RemoveDeleted (const std::vector<std::string> & keys)   = 0;

    //  The count of thumbnails the user set, and the removal of every
    //  thumbnail made by booting, and with includeUserSet those too.
    virtual int      CountUserSet () = 0;
    virtual HRESULT  Clear        (bool includeUserSet) = 0;
};
