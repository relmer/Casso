#pragma once

#include "Pch.h"

#include "Seams/IDiskPictures.h"
#include "Seams/IShellIcons.h"
#include "Ui/BitmapInkPen.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Win32ShellIcons
//
//  IShellIcons through SHGetFileInfo, rasterized once at the row's pixel size
//  and cached.
//
//  THE CACHE KEY DETERMINES WHICH ICONS ARE SHARED. Every .dsk file has the
//  same icon, so an ordinary file is cached by extension; folders, drives and
//  file types with per-file icons (.exe, .lnk, .ico, .url) are cached by path.
//  Each size keeps its own, so moving between views reloads nothing.
//
//  A per-path icon can take the shell a millisecond or more, and a folder such
//  as System32 has a thousand of them. With a window to tell, those load on a
//  background thread, as Explorer's do: the item shows its type's icon until
//  its own is ready, and the window is posted a message to take them.
//
////////////////////////////////////////////////////////////////////////////////

class Win32ShellIcons : public IShellIcons
{
public:
    Win32ShellIcons() = default;
    ~Win32ShellIcons() override;

    Win32ShellIcons (const Win32ShellIcons &)             = delete;
    Win32ShellIcons & operator= (const Win32ShellIcons &) = delete;

    //  The size the icons are drawn at, in pixels.
    void  SetSizePx (int sizePx) override;

    void  SetDarkSurface (bool isDark) override { m_isDarkSurface = isDark; }

    //  The window's DPI, nonzero once set: an icon with no image at the size
    //  asked for is then drawn at its own pixel size, centered, as Explorer
    //  draws it.
    void  SetDpi    (UINT dpi) { m_dpi = dpi; }

    //  Whether a picture or a video has a thumbnail in place of its type's
    //  icon, made in the background.
    void  SetThumbnails (bool thumbnails) { m_thumbnails = thumbnails; }

    //  Where a disk image's picture is from, drawn in place of the floppy
    //  where thumbnails are drawn; set before LoadInBackground. With none,
    //  a disk image has the floppy.
    void  SetPictures   (IDiskPictures * pictures) { m_pictures = pictures; }

    //  Each disk image whose picture was missing is loaded again when it
    //  is next drawn. Whether there were any.
    bool  ForgetMissingPictures ();

    //  Every disk image's picture is loaded again when it is next drawn, as
    //  after a thumbnail is removed.
    void  ForgetPictures        ();

    //  Home draws a folder's plain icon, and sync marks on its items.
    void  SetPlainFolders (bool plain) { m_plainFolders = plain; }

    std::shared_ptr<const DxuiIconImage>  GetLinkBadge () override;

    //  Loads per-path icons in the background and posts `message` to `hwnd`
    //  when some are ready; the window then calls TakeLoaded.
    void  LoadInBackground (HWND hwnd, UINT message);

    //  As LoadInBackground, for the tree's per-path icons only. Every other
    //  icon is read when it is asked for.
    void  LoadTreeInBackground (HWND hwnd, UINT message);

    //  Moves the icons loaded since the last call into the cache. Whether
    //  there were any.
    bool  TakeLoaded();

    std::shared_ptr<const DxuiIconImage>  GetForPath     (const std::wstring & path, bool isDirectory) override;
    std::shared_ptr<const DxuiIconImage>  GetForTreePath (const std::wstring & path, bool isDirectory) override;

    //  An icon by its "path,index" resource, as IExplorerCommand::GetIcon
    //  returns it, at the row's size; null when it cannot be read.
    std::shared_ptr<const DxuiIconImage>  GetForIconResource (const std::wstring & resource) override;

    //  The icon of every file of a type, by its extension, at the row's size.
    std::shared_ptr<const DxuiIconImage>  GetForExtension (const std::wstring & extension) override;
    std::shared_ptr<const DxuiIconImage>  GetForKind      (Kind kind) override;
    std::shared_ptr<const DxuiIconImage>  GetForDiskImage (const std::wstring & path) override;

    //  From s_kWrittenTapeFromPx up, the title is written on the cassette's
    //  label, as the desk scene's recorder writes it. Smaller, the letters
    //  are too small to read.
    std::shared_ptr<const DxuiIconImage>  GetForTapeImage (const std::wstring & title) override;
    std::wstring                          GetTypeName     (const std::wstring & path, bool isDirectory) override;
    bool                                  GetDriveInfo    (const std::wstring & root, DriveInfo & outInfo) override;

    static constexpr int  kDefaultSizePx = 16;

    //  Whether the item looks like every other file with its extension, so
    //  its image is found by type instead of by opening the file.
    static bool  IsFoundByType (const std::wstring & path, bool isDirectory);

private:
    //  File types that have an icon of their own rather than their extension's.
    static constexpr const wchar_t *  kOwnIconExtensions[] = { L".exe", L".lnk", L".ico", L".url" };
    static constexpr const wchar_t *  kExtensionKeyPrefix  = L"*ext:";

    struct Request
    {
        std::wstring  key;
        std::wstring  path;
        bool          isDirectory = false;
        int           sizePx      = kDefaultSizePx;
        bool          overlays    = true;
        bool          thumbnail   = false;   // a picture's or a video's thumbnail, as File Explorer's icon views draw it
        bool          plain       = false;
        bool          picture     = false;   // a disk image's picture, from m_pictures
    };

    struct Loaded
    {
        std::wstring                     key;
        std::shared_ptr<DxuiIconImage>   image;
    };

    //  The folder of the last item a loader thread created. The items of one
    //  folder are created relative to it, since parsing each path from the
    //  desktop down costs about 10 ms an item in a OneDrive folder.
    struct ParentFolder
    {
        std::wstring        path;
        ComPtr<IShellItem>  item;
    };

    std::shared_ptr<const DxuiIconImage>  Remember (const std::wstring & key, HICON icon, int overlay = 0);
    std::wstring                          GetSizedKey (const std::wstring & key) const { return std::to_wstring (m_sizePx) + L"|" + key; }
    std::shared_ptr<const DxuiIconImage>  LoadPicture      (const std::wstring & key, const std::wstring & file);
    std::shared_ptr<const DxuiIconImage>  Queue            (const std::wstring & key, const std::wstring & path, bool isDirectory, bool overlays, bool thumbnail = false, int sizePx = 0);
    bool                                  HasThumbnail     (const std::wstring & extension);
    std::shared_ptr<const DxuiIconImage>  GetIconForPath   (const std::wstring & path, bool isDirectory, bool overlays);
    static bool                           IsPlainFolder    (const std::wstring & path);
    void                                  StoreIcon        (const std::wstring & key, std::shared_ptr<const DxuiIconImage> image);
    bool                                  IsFailureExpired (const std::wstring & key) const;
    void                                  RunLoader        ();

    static constexpr int       s_kLargeIconPx      = 32;
    static constexpr int       s_kExtraLargeIconPx = 48;

    //  Overlays above this are a sync client's.
    static constexpr int  s_kLastWindowsOverlay = 3;

    static constexpr int       s_kSmallThumbnailPx  = 128;
    static constexpr int       s_kLargeThumbnailPx  = 256;
    static constexpr int       s_kLoaderCount       = 3;
    static constexpr uint64_t  s_kLoadBatchMs       = 100;
    static constexpr size_t    s_kMaxCachedIcons    = 4096;
    static constexpr uint64_t  s_kRetryFailedMs     = 30000;
    static constexpr int       s_kWrittenTapeFromPx = 96;

    static std::wstring                    GetCacheKey            (const std::wstring & path, bool isDirectory);
    static HICON                           LoadForPath            (const std::wstring & path, UINT sizeFlag, bool overlays = true, int * outOverlay = nullptr);
    static HICON                           LoadLargerForPath      (const std::wstring & path, bool isDirectory, int sizePx, int * outOverlay = nullptr);
    static HICON                           LoadSized              (const std::wstring & path, bool isDirectory, int sizePx, bool overlays = true, int * outOverlay = nullptr);
    static HICON                           LoadByAttributes       (const std::wstring & path, bool isDirectory, int sizePx);
    static HICON                           LoadLargerByAttributes (bool isDirectory, int sizePx);
    static HICON                           LoadLargerForFolderId  (REFKNOWNFOLDERID folderId, int sizePx);
    static HICON                           LoadShellItemIcon      (const std::wstring & path, int sizePx, SIIGBF flags);
    static HICON                           LoadThumbnail          (ParentFolder & parent, const std::wstring & path, int sizePx);
    static HRESULT                         CreateItem             (ParentFolder & parent, const std::wstring & path, REFIID iid, void ** outItem);
    static int                             GetOverlayIndex        (const std::wstring & path);
    static HICON                           LoadForShellName       (const std::wstring & name, bool overlays, int * outOverlay = nullptr);
    static std::shared_ptr<DxuiIconImage>  Rasterize              (HICON icon, int sizePx, UINT dpi = 0);
    static HICON                           LoadForKind            (Kind kind, UINT sizeFlag);
    static HICON                           CropToCorner           (HICON icon, bool & outCropped);
    static void                            DeleteIconBitmaps      (const ICONINFO & info);
    static bool                            RunsElevated           (const std::wstring & path);
    static void                            AddShield              (DxuiIconImage & image);
    static void                            AddOverlay             (DxuiIconImage & image, int overlay, bool smallMark, UINT dpi);
    static void                            DrawOver               (DxuiIconImage & image, const DxuiIconImage & top, int left, int topY);
    static UINT                            GetOverlayFlags        (bool overlays, const int * outOverlay);

    static std::shared_ptr<const DxuiIconImage>  DrawAppleTypeIcon  (Kind kind, std::shared_ptr<DxuiIconImage> page, int sizePx);
    static float                                 GetRoundedCoverage (int x, int y, int side, float radius);
    static HRESULT                               DrawLetterCoverage (wchar_t letter, int side, std::vector<uint8_t> & outCoverage);

    int                                                                      m_sizePx        = kDefaultSizePx;
    UINT                                                                     m_dpi           = 0;
    bool                                                                     m_isDarkSurface = true;
    std::unordered_map<std::wstring, std::shared_ptr<const DxuiIconImage>>  m_cache;
    std::unordered_map<std::wstring, uint64_t>                              m_failedAt;   // GetTickCount64 of a per-path icon that failed to load
    std::unordered_map<std::wstring, std::wstring>                          m_typeNames;
    std::unordered_map<std::wstring, bool>                                  m_thumbnailTypes;   // by extension, whether the shell makes thumbnails of it
    std::unordered_map<std::wstring, std::shared_ptr<const DxuiIconImage>>  m_lastThumbnails;   // by path, the last made, drawn until the one at a new size is ready
    bool                                                                    m_thumbnails = false;
    IDiskPictures                                                         * m_pictures   = nullptr;
    BitmapInkPen                                                            m_inkPen;   // writes a tape recording's title on its cassette

    //  The background loader. Requests and results pass under the lock;
    //  m_pending holds the keys asked for and not yet taken.
    HWND                              m_notifyHwnd    = nullptr;
    UINT                              m_notifyMessage = 0;
    std::vector<std::thread>          m_loaders;
    bool                              m_plainFolders  = false;
    bool                              m_treeOnly      = false;
    std::mutex                        m_lock;
    std::condition_variable           m_wake;
    std::deque<Request>               m_requests;
    std::vector<Loaded>               m_loaded;
    std::unordered_set<std::wstring>  m_pending;
    bool                              m_stopping      = false;
    int                               m_loading       = 0;   // requests the loaders are working on
    uint64_t                          m_postedAtMs    = 0;
    bool                              m_posted        = false;
};
