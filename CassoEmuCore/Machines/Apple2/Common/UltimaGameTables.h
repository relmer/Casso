#pragma once

#include "Pch.h"

#include "Machines/Apple2/Common/IUltimaGameTables.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaGameTables
//
//  The fields of each game whose places are confirmed in the game. A game
//  that isn't in the tables has no fields, so its characters can't be edited.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaGameTables : public IUltimaGameTables
{
public:
    UltimaGameTables();

    std::span<const UltimaField>  GetFields (UltimaSavedGame::Game game) const override;

private:
    //  How a game stores its counts, and the most of each.
    struct Counts
    {
        UltimaField::Encoding  encoding = UltimaField::Encoding::Bcd1;
        int64_t                most     = 99;
        size_t                 bytes    = 1;
    };

    static UltimaField  MakeField    (UltimaField::Id id, int index, const wchar_t * label, size_t offset, UltimaField::Encoding encoding, int64_t least, int64_t most);
    static void         AddItems     (UltimaField::Id id, std::span<const wchar_t * const> names, size_t equippedAt, std::vector<UltimaField> & ioFields, const Counts & counts = {});
    static void         AddPlace     (size_t mapAt, size_t columnAt, size_t rowAt, size_t transportAt, std::vector<UltimaField> & ioFields);
    static void         AddFlags     (UltimaField::Id id, std::span<const wchar_t * const> names, size_t offset, int firstBit, std::vector<UltimaField> & ioFields);

    static void  AddCounts              (UltimaField::Id id, std::span<const wchar_t * const> names, size_t offset, std::vector<UltimaField> & ioFields, const Counts & counts = {});
    void         BuildUltima1981        ();
    void         BuildUltima1           ();
    void         BuildUltima2           ();
    void         BuildUltima3           ();
    void         BuildUltima4           ();
    void         AddUltima4Quest        ();
    void         BuildUltima5           ();
    void         AddUltima5Armaments    ();
    void         AddUltima5SpecialItems ();

    std::vector<UltimaField>  m_ultima1981;
    std::vector<UltimaField>  m_ultima1;
    std::vector<UltimaField>  m_ultima2;
    std::vector<UltimaField>  m_ultima3;
    std::vector<UltimaField>  m_ultima4;
    std::vector<UltimaField>  m_ultima5;
};
