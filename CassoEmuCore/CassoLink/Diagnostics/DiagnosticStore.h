#pragma once

#include "Pch.h"

#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "Config/IFileSystem.h"
#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiagnosticStore
//
//  The computers, drives, and disks in <root>/Diagnostics/Catalog.json, and
//  one .cassodiag file for each run under <root>/Diagnostics/Runs/<drive id>/.
//  Changes to the catalog are made in memory and written by Save. A run is
//  written when it is saved. A run that is read has the id of its disk's entry
//  in the catalog, for a disk with more than one ID.
//
////////////////////////////////////////////////////////////////////////////////

class DiagnosticStore
{
public:
    static constexpr int  kVersion = 1;

    DiagnosticStore (IFileSystem & fs, const std::wstring & root);

    HRESULT  Load();
    HRESULT  Save();

    std::wstring  GetCatalogPath() const;

    const DiagnosticCatalogData & GetCatalog() const { return m_catalog; }
    DiagnosticCatalogData       & GetCatalog()       { return m_catalog; }

    Computer  * FindComputer (const std::string & id);
    Drive     * FindDrive    (const std::string & id);
    TestDisk  * FindDisk     (const std::string & id);

    std::string  AddComputer    (const std::string & label, const std::string & model);
    HRESULT      RenameComputer (const std::string & id, const std::string & label);
    HRESULT      DeleteComputer (const std::string & id);

    std::string  AddDrive       (const std::string & label, DriveKind kind, bool isBuiltIn);
    HRESULT      RenameDrive    (const std::string & id, const std::string & label);
    HRESULT      DeleteDrive    (const std::string & id);

    HRESULT      AddDisk        (const std::string & id, const std::string & label, bool isReference);

    //  A disk with no ID on it yet, and the entry for a disk's other side, which
    //  has the first side's label until it is renamed. id is a new one.
    HRESULT      AddDiskByName  (const std::string & id, const std::string & label, DiskSide side);
    HRESULT      AddOtherSide   (const std::string & diskId, const std::string & id);

    //  The entry's ID has been written on the disk.
    HRESULT      SetDiskWritten (const std::string & id);

    //  Two entries that are one side of one disk: `fromId` is removed, and the
    //  runs that have it are runs of `intoId`.
    HRESULT      MergeDisk      (const std::string & fromId, const std::string & intoId);

    //  Each side has a label. Deleting a disk is for both of its sides.
    HRESULT      RenameDisk     (const std::string & id, const std::string & label);
    HRESULT      DeleteDisk     (const std::string & id);

    //  Side A of the disk is side B afterward and the reverse. The runs stay with
    //  their entries. A disk with one entry has its side changed.
    HRESULT      SwapSides      (const std::string & id);

    //  The order of the list of disks, which is saved with the catalog.
    void         SetDiskOrder   (DiskOrder order) { m_catalog.diskOrder = order; }

    //  The disk marked as the reference disk, or not. Only one disk has the
    //  mark, so marking one removes it from any other.
    HRESULT      SetReferenceDisk (const std::string & id, bool isReference);

    HRESULT      SaveRun        (DiagnosticRun & run);
    HRESULT      ListRuns       (const std::string & driveId, std::vector<DiagnosticRun> & outRuns, size_t & outUnreadable);
    HRESULT      DeleteRun      (const std::string & driveId, const std::string & runId);

    //  Files the run under another drive.
    HRESULT      MoveRun        (const std::string & driveId, const std::string & runId, const std::string & toDriveId);

    //  An example catalog and its runs in place of the saved ones, until
    //  EndExample. Meanwhile no file is written or deleted.
    void         StartExample   (DiagnosticCatalogData catalog, std::vector<DiagnosticRun> runs);
    void         EndExample     ();
    bool         IsExample      () const { return m_isExample; }

    static HRESULT  ToCatalogText   (const DiagnosticCatalogData & catalog, std::string & outText);
    static HRESULT  FromCatalogText (const std::string & text, DiagnosticCatalogData & outCatalog);
    static HRESULT  ToRunText       (const DiagnosticRun & run, std::string & outText);
    static HRESULT  FromRunText     (const std::string & text, DiagnosticRun & outRun);

    static const char  * GetDriveKindName    (DriveKind kind);
    static const char  * GetPositionKindName (DrivePositionKind kind);
    static const char  * GetRunKindName      (DiagnosticRunKind kind);

private:
    static constexpr HRESULT  kBadFile  = HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);
    static constexpr HRESULT  kNotFound = HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);
    static constexpr HRESULT  kNotValid = HRESULT_FROM_WIN32 (ERROR_INVALID_OPERATION);

    static constexpr const char  * kSideB       = "B";
    static constexpr const char  * kOrderByName = "name";

    static bool  TryParseDriveKind    (const std::string & name, DriveKind & outKind);
    static bool  TryParsePositionKind (const std::string & name, DrivePositionKind & outKind);
    static bool  TryParseRunKind      (const std::string & name, DiagnosticRunKind & outKind);
    static bool  IsDiskId             (const std::string & id);

    static JsonValue  ToJson (const Computer & computer);
    static JsonValue  ToJson (const Drive & drive);
    static JsonValue  ToJson (const TestDisk & disk);
    static JsonValue  ToJson (const DrivePosition & position);

    static HRESULT  ParseComputer (const JsonValue & json, Computer & outComputer);
    static HRESULT  ParseDrive    (const JsonValue & json, Drive & outDrive);
    static HRESULT  ParseDisk     (const JsonValue & json, TestDisk & outDisk);
    static HRESULT  ParsePosition (const JsonValue & json, DrivePosition & outPosition);

    static void  RepairSides (DiagnosticCatalogData & catalog);

    static std::string  TakeId (DiagnosticCatalogData & catalog, const char * prefix);

    std::wstring  GetDiagnosticsPath () const;
    std::wstring  GetRunsPath        () const;
    std::wstring  GetDriveRunsPath   (const std::string & driveId) const;
    std::wstring  GetRunFileName     (const DiagnosticRun & run) const;
    HRESULT       MakeRunsFolder     (const std::string & driveId);
    HRESULT       FindRunFile        (const std::string & driveId, const std::string & runId, std::wstring & outPath);
    HRESULT       DeleteDriveRuns    (const std::string & driveId);

    static void  SortNewestFirst (std::vector<DiagnosticRun> & ioRuns);

    IFileSystem                 & m_fs;
    std::wstring                  m_root;
    DiagnosticCatalogData         m_catalog;
    DiagnosticCatalogData         m_savedCatalog;           // the saved catalog, during an example
    std::vector<DiagnosticRun>    m_exampleRuns;
    bool                          m_isExample    = false;
};
