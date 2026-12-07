#include "Pch.h"

#include "Devices/Disk/Chd/ChdBitReader.h"
#include "Devices/Disk/Chd/ChdBitWriter.h"
#include "Devices/Disk/Chd/ChdHuffman.h"
#include "Devices/Disk/Chd/ChdImage.h"
#include "Devices/Disk/Chd/FlacDecoder.h"
#include "Devices/Disk/Chd/LzmaDecoder.h"
#include "Devices/Disk/Chd/Sha1Digest.h"
#include "Devices/Disk/Chd/ZstdDecoder.h"
#include "Update/Deflate.h"
#include "Update/Inflate.h"
#include "Update/ZipArchive.h"





////////////////////////////////////////////////////////////////////////////////
//
//  The version 5 header's fields, by offset, from MAME's chd.cpp: the
//  signature, header size, version, four codecs, logical size, map and
//  metadata offsets, hunk and unit sizes, then the data's SHA-1, the overall
//  SHA-1 and the parent's SHA-1.
//
////////////////////////////////////////////////////////////////////////////////

static constexpr char    s_kSignature[]    = "MComprHD";
static constexpr size_t  s_kOffHeaderSize  = 8;
static constexpr size_t  s_kOffVersion     = 12;
static constexpr size_t  s_kOffCodecs      = 16;
static constexpr size_t  s_kOffLogical     = 32;
static constexpr size_t  s_kOffMap         = 40;
static constexpr size_t  s_kOffMeta        = 48;
static constexpr size_t  s_kOffHunkBytes   = 56;
static constexpr size_t  s_kOffUnitBytes   = 60;
static constexpr size_t  s_kOffRawSha1     = 64;
static constexpr size_t  s_kOffSha1        = 84;
static constexpr size_t  s_kOffParentSha1  = 104;

//  Versions 3 and 4 have the logical size here.
static constexpr size_t  s_kOffLegacyLogical = 28;

static constexpr char    s_kNotChd[]       = "The file isn't a CHD file.";
static constexpr char    s_kDamaged[]      = "The CHD file is damaged.";





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::IsChd
//
////////////////////////////////////////////////////////////////////////////////

bool ChdImage::IsChd (std::span<const Byte> file)
{
    constexpr size_t  kSignatureBytes = sizeof (s_kSignature) - 1;



    return file.size() >= kSignatureBytes && std::equal (s_kSignature, s_kSignature + kSignatureBytes, file.begin(), [] (char a, Byte b) { return (Byte) a == b; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::GetLogicalBytes
//
//  0 when the bytes are too few for a header.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ChdImage::GetLogicalBytes (std::span<const Byte> head)
{
    uint32_t  version = (uint32_t) GetBig (head, s_kOffVersion, sizeof (uint32_t));
    size_t    at      = (version >= kVersion) ? s_kOffLogical : s_kOffLegacyLogical;
    bool      isRead  = IsChd (head) && version >= kMinVersion && version <= kVersion && head.size() >= at + sizeof (uint64_t);



    return isRead ? GetBig (head, at, sizeof (uint64_t)) : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::GetBig
//
//  A big-endian number of `count` bytes; 0 past the end of the bytes.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t ChdImage::GetBig (std::span<const Byte> bytes, size_t at, size_t count)
{
    constexpr int  kByteBits = 8;



    uint64_t  value = 0;



    if (at > bytes.size() || count > bytes.size() - at)
    {
        return 0;
    }

    for (size_t i = 0; i < count; i++)
    {
        value = (value << kByteBits) | bytes[at + i];
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::PutBig
//
////////////////////////////////////////////////////////////////////////////////

void ChdImage::PutBig (std::vector<Byte> & bytes, size_t at, uint64_t value, size_t count)
{
    constexpr int  kByteBits = 8;



    for (size_t i = 0; i < count; i++)
    {
        bytes[at + i] = (Byte) (value >> ((count - 1 - i) * kByteBits));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ComputeCrc16
//
////////////////////////////////////////////////////////////////////////////////

uint16_t ChdImage::ComputeCrc16 (std::span<const Byte> bytes)
{
    constexpr uint16_t  kPolynomial = 0x1021;
    constexpr uint16_t  kInitial    = 0xFFFF;
    constexpr uint16_t  kTopBit     = 0x8000;
    constexpr int       kByteBits   = 8;



    static const std::array<uint16_t, 256>  s_table = []
    {
        std::array<uint16_t, 256>  table = {};

        for (size_t i = 0; i < table.size(); i++)
        {
            uint16_t  crc = (uint16_t) (i << kByteBits);

            for (int b = 0; b < kByteBits; b++)
            {
                crc = (crc & kTopBit) ? (uint16_t) ((crc << 1) ^ kPolynomial) : (uint16_t) (crc << 1);
            }

            table[i] = crc;
        }

        return table;
    }();

    uint16_t  crc = kInitial;



    for (Byte value : bytes)
    {
        crc = (uint16_t) ((crc << kByteBits) ^ s_table[(Byte) ((crc >> kByteBits) ^ value)]);
    }

    return crc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::IsKnownCodec
//
////////////////////////////////////////////////////////////////////////////////

bool ChdImage::IsKnownCodec (uint32_t codec)
{
    return codec == kCodecNone || codec == kCodecZlib || codec == kCodecZstd || codec == kCodecLzma || codec == kCodecHuff || codec == kCodecFlac;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::GetCodecName
//
//  The four characters of a codec's tag, such as "zstd".
//
////////////////////////////////////////////////////////////////////////////////

std::string ChdImage::GetCodecName (uint32_t codec)
{
    constexpr int   kByteBits = 8;
    constexpr char  kFirst    = ' ';
    constexpr char  kLast     = '~';



    std::string  name;



    for (int shift = 3 * kByteBits; shift >= 0; shift -= kByteBits)
    {
        char  c = (char) (codec >> shift);

        name += (c >= kFirst && c <= kLast) ? c : '?';
    }

    return name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ParseHeader
//
//  A version other than 5, a codec this reader lacks or a parent's SHA-1 is
//  declined with a sentence for the user.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::ParseHeader (std::span<const Byte> file, Header & outHeader, std::string & outError)
{
    constexpr size_t    kSha1Bytes    = Sha1Digest::kDigestBytes;
    constexpr uint32_t  kMaxHunkBytes = 1u << 24;



    HRESULT  hr        = S_OK;
    bool     isChd     = IsChd (file) && file.size() >= s_kOffVersion + sizeof (uint32_t);
    bool     isLong    = file.size() >= kHeaderBytes;
    bool     isSized   = false;
    bool     isVersion = false;
    bool     isHunk    = false;



    outHeader = {};

    CBRFEx (isChd, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT), outError = s_kNotChd);

    outHeader.version = (uint32_t) GetBig (file, s_kOffVersion, sizeof (uint32_t));
    isVersion         = outHeader.version >= kMinVersion && outHeader.version <= kVersion;
    CBRFEx (isVersion, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT),
            outError = std::format ("Casso supports CHD v3 to v5. This file is v{}.", outHeader.version));

    if (outHeader.version < kVersion)
    {
        hr = ParseLegacyHeader (file, outHeader, outError);
        CHR (hr);
    }
    else
    {
        isSized = isLong && GetBig (file, s_kOffHeaderSize, sizeof (uint32_t)) == kHeaderBytes;
        CBRFEx (isSized, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT), outError = s_kNotChd);

        for (size_t i = 0; i < kCodecSlots; i++)
        {
            outHeader.codecs[i] = (uint32_t) GetBig (file, s_kOffCodecs + i * sizeof (uint32_t), sizeof (uint32_t));

            hr = CheckCodec (outHeader.codecs[i], outError);
            CHR (hr);
        }

        outHeader.logicalBytes = GetBig (file, s_kOffLogical, sizeof (uint64_t));
        outHeader.mapOffset    = GetBig (file, s_kOffMap, sizeof (uint64_t));
        outHeader.metaOffset   = GetBig (file, s_kOffMeta, sizeof (uint64_t));
        outHeader.hunkBytes    = (uint32_t) GetBig (file, s_kOffHunkBytes, sizeof (uint32_t));
        outHeader.unitBytes    = (uint32_t) GetBig (file, s_kOffUnitBytes, sizeof (uint32_t));
        outHeader.hasParent    = std::any_of (file.begin() + s_kOffParentSha1, file.begin() + s_kOffParentSha1 + kSha1Bytes, [] (Byte b) { return b != 0; });
        outHeader.hunkCount    = (outHeader.hunkBytes == 0) ? 0 : (outHeader.logicalBytes + outHeader.hunkBytes - 1) / outHeader.hunkBytes;
    }

    CBRFEx (!outHeader.hasParent, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED),
            outError = "The CHD file is a difference file with a parent CHD. Casso opens only CHD files with no parent.");

    isHunk = outHeader.hunkBytes != 0 && outHeader.hunkBytes <= kMaxHunkBytes && outHeader.unitBytes != 0;
    CBRFEx (isHunk, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT), outError = s_kDamaged);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ParseLegacyHeader
//
//  Versions 3 and 4, from MAME's chd.cpp: flags, a compression number,
//  the hunk count, the logical size and the metadata offset at the same
//  places in both, and the hunk size at 76 in version 3 and at 44 in
//  version 4. The map follows the header. Compression 1 and 2 are both
//  `zlib`, and 3 is LaserDisc video. The unit size comes from the metadata.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::ParseLegacyHeader (std::span<const Byte> file, Header & ioHeader, std::string & outError)
{
    constexpr size_t    kV3HeaderBytes   = 120;
    constexpr size_t    kV4HeaderBytes   = 108;
    constexpr size_t    kOffFlags        = 16;
    constexpr size_t    kOffCompression  = 20;
    constexpr size_t    kOffHunkCount    = 24;
    constexpr size_t    kOffMeta         = 36;
    constexpr size_t    kV3OffHunkBytes  = 76;
    constexpr size_t    kV4OffHunkBytes  = 44;
    constexpr uint32_t  kFlagHasParent   = 1;
    constexpr uint32_t  kCompressionNone = 0;
    constexpr uint32_t  kCompressionZlib = 1;
    constexpr uint32_t  kCompressionPlus = 2;
    constexpr uint32_t  kCompressionAv   = 3;
    constexpr uint32_t  kVersion3        = 3;



    HRESULT   hr          = S_OK;
    bool      isVersion3  = ioHeader.version == kVersion3;
    size_t    headerBytes = isVersion3 ? kV3HeaderBytes : kV4HeaderBytes;
    bool      isSized     = file.size() >= headerBytes && GetBig (file, s_kOffHeaderSize, sizeof (uint32_t)) == headerBytes;
    uint32_t  flags       = 0;
    uint32_t  compression = 0;



    CBRFEx (isSized, HRESULT_FROM_WIN32 (ERROR_BAD_FORMAT), outError = s_kNotChd);

    flags       = (uint32_t) GetBig (file, kOffFlags, sizeof (uint32_t));
    compression = (uint32_t) GetBig (file, kOffCompression, sizeof (uint32_t));

    switch (compression)
    {
        case kCompressionNone:
            ioHeader.codecs[0] = kCodecNone;
            break;

        case kCompressionZlib:
        case kCompressionPlus:
            ioHeader.codecs[0] = kCodecZlib;
            break;

        case kCompressionAv:
            hr = CheckCodec (kCodecAvHuff, outError);
            CHR (hr);
            break;

        default:
            CBRFEx (false, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED),
                    outError = std::format ("The CHD file uses compression type {}, which Casso doesn't read.", compression));
            break;
    }

    ioHeader.isLegacy     = true;
    ioHeader.hunkCount    = GetBig (file, kOffHunkCount, sizeof (uint32_t));
    ioHeader.logicalBytes = GetBig (file, s_kOffLegacyLogical, sizeof (uint64_t));
    ioHeader.metaOffset   = GetBig (file, kOffMeta, sizeof (uint64_t));
    ioHeader.hunkBytes    = (uint32_t) GetBig (file, isVersion3 ? kV3OffHunkBytes : kV4OffHunkBytes, sizeof (uint32_t));
    ioHeader.unitBytes    = ioHeader.hunkBytes;
    ioHeader.mapOffset    = headerBytes;
    ioHeader.hasParent    = (flags & kFlagHasParent) != 0;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::CheckCodec
//
//  A CD-ROM or LaserDisc codec gets a message about the kind of file.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::CheckCodec (uint32_t codec, std::string & outError)
{
    HRESULT  hr      = S_OK;
    bool     isKnown = IsKnownCodec (codec);
    bool     isCd    = codec == kCodecCdZlib || codec == kCodecCdZstd || codec == kCodecCdLzma || codec == kCodecCdFlac;



    BAIL_OUT_IF (isKnown, S_OK);

    CBRFEx (!isCd, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED),
            outError = "This CHD file is a CD-ROM image. Casso opens CHD files of hard disks only.");

    CBRFEx (codec != kCodecAvHuff, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED),
            outError = "This CHD file is a LaserDisc image. Casso opens CHD files of hard disks only.");

    CBRFEx (false, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED),
            outError = std::format ("The CHD file uses the {} compression codec, which Casso doesn't read.", GetCodecName (codec)));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ResolveUnitBytes
//
//  A file of version 3 or 4 has no unit size: a hard disk's is its sector
//  size, and any other file's is its hunk size, as MAME takes them.
//
////////////////////////////////////////////////////////////////////////////////

void ChdImage::ResolveUnitBytes (Header & ioHeader, const std::vector<ChdMetadata> & metadata)
{
    ChdGeometry  geometry;



    if (ioHeader.isLegacy && TryGetGeometry (metadata, geometry) && geometry.sectorBytes != 0)
    {
        ioHeader.unitBytes = geometry.sectorBytes;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ReadMetadata
//
//  Each entry is a tag, a flags byte, a 24-bit length and the next entry's
//  offset, then the data. A chain longer than the file has room for is
//  damage.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::ReadMetadata (std::span<const Byte> file, const Header & header, std::vector<ChdMetadata> & outMetadata)
{
    constexpr size_t  kOffFlags  = 4;
    constexpr size_t  kOffLength = 5;
    constexpr size_t  kLengthLen = 3;
    constexpr size_t  kOffNext   = 8;



    HRESULT   hr     = S_OK;
    uint64_t  offset = header.metaOffset;
    size_t    count  = 0;
    size_t    limit  = file.size() / kMetaHeaderBytes;



    outMetadata.clear();

    while (offset != 0)
    {
        ChdMetadata  entry;
        uint64_t     length = 0;
        bool         isIn   = offset <= file.size() && kMetaHeaderBytes <= file.size() - offset;

        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
        count++;
        CBREx (count <= limit, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        entry.tag   = (uint32_t) GetBig (file, (size_t) offset, sizeof (uint32_t));
        entry.flags = file[(size_t) offset + kOffFlags];
        length      = GetBig (file, (size_t) offset + kOffLength, kLengthLen);

        isIn = length <= file.size() - offset - kMetaHeaderBytes;
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        entry.data.assign (file.begin() + (ptrdiff_t) (offset + kMetaHeaderBytes), file.begin() + (ptrdiff_t) (offset + kMetaHeaderBytes + length));

        outMetadata.push_back (std::move (entry));

        offset = GetBig (file, (size_t) offset + kOffNext, sizeof (uint64_t));
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ReadLayout
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::ReadLayout (
    std::span<const Byte>         file,
    uint64_t                    & outLogicalBytes,
    uint32_t                    & outHunkBytes,
    uint32_t                    & outUnitBytes,
    std::vector<ChdMetadata>    & outMetadata,
    std::string                 & outError)
{
    HRESULT  hr = S_OK;
    Header   header;



    hr = ParseHeader (file, header, outError);
    CHR (hr);

    hr = ReadMetadata (file, header, outMetadata);
    CHRF (hr, outError = s_kDamaged);

    ResolveUnitBytes (header, outMetadata);

    outLogicalBytes = header.logicalBytes;
    outHunkBytes    = header.hunkBytes;
    outUnitBytes    = header.unitBytes;

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::Read
//
//  The map is checked against its CRC, and each hunk against the hunk's CRC, so
//  damage is reported rather than read as data.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::Read (
    std::span<const Byte>         file,
    std::vector<Byte>           & outData,
    std::vector<ChdMetadata>    & outMetadata,
    std::string                 & outError)
{
    constexpr double  kGigabyte = (double) (1ull << 30);



    HRESULT                hr         = S_OK;
    Header                 header;
    std::vector<MapEntry>  map;
    bool                   isSized    = false;
    bool                   compressed = false;



    outData.clear();

    hr = ParseHeader (file, header, outError);
    CHR (hr);

    isSized = header.logicalBytes <= kMaxLogicalBytes;
    CBRFEx (isSized, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED),
            outError = std::format ("The disk in this CHD file is {:.1f} GB. Casso opens disks up to 4 GB.", (double) header.logicalBytes / kGigabyte));

    hr = ReadMetadata (file, header, outMetadata);
    CHRF (hr, outError = s_kDamaged);

    ResolveUnitBytes (header, outMetadata);

    compressed = header.codecs[0] != kCodecNone;

    if (header.isLegacy)
    {
        hr = ReadLegacyMap (file, header, map);
    }
    else
    {
        hr = compressed ? ReadCompressedMap (file, header, map) : ReadRawMap (file, header, map);
    }

    CHRF (hr, outError = s_kDamaged);

    hr = ReadHunks (file, header, map, outData);
    CHRF (hr, outError = s_kDamaged);

Error:
    if (FAILED (hr))
    {
        outData.clear();
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ReadLegacyMap
//
//  Versions 3 and 4 have 16 bytes a hunk: a 64-bit offset, a CRC-32, a
//  24-bit length in a 16-bit and an 8-bit part, and flags. The flags' low
//  bits are the type: compressed, raw, mini (the offset is 8 bytes repeated
//  through the hunk), a copy of another hunk, or a parent's hunk. Bit 4 is
//  set when there is no CRC.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::ReadLegacyMap (std::span<const Byte> file, const Header & header, std::vector<MapEntry> & outMap)
{
    constexpr size_t  kEntryBytes       = 16;
    constexpr size_t  kOffCrc           = 8;
    constexpr size_t  kOffLength        = 12;
    constexpr size_t  kOffLengthHigh    = 14;
    constexpr size_t  kOffFlags         = 15;
    constexpr Byte    kTypeMask         = 0x0F;
    constexpr Byte    kNoCrc            = 0x10;
    constexpr Byte    kLegacyCompressed = 1;
    constexpr Byte    kLegacyRaw        = 2;
    constexpr Byte    kLegacyMini       = 3;
    constexpr Byte    kLegacySelf       = 4;
    constexpr Byte    kLegacyParent     = 5;
    constexpr int     kHighShift        = 16;



    HRESULT  hr     = S_OK;
    bool     isIn   = header.mapOffset <= file.size() && header.hunkCount <= (file.size() - header.mapOffset) / kEntryBytes &&
                      header.hunkCount * header.hunkBytes >= header.logicalBytes;



    outMap.clear();

    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outMap.resize ((size_t) header.hunkCount);

    for (size_t i = 0; i < outMap.size(); i++)
    {
        size_t      at    = (size_t) header.mapOffset + i * kEntryBytes;
        Byte        flags = file[at + kOffFlags];
        MapEntry &  entry = outMap[i];

        entry.offset = GetBig (file, at, sizeof (uint64_t));
        entry.crc32  = (uint32_t) GetBig (file, at + kOffCrc, sizeof (uint32_t));
        entry.length = (uint32_t) GetBig (file, at + kOffLength, sizeof (uint16_t)) | ((uint32_t) file[at + kOffLengthHigh] << kHighShift);
        entry.hasCrc = (flags & kNoCrc) == 0;

        switch (flags & kTypeMask)
        {
            case kLegacyCompressed:
                entry.type = 0;
                break;

            case kLegacyRaw:
                entry.type   = kTypeNone;
                entry.length = header.hunkBytes;
                break;

            case kLegacyMini:
                entry.type = kTypeMini;
                break;

            case kLegacySelf:
                entry.type = kTypeSelf;
                break;

            case kLegacyParent:
                entry.type = kTypeParent;
                break;

            default:
                CBREx (false, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
                break;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ReadRawMap
//
//  An uncompressed file's map is a 32-bit hunk number per hunk, its offset
//  divided by the hunk size; 0 is a hunk of zeros.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::ReadRawMap (std::span<const Byte> file, const Header & header, std::vector<MapEntry> & outMap)
{
    constexpr size_t  kRawEntryBytes = sizeof (uint32_t);



    HRESULT   hr        = S_OK;
    uint64_t  hunkCount = (header.logicalBytes + header.hunkBytes - 1) / header.hunkBytes;
    bool      isIn      = header.mapOffset <= file.size() && hunkCount * kRawEntryBytes <= file.size() - header.mapOffset;



    outMap.clear();

    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outMap.resize ((size_t) hunkCount);

    for (size_t i = 0; i < outMap.size(); i++)
    {
        uint64_t  number = GetBig (file, (size_t) header.mapOffset + i * kRawEntryBytes, kRawEntryBytes);

        outMap[i].type   = kTypeNone;
        outMap[i].length = header.hunkBytes;
        outMap[i].offset = number * header.hunkBytes;
        outMap[i].crc    = 0;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ReadCompressedMap
//
//  A 16-byte header: the compressed size, the first hunk's offset, the
//  map's CRC and the bit widths of a length, a self reference and a parent
//  reference. Then each hunk's type in Huffman codes with run lengths, then
//  each hunk's fields by its type.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::ReadCompressedMap (std::span<const Byte> file, const Header & header, std::vector<MapEntry> & outMap)
{
    constexpr size_t  kOffFirst      = 4;
    constexpr size_t  kFirstLen      = 6;
    constexpr size_t  kOffCrc        = 10;
    constexpr size_t  kOffLengthBits = 12;
    constexpr size_t  kOffSelfBits   = 13;
    constexpr size_t  kOffParentBits = 14;



    HRESULT   hr          = S_OK;
    uint64_t  hunkCount   = (header.logicalBytes + header.hunkBytes - 1) / header.hunkBytes;
    bool      isIn        = header.mapOffset <= file.size() && kMapHeaderBytes <= file.size() - header.mapOffset;
    uint64_t  mapBytes    = 0;
    uint64_t  firstOffset = 0;
    uint16_t  mapCrc      = 0;
    size_t    at          = (size_t) header.mapOffset;
    bool      isRead      = false;
    bool      isCrc       = false;



    outMap.clear();

    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    mapBytes    = GetBig (file, at, sizeof (uint32_t));
    firstOffset = GetBig (file, at + kOffFirst, kFirstLen);
    mapCrc      = (uint16_t) GetBig (file, at + kOffCrc, sizeof (uint16_t));

    isIn = mapBytes <= file.size() - at - kMapHeaderBytes;
    CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    {
        ChdBitReader  reader (file.subspan (at + kMapHeaderBytes, (size_t) mapBytes));

        outMap.resize ((size_t) hunkCount);

        hr = ReadMapTypes (reader, outMap);
        CHR (hr);

        ReadMapFields (reader, header, file[at + kOffLengthBits], file[at + kOffSelfBits], file[at + kOffParentBits], firstOffset, outMap);

        isRead = !reader.HasOverrun();
        CBREx (isRead, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    }

    isCrc = ComputeMapCrc (outMap) == mapCrc;
    CBREx (isCrc, HRESULT_FROM_WIN32 (ERROR_CRC));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ReadMapTypes
//
//  Each hunk's type, or a run of the type before: a small run is 3 plus a
//  4-bit count, a large one 19 plus an 8-bit count in two codes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::ReadMapTypes (ChdBitReader & reader, std::vector<MapEntry> & ioMap)
{
    constexpr int  kTypeCodes     = 16;
    constexpr int  kTypeMaxBits   = 8;
    constexpr int  kSmallRunBase  = 2;
    constexpr int  kLargeRunBase  = 2 + 16;
    constexpr int  kNibbleBits    = 4;



    HRESULT     hr      = S_OK;
    ChdHuffman  huffman (kTypeCodes, kTypeMaxBits);
    Byte        last    = 0;
    int         repeat  = 0;



    hr = huffman.ImportTreeRle (reader);
    CHR (hr);

    for (MapEntry & entry : ioMap)
    {
        Byte  value = 0;

        if (repeat > 0)
        {
            entry.type = last;
            repeat--;
            continue;
        }

        value = (Byte) huffman.DecodeOne (reader);

        if (value == kTypeRleSmall)
        {
            entry.type = last;
            repeat     = kSmallRunBase + (int) huffman.DecodeOne (reader);
        }
        else if (value == kTypeRleLarge)
        {
            entry.type = last;
            repeat     = kLargeRunBase + ((int) huffman.DecodeOne (reader) << kNibbleBits);
            repeat    += (int) huffman.DecodeOne (reader);
        }
        else
        {
            entry.type = value;
            last       = value;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ReadMapFields
//
//  A compressed hunk's length and CRC, a raw hunk's CRC, a reference's hunk
//  or unit. Compressed and raw hunks follow each other from the first
//  offset. The shorthand references become plain ones: the same hunk as the
//  last self reference or the one after it, and the parent's unit at this
//  hunk, at the last parent reference or the one after it.
//
////////////////////////////////////////////////////////////////////////////////

void ChdImage::ReadMapFields (ChdBitReader & reader, const Header & header, int lengthBits, int selfBits, int parentBits, uint64_t firstOffset, std::vector<MapEntry> & ioMap)
{
    constexpr int  kCrcBits = 16;



    uint64_t  current    = firstOffset;
    uint64_t  lastSelf   = 0;
    uint64_t  lastParent = 0;
    uint64_t  unitsPer   = header.hunkBytes / header.unitBytes;



    for (size_t hunk = 0; hunk < ioMap.size(); hunk++)
    {
        MapEntry &  entry = ioMap[hunk];

        entry.offset = current;
        entry.length = 0;
        entry.crc    = 0;

        switch (entry.type)
        {
            case kTypeNone:
                entry.length  = header.hunkBytes;
                current      += entry.length;
                entry.crc     = (uint16_t) reader.Read (kCrcBits);
                break;

            case kTypeSelf:
                entry.offset = reader.Read (selfBits);
                lastSelf     = entry.offset;
                break;

            case kTypeParent:
                entry.offset = reader.Read (parentBits);
                lastParent   = entry.offset;
                break;

            case kTypeSelf1:
            case kTypeSelf0:
                lastSelf     += (entry.type == kTypeSelf1) ? 1 : 0;
                entry.type    = kTypeSelf;
                entry.offset  = lastSelf;
                break;

            case kTypeParentSelf:
                entry.type   = kTypeParent;
                entry.offset = (uint64_t) hunk * header.hunkBytes / header.unitBytes;
                lastParent   = entry.offset;
                break;

            case kTypeParent1:
            case kTypeParent0:
                lastParent   += (entry.type == kTypeParent1) ? unitsPer : 0;
                entry.type    = kTypeParent;
                entry.offset  = lastParent;
                break;

            default:
                if (entry.type < kCodecSlots)
                {
                    entry.length  = reader.Read (lengthBits);
                    current      += entry.length;
                    entry.crc     = (uint16_t) reader.Read (kCrcBits);
                }

                break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ComputeMapCrc
//
//  Over each entry as 12 bytes: the type, a 24-bit length, a 48-bit offset
//  and the CRC.
//
////////////////////////////////////////////////////////////////////////////////

uint16_t ChdImage::ComputeMapCrc (const std::vector<MapEntry> & map)
{
    constexpr size_t  kOffLength = 1;
    constexpr size_t  kLengthLen = 3;
    constexpr size_t  kOffOffset = 4;
    constexpr size_t  kOffsetLen = 6;
    constexpr size_t  kOffCrc    = 10;



    std::vector<Byte>  raw (map.size() * kMapEntryBytes, 0);



    for (size_t i = 0; i < map.size(); i++)
    {
        size_t  at = i * kMapEntryBytes;

        raw[at] = map[i].type;
        PutBig (raw, at + kOffLength, map[i].length, kLengthLen);
        PutBig (raw, at + kOffOffset, map[i].offset, kOffsetLen);
        PutBig (raw, at + kOffCrc, map[i].crc, sizeof (uint16_t));
    }

    return ComputeCrc16 (raw);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ReadHunks
//
//  Stored hunks first; then the copies, each from a hunk already read, in
//  passes until none is left, so a copy of a copy reads whatever the order.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::ReadHunks (std::span<const Byte> file, const Header & header, const std::vector<MapEntry> & map, std::vector<Byte> & outData)
{
    HRESULT            hr        = S_OK;
    size_t             hunkBytes = header.hunkBytes;
    std::vector<bool>  isDone (map.size(), false);
    size_t             remaining = 0;



    outData.assign (map.size() * hunkBytes, 0);

    for (size_t i = 0; i < map.size(); i++)
    {
        bool  isParent = map[i].type == kTypeParent;

        CBREx (!isParent, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

        if (map[i].type == kTypeSelf)
        {
            remaining++;
            continue;
        }

        hr = ReadHunk (file, header, map[i], std::span<Byte> (outData).subspan (i * hunkBytes, hunkBytes));
        CHR (hr);

        isDone[i] = true;
    }

    while (remaining > 0)
    {
        size_t  before = remaining;

        for (size_t i = 0; i < map.size(); i++)
        {
            size_t  from = (size_t) map[i].offset;

            if (isDone[i] || from >= map.size() || !isDone[from])
            {
                continue;
            }

            std::copy_n (outData.begin() + (ptrdiff_t) (from * hunkBytes), hunkBytes, outData.begin() + (ptrdiff_t) (i * hunkBytes));

            isDone[i] = true;
            remaining--;
        }

        CBREx (remaining < before, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));
    }

    outData.resize ((size_t) header.logicalBytes);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::ReadHunk
//
//  A raw file's hunk at offset 0 is zeros, and has no CRC.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::ReadHunk (std::span<const Byte> file, const Header & header, const MapEntry & entry, std::span<Byte> out)
{
    constexpr size_t  kMiniBytes = sizeof (uint64_t);
    constexpr int     kByteBits  = 8;



    HRESULT  hr         = S_OK;
    bool     compressed = header.codecs[0] != kCodecNone;
    bool     isIn       = entry.offset <= file.size() && entry.length <= file.size() - entry.offset;
    bool     isCodec    = false;
    bool     isCrc      = false;



    if (!header.isLegacy && !compressed && entry.offset == 0)
    {
        std::fill (out.begin(), out.end(), (Byte) 0);
        BAIL_OUT_IF (true, S_OK);
    }

    if (entry.type == kTypeMini)
    {
        for (size_t i = 0; i < out.size(); i++)
        {
            out[i] = (Byte) (entry.offset >> ((kMiniBytes - 1 - i % kMiniBytes) * kByteBits));
        }
    }
    else
    {
        CBREx (isIn, HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));

        if (entry.type == kTypeNone)
        {
            std::copy_n (file.begin() + (ptrdiff_t) entry.offset, out.size(), out.begin());
        }
        else
        {
            isCodec = entry.type < kCodecSlots && header.codecs[entry.type] != kCodecNone;
            CBREx (isCodec, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

            hr = DecodeHunk (header.codecs[entry.type], file.subspan ((size_t) entry.offset, entry.length), out);
            CHR (hr);
        }
    }

    if (header.isLegacy)
    {
        BAIL_OUT_IF (!entry.hasCrc, S_OK);

        isCrc = ZipArchive::ComputeCrc32 (out) == entry.crc32;
        CBREx (isCrc, HRESULT_FROM_WIN32 (ERROR_CRC));
        BAIL_OUT_IF (true, S_OK);
    }

    BAIL_OUT_IF (!compressed, S_OK);

    isCrc = ComputeCrc16 (out) == entry.crc;
    CBREx (isCrc, HRESULT_FROM_WIN32 (ERROR_CRC));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::DecodeHunk
//
//  `zlib` is raw DEFLATE. `lzma` has no header: its properties are the LZMA
//  defaults of MAME's encoder settings, lc 3, lp 0 and pb 2, and its
//  dictionary is at least the hunk. `flac` starts with 'L' or 'B' for the
//  byte order of its 16-bit stereo samples.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT ChdImage::DecodeHunk (uint32_t codec, std::span<const Byte> in, std::span<Byte> out)
{
    constexpr Byte    kLittleEndian  = 'L';
    constexpr Byte    kBigEndian     = 'B';
    constexpr int     kFlacChannels  = 2;
    constexpr size_t  kSampleBytes   = sizeof (int16_t);
    constexpr int     kByteBits      = 8;



    HRESULT                  hr       = S_OK;
    std::vector<Byte>        inflated;
    std::vector<int16_t>     samples;
    LzmaDecoder::Properties  lzma;
    bool                     isFull   = false;
    bool                     isBig    = false;
    bool                     hasOrder = false;



    switch (codec)
    {
        case kCodecZlib:
            hr = Inflate::Decompress (in, out.size(), inflated);
            CHR (hr);

            isFull = inflated.size() == out.size();
            CBREx (isFull, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

            std::copy (inflated.begin(), inflated.end(), out.begin());
            break;

        case kCodecZstd:
            hr = ZstdDecoder::Decode (in, out);
            CHR (hr);
            break;

        case kCodecLzma:
            hr = LzmaDecoder::Decode (in, lzma, out);
            CHR (hr);
            break;

        case kCodecHuff:
            hr = ChdHuffman::DecodeBytes (in, out);
            CHR (hr);
            break;

        case kCodecFlac:
            hasOrder = !in.empty() && (in[0] == kLittleEndian || in[0] == kBigEndian);
            CBREx (hasOrder, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

            isBig = in[0] == kBigEndian;
            samples.resize (out.size() / kSampleBytes);

            hr = FlacDecoder::Decode (in.subspan (1), kFlacChannels, samples);
            CHR (hr);

            for (size_t i = 0; i < samples.size(); i++)
            {
                uint16_t  value = (uint16_t) samples[i];

                out[i * kSampleBytes]     = (Byte) (isBig ? value >> kByteBits : value);
                out[i * kSampleBytes + 1] = (Byte) (isBig ? value : value >> kByteBits);
            }

            break;

        default:
            CBREx (false, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));
            break;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::TryGetGeometry
//
//  The `GDDD` entry's text: "CYLS:c,HEADS:h,SECS:s,BPS:b".
//
////////////////////////////////////////////////////////////////////////////////

bool ChdImage::TryGetGeometry (const std::vector<ChdMetadata> & metadata, ChdGeometry & outGeometry)
{
    for (const ChdMetadata & entry : metadata)
    {
        std::string  text (entry.data.begin(), std::find (entry.data.begin(), entry.data.end(), (Byte) 0));
        int          matched = 0;

        if (entry.tag != kHardDiskTag)
        {
            continue;
        }

        outGeometry = {};
        matched     = sscanf_s (text.c_str(), "CYLS:%u,HEADS:%u,SECS:%u,BPS:%u", &outGeometry.cylinders, &outGeometry.heads, &outGeometry.sectors, &outGeometry.sectorBytes);

        return matched == 4;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::MakeGeometry
//
//  The `GDDD` entry chdman writes for a hard disk, with its zero byte and
//  the checksum flag.
//
////////////////////////////////////////////////////////////////////////////////

ChdMetadata ChdImage::MakeGeometry (const ChdGeometry & geometry)
{
    ChdMetadata  entry;
    std::string  text = std::format ("CYLS:{},HEADS:{},SECS:{},BPS:{}", geometry.cylinders, geometry.heads, geometry.sectors, geometry.sectorBytes);



    entry.tag   = kHardDiskTag;
    entry.flags = kChecksumFlag;
    entry.data.assign (text.begin(), text.end());
    entry.data.push_back (0);

    return entry;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::Write
//
//  The header, the metadata entries, the hunks in order, then the map. A
//  hunk the same as one before it is a copy of that one; any other is
//  compressed with `zlib` when that is smaller, and stored raw otherwise.
//  The last hunk is padded with zeros. Each hunk's CRC is of its data.
//
////////////////////////////////////////////////////////////////////////////////

void ChdImage::Write (
    std::span<const Byte>               data,
    const std::vector<ChdMetadata>    & metadata,
    uint32_t                            hunkBytes,
    uint32_t                            unitBytes,
    std::vector<Byte>                 & outFile)
{
    constexpr size_t  kOffFlags  = 4;
    constexpr size_t  kOffLength = 5;
    constexpr size_t  kLengthLen = 3;
    constexpr size_t  kOffNext   = 8;
    constexpr int     kLevel     = Deflate::kBest;



    size_t                                              hunkCount = (data.size() + hunkBytes - 1) / hunkBytes;
    std::vector<MapEntry>                               map (hunkCount);
    std::unordered_map<uint16_t, std::vector<size_t>>   seen;
    std::vector<Byte>                                   hunk (hunkBytes);
    std::vector<Byte>                                   packed;
    std::vector<Byte>                                   mapBytes;
    uint64_t                                            firstOffset = 0;
    Sha1Digest                                          overall;
    Sha1Digest::Digest                                  rawSha1     = Sha1Digest::Compute (data);
    std::vector<std::array<Byte, 4 + Sha1Digest::kDigestBytes>>  hashes;



    outFile.assign (kHeaderBytes, 0);

    std::copy (s_kSignature, s_kSignature + sizeof (s_kSignature) - 1, outFile.begin());
    PutBig (outFile, s_kOffHeaderSize, kHeaderBytes, sizeof (uint32_t));
    PutBig (outFile, s_kOffVersion, 5, sizeof (uint32_t));
    PutBig (outFile, s_kOffCodecs, kCodecZlib, sizeof (uint32_t));
    PutBig (outFile, s_kOffLogical, data.size(), sizeof (uint64_t));
    PutBig (outFile, s_kOffMeta, metadata.empty() ? 0 : kHeaderBytes, sizeof (uint64_t));
    PutBig (outFile, s_kOffHunkBytes, hunkBytes, sizeof (uint32_t));
    PutBig (outFile, s_kOffUnitBytes, unitBytes, sizeof (uint32_t));

    for (size_t i = 0; i < metadata.size(); i++)
    {
        size_t  at   = outFile.size();
        size_t  next = at + kMetaHeaderBytes + metadata[i].data.size();

        outFile.resize (next);
        PutBig (outFile, at, metadata[i].tag, sizeof (uint32_t));
        outFile[at + kOffFlags] = metadata[i].flags;
        PutBig (outFile, at + kOffLength, metadata[i].data.size(), kLengthLen);
        PutBig (outFile, at + kOffNext, (i + 1 < metadata.size()) ? next : 0, sizeof (uint64_t));
        std::copy (metadata[i].data.begin(), metadata[i].data.end(), outFile.begin() + (ptrdiff_t) (at + kMetaHeaderBytes));
    }

    firstOffset = outFile.size();

    for (size_t i = 0; i < hunkCount; i++)
    {
        size_t     start = i * hunkBytes;
        size_t     take  = std::min<size_t> (hunkBytes, data.size() - start);
        uint16_t   crc   = 0;
        MapEntry & entry = map[i];
        bool       found = false;

        std::fill (hunk.begin(), hunk.end(), (Byte) 0);
        std::copy_n (data.begin() + (ptrdiff_t) start, take, hunk.begin());

        crc = ComputeCrc16 (hunk);

        for (size_t earlier : seen[crc])
        {
            size_t  earlierStart = earlier * hunkBytes;
            size_t  earlierTake  = std::min<size_t> (hunkBytes, data.size() - earlierStart);

            if (!found && earlierTake == take && std::equal (hunk.begin(), hunk.begin() + (ptrdiff_t) take, data.begin() + (ptrdiff_t) earlierStart))
            {
                entry.type   = kTypeSelf;
                entry.offset = earlier;
                found        = true;
            }
        }

        if (found)
        {
            continue;
        }

        seen[crc].push_back (i);

        Deflate::Compress (hunk, packed, kLevel);

        entry.offset = outFile.size();
        entry.crc    = crc;

        if (packed.size() < hunkBytes)
        {
            entry.type   = 0;
            entry.length = (uint32_t) packed.size();
            outFile.insert (outFile.end(), packed.begin(), packed.end());
        }
        else
        {
            entry.type   = kTypeNone;
            entry.length = hunkBytes;
            outFile.insert (outFile.end(), hunk.begin(), hunk.end());
        }
    }

    WriteMap (map, firstOffset, mapBytes);

    PutBig (outFile, s_kOffMap, outFile.size(), sizeof (uint64_t));
    outFile.insert (outFile.end(), mapBytes.begin(), mapBytes.end());

    for (const ChdMetadata & entry : metadata)
    {
        std::array<Byte, 4 + Sha1Digest::kDigestBytes>  hash = {};
        Sha1Digest::Digest                               sha1 = Sha1Digest::Compute (entry.data);

        if ((entry.flags & kChecksumFlag) == 0)
        {
            continue;
        }

        for (size_t b = 0; b < sizeof (uint32_t); b++)
        {
            hash[b] = (Byte) (entry.tag >> ((sizeof (uint32_t) - 1 - b) * 8));
        }

        std::copy (sha1.begin(), sha1.end(), hash.begin() + sizeof (uint32_t));
        hashes.push_back (hash);
    }

    std::sort (hashes.begin(), hashes.end());

    overall.Append (rawSha1);

    for (const auto & hash : hashes)
    {
        overall.Append (hash);
    }

    {
        Sha1Digest::Digest  sha1 = overall.Finish();

        std::copy (rawSha1.begin(), rawSha1.end(), outFile.begin() + s_kOffRawSha1);
        std::copy (sha1.begin(), sha1.end(), outFile.begin() + s_kOffSha1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage::WriteMap
//
//  The types in a 4-bit code for each of the 16 types, sent as lengths of 4
//  repeated 16 times, so a type's code is the type's value; no runs. Then each
//  entry's fields, as ReadMapFields reads them.
//
////////////////////////////////////////////////////////////////////////////////

void ChdImage::WriteMap (const std::vector<MapEntry> & map, uint64_t firstOffset, std::vector<Byte> & outMap)
{
    constexpr int       kTreeFieldBits = 4;
    constexpr uint32_t  kEscape        = 1;
    constexpr uint32_t  kTypeBits      = 4;
    constexpr uint32_t  kTypeCodes     = 16;
    constexpr uint32_t  kMinRepeat     = 3;
    constexpr int       kCrcBits       = 16;
    constexpr size_t    kOffFirst      = 4;
    constexpr size_t    kFirstLen      = 6;
    constexpr size_t    kOffCrc        = 10;
    constexpr size_t    kOffLengthBits = 12;
    constexpr size_t    kOffSelfBits   = 13;



    ChdBitWriter  writer;
    uint32_t      maxLength  = 0;
    uint64_t      maxSelf    = 0;
    int           lengthBits = 0;
    int           selfBits   = 0;



    for (const MapEntry & entry : map)
    {
        if (entry.type == kTypeSelf)
        {
            maxSelf = std::max (maxSelf, entry.offset);
        }
        else if (entry.type < kCodecSlots)
        {
            maxLength = std::max (maxLength, entry.length);
        }
    }

    for ( ; (maxLength >> lengthBits) != 0; lengthBits++)
    {
    }

    for ( ; (maxSelf >> selfBits) != 0; selfBits++)
    {
    }

    writer.Write (kEscape, kTreeFieldBits);
    writer.Write (kTypeBits, kTreeFieldBits);
    writer.Write (kTypeCodes - kMinRepeat, kTreeFieldBits);

    for (const MapEntry & entry : map)
    {
        writer.Write (entry.type, kTypeBits);
    }

    for (const MapEntry & entry : map)
    {
        if (entry.type == kTypeSelf)
        {
            writer.Write ((uint32_t) entry.offset, selfBits);
        }
        else if (entry.type == kTypeNone)
        {
            writer.Write (entry.crc, kCrcBits);
        }
        else
        {
            writer.Write (entry.length, lengthBits);
            writer.Write (entry.crc, kCrcBits);
        }
    }

    outMap.assign (kMapHeaderBytes, 0);
    PutBig (outMap, 0, writer.GetBytes().size(), sizeof (uint32_t));
    PutBig (outMap, kOffFirst, firstOffset, kFirstLen);
    PutBig (outMap, kOffCrc, ComputeMapCrc (map), sizeof (uint16_t));
    outMap[kOffLengthBits] = (Byte) lengthBits;
    outMap[kOffSelfBits]   = (Byte) selfBits;

    outMap.insert (outMap.end(), writer.GetBytes().begin(), writer.GetBytes().end());
}
