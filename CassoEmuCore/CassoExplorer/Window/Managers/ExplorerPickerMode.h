#pragma once

#include "Pch.h"

#include "CassoExplorer/Picker/PickerScope.h"

struct ExplorerContext;
struct PickerRequest;
struct Location;





////////////////////////////////////////////////////////////////////////////////
//
//  ExplorerPickerMode
//
//  A window opened as a picker: its row scope, which row can be confirmed,
//  and the confirm and the cancel. In a window that is not a picker every
//  call does nothing.
//
//  A confirm in a drive's picker inserts the image through the request and
//  closes the window when the insert was taken. In a modal picker it puts
//  the path in the outcome and closes the window.
//
////////////////////////////////////////////////////////////////////////////////

class ExplorerPickerMode
{
public:
    explicit ExplorerPickerMode (ExplorerContext & context);

    //  Before the first listing: the browser lists only rows in scope.
    void  Start ();

    //  After the first listing: a picker with stock disks opens on them when
    //  the Casso node lists nothing the picker can use.

    //  The path of the one file row selected, in a folder or in the Casso
    //  node's list.
    bool  TryGetSelectedFile (std::wstring & outPath) const;
    bool  CanConfirm         () const;

    //  A save form's path for the name or path in its box, and the rule it is
    //  made by.
    bool                 TryGetSavePath   (std::wstring & outPath) const;
    static bool          TryMakeSavePath  (const PickerRequest & request, size_t activeFilter, const Location & location, const std::wstring & typedName, std::wstring & outPath);

    //  The path typed, without the extension a save adds. outIsPath is false
    //  for a plain file name.
    static bool          TryResolveTyped  (const Location & location, const std::wstring & typed, std::wstring & outPath, bool & outIsPath);

    //  The text without the quotes that Copy as path puts around a path.
    static std::wstring  StripQuotes      (const std::wstring & typed);

    //  Replaces the save form's question before a file is replaced, for tests.
    void  SetAskToReplace    (std::function<bool (const std::wstring & path)> ask) { m_askToReplace = std::move (ask); }
    void  Confirm            ();
    void  Cancel             ();

    //  The request's skip button: the picker ends confirmed, with no path.
    void  Skip               ();

    //  Creates a disk or a tape for the drive and confirms it.
    bool  CanCreateNew       () const;
    void  CreateNew          ();

    //  A row opened by Enter or a double-click. True when the row is a file,
    //  which is confirmed rather than opened.
    bool  HandleActivateRow (int row);

    //  Esc cancels.
    bool  HandleKey (const DxuiKeyEvent & ev);

    size_t  GetFilterCount  () const { return m_scope.GetFilterCount(); }
    size_t  GetActiveFilter () const { return m_scope.GetActiveFilter(); }
    void    SetActiveFilter (size_t index);

    std::wstring  GetConfirmLabel () const;
    std::wstring  GetFilterLabel  (size_t index) const;

private:
    bool  TryGetRowFile      (int row, std::wstring & outPath) const;
    bool  IsStockDiskToFetch (int row) const;
    bool  AskToReplace       (const std::wstring & path);
    bool  FetchStockDisk     (const std::wstring & path);
    void  ConfirmPath        (const std::wstring & path);
    void  ConfirmSave        ();

    ExplorerContext  & m_context;
    PickerScope        m_scope;
    std::function<bool (const std::wstring & path)>  m_askToReplace;
};
