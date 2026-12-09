#include "Pch.h"

#include "Machines/Apple2/Common/CassoNscInstaller.h"
#include "Assembler.h"
#include "Assets/AssetFetcher.h"
#include "Cpu.h"
#include "Devices/Disk/FilePath.h"
#include "InstructionSetProvider.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"
#include "Machines/Apple2/Common/StockDisk800K.h"

#include "CassoNsc.s.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoNscInstaller::GetSource
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoNscInstaller::GetSource()
{
    return std::string (reinterpret_cast<const char *> (s_kCassoNscSource), sizeof (s_kCassoNscSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoNscInstaller::Assemble
//
//  The driver's bytes, which are the file's contents, and the size of the
//  resident routine between the symbols resident and resend. The resident
//  routine is copied into the language card, which has room for only
//  kMaxResidentBytes of it.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoNscInstaller::Assemble (std::vector<Byte> & outBytes, size_t & outResidentBytes, std::string & outErrors)
{
    static const Cpu  s_cpu;
    HRESULT           hr             = S_OK;
    Assembler         assembler (InstructionSetProvider (s_cpu.GetInstructionSet()));
    AssemblyResult    result;
    bool              isAssembled    = false;
    bool              hasSymbols     = false;
    bool              fits           = false;



    outBytes.clear();
    outErrors.clear();
    outResidentBytes = 0;

    result = assembler.Assemble (GetSource());

    for (const AssemblyError & error : result.errors)
    {
        outErrors += std::format ("line {}: {}\n", error.lineNumber, error.message);
    }

    isAssembled = result.success;
    CBREx (isAssembled, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    hasSymbols = result.symbols.contains ("resident") && result.symbols.contains ("resend");
    CBREx (hasSymbols, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outResidentBytes = (size_t) (result.symbols["resend"] - result.symbols["resident"]);
    outBytes         = result.bytes;

    fits = outResidentBytes <= kMaxResidentBytes;
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoNscInstaller::Install
//
//  Writes CASSONSC.SYSTEM (type $FF, aux type $2000) into the volume directory
//  and moves it ahead of the other system files. A copy with different bytes,
//  from an earlier build, is replaced. A volume with this build's copy is not
//  changed.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoNscInstaller::Install (std::vector<Byte> & image)
{
    HRESULT             hr          = S_OK;
    ProDosVolume        volume (image);
    VolumeListing       listing;
    FilePayload         payload;
    FilePayload         existing;
    FilePath            path        = FilePath::FromName (kpszFileName);
    std::vector<Byte>   written;
    std::vector<Byte>   started;
    std::string         errors;
    size_t              resident    = 0;
    bool                hasFile     = false;



    hr = volume.Enumerate (listing);
    CHR (hr);

    for (const FileEntry & entry : listing.entries)
    {
        hasFile = hasFile || _stricmp (entry.name.c_str(), kpszFileName) == 0;
    }

    hr = Assemble (payload.bytes, resident, errors);
    CHR (hr);

    if (hasFile)
    {
        hr = volume.Read (path, existing);
        CHR (hr);

        BAIL_OUT_IF (existing.bytes == payload.bytes, S_OK);
    }

    payload.type       = ProDosVolume::kTypeSystem;
    payload.auxType    = kLoadAddress;
    payload.hasAuxType = true;

    hr = volume.Write (path, payload, written);
    CHR (hr);

    hr = ProDosVolume (written).SetStartupProgram (path, started);
    CHR (hr);

    image = std::move (started);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoNscInstaller::ToProDosOrder
//
//  The reverse of StockDisk800K::ToDosOrder: block b of the result is at
//  b * 512.
//
////////////////////////////////////////////////////////////////////////////////

void CassoNscInstaller::ToProDosOrder (const std::vector<Byte> & dosOrder, std::vector<Byte> & outProDosOrder)
{
    int     blocks = (int) (dosOrder.size() / ProDosSkeleton::kBlockByteSize);
    size_t  i      = 0;



    outProDosOrder.assign (dosOrder.size(), 0);

    for (int block = 0; block < blocks; block++)
    {
        for (i = 0; i < (size_t) ProDosSkeleton::kBlockByteSize; i++)
        {
            outProDosOrder[(size_t) block * ProDosSkeleton::kBlockByteSize + i] = dosOrder[ProDosSkeleton::GetBlockByteOffset (block, i)];
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoNscInstaller::PatchStockDisk
//
//  Installs the driver in a copy of the stock ProDOS 2.4.3 disk when the disk's
//  SHA-256 equals the catalog's pinned hash, and returns Install. Any other
//  disk, including one that already has the driver and so no longer matches,
//  returns Skip with outPatched empty. Failed indicates a matching disk that
//  could not take the driver.
//
////////////////////////////////////////////////////////////////////////////////

CassoNscInstaller::StockDiskAction CassoNscInstaller::PatchStockDisk (
    const std::vector<Byte>  & original,
    const std::string        & pinnedSha256,
    std::vector<Byte>        & outPatched)
{
    HRESULT            hr          = S_OK;
    StockDiskAction    action      = StockDiskAction::Skip;
    std::string        actual;
    std::vector<Byte>  dosOrder;
    bool               isPinned    = false;
    bool               isStock     = false;



    outPatched.clear();

    isPinned = !pinnedSha256.empty();
    CBR (isPinned);

    actual  = AssetFetcher::ComputeSha256Hex (original);
    isStock = _stricmp (actual.c_str(), pinnedSha256.c_str()) == 0;
    CBR (isStock);

    StockDisk800K::ToDosOrder (original, dosOrder);

    hr = Install (dosOrder);
    CHRF (hr, action = StockDiskAction::Failed);

    ToProDosOrder (dosOrder, outPatched);
    action     = StockDiskAction::Install;

Error:
    return action;
}




