#pragma once

#include "Pch.h"

#include "PartitionCard.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeCardHost
//
//  Drive 0 is fixed, and drive 2 is removable with a MicroDrive card in it.
//
////////////////////////////////////////////////////////////////////////////////

struct FakeCardHost : public IPhysicalCardHost
{
    std::vector<Byte>    card;
    MemoryBlockStore   * store = nullptr;
    int                  opens = 0;

    FakeCardHost()
    {
        card = PartitionCard::MakeCard();
        card.resize ((size_t) PartitionCard::kCardBlocks * PartitionCard::kBlock);
    }

    HRESULT ListDrives (std::vector<PhysicalDrive> & outDrives) override
    {
        outDrives = { MakeDrive (0, false), MakeDrive (2, true) };
        return S_OK;
    }

    HRESULT OpenDrive (int number, HWND, PhysicalDrive & outDrive, std::unique_ptr<IBlockStore> & outStore) override
    {
        auto  memory = std::make_unique<MemoryBlockStore> (card);

        opens++;
        store    = memory.get();
        outDrive = MakeDrive (number, true);
        outStore = std::move (memory);

        return S_OK;
    }

    HRESULT HasUnmountedPartition (int, bool & outHasUnmounted) override
    {
        outHasUnmounted = hasUnmounted;
        return S_OK;
    }

    HRESULT ListVolumes (int, std::vector<WindowsVolume> & outVolumes) override
    {
        outVolumes = volumes;
        return S_OK;
    }

    HRESULT FormatFirstPartition (int number, const WriteProgress &, bool & outDone) override
    {
        outDone = firstPartition;

        if (firstPartition)
        {
            formatted.push_back (number);
        }

        return S_OK;
    }

    bool              firstPartition = false;
    std::vector<int>  formatted;

    HRESULT InitializeDrive (int number, HWND, uint64_t, const WriteProgress & progress) override
    {
        initialized.push_back (number);

        if (onInitialize)
        {
            onInitialize (progress);
        }

        return S_OK;
    }

    std::function<void (const WriteProgress &)>  onInitialize;

    bool IsBrokerRunning() override { return brokerRunning; }

    bool  brokerRunning = false;

    HRESULT FindVolumeDrive (const std::wstring &, int & outNumber) override
    {
        outNumber = volumeDrive;
        return outNumber >= 0 ? S_OK : HRESULT_FROM_WIN32 (ERROR_NOT_FOUND);
    }

    int                         volumeDrive  = -1;
    bool                        hasUnmounted = true;
    std::vector<WindowsVolume>  volumes;
    std::vector<int>            initialized;

    static PhysicalDrive MakeDrive (int number, bool removable)
    {
        return PhysicalDrive { number, "Test Card", (uint64_t) PartitionCard::kCardBlocks * PartitionCard::kBlock, "USB", removable };
    }
};
