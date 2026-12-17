#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/StockDisksListing.h"
#include "Devices/Disk/DriveImageRule.h"
#include "Seams/IHostDialogs.h"
#include "Shell/DiskMru.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PickerForm
//
//  DriveWindow is a drive's picker: not modal, and a confirm inserts the
//  image through onConfirm. ModalOpen returns an existing file's path to a
//  caller that waits for it. ModalSave returns a path to write, which may
//  not exist.
//
////////////////////////////////////////////////////////////////////////////////

enum class PickerForm
{
    DriveWindow,
    ModalOpen,
    ModalSave,
};





////////////////////////////////////////////////////////////////////////////////
//
//  PickerRequest
//
//  What a Casso Explorer window in picker mode is opened for: the caller's
//  title, starting folder and filter entries, and, for a drive, the drive
//  whose images are listed. The first filter entry is active; a request
//  with none lists every file.
//
////////////////////////////////////////////////////////////////////////////////

struct PickerRequest
{
    PickerForm                     form             = PickerForm::ModalOpen;
    std::wstring                   title;
    std::filesystem::path          initialFolder;
    std::vector<FileDialogFilter>  filters;
    std::optional<ReceivingDrive>  receivingDrive;
    std::vector<std::wstring>      listedTerms;      // the bar's capsules in place of the drive's
    bool                           startInCasso     = false;   // opens on the Casso node, as a drive's picker does
    std::wstring                   initialSearch;    // typed in the search box at the start, and cleared as any search is

    //  "Apple 3.5 Drive, slot 5 drive 1", for the picker's header.
    std::wstring                   driveLabel;

    //  Which saved view the picker opens with: one for each kind of drive,
    //  or the caller's.
    std::wstring                   viewKey;

    //  ModalSave: the name the file name box starts with, the extension a
    //  name typed without one gets (without the dot), and whether the picker
    //  confirms replacing a file.
    std::wstring                   defaultFileName;
    std::wstring                   defaultExtension;
    bool                           isImageContent   = false;   // the type box is labeled "Disk image type:"
    bool                           askToReplace     = true;

    //  DriveWindow: inserts the image. False leaves the picker open.
    std::function<bool (const std::wstring & path)>  onConfirm;

    //  The caller's create flow, which the recorder has: true with the new
    //  file's path, which is then confirmed, or true with no path when the
    //  flow inserted it. A disk drive without one creates through the New
    //  disk image dialog, in the folder listed or else in `createFolder`.
    std::function<bool (std::wstring & outPath)>     onCreateNew;
    std::filesystem::path                            createFolder;

    //  The "Stock disks" node's rows; with none the tree has no such node.
    //  `onFetchStock` downloads the stock disk at a row's path when the row
    //  is confirmed before its image is on the disk; false with the reason
    //  when it could not, which the picker reports.
    std::vector<StockDiskRow>      stockDisks;

    //  The "Demo disks" node's rows: the disks that come with Casso in its
    //  Apple2\Demos folder. With none the tree has no such node.
    std::vector<StockDiskRow>      demoDisks;
    std::function<bool (const std::wstring & path, std::wstring & outError)>  onFetchStock;

    //  The confirm button's label in place of Insert, Open or Save; empty
    //  for the form's.
    std::wstring                   confirmLabel;

    //  A button that confirms with no path, such as the startup form's
    //  "Start without a disk"; empty for none.
    std::wstring                   skipLabel;

    //  The images inserted in the running machine's drives, by path, each
    //  with its drive's label, for the "In drive" mark.
    std::map<std::wstring, std::wstring>  mounted;

    //  A Verify check box in the bar, and whether it starts checked. Its
    //  state on confirm is PickerOutcome::verified.
    bool                           offerVerify      = false;
    bool                           verify           = false;
    std::wstring                   verifyLabel;

    //  A labeled choice in the bar, such as "Partitions:" between Default and
    //  Custom, and the segment it starts on. Its segment on confirm is
    //  PickerOutcome::option.
    std::wstring                   optionLabel;
    std::vector<std::wstring>      optionChoices;
    int                            option           = 0;

    bool  IsSave     () const { return form == PickerForm::ModalSave; }
    bool  IsForDrive () const { return receivingDrive.has_value(); }
};





////////////////////////////////////////////////////////////////////////////////
//
//  PickerOutcome
//
//  What a picker ended with: confirmed with a path, or closed without one.
//
////////////////////////////////////////////////////////////////////////////////

struct PickerOutcome
{
    bool          isConfirmed = false;
    bool          isClosed    = false;
    bool          verified    = false;   // the Verify check box was checked
    int           option      = 0;       // the segment of the bar's choice
    std::wstring  path;
};
