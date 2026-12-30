#pragma once

#include "Pch.h"

#include "Ui/Debugger/Panes/ProDosFileMap.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SectorFileMap
//
//  The file each sector of a 5.25-inch disk is in, from the sectors a
//  program read and wrote. A DOS 3.3 catalog has its files' track and sector
//  lists, and each list the sectors of its file. On a ProDOS disk two sectors
//  are a block of a ProDosFileMap.
//
////////////////////////////////////////////////////////////////////////////////

class SectorFileMap
{
public:
    static constexpr size_t  kSectorBytes = 256;

    void         Clear   ();

    //  A sector by its number in its address field, its bytes, and the log's
    //  row that has them. Returns the row with the other half of its ProDOS
    //  block, once the block is whole.
    std::optional<size_t>  Add (int track, int sector, std::span<const Byte> bytes, size_t row = 0);

    //  "HELLO", "HELLO track and sector list", "Catalog", "/WORK/NET", or
    //  empty.
    std::string  GetName (int track, int sector) const;

    //  What a sector is, without its place, or none if that isn't known.
    std::optional<LogBlock>  GetBlock (int track, int sector) const;

private:
    enum class Kind { Data, List, Catalog, Vtoc };

    struct Role
    {
        Kind         kind = Kind::Data;
        std::string  name;
    };

    using Place = std::pair<int, int>;     // a track, and a DOS 3.3 sector

    struct Half
    {
        uint32_t  block = 0;
        int       half  = 0;
    };

    //  The bytes of half a block, and the log's row with them.
    struct HalfBytes
    {
        std::vector<Byte>  bytes;
        size_t             row = 0;
    };

    static int   GetDosSector (int physical);
    static Half  GetHalf      (int track, int physical);
    static bool  IsVtoc       (Place place, std::span<const Byte> bytes);
    static bool  IsPlace      (Byte track, Byte sector);

    void  AddDos      (Place place, std::span<const Byte> bytes);
    void  AddCatalog  (std::span<const Byte> bytes);
    void  AddList     (const std::string & name, std::span<const Byte> bytes);

    std::optional<size_t>  AddHalf (const Half & half, std::span<const Byte> bytes, size_t row);

    std::map<Place, Role>                                m_roles;
    ProDosFileMap                                        m_blocks;
    std::map<uint32_t, std::array<HalfBytes, 2>>         m_halves;     // the bytes of the blocks not whole yet
};
