#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendUsedBlocks
//
//  Which blocks of a 3.5-inch disk have to be read: those its free map marks
//  in use, and those the map has no bits for, such as an HFS volume's boot
//  blocks. Only ProDOS and HFS volumes the size of their disk have an answer.
//  The free map can be wrong, so the image is checked again once those blocks
//  are read, and any doubt means the whole disk has to be. An image here is
//  the disk's size, with zeros for each block not read.
//
////////////////////////////////////////////////////////////////////////////////

class FullSendUsedBlocks
{
public:
    //  The free map's blocks, from the disk's first blocks. False for a disk
    //  that has to be read whole.
    static bool  TryFindMap (const std::vector<Byte> & image, uint32_t & outFirst, uint32_t & outCount);

    //  A flag for each block, set for one to read, from an image with the free
    //  map's blocks. False for a disk that has to be read whole.
    static bool  TryFindUsed (const std::vector<Byte> & image, std::vector<bool> & outUsed);

    //  Why the blocks not read may have data, as the end of a sentence, from
    //  an image with every block of `used`. Empty when no file uses them.
    static std::string  FindDoubt (const std::vector<Byte> & image, const std::vector<bool> & used);

private:
    static constexpr uint32_t  kBlockBytes  = 512;
    static constexpr uint32_t  kBitsPerByte = 8;
    static constexpr uint32_t  kMapBits     = kBlockBytes * kBitsPerByte;

    static bool  TryFindUsedProDos (const std::vector<Byte> & image, uint32_t mapFirst, uint32_t mapCount, std::vector<bool> & outUsed);
    static bool  TryFindUsedHfs    (const std::vector<Byte> & image, uint32_t mapFirst, std::vector<bool> & outUsed);
    static bool  IsBitSet          (const std::vector<Byte> & image, uint32_t mapFirst, uint32_t bit);
};
