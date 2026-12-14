#pragma once

#include "Pch.h"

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
    MoveToAnotherDrive,
    ExportReport,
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
//  RunMoveTarget
//
//  A drive a run can move to. groupText is the label of the drive's
//  computer, or Not attached, so a menu can group the drives under it.
//
////////////////////////////////////////////////////////////////////////////////

struct RunMoveTarget
{
    std::string   driveId;
    std::wstring  groupText;
    std::wstring  driveText;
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
//  A computer that is connected and a drive that is detected cannot be
//  deleted. A built-in drive can be renamed and cannot move. A drive moves to
//  another computer at its external position, or at another position of
//  that computer that fits it, when no drive is there or a drive of the same
//  kind is. A drive that was at the position is not attached afterward.
//
////////////////////////////////////////////////////////////////////////////////

class DriveTestTreeActions
{
public:
    static constexpr size_t  kMaxLabelLength = 64;

    static constexpr const wchar_t  * kNotAttachedText = L"Not attached";

    static std::vector<DriveTestMenuEntry>  GetMenu (const DiagnosticCatalogData & catalog,
                                                     const DriveTestSelection    & selection,
                                                     const ComputerLinks         & links);

    static bool  CanRename (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection);
    static bool  CanDelete (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection, const ComputerLinks & links);

    //  The label as it is saved: trimmed, and at most kMaxLabelLength
    //  characters. False for a label that is empty or too long.
    static bool  TryNormalizeLabel (const std::wstring & text, std::string & outLabel);

    //  The label a rename of the node starts with; empty for a node with
    //  none.
    static std::wstring  GetLabel (const DiagnosticCatalogData & catalog, const DriveTestSelection & selection);

    static std::vector<DriveMoveTarget>  GetDriveMoveTargets (const DiagnosticCatalogData & catalog, const std::string & driveId);
    static std::vector<RunMoveTarget>    GetRunMoveTargets   (const DiagnosticCatalogData & catalog, const std::string & driveId);

    //  Whether the drive can be dropped on the node, and where it goes: on
    //  a computer, or on Not attached.
    static bool  TryGetDropTarget (const DiagnosticCatalogData & catalog,
                                   const std::string           & driveId,
                                   const DriveTestSelection    & node,
                                   DriveMoveTarget             & outTarget);

    static HRESULT  Rename    (DiagnosticStore & store, const DriveTestSelection & selection, const std::wstring & label, std::wstring & outSelectId);
    static HRESULT  MoveDrive (DiagnosticStore & store, const std::string & driveId, const DriveMoveTarget & target, std::wstring & outSelectId);
    static HRESULT  MoveRun   (DiagnosticStore & store, const std::string & fromDriveId, const std::string & runId, const std::string & toDriveId, std::wstring & outSelectId);
    static HRESULT  Delete    (DiagnosticStore & store, const DriveTestSelection & selection, const ComputerLinks & links, std::wstring & outSelectId);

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

    static const Computer  * FindComputer (const DiagnosticCatalogData & catalog, const std::string & id);
    static const Drive     * FindDrive    (const DiagnosticCatalogData & catalog, const std::string & id);
    static const Drive     * FindDriveAt  (const DiagnosticCatalogData & catalog, const std::string & computerId, const DrivePosition & position);
    static bool           DoesFit     (const DiagnosticCatalogData & catalog, const Drive & drive, const Computer & computer, const DrivePosition & position);
    static std::wstring   GetNodeIdAfterLeaving (const DiagnosticCatalogData & catalog, const std::string & computerId);
    static size_t         CountDrives           (const DiagnosticCatalogData & catalog, const std::string & computerId, bool isBuiltIn);
    static std::wstring   Quote                 (const std::string & label);
};
