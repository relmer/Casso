#include "Pch.h"

#include "Apple2EmulationDiskFixture.h"
#include "EmuTests/TestMachine.h"
#include "Machines/Apple3/Apple3System.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Apple2EmulationTests
//
//  An Apple /// that is turned on in Apple II emulation: the image in the
//  system bank and the character set, the registers, the lockout and the
//  CPU's start address, each time the power is turned on.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3Apple2EmulationTests)
{
public:

    using Fixture = Apple2EmulationDiskFixture;

    static constexpr Byte  kEmulationEnvironment = 0xFC;
    static constexpr Word  kSoftEntry            = 0x03F2;
    static constexpr Word  kPowerUpByte          = 0x03F4;
    static constexpr Byte  kPowerUpCheck         = 0xA5;


    static Apple2EmulationImage MakeImage (Apple2EmulationLanguage language)
    {
        Apple2EmulationImage  image;



        Assert::AreEqual (S_OK, image.Load (Fixture::MakeDisk(), language));

        return image;
    }


    TEST_METHOD (PowerOn_WithAnImage_IsInEmulationAtTheResetEntry)
    {
        TestMachine    machine ("Apple3");
        Apple3System & apple3  = *machine.GetApple3();



        machine.SetApple2EmulationImage (MakeImage (Apple2EmulationLanguage::Applesoft));
        machine.PowerCycle();

        Assert::IsTrue   (apple3.GetMmu().IsLockedOut(),                 L"the lockout is on");
        Assert::AreEqual (Fixture::kResetEntry,  machine.GetCpu()->GetPC());
        Assert::AreEqual (kEmulationEnvironment, apple3.GetMmu().GetEnvironment());
        Assert::AreEqual ((Byte) 0,              apple3.GetMmu().GetZeroPage());
    }


    TEST_METHOD (PowerOn_WithAnImage_HasTheRomAndFirmwareInTheSystemBank)
    {
        TestMachine    machine ("Apple3");
        Apple3System & apple3  = *machine.GetApple3();



        machine.SetApple2EmulationImage (MakeImage (Apple2EmulationLanguage::IntegerBasic));
        machine.PowerCycle();

        Assert::AreEqual (Fixture::GetByte (Fixture::kIntegerPage, 0),     apple3.GetMmu().PeekSystem (0xD000));
        Assert::AreEqual (Fixture::GetByte (Fixture::kIntegerPage + 1, 2), apple3.GetMmu().PeekSystem (0xD102));
        Assert::AreEqual (Fixture::GetByte (Fixture::kSerialPage, 0),      apple3.GetMmu().PeekSystem (0xC500));
        Assert::AreEqual (Fixture::GetByte (Fixture::kSerialPage + 2, 0xFF), apple3.GetMmu().PeekSystem (0xC7FF));
        Assert::AreEqual (Fixture::GetByte (Fixture::kIntegerPage, 0),     machine.GetCpu()->ReadByte (0xD000), L"the CPU reads the image");
    }


    //  The monitor's reset starts the language cold when the check byte
    //  doesn't match the soft entry's high byte.
    TEST_METHOD (PowerOn_WithAnImage_SetsTheSoftEntryForAColdStart)
    {
        TestMachine    machine ("Apple3");
        Apple3System & apple3  = *machine.GetApple3();
        Byte           high    = 0;



        machine.SetApple2EmulationImage (MakeImage (Apple2EmulationLanguage::Applesoft));
        machine.PowerCycle();

        high = apple3.GetMmu().PeekSystem (kSoftEntry + 1);

        Assert::AreEqual ((Byte) 0x00, apple3.GetMmu().PeekSystem (kSoftEntry));
        Assert::AreEqual ((Byte) 0xE0, high);
        Assert::AreNotEqual ((Byte) (high ^ kPowerUpCheck), apple3.GetMmu().PeekSystem (kPowerUpByte));
    }


    TEST_METHOD (PowerOn_WithAnImage_HasTheApple2CharacterSet)
    {
        TestMachine           machine ("Apple3");
        Apple2EmulationImage  image   = MakeImage (Apple2EmulationLanguage::Applesoft);
        std::vector<Byte>     glyphs (image.GetGlyphs().begin(), image.GetGlyphs().end());



        machine.SetApple2EmulationImage (std::move (image));
        machine.PowerCycle();

        Assert::AreEqual (glyphs[0],                 machine.GetApple3()->GetCharacterSet().GetGlyphRow (0, 0));
        Assert::AreEqual (glyphs[0x41 * 8 + 3],      machine.GetApple3()->GetCharacterSet().GetGlyphRow (0x41, 3));
        Assert::AreEqual (glyphs[glyphs.size() - 1], machine.GetApple3()->GetCharacterSet().GetGlyphRow (0x7F, 7));
    }


    TEST_METHOD (PowerOn_AfterTheImageIsRemoved_StartsAsAnApple3)
    {
        TestMachine  machine ("Apple3");



        machine.SetApple2EmulationImage (MakeImage (Apple2EmulationLanguage::Applesoft));
        machine.PowerCycle();
        machine.SetApple2EmulationImage ({});
        machine.PowerCycle();

        Assert::IsFalse     (machine.GetApple3()->GetMmu().IsLockedOut());
        Assert::AreNotEqual (Fixture::kResetEntry, machine.GetCpu()->GetPC());
    }


    TEST_METHOD (SettingAnImage_DoesNothingToARunningMachine)
    {
        TestMachine  machine ("Apple3");



        machine.SetApple2EmulationImage (MakeImage (Apple2EmulationLanguage::Applesoft));

        Assert::IsFalse (machine.GetApple3()->GetMmu().IsLockedOut());
    }
};
