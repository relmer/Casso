#pragma once

#include "Pch.h"

#include "Devices/Disk/Inspector/DiskComparison.h"

class BlockInspectorModel;
struct BlockField;





//  A capsule beside the block's number: Free or Used, the block's role, or a
//  file the block is in. A damaged role's capsule is drawn red.
struct BlockCapsule
{
    std::wstring  text;
    bool          isBad = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  BlockHeaderText
//
//  The text of block mode's block header and hex view: the capsules, the
//  field line, a byte's tip, and the block as text for Copy block.
//
////////////////////////////////////////////////////////////////////////////////

class BlockHeaderText
{
public:
    //  Free or Used, then the block's role for a block in use, then each
    //  file the block is in.
    static vector<BlockCapsule>  BuildCapsules (const BlockInspectorModel & model, uint32_t block);

    //  The block's Disk Copy tag bytes, and whether the block differs from
    //  the other image.
    static std::wstring          BuildFieldLine (const BlockInspectorModel & model, uint32_t block);

    //  A byte's offset, then its field and the field's value, then what its
    //  BlockHexSource mark indicates. `outNoteLine` is the line of the
    //  mark's note, or -1.
    static std::wstring  BuildByteTip   (uint64_t offset, uint8_t mark, const BlockField * field, const std::wstring & otherName, int & outNoteLine);

    //  `bytesPerRow` bytes a line: the offset, the bytes in hex, and their
    //  text.
    static std::wstring  BuildBlockText (std::span<const Byte> bytes, size_t bytesPerRow);

    //  The two images' labels: each file name, followed by the nearest
    //  folder where the paths differ when the file names match. The paths
    //  are UTF-8. From a model, "A" and "B" when it isn't comparing.
    static SideNames  GetSideNames (const std::string & pathA, const std::string & pathB);
    static SideNames  GetSideNames (const BlockInspectorModel & model);

    //  The other image's label. Empty when the model isn't comparing.
    static std::wstring  GetOtherName   (const BlockInspectorModel & model);

    //  The header line's title: "Block 313", or while comparing with the
    //  other image's block at another number, "Block 313 in before.po, 407
    //  in after.po".
    static std::wstring  BuildTitle (uint32_t blockA, uint32_t blockB, bool isComparing, const SideNames & names);
};
