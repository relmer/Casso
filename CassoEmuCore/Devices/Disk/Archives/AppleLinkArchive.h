#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  AppleLinkEntry
//
//  One record of an AppleLink Conversion Utility archive: its ProDOS
//  attributes, its path, and its expanded forks. A folder is a record with
//  storage type $0D and no data.
//
////////////////////////////////////////////////////////////////////////////////

struct AppleLinkEntry
{
    static constexpr Word  kStorageDirectory = 0x0D;

    Word               access          = 0xE3;
    Word               fileType        = 0;
    uint32_t           auxType         = 0;
    Word               storageType     = 1;
    Word               modDate         = 0;
    Word               modTime         = 0;
    Word               createDate      = 0;
    Word               createTime      = 0;
    bool               hasResourceFork = false;
    std::string        name;
    std::vector<Byte>  data;
    std::vector<Byte>  resourceFork;
};





////////////////////////////////////////////////////////////////////////////////
//
//  AppleLinkArchive
//
//  Reads AppleLink Conversion Utility archives (`.acu`, LBR/$8001): a
//  20-byte header with the record count and the signature "fZink", then each
//  record's header, file name, resource fork and data fork, with no padding.
//  A fork is stored or squeezed. Damage to a record is listed by its name
//  rather than failing the archive, so the other files can be read.
//
////////////////////////////////////////////////////////////////////////////////

class AppleLinkArchive
{
public:
    static constexpr size_t  kFileHeaderSize   = 20;
    static constexpr size_t  kRecordHeaderSize = 0x36;
    static constexpr size_t  kOffSignature     = 4;
    static constexpr Byte    kMethodStored     = 0x00;
    static constexpr Byte    kMethodSqueeze    = 0x03;

    static bool     IsAppleLink (std::span<const Byte> bytes);
    static HRESULT  Parse       (std::span<const Byte> bytes, std::vector<AppleLinkEntry> & outEntries, std::vector<std::string> & outDamage, std::string & outError);

private:
    static Word      ReadWord   (std::span<const Byte> bytes, size_t offset);
    static uint32_t  ReadLong   (std::span<const Byte> bytes, size_t offset);
    static HRESULT   ExpandFork (std::span<const Byte> stored, Byte method, size_t length, Word crc, std::vector<Byte> & outBytes, std::string & outError);

    static constexpr size_t  kOffRsrcMethod   = 0x00;
    static constexpr size_t  kOffDataMethod   = 0x01;
    static constexpr size_t  kOffRsrcCrc      = 0x02;
    static constexpr size_t  kOffDataCrc      = 0x04;
    static constexpr size_t  kOffRsrcStored   = 0x0E;
    static constexpr size_t  kOffDataStored   = 0x12;
    static constexpr size_t  kOffAccess       = 0x16;
    static constexpr size_t  kOffFileType     = 0x18;
    static constexpr size_t  kOffAuxType      = 0x1A;
    static constexpr size_t  kOffStorage      = 0x20;
    static constexpr size_t  kOffRsrcLength   = 0x22;
    static constexpr size_t  kOffDataLength   = 0x26;
    static constexpr size_t  kOffCreateDate   = 0x2A;
    static constexpr size_t  kOffCreateTime   = 0x2C;
    static constexpr size_t  kOffModDate      = 0x2E;
    static constexpr size_t  kOffModTime      = 0x30;
    static constexpr size_t  kOffNameLength   = 0x32;
    static constexpr size_t  kOffHeaderCrc    = 0x34;
    static constexpr size_t  kMaxCheckedCrc   = 256;
};
