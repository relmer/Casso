#pragma once

#include "Pch.h"

class ChdBitReader;





////////////////////////////////////////////////////////////////////////////////
//
//  ChdMetadata
//
//  One metadata entry of a CHD file: its four-character tag, its flags and
//  its data. A hard disk's geometry is the `GDDD` entry, text such as
//  "CYLS:612,HEADS:4,SECS:32,BPS:256" ending in a zero byte.
//
////////////////////////////////////////////////////////////////////////////////

struct ChdMetadata
{
    uint32_t           tag   = 0;
    Byte               flags = 0;
    std::vector<Byte>  data;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChdGeometry
//
////////////////////////////////////////////////////////////////////////////////

struct ChdGeometry
{
    uint32_t  cylinders   = 0;
    uint32_t  heads       = 0;
    uint32_t  sectors     = 0;
    uint32_t  sectorBytes = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ChdImage
//
//  MAME's CHD file, read whole in memory from versions 3 to 5 and written
//  as version 5, from the format as MAME's chd.cpp and chdcodec.cpp
//  implement it. The data is cut
//  into hunks, each stored raw or compressed with one of up to four codecs
//  in the header, or as a copy of another hunk; a map has each hunk's
//  form, length, place and CRC-16, raw or compressed with Huffman codes and
//  run lengths. Metadata entries follow a chain of offsets.
//
//  Read decodes the `zlib`, `zstd`, `lzma`, `huff` and `flac` codecs. It
//  declines a file of another version, a CD-ROM or LaserDisc codec, or with
//  a parent. A file of version 3 or 4 has a map of 16-byte entries, hunks
//  stored raw or with `zlib`, and a CRC-32 for each hunk.
//
//  Write compresses each hunk with `zlib` when that makes it smaller, stores
//  each repeated hunk as a copy of the first, and writes the data's SHA-1
//  and the overall SHA-1 over it and the metadata, so MAME's chdman verifies
//  the file.
//
////////////////////////////////////////////////////////////////////////////////

class ChdImage
{
public:
    static constexpr size_t    kHeaderBytes      = 124;
    static constexpr uint32_t  kDefaultHunkBytes = 4096;
    static constexpr uint32_t  kCodecNone        = 0;
    static constexpr uint32_t  kCodecZlib        = 0x7A6C6962;
    static constexpr uint32_t  kCodecLzma        = 0x6C7A6D61;
    static constexpr uint32_t  kCodecHuff        = 0x68756666;
    static constexpr uint32_t  kCodecFlac        = 0x666C6163;
    static constexpr uint32_t  kCodecZstd        = 0x7A737464;
    static constexpr uint32_t  kCodecCdZlib      = 0x63647A6C;
    static constexpr uint32_t  kCodecCdZstd      = 0x63647A73;
    static constexpr uint32_t  kCodecCdLzma      = 0x63646C7A;
    static constexpr uint32_t  kCodecCdFlac      = 0x6364666C;
    static constexpr uint32_t  kCodecAvHuff      = 0x61766875;
    static constexpr uint32_t  kMinVersion       = 3;
    static constexpr uint32_t  kVersion          = 5;
    static constexpr uint64_t  kMaxLogicalBytes  = 1ull << 32;
    static constexpr uint32_t  kHardDiskTag      = 0x47444444;
    static constexpr Byte      kChecksumFlag     = 0x01;

    //  Whether the bytes start with a CHD file's signature.
    static bool     IsChd (std::span<const Byte> file);

    //  The logical size in a header, from a file's first bytes.
    static uint64_t  GetLogicalBytes (std::span<const Byte> head);

    //  The logical data, cut to the header's size, and the metadata. A
    //  failure has a sentence for the user in `outError`.
    static HRESULT  Read  (std::span<const Byte>         file,
                           std::vector<Byte>           & outData,
                           std::vector<ChdMetadata>    & outMetadata,
                           std::string                 & outError);

    //  The header's logical size, hunk size and unit size, and the metadata,
    //  read without decoding a hunk.
    static HRESULT  ReadLayout (std::span<const Byte>         file,
                                uint64_t                    & outLogicalBytes,
                                uint32_t                    & outHunkBytes,
                                uint32_t                    & outUnitBytes,
                                std::vector<ChdMetadata>    & outMetadata,
                                std::string                 & outError);

    static void     Write (std::span<const Byte>               data,
                           const std::vector<ChdMetadata>    & metadata,
                           uint32_t                            hunkBytes,
                           uint32_t                            unitBytes,
                           std::vector<Byte>                 & outFile);

    //  One hunk compressed by a codec, into `out`, which is the hunk's size.
    static HRESULT  DecodeHunk (uint32_t codec, std::span<const Byte> in, std::span<Byte> out);

    static bool         TryGetGeometry (const std::vector<ChdMetadata> & metadata, ChdGeometry & outGeometry);
    static ChdMetadata  MakeGeometry   (const ChdGeometry & geometry);

    //  CRC-16 with polynomial $1021 from $FFFF, as each hunk and the map
    //  have.
    static uint16_t  ComputeCrc16 (std::span<const Byte> bytes);

private:
    static constexpr size_t    kMapEntryBytes    = 12;
    static constexpr size_t    kMapHeaderBytes   = 16;
    static constexpr size_t    kMetaHeaderBytes  = 16;
    static constexpr size_t    kCodecSlots       = 4;
    static constexpr Byte      kTypeNone         = 4;
    static constexpr Byte      kTypeSelf         = 5;
    static constexpr Byte      kTypeParent       = 6;
    static constexpr Byte      kTypeRleSmall     = 7;
    static constexpr Byte      kTypeRleLarge     = 8;
    static constexpr Byte      kTypeSelf0        = 9;
    static constexpr Byte      kTypeSelf1        = 10;
    static constexpr Byte      kTypeParentSelf   = 11;
    static constexpr Byte      kTypeParent0      = 12;
    static constexpr Byte      kTypeParent1      = 13;
    static constexpr Byte      kTypeMini         = 14;

    struct Header
    {
        uint32_t                             version      = 0;
        std::array<uint32_t, kCodecSlots>    codecs       = {};
        uint64_t                             logicalBytes = 0;
        uint64_t                             mapOffset    = 0;
        uint64_t                             metaOffset   = 0;
        uint32_t                             hunkBytes    = 0;
        uint32_t                             unitBytes    = 0;
        uint64_t                             hunkCount    = 0;
        bool                                 hasParent    = false;
        bool                                 isLegacy     = false;
    };

    struct MapEntry
    {
        Byte      type   = 0;
        uint32_t  length = 0;
        uint64_t  offset = 0;
        uint16_t  crc    = 0;
        uint32_t  crc32  = 0;
        bool      hasCrc = true;
    };

    static HRESULT      ParseHeader       (std::span<const Byte> file, Header & outHeader, std::string & outError);
    static HRESULT      ParseLegacyHeader (std::span<const Byte> file, Header & ioHeader, std::string & outError);
    static HRESULT      CheckCodec        (uint32_t codec, std::string & outError);
    static void         ResolveUnitBytes  (Header & ioHeader, const std::vector<ChdMetadata> & metadata);
    static HRESULT      ReadLegacyMap     (std::span<const Byte> file, const Header & header, std::vector<MapEntry> & outMap);
    static HRESULT      ReadMetadata      (std::span<const Byte> file, const Header & header, std::vector<ChdMetadata> & outMetadata);
    static HRESULT      ReadRawMap        (std::span<const Byte> file, const Header & header, std::vector<MapEntry> & outMap);
    static HRESULT      ReadCompressedMap (std::span<const Byte> file, const Header & header, std::vector<MapEntry> & outMap);
    static HRESULT      ReadMapTypes      (ChdBitReader & reader, std::vector<MapEntry> & ioMap);
    static void         ReadMapFields     (ChdBitReader & reader, const Header & header, int lengthBits, int selfBits, int parentBits, uint64_t firstOffset, std::vector<MapEntry> & ioMap);
    static uint16_t     ComputeMapCrc     (const std::vector<MapEntry> & map);
    static HRESULT      ReadHunks         (std::span<const Byte> file, const Header & header, const std::vector<MapEntry> & map, std::vector<Byte> & outData);
    static HRESULT      ReadHunk          (std::span<const Byte> file, const Header & header, const MapEntry & entry, std::span<Byte> out);
    static bool         IsKnownCodec      (uint32_t codec);
    static std::string  GetCodecName      (uint32_t codec);

    static void      PutBig             (std::vector<Byte> & bytes, size_t at, uint64_t value, size_t count);
    static uint64_t  GetBig             (std::span<const Byte> bytes, size_t at, size_t count);
    static void      WriteMap           (const std::vector<MapEntry> & map, uint64_t firstOffset, std::vector<Byte> & outMap);
};
