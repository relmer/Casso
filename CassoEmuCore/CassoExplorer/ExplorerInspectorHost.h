#pragma once

#include "Pch.h"

#include "Devices/Disk/Archives/WrappedImageFileIo.h"
#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/DiskImageSession.h"
#include "Shell/InspectorRequestQueue.h"
#include "Ui/DiskInspector/IDiskInspectorHost.h"

class FilesystemChoices;
class IDiskFileIo;
class IIntentChannel;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerInspectorHost
//
//  Casso Explorer's side of one disk inspector window: an image file in
//  place of a drive. The file is read the way a drive mounts it, on the
//  window's first request for a copy and again after Reload, always as the
//  same disk, as drive 0 of a host with no drives (FR-001). Requests are
//  drained on the UI thread as they are posted, and the replies are
//  collected on the window's next frame. There is no head, no motion and
//  no machine, so every moment is a safe point for an apply.
//
//  An applied edit, undo or redo is saved the way Explorer commits its
//  other changes to an image: only when the file has not changed since it
//  was read, by replacing the file whole and durably, and then by telling a
//  running Casso, with the reload intent, that the file changed (FR-105).
//  Casso's reply arrives at the window, and any reply other than a reload
//  becomes a note.
//
//  The bytes of the first successful read are the comparison source "As
//  first opened" (FR-117), whatever the window saves or reads afterward.
//
//  An image in a gzip file or a ZIP is read and saved through a
//  WrappedImageFileIo, so a save rebuilds and commits the host file.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerInspectorHost : public IDiskInspectorHost,
                              private IInspectorDiskSource
{
public:
    ExplorerInspectorHost (const std::wstring & path, IDiskFileIo & fileIo, IIntentChannel * intents = nullptr);

    uint64_t  PostInspectorRequest (const InspectorRequest & request)   override;
    void      TakeInspectorReplies (vector<InspectorReply> & outReplies) override;
    int       GetDriveCount        () const                               override { return 0; }
    void      OnInspectorClosed    ()                                     override { if (m_onClosed) { m_onClosed(); } }

    std::shared_ptr<const DriveHeadState>  GetHeadState       (int drive) const override { (void) drive; return nullptr; }
    void                                   SetHeadStateWanted (bool isWanted)  override { (void) isWanted; }

    bool          HandleCopyData        (const COPYDATASTRUCT & data) override;
    std::wstring  TakeHostNote          ()                            override;
    void          OnRepairedCopyWritten (const std::wstring & path) override { if (m_onRepaired) { m_onRepaired (path); } }
    bool          CanOpenRepairedCopy   () const override                     { return static_cast<bool> (m_onRepaired); }

    //  The choice is Casso Explorer's for the image, so Explorer reads the
    //  image the same way.
    bool          CanChooseFilesystem   () const override { return m_choices != nullptr; }
    bool          IsReadAsCpm           () const override;
    void          SetReadAsCpm          (bool isCpm) override;
    void          SetFilesystemChoices  (FilesystemChoices * choices) { m_choices = choices; }

    //  Casso Explorer runs the transfer on the window's image.
    bool          CanTransferRaw        () const override                                { return static_cast<bool> (m_onTransferRaw); }
    void          TransferRaw           (const InspectorRawTransfer & transfer) override { if (m_onTransferRaw) { m_onTransferRaw (transfer); } }
    void          SetOnTransferRaw      (std::function<void (const InspectorRawTransfer &)> onTransferRaw) { m_onTransferRaw = std::move (onTransferRaw); }

    void                  SetOnClosed   (std::function<void ()> onClosed) { m_onClosed = std::move (onClosed); }
    void                  SetOnRepaired (std::function<void (const std::wstring &)> onRepaired) { m_onRepaired = std::move (onRepaired); }
    void                  SetIntents    (IIntentChannel * intents)        { m_intents = intents; }
    const std::wstring  & GetPath       () const { return m_path; }

    //  The file is read again for the next copy, as a new disk.
    void  Reload ();

    //  Another file in the window, read for the next copy with the same media
    //  id, so the selection stays; its bytes are then the window's "As first
    //  opened".
    void  Retarget (const std::wstring & path);

    //  Whether the file's size and time are as the window last read or
    //  saved it, so a change the window made itself is not read again.
    bool  IsFileCurrent ();

    //  The note for a reply from Casso, or empty for a reload (FR-105).
    static std::wstring  DescribeCassoReply (const Byte * bytes, size_t byteCount);

    bool  IsChangedSinceOpened () const override { return m_isChanged; }

private:
    const DiskImage     * GetImage        (int drive, InspectorDiskIdentity & outIdentity) override;
    DiskImage           * GetImageForEdit (int drive) override;
    InspectorSaveResult   SaveDrive       (int drive) override;
    vector<std::string>   GetMountedPaths ()          override { return { m_utf8Path }; }
    std::wstring          GetOpenError    (int drive) override;

    std::shared_ptr<const vector<Byte>>  GetAsInsertedBytes (int drive) override { (void) drive; return m_firstBytes; }

    void           Load      ();
    IDiskFileIo &  GetFileIo () { return m_wrapped != nullptr ? *m_wrapped : m_fileIo; }

    std::wstring                   m_path;
    std::string                    m_utf8Path;
    IDiskFileIo                  & m_fileIo;
    IIntentChannel               * m_intents   = nullptr;
    FilesystemChoices            * m_choices   = nullptr;
    uint64_t                       m_mediaId   = 0;
    InspectorRequestQueue          m_queue;
    std::unique_ptr<DiskImage>     m_image;
    InspectorDiskIdentity          m_identity;
    DiskImageSession::OpenedImage  m_opened;

    //  The file as the window first read it, for "As first opened" (FR-117).
    std::shared_ptr<const vector<Byte>>  m_firstBytes;
    std::wstring                         m_openError;
    std::wstring                         m_hostNote;
    bool                                 m_isRead     = false;
    std::atomic<bool>                    m_isChanged  = false;   // edited, saved, or read again with other bytes since first read
    std::function<void ()>         m_onClosed;
    std::function<void (const std::wstring &)>  m_onRepaired;
    std::function<void (const InspectorRawTransfer &)>  m_onTransferRaw;

    //  An image in a gzip file or a ZIP is read and saved through this. It's
    //  empty for any other file.
    std::unique_ptr<WrappedImageFileIo>  m_wrapped;
};
