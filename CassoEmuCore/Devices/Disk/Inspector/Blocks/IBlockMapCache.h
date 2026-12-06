#pragma once

#include "Pch.h"

struct BlockMap;
struct BlockMapSummary;





////////////////////////////////////////////////////////////////////////////////
//
//  IBlockMapCache
//
//  Volume maps saved by their volume's key blocks, so a volume opened again
//  isn't walked again. A change to the volume directory or the free space
//  changes the key blocks, and so the map is built again. A map's summary,
//  for a preview, is saved beside it.
//
////////////////////////////////////////////////////////////////////////////////

class IBlockMapCache
{
public:
    virtual ~IBlockMapCache () = default;

    virtual bool  FindMap  (const std::vector<Byte> & keyBlocks, BlockMap & outMap) = 0;
    virtual void  StoreMap (const std::vector<Byte> & keyBlocks, const BlockMap & map) = 0;

    virtual bool  FindSummary  (const std::vector<Byte> & keyBlocks, BlockMapSummary & outSummary) = 0;
    virtual void  StoreSummary (const std::vector<Byte> & keyBlocks, const BlockMapSummary & summary) = 0;
};
