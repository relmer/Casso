#include "Pch.h"

#include "Devices/Disk/Archives/AppleLinkArchive.h"
#include "Devices/Disk/Archives/NuLzw.h"
#include "Devices/Disk/Archives/SqueezeDecoder.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleLinkArchive::IsAppleLink
//
//  The signature "fZink" after the record count and file system ID.
//
////////////////////////////////////////////////////////////////////////////////

bool AppleLinkArchive::IsAppleLink (std::span<const Byte> bytes)
{
    constexpr std::string_view  kSignature = "fZink";



    return bytes.size() >= kFileHeaderSize
        && std::equal (kSignature.begin(), kSignature.end(), bytes.begin() + kOffSignature);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleLinkArchive::ReadWord
//
////////////////////////////////////////////////////////////////////////////////

Word AppleLinkArchive::ReadWord (std::span<const Byte> bytes, size_t offset)
{
    return (Word) (bytes[offset] | (bytes[offset + 1] << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleLinkArchive::ReadLong
//
////////////////////////////////////////////////////////////////////////////////

uint32_t AppleLinkArchive::ReadLong (std::span<const Byte> bytes, size_t offset)
{
    return (uint32_t) ReadWord (bytes, offset) | ((uint32_t) ReadWord (bytes, offset + 2) << 16);
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleLinkArchive::ExpandFork
//
//  A stored fork is copied, and a squeezed one is SQ data without the `.QQ`
//  name header. The CRC is CRC-16/XMODEM of the expanded fork, but ACU
//  computes it correctly only for forks of up to 256 bytes, so a longer
//  fork's CRC is not checked.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AppleLinkArchive::ExpandFork (
    std::span<const Byte>   stored,
    Byte                    method,
    size_t                  length,
    Word                    crc,
    std::vector<Byte>     & outBytes,
    std::string           & outError)
{
    HRESULT  hr       = S_OK;
    bool     isStored = method == kMethodStored;
    bool     isKnown  = isStored || method == kMethodSqueeze;
    bool     isWhole  = false;
    bool     isIntact = true;



    outBytes.clear();

    CBRFEx (isKnown, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), outError = std::format ("Compression method ${:02X} is not supported.", method));

    if (isStored)
    {
        outBytes.assign (stored.begin(), stored.end());
    }
    else
    {
        hr = SqueezeDecoder::Expand (stored, length, outBytes, outError);
        CHR (hr);
    }

    isWhole = outBytes.size() == length;
    CBRFEx (isWhole, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = std::format ("The fork expands to {} bytes, not {}.", outBytes.size(), length));

    if (length <= kMaxCheckedCrc)
    {
        isIntact = NuLzw::ComputeCrc (outBytes, 0) == crc;
    }

    CBRFEx (isIntact, HRESULT_FROM_WIN32 (ERROR_CRC), outError = "The data doesn't match its CRC.");

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppleLinkArchive::Parse
//
//  Parse as many entries as the file header specifies and ignore any bytes
//  after the last. An entry whose header or data fails its CRC, or whose data
//  doesn't expand, is added to outDamage and to outEntries. An entry cut short
//  ends the parse and is added to outDamage.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT AppleLinkArchive::Parse (
    std::span<const Byte>           bytes,
    std::vector<AppleLinkEntry>   & outEntries,
    std::vector<std::string>      & outDamage,
    std::string                   & outError)
{
    HRESULT  hr      = S_OK;
    bool     isAcu   = IsAppleLink (bytes);
    size_t   count   = 0;
    size_t   offset  = kFileHeaderSize;
    size_t   index   = 0;



    outEntries.clear();
    outDamage.clear();

    CBRFEx (isAcu, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = "The file is not an AppleLink archive.");

    count = ReadWord (bytes, 0);

    for (index = 0; index < count; index++)
    {
        AppleLinkEntry         entry;
        std::span<const Byte>  header;
        size_t                 nameLength  = 0;
        size_t                 rsrcStored  = 0;
        size_t                 dataStored  = 0;
        Word                   headerCrc   = 0;
        std::string            error;

        if (offset + kRecordHeaderSize > bytes.size())
        {
            outDamage.push_back (std::format ("Record {}: the header runs past the end of the archive.", index + 1));
            break;
        }

        header     = bytes.subspan (offset, kRecordHeaderSize);
        nameLength = ReadWord (header, kOffNameLength);
        rsrcStored = ReadLong (header, kOffRsrcStored);
        dataStored = ReadLong (header, kOffDataStored);

        if (offset + kRecordHeaderSize + nameLength > bytes.size())
        {
            outDamage.push_back (std::format ("Record {}: the file name runs past the end of the archive.", index + 1));
            break;
        }

        entry.name.assign (bytes.begin() + (ptrdiff_t) (offset + kRecordHeaderSize), bytes.begin() + (ptrdiff_t) (offset + kRecordHeaderSize + nameLength));
        entry.access      = ReadWord (header, kOffAccess);
        entry.fileType    = ReadWord (header, kOffFileType);
        entry.auxType     = ReadLong (header, kOffAuxType);
        entry.storageType = ReadWord (header, kOffStorage);
        entry.createDate  = ReadWord (header, kOffCreateDate);
        entry.createTime  = ReadWord (header, kOffCreateTime);
        entry.modDate     = ReadWord (header, kOffModDate);
        entry.modTime     = ReadWord (header, kOffModTime);

        //  The header CRC covers the fixed fields up to the CRC, then the name.
        headerCrc = NuLzw::ComputeCrc (header.first (kOffHeaderCrc), 0);
        headerCrc = NuLzw::ComputeCrc (bytes.subspan (offset + kRecordHeaderSize, nameLength), headerCrc);

        if (headerCrc != ReadWord (header, kOffHeaderCrc))
        {
            outDamage.push_back (entry.name + ": the record header doesn't match its CRC.");
        }

        offset += kRecordHeaderSize + nameLength;

        if (offset + rsrcStored + dataStored > bytes.size())
        {
            outDamage.push_back (entry.name + ": the record runs past the end of the archive.");
            break;
        }

        if (rsrcStored > 0 || ReadLong (header, kOffRsrcLength) > 0)
        {
            entry.hasResourceFork = true;

            hr = ExpandFork (bytes.subspan (offset, rsrcStored), header[kOffRsrcMethod], ReadLong (header, kOffRsrcLength), ReadWord (header, kOffRsrcCrc), entry.resourceFork, error);

            if (FAILED (hr))
            {
                outDamage.push_back (entry.name + " (resource fork): " + error);
                hr = S_OK;
            }
        }

        hr = ExpandFork (bytes.subspan (offset + rsrcStored, dataStored), header[kOffDataMethod], ReadLong (header, kOffDataLength), ReadWord (header, kOffDataCrc), entry.data, error);

        if (FAILED (hr))
        {
            outDamage.push_back (entry.name + ": " + error);
            hr = S_OK;
        }

        offset += rsrcStored + dataStored;
        outEntries.push_back (std::move (entry));
    }

Error:
    return hr;
}
