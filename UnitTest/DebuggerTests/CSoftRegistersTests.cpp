#include "Pch.h"

#include "Debugger/CSoftRegisters.h"
#include "DebuggerTests/MockDebugTarget.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CSoftRegistersTests
//
//  RC0-RC31 and RS0-RS15 read and written through a mock machine whose RC0 is
//  not at $00, so a read that ignores the map's RC0 reads the wrong bytes.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CSoftRegistersTests)
    {
    public:

        static constexpr Word  kRc0 = 0x80;


        struct Rig
        {
            MockDebugTarget  target;
            CRegisterMap     map;

            Rig()
            {
                map.SetRc0 (kRc0);

                for (size_t i = 0; i < CSoftRegisters::kRcCount; i++)
                {
                    target.memory[kRc0 + i] = (Byte) (0x10 + i);
                }
            }
        };


        static CRegister MakeRegister (CRegisterKind kind, uint32_t index)
        {
            return { .kind = kind, .index = index };
        }



        TEST_METHOD (ReadsAllRcBytesFromRc0)
        {
            Rig                    rig;
            CSoftRegisters::Bytes  bytes = {};



            Assert::IsTrue   (CSoftRegisters::TryRead (rig.target, rig.map, bytes));
            Assert::AreEqual ((Byte) 0x10, bytes[0],  L"RC0 is at the map's RC0");
            Assert::AreEqual ((Byte) 0x14, bytes[4],  L"RC4");
            Assert::AreEqual ((Byte) 0x2F, bytes[31], L"RC31");
        }


        TEST_METHOD (ReadFailsWhenAByteCannotBeRead)
        {
            Rig                    rig;
            CSoftRegisters::Bytes  bytes = {};



            rig.map.SetRc0 (0xC000 - 4);

            Assert::IsFalse (CSoftRegisters::TryRead (rig.target, rig.map, bytes), L"RC4 and up are in the I/O page");
        }


        TEST_METHOD (ReadsAnRcRegisterAsAByteAndAnRsRegisterAsAWord)
        {
            Rig   rig;
            Word  value = 0;



            Assert::IsTrue   (CSoftRegisters::TryReadRegister (rig.target, rig.map, MakeRegister (CRegisterKind::Rc, 4), value));
            Assert::AreEqual ((Word) 0x14, value);

            Assert::IsTrue   (CSoftRegisters::TryReadRegister (rig.target, rig.map, MakeRegister (CRegisterKind::Rs, 2), value));
            Assert::AreEqual ((Word) 0x1514, value, L"RS2 is RC5:RC4, little-endian");
        }


        TEST_METHOD (OtherRegistersAreNotSoftRegisters)
        {
            Rig   rig;
            Word  value = 0;



            Assert::IsFalse (CSoftRegisters::TryReadRegister  (rig.target, rig.map, MakeRegister (CRegisterKind::A, 0), value));
            Assert::IsFalse (CSoftRegisters::TryWriteRegister (rig.target, rig.map, MakeRegister (CRegisterKind::X, 0), 1));
        }


        TEST_METHOD (WritesAnRcRegisterAsAByte)
        {
            Rig  rig;



            Assert::IsTrue   (CSoftRegisters::TryWriteRegister (rig.target, rig.map, MakeRegister (CRegisterKind::Rc, 4), 0xA5));
            Assert::AreEqual ((Byte) 0xA5, rig.target.memory[kRc0 + 4]);
            Assert::AreEqual ((Byte) 0x15, rig.target.memory[kRc0 + 5], L"the next byte is untouched");
        }


        TEST_METHOD (WritesAnRsRegisterAsTwoBytes)
        {
            Rig  rig;



            Assert::IsTrue   (CSoftRegisters::TryWriteRegister (rig.target, rig.map, MakeRegister (CRegisterKind::Rs, 0), 0xBF00));
            Assert::AreEqual ((Byte) 0x00, rig.target.memory[kRc0]);
            Assert::AreEqual ((Byte) 0xBF, rig.target.memory[kRc0 + 1]);
        }


        TEST_METHOD (APairIsTwoBytesLowFirst)
        {
            CSoftRegisters::Bytes  bytes = {};



            bytes[6] = 0x34;
            bytes[7] = 0x12;

            Assert::AreEqual ((Word) 0x1234, CSoftRegisters::GetPair (bytes, 3));
        }


        TEST_METHOD (OnlyRsNamesAreWords)
        {
            Assert::IsTrue  (CSoftRegisters::IsWordName ("RS0"));
            Assert::IsTrue  (CSoftRegisters::IsWordName ("RS15"));
            Assert::IsFalse (CSoftRegisters::IsWordName ("RC4"));
            Assert::IsFalse (CSoftRegisters::IsWordName ("PC"));
            Assert::IsFalse (CSoftRegisters::IsWordName ("RS16"), L"past the last pair");
        }
    };
}
