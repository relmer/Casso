#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/Blocks/BlockFieldList.h"
#include "Ui/Debugger/Panes/LogBlock.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LogBlockFields
//
//  The fields of a block or a sector in a log, for the boxes of a hex view.
//  A box is one thing on the disk, such as a directory's header or one of its
//  entries, and each field in it has a line for a tip.
//
////////////////////////////////////////////////////////////////////////////////

class LogBlockFields
{
public:
    struct Box
    {
        uint32_t      offset = 0;
        uint32_t      end    = 0;
        std::wstring  label;
        size_t        color  = 0;     // an index of the flame graph's colors
    };

    //  The most boxes a block can have: a directory's two pointers and its
    //  entries.
    static constexpr size_t  kMaxBoxes = 15;
    static constexpr size_t  kNoBox    = SIZE_MAX;

    LogBlockFields (const LogBlock & block, std::span<const Byte> bytes);

    const std::vector<Box>  & GetBoxes () const { return m_boxes; }

    //  The box a byte is in, or kNoBox.
    size_t                    FindBox  (uint32_t at) const;

    //  The place, and the field and its value: "Block 2\nEntry 2 NET: file
    //  type: $06".
    std::wstring              GetTip   (uint32_t at) const;

private:
    static constexpr size_t  kData  = 2;
    static constexpr size_t  kEntry = 0;
    static constexpr size_t  kLink  = 4;
    static constexpr size_t  kHead  = 7;

    void         ReadFields   (const LogBlock & block, std::span<const Byte> bytes);
    void         AddBoxes     (const LogBlock & block);
    void         AddFileNames ();
    static Box   MakeBox      (const LogBlock & block, const BlockField & field);

    uint32_t                 m_shift = 0;     // where the bytes are in the block the fields are of
    uint32_t                 m_size  = 0;
    std::wstring             m_place;
    std::vector<BlockField>  m_fields;
    std::vector<Box>         m_boxes;
};
