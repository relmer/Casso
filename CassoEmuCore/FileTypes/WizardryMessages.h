#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryMessages
//
//  The numbered text of Wizardry IV: ASCII.KRN has the messages, and
//  ASCII.HUFF the Huffman tree, in WizardryText's format.
//
//  The first word of ASCII.KRN is the block of its index, and the second is
//  the index's size in bytes. The index is a word for each block of the file,
//  the number of the block's first message, in rising order.
//
//  A block has its messages from the start, after the two words in the first
//  block, and a table of their sizes from its last byte down. The last byte
//  is a count of runs of consecutive numbers. Each run is its count of
//  messages, then the size of each message in bytes. Between two runs is the
//  step from the last number of one to the first number of the next, in one
//  byte, or in two with the high bit of the first set.
//
//  The file is on several sides of the game. Side A has the index, the tree,
//  and every monster, item, and spell name. A block on another side is zeros here,
//  so it has no messages.
//
//  Characters 9, 10, and 11 are pictures in the game's font, for " OF ",
//  "POTION", and "SCROLL". The words replace them in the text of an item.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryMessages
{
public:
    static constexpr int     kMonsters     = 120;
    static constexpr int     kItems        = 120;

    //  A monster has four messages, and the third and fourth are its name in
    //  the singular and the plural, after two for it before it is identified.
    //  An item has two, and the second is its name once identified.
    static constexpr int     kFirstMonster = 13002;
    static constexpr int     kMonsterStep  = 4;
    static constexpr int     kFirstItem    = 14001;
    static constexpr int     kItemStep     = 2;

    //  The spells are numbered from 1, in Wizardry I's order. A mark before the
    //  name of the first spell of each spell level isn't part of the name.
    static constexpr int     kSpells       = 50;
    static constexpr int     kNoSpell      = 5000;
    static constexpr char    kLevelMark    = '*';

    //  The two files' bytes, or the sectors of the disk they are on, in DOS
    //  order.
    HRESULT  Open     (std::span<const Byte> strings, std::span<const Byte> tree);
    HRESULT  OpenDisk (std::span<const Byte> sectors);
    bool     IsOpen   () const { return !m_index.empty(); }

    //  A message's characters, as stored.
    HRESULT  Read     (int number, std::string & outText) const;

    //  False when the file has no printable name for the number.
    bool     TryGetMonsterName (int monster, bool isOne, std::string & outName) const;
    bool     TryGetItemName    (int item, std::wstring & outName) const;
    bool     TryGetSpellName   (int spell, std::wstring & outName) const;

private:
    static constexpr size_t  kBlockBytes   = 512;
    static constexpr size_t  kHeaderBytes  = 4;
    static constexpr int     kLongStep     = 0x80;

    static int   ReadCount   (std::span<const Byte> bytes, size_t at);
    static bool  TryFindText (std::span<const Byte> block, size_t textAt, int first, int number, std::span<const Byte> & outCoded);
    static bool  IsPrintable (const std::string & text);

    std::vector<Byte>  m_strings;
    std::vector<Byte>  m_tree;
    std::vector<int>   m_index;
};
