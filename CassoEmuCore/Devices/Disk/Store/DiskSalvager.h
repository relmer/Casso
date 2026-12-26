#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/Denibblizer.h"

class  BayFileAccess;
class  DiskBayTable;
struct DiskBay;
struct DiskStoreHooks;





//
//  What salvaging a bay would produce, and whether it is worth offering.
//  Read-only: producing one writes nothing and touches nothing.
//
//      isOffered      the disk is damaged AND has ordinary 16-sector
//                     structure. Both halves matter. A disk that is not
//                     damaged is not write-protected, so there is nothing to
//                     escape and a lossy copy would only lose data; a
//                     copy-protected disk has no standard sectors to salvage,
//                     and rebuilding it from sectors would destroy the very
//                     tracks that make it work.
//      totalSectors   sectors on the tracks this disk actually has -- 320 on a
//                     20-track disk, not a flat 560, or the count is a lie.
//      suggestedPath  "<name>.salvaged.woz" beside the original.
//      mediaId        the medium assessed; the copy is written only while the
//                     bay has it.
//      sourcePath     the file that medium came from.
//
struct SalvageAssessment
{
    bool              isOffered     = false;
    int               totalSectors  = 0;
    DenibblizeReport  report;
    string            suggestedPath;
    uint64_t          mediaId       = 0;
    string            sourcePath;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskSalvager
//
//  Recovers the readable sectors of a damaged, ordinarily formatted disk
//  into a new WOZ. The original file is never written.
//
////////////////////////////////////////////////////////////////////////////////

class DiskSalvager
{
public:
    DiskSalvager (DiskBayTable & bays, const DiskStoreHooks & hooks, const BayFileAccess & files) :
        m_bays  (bays),
        m_hooks (hooks),
        m_files (files)
    {
    }

    //  Where a salvage's result goes, on the store's thread.
    using SalvageDone = std::function<void (HRESULT hr, const DenibblizeReport & report)>;

    //  Writes nothing, so a caller can report the counts before making a copy.
    HRESULT         AssessSalvage      (int slot, int drive, SalvageAssessment & out);

    //  `mediaId` is the medium the user saw assessed. With another disk in
    //  the bay since, or the same file put back, nothing is written. The
    //  overload with a done function commits on the I/O queue and calls done
    //  in its completion; the other returns the result.
    HRESULT         SalvageToFile      (int slot, int drive, uint64_t mediaId, const string & path,
                                        DenibblizeReport & report);
    void            SalvageToFile      (int slot, int drive, uint64_t mediaId, const string & path,
                                        SalvageDone done);

private:
    //  How long a caller that uses the result waits for it.
    static constexpr DWORD  s_kSyncIoTimeoutMs = 30000;

    static HRESULT  DecodeForSalvage   (DiskBay & entry, vector<Byte> & outSectors,
                                        DenibblizeReport & report);
    static HRESULT  BuildSalvagedImage (DiskBay & entry, vector<Byte> & outBytes,
                                        DenibblizeReport & report);

    DiskBayTable          & m_bays;
    const DiskStoreHooks  & m_hooks;
    const BayFileAccess   & m_files;
};
