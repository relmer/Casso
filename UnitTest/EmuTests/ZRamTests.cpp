#include "Pch.h"

#include "Core/ICoprocessor.h"
#include "Machines/Apple2/Apple2c/ZRam.h"
#include "Machines/Apple2/Common/Z80Card.h"
#include "TestMachine.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ZRamTests
//
//  The Applied Engineering boards in a //c.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ZRamTests)
{
public:

    TEST_METHOD (ControlPageSwitchesProcessors)
    {
        for (ZRam::Model model : { ZRam::Model::kUltra3, ZRam::Model::kZRam2 })
        {
            TestMachine  machine ("Apple2c", WithZRam (model));



            Load (machine, kMain, { 0x8D, 0x00, 0xC7,       // STA $C700
                                    0xE6, 0x02 });          // INC $02
            Load (machine, kZ80,  { 0x3E, 0x5A,             // LD A,5AH
                                    0x32, 0x00, 0x20,       // LD (2000H),A
                                    0x32, 0x00, 0xE7 });    // LD (E700H),A
            machine.GetCpu()->SetPC (kMain);

            Step (machine, 1);
            Assert::IsTrue   (machine.GetRefs().coprocessor->IsActive());

            Step (machine, 3);
            Assert::IsFalse  (machine.GetRefs().coprocessor->IsActive());
            Assert::AreEqual (0x5A,      (int) machine.GetMemoryBus().ReadByte (0x3000));
            Assert::AreEqual (kMain + 3, (int) machine.GetCpu()->GetPC());
        }
    }





    //  The board only watches writes, so the mouse firmware at $C700 reads the
    //  same as on a //c without it.
    TEST_METHOD (FirmwareReadsAreTheSame)
    {
        TestMachine  machine ("Apple2c", WithZRam (ZRam::Model::kUltra3));
        TestMachine  plain   ("Apple2c");



        for (int address = 0xC100; address < 0xCFFF; address++)
        {
            Assert::AreEqual ((int) plain.GetMemoryBus().ReadByte ((Word) address), (int) machine.GetMemoryBus().ReadByte ((Word) address));
        }

        Assert::IsFalse (machine.GetRefs().coprocessor->IsActive());
    }





    TEST_METHOD (OtherPagesDoNotSwitch)
    {
        TestMachine  machine ("Apple2c", WithZRam (ZRam::Model::kZRam2));



        for (int address = 0xC100; address < 0xD000; address++)
        {
            if ((address >> 8) != 0xC7)
            {
                machine.GetMemoryBus().WriteByte ((Word) address, 0);
                Assert::IsFalse (machine.GetRefs().coprocessor->IsActive());
            }
        }
    }





    TEST_METHOD (ModelsWithNoZ80HaveNoCoprocessor)
    {
        for (int model : { 0, 1, 2, 5, -1 })
        {
            TestMachine  machine ("Apple2c", [model] (MachineConfig & config) { config.zramModel = model; });



            Assert::IsNull (machine.GetRefs().coprocessor);
        }
    }





    //  Only a //c has the sockets the board plugs into.
    TEST_METHOD (OtherMachinesIgnoreTheBoard)
    {
        for (const char * machineId : { "Apple2e", "Apple2cPlus" })
        {
            TestMachine  machine (machineId, WithZRam (ZRam::Model::kUltra3));



            Assert::IsNull (machine.GetZRam());
            Assert::IsNull (machine.GetRefs().coprocessor);
        }
    }





    TEST_METHOD (SizesAreTheOnesSold)
    {
        Assert::AreEqual (512, ZRam::GetNearestSizeKB (ZRam::Model::kUltra1, 960));
        Assert::AreEqual (960, ZRam::GetNearestSizeKB (ZRam::Model::kUltra2, 1024));
        Assert::AreEqual (768, ZRam::GetNearestSizeKB (ZRam::Model::kUltra3, 800));
        Assert::AreEqual (256, ZRam::GetNearestSizeKB (ZRam::Model::kZRam2,  0));
    }





    TEST_METHOD (TheBoardHasASizeItsModelWasSoldIn)
    {
        TestMachine  machine ("Apple2c", [] (MachineConfig & config) { config.zramModel = (int) ZRam::Model::kUltra1; config.zramKB = 960; });



        Assert::IsNotNull (machine.GetZRam());
        Assert::AreEqual  (512, machine.GetZRam()->GetMemoryKB());
        Assert::IsTrue    (machine.GetZRam()->GetModel() == ZRam::Model::kUltra1);
    }

private:

    static constexpr Word  kMain = 0x0300;
    static constexpr Word  kZ80  = 0x1000;

    static std::function<void (MachineConfig &)> WithZRam (ZRam::Model model)
    {
        return [model] (MachineConfig & config) { config.zramModel = (int) model; };
    }

    static void Load (TestMachine & machine, Word address, std::initializer_list<Byte> bytes)
    {
        for (Byte value : bytes)
        {
            machine.GetMemoryBus().WriteByte (address++, value);
        }
    }

    static void Step (TestMachine & machine, int count)
    {
        for (int i = 0; i < count; i++)
        {
            machine.StepOne();
        }
    }
};
