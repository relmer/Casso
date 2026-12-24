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
//  written when it is saved.
//
////////////////////////////////////////////////////////////////////////////////

class DiagnosticStore
{
public:
    static constexpr int  kVersion = 1;

    DiagnosticStore (IFileSystem & fs, const std::wstring & root);

    HRESULT  Load();
    HRESULT  Save();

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
    HRESULT      RenameDisk     (const std::string & id, const std::string & label);
    HRESULT      DeleteDisk     (const std::string & id);

    //  The disk marked as the reference disk, or not. Only one disk has the
    //  mark, so marking one removes it from any other.
    HRESULT      SetReferenceDisk (const std::string & id, bool isReference);

    HRESULT      SaveRun        (DiagnosticRun & run);
    HRESULT      ListRuns       (const std::string & driveId, std::vector<DiagnosticRun> & outRuns, size_t & outUnreadable);
    HRESULT      DeleteRun      (const std::string & driveId, const std::string & runId);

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

    static std::string  TakeId (DiagnosticCatalogData & catalog, const char * prefix);

    std::wstring  GetDiagnosticsPath () const;
    std::wstring  GetCatalogPath     () const;
    std::wstring  GetRunsPath        () const;
    std::wstring  GetDriveRunsPath   (const std::string & driveId) const;
    std::wstring  GetRunFileName     (const DiagnosticRun & run) const;
    HRESULT       MakeRunsFolder     (const std::string & driveId);
    HRESULT       FindRunFile        (const std::string & driveId, const std::string & runId, std::wstring & outPath);
    HRESULT       DeleteDriveRuns    (const std::string & driveId);

    IFileSystem          & m_fs;
    std::wstring           m_root;
    DiagnosticCatalogData  m_catalog;
};
