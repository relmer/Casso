#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/CauseChecklist.h"
#include "CassoExplorer/Model/DiskHistory.h"
#include "CassoExplorer/Model/DriveHeaderModel.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DiskPageModel
//
//  The text of a disk's page: the header, what the reads mean together, a caption
//  for each picture, the tests that wrote on the disk, and its other side.
//
//  The page of a disk with two sides is for the side that was tested last. The
//  page of a side, a computer, or a drive under it is for the tests of that row.
//
////////////////////////////////////////////////////////////////////////////////

class DiskPageModel
{
public:
    static constexpr const wchar_t  * kWritesText  = L"Tests that wrote to this disk";
    static constexpr const wchar_t  * kOlderText   = L"Reads from before the last format aren't used here.";
    static constexpr const wchar_t  * kNoDriveText = L"Connect a computer to test this disk.";

    struct Write
    {
        std::wstring  text;
        DriveHealth   health = DriveHealth::Untested;
    };

    void  Set (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs, const DriveTestSelection & selection);

    //  The entry of the side the page is for; empty when it isn't in the
    //  catalog.
    const std::string       & GetDiskId    () const { return m_diskId; }
    const DriveHeaderModel  & GetHeader    () const { return m_header; }
    const DiskHistory       & GetHistory   () const { return m_history; }

    const std::vector<std::wstring>  & GetCaptions () const { return m_captions; }
    const std::vector<Write>         & GetWrites   () const { return m_writes; }

    //  The verdict and its health, which is Untested without a completed test.
    DriveHealth           GetHealth        () const { return m_health; }
    const std::wstring  & GetHeading       () const { return m_heading; }
    const std::wstring  & GetDetail        () const { return m_detail; }
    const std::wstring  & GetNextStep      () const { return m_next; }
    const std::wstring  & GetOtherSideText () const { return m_otherSide; }

    //  The checklist to go on with, and the text of its button. Empty when the
    //  disk has no problem, or when its cause is known.
    const std::optional<CauseTopic>  & GetCause     () const { return m_cause; }
    const std::wstring               & GetCauseText () const { return m_causeText; }

private:
    void  SetHeader  (const DiagnosticCatalogData & catalog, const TestDisk & disk, const DriveTestSelection & selection, const DiskHistory & wholeSide);
    void  SetVerdict (const DiagnosticCatalogData & catalog);
    void  SetCause   (const DiagnosticCatalogData & catalog, const DriveRunsByDrive & runs);

    static bool  IsOnManyComputers (const DiagnosticCatalogData & catalog, const DiskHistory & history);

    std::wstring  GetDriveLabel (const DiagnosticCatalogData & catalog, const std::string & driveId) const;

    std::string                m_diskId;
    DriveHeaderModel           m_header;
    DiskHistory                m_history;
    bool                       m_isOnManyComputers = false;
    std::vector<std::wstring>  m_captions;
    std::vector<Write>         m_writes;
    DriveHealth                m_health            = DriveHealth::Untested;
    std::wstring               m_heading;
    std::wstring               m_detail;
    std::wstring               m_next;
    std::wstring               m_otherSide;
    std::optional<CauseTopic>  m_cause;
    std::wstring               m_causeText;
};
