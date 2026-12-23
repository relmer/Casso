#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "Devices/Disk/BlockImage.h"
#include "Devices/Disk/CachingBlockStore.h"
#include "Devices/Disk/FilePath.h"
#include "Devices/Disk/MemoryBlockStore.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"
#include "Machines/Apple2/Common/IVolume.h"
#include "Machines/Apple2/Common/ProDosVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BlockCountRig
//
//  The blocks a large volume reads and writes on a storage card. The card is
//  a memory store with a count of each block read and written, under the
//  CachingBlockStore a card opened in Casso Explorer reads through. A volume
//  reads through a BlockImage over the cache, and a write's whole image goes
//  back through the cache, which sends only the blocks that differ, as
//  PartitionAccess::WriteBytes does for a card.
//
//  The counts are of the blocks the volume reads from the cache. The card
//  itself is read in the cache's chunks, and those counts are written to the
//  log.
//
////////////////////////////////////////////////////////////////////////////////

class BlockCountRig
{
public:

    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;
    using Logger = Microsoft::VisualStudio::CppUnitTestFramework::Logger;

    static constexpr size_t  kFileBytes  = 10 * 1024;
    static constexpr size_t  kBlockLimit = 64;

    //  A memory store with the blocks read from it and written to it.
    class CountingBlockStore : public IBlockStore
    {
    public:
        explicit CountingBlockStore (std::vector<Byte> bytes) : m_store (std::move (bytes)) {}

        uint32_t  GetBlockCount() const override { return m_store.GetBlockCount(); }

        HRESULT  ReadBlocks (uint32_t first, uint32_t count, std::span<Byte> outBytes) override
        {
            blocksRead += count;
            return m_store.ReadBlocks (first, count, outBytes);
        }

        HRESULT  WriteBlocks (uint32_t first, std::span<const Byte> bytes) override
        {
            blocksWritten += bytes.size() / kBlockBytes;
            return m_store.WriteBlocks (first, bytes);
        }

        HRESULT  Commit() override { return m_store.Commit(); }

        size_t  blocksRead    = 0;
        size_t  blocksWritten = 0;

    private:
        MemoryBlockStore  m_store;
    };

    //  A store with a count of the blocks a volume reads from the cache over
    //  the card.
    class VolumeReads : public IBlockStore
    {
    public:
        explicit VolumeReads (IBlockStore & inner) : m_inner (inner) {}

        uint32_t  GetBlockCount() const override { return m_inner.GetBlockCount(); }

        HRESULT  ReadBlocks (uint32_t first, uint32_t count, std::span<Byte> outBytes) override
        {
            blocksRead += count;
            return m_inner.ReadBlocks (first, count, outBytes);
        }

        HRESULT  WriteBlocks (uint32_t first, std::span<const Byte> bytes) override { return m_inner.WriteBlocks (first, bytes); }

        HRESULT  Commit() override { return m_inner.Commit(); }

        size_t  blocksRead = 0;

    private:
        IBlockStore  & m_inner;
    };

    static FilePayload MakeFile (size_t bytes, Byte seed)
    {
        FilePayload  payload;



        payload.type           = ProDosVolume::kTypeBinary;
        payload.loadAddress    = 0x2000;
        payload.hasLoadAddress = true;
        payload.bytes.resize (bytes);

        for (size_t i = 0; i < bytes; i++)
        {
            payload.bytes[i] = (Byte) (i * 31 + seed);
        }

        return payload;
    }


    //  The root listing and a 10 KB copy on the card's volume, with the
    //  blocks each reads and writes. `open` makes the volume over an image.
    template <typename Open>
    static void CountOnCard (std::vector<Byte> image, const char * label, const char * newFile, Open open)
    {
        CountingBlockStore  card  (std::move (image));
        CachingBlockStore   cache (card);
        VolumeReads         reads (cache);
        VolumeListing       listing;
        std::vector<Byte>   written;
        size_t              listed  = 0;
        size_t              cardIn  = 0;



        {
            BlockImage  blocks (reads);
            auto        volume = open (blocks);

            AssertSucceeded (volume->Enumerate (listing));

            listed = reads.blocksRead;
            cardIn = card.blocksRead;

            Assert::IsFalse (listing.entries.empty(), L"the root has files");

            AssertSucceeded (volume->Write (FilePath::Parse (newFile), MakeFile (kFileBytes, 7), written));
        }

        AssertSucceeded (cache.WriteBlocks (0, written));
        AssertSucceeded (cache.Commit());

        Logger::WriteMessage (std::format ("{}: the root listing read {} blocks from the cache and {} from the card; the copy wrote {} blocks to the card\n",
                                           label, listed, cardIn, card.blocksWritten).c_str());

        Assert::IsTrue (listed < kBlockLimit,              L"listing the root reads fewer than 64 blocks");
        Assert::IsTrue (card.blocksWritten < kBlockLimit, L"copying a 10 KB file writes fewer than 64 blocks");
        Assert::IsTrue (card.blocksWritten > 0,           L"the copy is on the card");
    }


    //  A card in a reader, its blocks counted as the card is read and
    //  written: drive 2, removable.
    struct CardHost : public IPhysicalCardHost
    {
        explicit CardHost (std::vector<Byte> card) : store (std::move (card)) {}

        //  The card's store, for each open by PhysicalCards.
        class Lent : public IBlockStore
        {
        public:
            explicit Lent (IBlockStore & inner) : m_inner (inner) {}

            uint32_t  GetBlockCount () const override { return m_inner.GetBlockCount(); }
            HRESULT   ReadBlocks    (uint32_t first, uint32_t count, std::span<Byte> outBytes) override { return m_inner.ReadBlocks (first, count, outBytes); }
            HRESULT   WriteBlocks   (uint32_t first, std::span<const Byte> bytes) override               { return m_inner.WriteBlocks (first, bytes); }

            HRESULT   Commit() override { return m_inner.Commit(); }

        private:
            IBlockStore  & m_inner;
        };

        HRESULT ListDrives (std::vector<PhysicalDrive> & outDrives) override
        {
            outDrives = { MakeDrive() };
            return S_OK;
        }

        HRESULT OpenDrive (int, HWND, PhysicalDrive & outDrive, std::unique_ptr<IBlockStore> & outStore) override
        {
            outDrive = MakeDrive();
            outStore = std::make_unique<Lent> (store);
            return S_OK;
        }

        HRESULT HasUnmountedPartition (int, bool & outHasUnmounted) override                  { outHasUnmounted = true; return S_OK; }
        HRESULT ListVolumes           (int, std::vector<WindowsVolume> & outVolumes) override { outVolumes.clear(); return S_OK; }
        HRESULT FindVolumeDrive       (const std::wstring &, int &) override                  { return HRESULT_FROM_WIN32 (ERROR_NOT_FOUND); }
        HRESULT InitializeDrive       (int, HWND, uint64_t, const WriteProgress &) override    { return E_NOTIMPL; }
        HRESULT FormatFirstPartition  (int, const WriteProgress &, bool & outDone) override    { outDone = false; return S_OK; }
        bool    IsBrokerRunning       () override                                             { return true; }

        PhysicalDrive MakeDrive() const
        {
            return PhysicalDrive { 2, "Test Card", (uint64_t) store.GetBlockCount() * IBlockStore::kBlockBytes, "USB", true };
        }

        CountingBlockStore  store;
    };
};
