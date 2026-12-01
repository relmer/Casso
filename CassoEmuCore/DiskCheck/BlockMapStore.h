#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockMap.h"
#include "Devices/Disk/Inspector/Blocks/IBlockMapCache.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockMapStore
//
//  Volume maps as binary files in a cache folder, each file's name the
//  SHA-256 of its volume's key blocks. Safe to call from any thread.
//
////////////////////////////////////////////////////////////////////////////////

class BlockMapStore : public IBlockMapCache
{
public:
    explicit BlockMapStore (std::filesystem::path folder);

    //  The folder under the user's local application data.
    static std::filesystem::path  GetDefaultFolder ();

    bool  FindMap  (const std::vector<Byte> & keyBlocks, BlockMap & outMap) override;
    void  StoreMap (const std::vector<Byte> & keyBlocks, const BlockMap & map) override;

    bool  FindSummary  (const std::vector<Byte> & keyBlocks, BlockMapSummary & outSummary) override;
    void  StoreSummary (const std::vector<Byte> & keyBlocks, const BlockMapSummary & summary) override;

    static void  Encode (const BlockMap & map, std::vector<Byte> & outBytes);
    static bool  Decode (const std::vector<Byte> & bytes, BlockMap & outMap);

    static void  EncodeSummary (const BlockMapSummary & summary, std::vector<Byte> & outBytes);
    static bool  DecodeSummary (const std::vector<Byte> & bytes, BlockMapSummary & outSummary);

private:
    static constexpr uint32_t  s_kMagic   = 0x314D4243;   // 'CBM1'
    static constexpr uint32_t  s_kVersion = 1;
    static constexpr uint32_t  s_kSummary = 0x31534243;   // 'CBS1'

    static void  ReadWholeFile  (const std::filesystem::path & path, std::vector<Byte> & outBytes);
    void         WriteWholeFile (const std::filesystem::path & path, const std::vector<Byte> & bytes);

    //  Bytes read from the start of a file, with `isGood` false once a read
    //  runs past its end.
    struct Reader
    {
        const std::vector<Byte> &  bytes;
        size_t                     at     = 0;
        bool                       isGood = true;
    };

    static void          PutLong  (std::vector<Byte> & ioBytes, uint32_t value);
    static void          PutText  (std::vector<Byte> & ioBytes, const std::wstring & text);
    static void          PutLongs (std::vector<Byte> & ioBytes, const std::vector<uint32_t> & values);
    static uint32_t      GetLong  (Reader & reader);
    static std::wstring  GetText  (Reader & reader);
    static void          GetLongs (Reader & reader, std::vector<uint32_t> & outValues);
    static size_t        GetCount (Reader & reader);

    std::filesystem::path  GetCachePath (const std::vector<Byte> & keyBlocks, LPCWSTR extension = L".bin") const;

    std::filesystem::path  m_folder;
    std::mutex             m_lock;
};
