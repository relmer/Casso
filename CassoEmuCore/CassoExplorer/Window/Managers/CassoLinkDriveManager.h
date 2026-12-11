#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/LinkDiskChoices.h"
#include "CassoExplorer/Model/Location.h"
#include "CassoExplorer/Model/TreeModel.h"

class KrunchMapDialog;
struct CassoLinkBlockDevice;
struct DxuiPopupMenuItem;
struct ExplorerContext;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkDriveManager
//
//  A linked Apple's drives: their whole-disk reads, raw captures and
//  writes, writing CassoLink to a disk, formatting and krunching a disk,
//  and the drive a command applies to.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkDriveManager
{
public:
    explicit CassoLinkDriveManager (ExplorerContext & context);
    ~CassoLinkDriveManager();

    //  The whole-disk read and write pickers' history.
    static constexpr GUID  s_kLinkDiskPickerGuid = { 0x71d2ac7c, 0x3b03, 0x4c2c, { 0xac, 0xae, 0x2d, 0xa5, 0x0c, 0x9d, 0x7f, 0x8b } };

    //  Create image's types after Automatic, in the Full Send page's order.
    static constexpr const wchar_t *  s_kImageExtensions[] = { L".dsk", L".woz", L".do", L".po", L".nib", L".nb2", L".app", L".d13" };
    static constexpr uint32_t         s_kBlocks400K = 800;    // a 3.5-inch disk's blocks, single- and double-sided
    static constexpr uint32_t         s_kBlocks800K = 1600;

    void  ReadDiskToImage         (const Location & drive = Location(), bool forceVerify = false);
    void  CaptureRawDisk          (const Location & drive, const std::wstring & suggested = std::wstring());
    void  CaptureToImage          (const std::wstring & link, int number, const std::filesystem::path & image);
    void  WriteImageToDisk        (const Location & drive = Location(), bool forceVerify = false);
    void  StartImageWrite         (const Location & drive, const std::wstring & imagePath, bool forceVerify = false);
    bool  TryGetSelectedLinkDrive (Location & outDrive) const;
    bool  TryGetTargetDrive       (const Location & drive, Location & outDrive, std::wstring & outLink, int & outNumber) const;
    bool  IsOnLinkedMachine       () const;
    void  OpenSelectedLinkDrive   ();
    void  FormatAppleDisk         (const Location & location);
    void  KrunchAppleDisk         (const Location & location);
    void  WriteLinkDisk           (const Location & drive);
    void  SaveLinkDisk            (const std::string & name);
    void  SaveLinkDisk            (const CassoLinkSettings & settings);
    bool  TryFindLink             (const std::string & name, CassoLinkSettings & outSettings) const;

    //  The file pickers for the user's ProDOS or SOS disk, and for where a
    //  CassoLink disk is saved; false when canceled.
    bool  BrowseUsersDisk         (HWND owner, LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, std::wstring & ioDisk);
    bool  BrowseSavePath          (HWND owner, LinkDiskChoices::Kind kind, LinkDiskChoices::Size size, std::wstring & ioPath);

    //  The CassoLink disk's write job on a drive, without the dialogs. With no
    //  onNoDisk, a drive with no disk gets an error with Try again. With
    //  showJobWindow false, the job opens no CassoLink job window.
    void  StartLinkDiskWrite      (const std::wstring & title, const std::string & link, int number, LinkDiskChoices::Kind kind, const std::wstring & usersDisk,
                                   std::function<void()> onNoDisk = {}, bool showJobWindow = true);

    //  The Write to CassoLink floppy submenu for `image`, inserted in `items`
    //  at `at`, when the image is a 5.25-inch one (CassoLinkDriveManagerMenu.cpp).
    void         AddWriteToFloppyMenu (std::vector<DxuiPopupMenuItem> & items, size_t at, const std::wstring & image);
    static bool  IsFloppyImage        (const std::wstring & path);

private:
    void  OfferRawCapture (const Location & drive, const std::filesystem::path & image);

    //  The CassoLink disk dialog's choice, and the user's disk it is made from
    //  when it is made from one. The disk is put first in its history. False
    //  when canceled.
    bool  ChooseLinkDisk     (const std::wstring & title, const std::wstring & confirm, bool destructive, const std::vector<LinkDiskChoices::Choice> & choices,
                              LinkDiskChoices::Size & ioSize, bool showSize, LinkDiskChoices::Kind & outKind, std::wstring & outUsersDisk, std::wstring * outSavePath = nullptr);

    std::wstring  GetOverwriteTarget (const std::wstring & driveId) const;

    void          AddWriteToFloppyRow (std::vector<DxuiPopupMenuItem> & rows, const std::wstring & link, const LinkTreeEntry::Drive & drive, const std::wstring & image);
    std::wstring  DescribeConnection  (const std::wstring & link) const;
    bool          IsDriveBusy         (const std::string & name, int number, int slot);

    //  A block device's whole-device read and write, in
    //  CassoLinkDriveManagerBlocks.cpp.
    void  ReadBlockDeviceToImage  (const Location & drive, const std::wstring & link, int number, bool forceVerify);
    void  WriteImageToBlockDevice (const Location & drive, const std::wstring & link, int number, bool forceVerify);
    void  StartBlockImageWrite    (const Location & drive, const std::wstring & link, int number, const std::filesystem::path & image, bool forceVerify);
    bool  TryGetBlockDevice       (const std::wstring & link, int number, CassoLinkBlockDevice & outDevice) const;
    bool  AskToResume             (const std::wstring & title, const CassoLinkBlockDevice & device, const std::filesystem::path & image, bool isRead, bool & outResume);
    void  SubmitBlockTransfer     (const std::wstring & link, int number, const std::filesystem::path & image, bool isRead, bool resume, bool forceVerify);

    ExplorerContext                   & m_context;

    //  The last krunch's window, which stays open after the krunch ends.
    std::unique_ptr<KrunchMapDialog>    m_krunchMap;
};
