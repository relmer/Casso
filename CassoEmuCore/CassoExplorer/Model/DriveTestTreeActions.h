#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/ComputerPageModel.h"
#include "CassoExplorer/Model/DriveTestTreeModel.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"

class DiagnosticStore;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeAction
//
////////////////////////////////////////////////////////////////////////////////

enum class DriveTestTreeAction : Byte
{
    Rename,
    MoveTo,
    MoveLaterTo,
    ReplaceWith,
    ChooseDisk,
    ExportReport,
    SwapSides,
    SortByName,
    SortByLatest,
    Delete
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestMenuEntry
//
//  One row of a tree node's context menu. The label has an ampersand before
//  its access key.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveTestMenuEntry
{
    DriveTestTreeAction  action      = DriveTestTreeAction::Rename;
    std::wstring         label;
    std::wstring         accelerator;
    bool                 isEnabled   = true;

    //  Set for one of a group where one is chosen.
    std::optional<bool>  isChosen;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveMoveTarget
//
//  Where a drive can move: a position on a computer, or Not attached. text
//  is the computer's label and the position, and what the drive replaces
//  when another drive of its kind is there.
//
////////////////////////////////////////////////////////////////////////////////

struct DriveMoveTarget
{
    bool           isNotAttached = false;
    std::string    computerId;
    DrivePosition  position;
    std::wstring   text;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestTreeActions
//
//  The rules for changing the drive test tree: what each node's menu has,
//  what can be renamed, moved, and deleted, and what a change does to the
//  catalog and the run files. A change returns the node to select
//  afterward in outSelectId, which is empty when the tree's first node is
//  to be selected. A change to the catalog is saved.
//
//  A computer that is connected, its built-in drives, and a drive with a test
//  running on it cannot be deleted. A position whose drive is deleted is empty.
//  A built-in drive can be renamed and cannot move. A drive moves to
//  another computer at its external position, or at another position of
//  that computer that fits it, when no drive is there or a drive of the same
//  kind is. A drive that was at the position is not attached afterward.
//
//  An attached drive can be replaced with any drive that fits its position, or
//  with a new one. The drive replaced is not attached afterward.
//
//  A run can be moved to another drive, by itself or with every later run of
//  its drive, for runs taken after a drive was swapped and before the user
//  picked the new one.
//
//  A disk can be renamed and deleted, both sides at a time, and its runs stay
//  under their drives. The disk of a run can be chosen.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestTreeActions
{
public:
    static constexpr size_t  kMaxLabelLength = 64;

    static constexpr const wchar_t  * kNotAttachedText = L"Not attached";

    static std::vector<DriveTestMenuEntry>  GetMenu (const DiagnosticCatalogData & catalog,
                                                     const DriveTestSelection    & selection,
                                                     const ComputerLinks         & links,
                                                     bool                          isTesting    = false,
                                                     bool                          hasLaterRuns = false);

    //  isTesting is true while a test runs on the selected drive, and
    //  hasLaterRuns when the selected run's drive has runs later than it.
    static bool  CanRename (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection);
    static bool  CanDelete (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection, const ComputerLinks & links, bool isTesting = false);

    //  The label as it is saved: trimmed, and at most kMaxLabelLength
    //  characters. False for a label that is empty or too long.
    static bool  TryNormalizeLabel (const std::wstring & text, std::string & outLabel);

    //  The label a rename of the node starts with; empty for a node with
    //  none.
    static std::wstring  GetLabel (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection);

    static std::vector<DriveMoveTarget>  GetDriveMoveTargets (const DiagnosticCatalogData & catalog, const std::string & driveId);

    //  The other drives that fit the drive's position, then New drive. Empty
    //  for a built-in drive and one that is not attached.
    static std::vector<ComputerDriveOption>  GetReplacements (const DiagnosticCatalogData & catalog, const std::string & driveId);

    //  Whether the drive can be dropped on the node, and where it goes: on
    //  a computer, or on Not attached. A drive or run counts as the computer
    //  it is under, or Not attached. outNodeId is that computer's node, or
    //  Not attached.
    static bool  TryGetDropTarget (const DiagnosticCatalogData & catalog,
                                   const std::string           & driveId,
                                   const DriveTestSelection    & node,
                                   DriveMoveTarget             & outTarget,
                                   std::wstring                & outNodeId);

    //  The drives a run of the drive can move to: the others with the same
    //  tests, built in when the run's drive is, and not from an emulator to a
    //  real Apple or the reverse.
    static std::vector<ComputerDriveOption>  GetRunMoveTargets (const DiagnosticCatalogData & catalog, const std::string & driveId);

    //  The run and the later ones of its drive, the run last. Empty for a run
    //  the drive doesn't have.
    static std::vector<std::string>  GetRunAndLater (const DriveRunsByDrive & runs, const std::string & driveId, const std::string & runId);

    //  Whether a run of the drive can be dropped on the node, a drive or a run
    //  under it. outDriveId is that drive.
    static bool  TryGetRunDropTarget (const DiagnosticCatalogData & catalog, const std::string & driveId, const DriveTestSelection & node, std::string & outDriveId);

    static HRESULT  Rename    (DiagnosticStore & store, const DriveTestSelection & selection, const std::wstring & label, std::wstring & outSelectId);
    static HRESULT  MoveDrive (DiagnosticStore & store, const std::string & driveId, const DriveMoveTarget & target, std::wstring & outSelectId);
    static HRESULT  MoveRuns  (DiagnosticStore & store, const std::string & driveId, const std::vector<std::string> & runIds, const std::string & toDriveId, std::wstring & outSelectId);
    static HRESULT  Replace   (DiagnosticStore & store, const std::string & driveId, const ComputerDriveOption & option, std::wstring & outSelectId);
    static HRESULT  Delete    (DiagnosticStore & store, const DriveTestSelection & selection, const ComputerLinks & links, std::wstring & outSelectId);

    static HRESULT  SwapSides    (DiagnosticStore & store, const DriveTestSelection & selection, std::wstring & outSelectId);
    static HRESULT  SetDiskOrder (DiagnosticStore & store, DiskOrder order);

    //  Several runs, and the confirmation before they are deleted.
    static HRESULT       DeleteRuns        (DiagnosticStore & store, const std::vector<DriveTestSelection> & selected, std::wstring & outSelectId);
    static std::wstring  GetDeleteRunsText (size_t count);

    //  The text of the confirmation before a node is deleted, including
    //  what the deletion removes.
    static std::wstring  GetDeleteText (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const DriveTestSelection & selection);

private:
    static constexpr HRESULT  kNotFound     = HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);
    static constexpr HRESULT  kCannotDelete = HRESULT_FROM_WIN32 (ERROR_BUSY);
    static constexpr HRESULT  kCannotMove   = HRESULT_FROM_WIN32 (ERROR_INVALID_OPERATION);

    static bool  TryChoosePosition (const DiagnosticCatalogData & catalog,
                                    const Drive                 & drive,
                                    const Computer              & computer,
                                    DrivePosition               & outPosition,
                                    std::wstring                & outText);

    static void  AddEntry (std::vector<DriveTestMenuEntry> & entries, DriveTestTreeAction action, const wchar_t * label, const wchar_t * accelerator, bool isEnabled);

    static const Computer  * FindComputer          (const DiagnosticCatalogData & catalog, const std::string & id);
    static const TestDisk  * FindDisk              (const DiagnosticCatalogData & catalog, const std::string & id);
    static const Drive     * FindDrive             (const DiagnosticCatalogData & catalog, const std::string & id);
    static const Drive     * FindDriveAt           (const DiagnosticCatalogData & catalog, const std::string & computerId, const DrivePosition & position);
    static bool              DoesFit               (const DiagnosticCatalogData & catalog, const Drive & drive, const Computer & computer, const DrivePosition & position);
    static std::wstring      GetNodeIdAfterLeaving (const DiagnosticCatalogData & catalog, const std::string & computerId);
    static bool              CanTakeRunsOf         (const Drive & drive, const Drive & from);
    static const wchar_t   * GetSwapText           (const DiagnosticCatalogData & catalog, const std::string & diskId);
    static size_t            CountDrives           (const DiagnosticCatalogData & catalog, const std::string & computerId, bool isBuiltIn);
    static size_t            CountRuns             (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const std::string & diskId);
    static std::wstring      Quote                 (const std::string & label);
    static std::wstring      QuoteOnOneLine        (const std::string & label);
};
