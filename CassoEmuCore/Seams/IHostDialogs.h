#pragma once

#include "Pch.h"

#include "Devices/Disk/DriveImageRule.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FileDialogSpec
//
//  What a file picker is told before it opens. Everything is optional; an
//  empty field is a thing the dialog decides for itself.
//
////////////////////////////////////////////////////////////////////////////////

struct FileDialogFilter
{
    std::wstring  name;      // "Disk images"
    std::wstring  pattern;   // "*.dsk;*.woz"

    //  Casso's picker only. A heading starts a group in the type list, above
    //  this entry; a note is listed under the entry and shown under the list
    //  while the entry is selected.
    std::wstring  heading;
    std::wstring  note;
};





////////////////////////////////////////////////////////////////////////////////
//
//  FileDialogContent
//
//  What a file request is for. A request for a disk or tape image opens
//  the Casso Explorer picker in a process that has one, and any other
//  request opens the operating system's dialog.
//
////////////////////////////////////////////////////////////////////////////////

enum class FileDialogContent
{
    Any,
    Images,
};


struct FileDialogSpec
{
    std::vector<FileDialogFilter>  filters;
    std::wstring                   defaultExtension;   // "png", without the dot
    std::wstring                   defaultFileName;    // seeds the name field
    std::filesystem::path          initialFolder;      // best effort: the dialog may open elsewhere
    std::wstring                   title;              // empty: Windows' own
    bool                           askToReplace = true;  // off: the caller asks, in its own theme

    //  Windows keeps the last folder and the names typed in a picker under
    //  this, apart from every other picker; none shares the common history.
    GUID                           clientGuid   = GUID_NULL;

    //  Images: the request is for a disk or tape image. With a receiving
    //  drive, only the images that drive accepts are listed, and the
    //  drive's label is stated, such as "UniDisk 3.5 - S5,D1".
    FileDialogContent              content      = FileDialogContent::Any;
    std::optional<ReceivingDrive>  receivingDrive;
    std::wstring                   driveLabel;

    //  Images: the capsules the picker's bar lists in place of the receiving
    //  drive's, such as 5.25" and 140K (16-sector).
    std::vector<std::wstring>      listedTerms;

    //  Images: the picker opens on the Casso node, the folders Casso has
    //  used, with the stock disks listed and initialSearch in its search box.
    //  An image to open with no initialFolder opens there as well.
    bool                           startInCasso = false;
    std::wstring                   initialSearch;

    //  Images: when set, the picker's bar has a Verify check box, checked
    //  as *verify is, and *verify is set to the box's state when a file is
    //  picked.
    bool                         * verify       = nullptr;
    std::wstring                   verifyLabel;                 // the Verify box's text; "Verify" when empty

    //  Images: when set, the picker's bar has a choice labeled optionLabel
    //  between optionChoices, starting at *option, and *option is set to the
    //  segment chosen when a file is picked.
    int                          * option       = nullptr;
    std::wstring                   optionLabel;
    std::vector<std::wstring>      optionChoices;
};





////////////////////////////////////////////////////////////////////////////////
//
//  IHostDialogs
//
//  The operating system's file and folder pickers, as a question with three
//  answers: a path, a cancel, or a failure.
//
//  A success with `outPicked` set carries a path. A success without it is
//  the user backing out, which every caller treats as keeping what it had --
//  a normal thing to do, not an error, and the reason it is not one here. A
//  failure is a failure to report.
//
//  The pickers are modal and belong to the window that owns them, which is
//  why an owner is passed rather than remembered: the shell has several
//  windows a picker can hang from.
//
////////////////////////////////////////////////////////////////////////////////

class IHostDialogs
{
public:

    virtual ~IHostDialogs () = default;

    virtual HRESULT  PickFileToOpen (HWND                     owner,
                                     const FileDialogSpec &   spec,
                                     std::filesystem::path &  outPath,
                                     bool &                   outPicked)  = 0;

    virtual HRESULT  PickFileToSave (HWND                     owner,
                                     const FileDialogSpec &   spec,
                                     std::filesystem::path &  outPath,
                                     bool &                   outPicked)  = 0;

    virtual HRESULT  PickFolder     (HWND                     owner,
                                     std::filesystem::path &  outFolder,
                                     bool &                   outPicked)  = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  NullHostDialogs
//
//  Pickers the user always backs out of, so every caller keeps what it had:
//  for a host with no windows to show one over, as a test's is.
//
////////////////////////////////////////////////////////////////////////////////

class NullHostDialogs : public IHostDialogs
{
public:
    HRESULT  PickFileToOpen (HWND, const FileDialogSpec &, std::filesystem::path &, bool & outPicked) override { outPicked = false; return S_OK; }
    HRESULT  PickFileToSave (HWND, const FileDialogSpec &, std::filesystem::path &, bool & outPicked) override { outPicked = false; return S_OK; }
    HRESULT  PickFolder     (HWND, std::filesystem::path &, bool & outPicked)                         override { outPicked = false; return S_OK; }
};
