#include "Pch.h"

#include "Config/UserConfigStore.h"
#include "Core/JsonValue.h"
#include "Core/MachineConfig.h"
#include "Core/Prng.h"
#include "Core/TextEncoding.h"
#include "EmuTests/EmbeddedMachineJson.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Machines/Apple3/Apple3CharacterSet.h"
#include "Machines/Apple3/Apple3Mmu.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Apple3TextCells.h"
#include "Machines/Apple3/Apple3Video.h"
#include "Machines/Apple3/Apple3VideoOutput.h"
#include "Machines/MachineDefinition.h"
#include "Machines/MachineDefinitions.h"
#include "Shell/TextInterlaceSwitch.h"
#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3PlusTests
//
//  The Apple /// Plus machine: registered beside the Apple ///, with 256K as
//  its only memory option, a shipped file that loads at 256K and an error
//  for 128K, and a machine that builds with 256K and starts in the ROM.
//  The Apple /// keyboard layout. The text interlace switch: off at
//  power-on, and on, a 384-line picture whose second field repeats the
//  dots of the first. The switch is on the Plus only, and a click on it
//  changes the video and the saved pref together.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3PlusTests)
{
public:

    static constexpr size_t  kRomBytes = 4096;


    //  A resolver that makes a 4K file for any ROM.
    static fs::path ResolveRom (const std::vector<fs::path> & searchPaths, const fs::path & relativePath)
    {
        fs::path       path = fs::temp_directory_path() / "CassoApple3PlusTests" / relativePath.filename();
        std::ofstream  out;



        UNREFERENCED_PARAMETER (searchPaths);

        fs::create_directories (path.parent_path());

        if (!fs::exists (path) || fs::file_size (path) != kRomBytes)
        {
            out.open (path, std::ios::binary | std::ios::trunc);
            out << std::string (kRomBytes, '\0');
        }

        return path;
    }


    static HRESULT Load (const std::string & json, MachineConfig & config, std::string & error)
    {
        return MachineConfigLoader::Load (json, "Apple3Plus", { fs::path (".") }, ResolveRom, config, error);
    }


    TEST_METHOD (Definition_IsRegistered_WithOnly256K)
    {
        const MachineDefinition  * plus   = MachineDefinitions::Find ("Apple3Plus");
        const MachineDefinition  * apple3 = MachineDefinitions::Find ("Apple3");



        Assert::IsNotNull (plus);
        Assert::IsTrue    (plus->hasBankedMemory);
        Assert::AreEqual  (apple3->builtInDriveCount, plus->builtInDriveCount);
        Assert::AreEqual  (apple3->maxExternalDrives, plus->maxExternalDrives);
        Assert::AreEqual  (apple3->slotCount,         plus->slotCount);
        Assert::AreEqual  ((size_t) 1,                plus->memoryOptions.size());
        Assert::AreEqual  (std::string ("256K"),      plus->memoryOptions[0]);
    }


    TEST_METHOD (ShippedFile_LoadsAt256K)
    {
        MachineConfig  config;
        std::string    error;
        HRESULT        hr = Load (EmbeddedMachineJson::Load (IDR_MACHINE_APPLE3_PLUS), config, error);



        AssertSucceeded (hr, TextEncoding::NarrowToWide (error).c_str());
        Assert::AreEqual (std::string ("Apple /// Plus"), config.name);
        Assert::AreEqual ((uint32_t) 256,                 config.memoryK);
        Assert::AreEqual ((Word) 0xF000,                  config.systemRom.address);
    }


    TEST_METHOD (Memory128K_IsAnError)
    {
        MachineConfig  config;
        std::string    error;
        std::string    json = EmbeddedMachineJson::Load (IDR_MACHINE_APPLE3_PLUS);
        size_t         at   = json.find ("\"memory\": \"256K\"");
        HRESULT        hr   = S_OK;



        Assert::AreNotEqual (std::string::npos, at);
        json.replace (at, strlen ("\"memory\": \"256K\""), "\"memory\": \"128K\"");

        hr = Load (json, config, error);

        Assert::IsTrue   (FAILED (hr));
        Assert::AreEqual (std::string ("Invalid memory: '128K' (the option is 256K)"), error);
    }


    TEST_METHOD (Machine_BuildsWith256K_AndStartsInTheRom)
    {
        TestMachine  machine ("Apple3Plus");



        Assert::IsNotNull (machine.GetApple3());
        Assert::AreEqual  (Apple3Mmu::kRam256K, machine.GetApple3()->GetMmu().GetRamSize());
        Assert::IsTrue    (machine.GetCpu()->GetPC() >= Apple3System::kRomStart);
    }


    //  The Plus keyboard has the Apple ///'s keys and codes, so the Plus has
    //  the Apple /// layout, and a PC keypad key reaches its keypad.
    TEST_METHOD (Keyboard_IsTheApple3Layout_AndTakesThePcKeypad)
    {
        constexpr Word             kKa     = 0xC000;
        constexpr Byte             kStrobe = 0x80;
        const MachineDefinition  * plus    = MachineDefinitions::Find ("Apple3Plus");
        const MachineDefinition  * apple3  = MachineDefinitions::Find ("Apple3");
        TestMachine                machine ("Apple3Plus");
        Apple3Keyboard::Stroke     stroke  = Apple3Keyboard::GetStrokeForKeypadVk (VK_NUMPAD7, false);



        Assert::AreEqual (std::string ("apple3-layout"), plus->keyboardType);
        Assert::AreEqual (apple3->keyboardType,          plus->keyboardType);

        machine.GetApple3()->GetKeyboard().PressStroke (stroke);
        Assert::AreEqual ((Byte) (0x37 | kStrobe), machine.GetApple3()->GetKeyboard().Read (kKa));
    }


    TEST_METHOD (InterlaceSwitch_IsOnThePlusOnly)
    {
        for (const std::string & id : MachineDefinitions::GetKnownIds())
        {
            const MachineDefinition  * machine = MachineDefinitions::Find (id);
            bool                       isPlus  = id == "Apple3Plus";
            bool                       is2c    = id == "Apple2c" || id == "Apple2cPlus";
            std::wstring               name    = TextEncoding::NarrowToWide (id);



            Assert::AreEqual (isPlus,         machine->hasTextInterlaceSwitch,     name.c_str());
            Assert::AreEqual (isPlus,         machine->hasApple3DeleteKey,         name.c_str());
            Assert::AreEqual (isPlus,         TextInterlaceSwitch::IsPresent (id), name.c_str());
            Assert::AreEqual (is2c,           machine->hasCaseSwitches,            name.c_str());
        }
    }


    //  A click turns the video's interlace on and saves the textInterlace
    //  pref, a second click turns both off, and the saved pref restores the
    //  switch.
    TEST_METHOD (InterlaceSwitch_Toggle_ChangesTheVideoAndThePref)
    {
        TestMachine                   machine ("Apple3Plus");
        JsonValue                     doc     { std::vector<std::pair<std::string, JsonValue>>() };
        const JsonValue             * uiPrefs = nullptr;
        bool                          isOn    = false;
        TextInterlaceSwitch::Persist  persist = [&doc] (const char * key, bool value)
        {
            doc = UserConfigStore::SpliceUiPrefs (doc, { { std::string (key), JsonValue (value) } });
        };



        TextInterlaceSwitch::Toggle (machine, persist);

        Assert::IsTrue   (machine.GetApple3()->GetVideo().IsInterlaced());
        Assert::IsTrue   (TextInterlaceSwitch::IsOn (machine));
        Assert::IsTrue   (doc.HasObject ("$cassoUiPrefs", uiPrefs));
        Assert::IsTrue   (uiPrefs->HasBool ("textInterlace", isOn));
        Assert::IsTrue   (isOn);

        TextInterlaceSwitch::Set     (machine, false);
        TextInterlaceSwitch::Restore (machine, uiPrefs);
        Assert::IsTrue   (machine.GetApple3()->GetVideo().IsInterlaced(), L"restored from the pref");

        TextInterlaceSwitch::Toggle (machine, persist);

        Assert::IsFalse  (machine.GetApple3()->GetVideo().IsInterlaced());
        Assert::IsTrue   (doc.HasObject ("$cassoUiPrefs", uiPrefs));
        Assert::IsTrue   (uiPrefs->HasBool ("textInterlace", isOn));
        Assert::IsFalse  (isOn);
    }


    //  The Apple /// has the same video and no switch.
    TEST_METHOD (InterlaceSwitch_DoesNothingOnTheApple3)
    {
        TestMachine  machine ("Apple3");
        int          saves   = 0;



        TextInterlaceSwitch::Toggle (machine, [&saves] (const char *, bool) { saves++; });

        Assert::AreEqual (0, saves);
        Assert::IsFalse  (machine.GetApple3()->GetVideo().IsInterlaced());
    }


    TEST_METHOD (Interlace_IsOffAtPowerOn)
    {
        TestMachine  machine ("Apple3Plus");



        Assert::IsFalse  (machine.GetApple3()->GetVideo().IsInterlaced());
        Assert::AreEqual (Apple3Video::kDisplayedLines, machine.GetApple3()->GetVideo().GetPictureLines());
    }


    //  The display memory and the video that reads it, with text on the
    //  first page and the power-on contents in the character set.
    struct VideoRig
    {
        static constexpr Word      kPageBytes = 0x0400;
        static constexpr uint64_t  kSeed      = 3;

        std::array<Byte, 0x2000>  ram          = {};
        Apple3CharacterSet        characterSet;
        Apple3Video               video;
        Prng                      prng         { kSeed };

        VideoRig()
            : video (characterSet)
        {
            characterSet.PowerOn (prng);
            video.SetSystemReader ([this] (Word address) { return ram[address]; });
            video.SetScreenOn     (true);

            for (Word cell = 0; cell < kPageBytes; cell++)
            {
                ram[Apple3TextCells::kPage1 + cell] = (Byte) cell;
            }
        }
    };


    TEST_METHOD (InterlaceSwitch_MakesA384LinePicture)
    {
        auto  rig    = std::make_unique<VideoRig>();
        auto  output = std::make_unique<Apple3VideoOutput> (rig->video);   // heap: the screen overflows the frame (C6262)



        rig->video.SetInterlace (true);

        Assert::IsTrue   (rig->video.IsInterlaced());
        Assert::AreEqual (Apple3Video::kInterlacedLines, rig->video.GetPictureLines());
        Assert::AreEqual ((uint32_t) 384,                output->GetPictureLines());

        rig->video.SetInterlace (false);
        Assert::AreEqual ((uint32_t) 192,                output->GetPictureLines());
    }


    //  Each field has the same dots, so the two frame lines of a text line
    //  are the same.
    TEST_METHOD (InterlacedText_SecondFieldRepeatsTheFirst)
    {
        constexpr int          kWidth  = 560;
        constexpr int          kHeight = (int) Apple3Video::kInterlacedLines;
        auto                   rig     = std::make_unique<VideoRig>();
        auto                   output  = std::make_unique<Apple3VideoOutput> (rig->video);   // heap: the screen overflows the frame (C6262)
        std::vector<uint32_t>  frame   ((size_t) kWidth * kHeight, 0);
        bool                   isLit   = false;
        bool                   isSame  = true;



        rig->video.SetInterlace (true);
        output->Render (nullptr, frame.data(), kWidth, kHeight);

        for (int line = 0; line < kHeight; line += 2)
        {
            const uint32_t  * first  = frame.data() + (size_t) line * kWidth;
            const uint32_t  * second = first + kWidth;



            isSame = isSame && std::equal (first, first + kWidth, second);
            isLit  = isLit  || std::any_of (first, first + kWidth, [first] (uint32_t pixel) { return pixel != first[0]; });
        }

        Assert::IsTrue (isLit,  L"the text draws dots");
        Assert::IsTrue (isSame, L"the second field repeats the first");
    }
};
