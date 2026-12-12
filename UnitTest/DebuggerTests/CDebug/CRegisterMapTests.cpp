#include "Pch.h"

#include "Debugger/CDebug/CRegisterMap.h"
#include "Debugger/CDebug/ElfImage.h"
#include "DebuggerTests/CDebug/DwarfImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CRegisterMapTests
//
//  llvm-mos DWARF register numbers (MOSRegisterInfo.td) to registers, and
//  the zero page addresses of the imaginary registers from __rc0.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CRegisterMapTests)
    {
    public:

        TEST_METHOD (HardwareRegistersAreZeroToThree)
        {
            Assert::IsTrue (CRegisterMap::GetRegister (0).kind == CRegisterKind::A);
            Assert::IsTrue (CRegisterMap::GetRegister (1).kind == CRegisterKind::X);
            Assert::IsTrue (CRegisterMap::GetRegister (2).kind == CRegisterKind::Y);
            Assert::IsTrue (CRegisterMap::GetRegister (3).kind == CRegisterKind::P);
            Assert::IsFalse (CRegisterMap::GetRegister (0).isBit);
        }



        TEST_METHOD (RcRegistersStartAt0x20000)
        {
            CRegister  rc0  = CRegisterMap::GetRegister (0x20000);
            CRegister  rc28 = CRegisterMap::GetRegister (0x2001c);
            CRegister  last = CRegisterMap::GetRegister (0x200ff);



            Assert::IsTrue   (rc0.kind == CRegisterKind::Rc);
            Assert::AreEqual (0u,   rc0.index);
            Assert::AreEqual (28u,  rc28.index);
            Assert::AreEqual (255u, last.index);
            Assert::AreEqual (1u,   CRegisterMap::GetSize (rc28));
        }



        TEST_METHOD (RsRegistersStartAt0x30000)
        {
            CRegister  rs0  = CRegisterMap::GetRegister (0x30000);
            CRegister  rs11 = CRegisterMap::GetRegister (0x3000b);



            Assert::IsTrue   (rs0.kind == CRegisterKind::Rs);
            Assert::AreEqual (0u,  rs0.index);
            Assert::AreEqual (11u, rs11.index);
            Assert::AreEqual (2u,  CRegisterMap::GetSize (rs0));
        }



        TEST_METHOD (OneBitRegistersAreBitsOfTheirRegister)
        {
            CRegister  xlsb   = CRegisterMap::GetRegister (257);
            CRegister  v      = CRegisterMap::GetRegister (517);
            CRegister  c      = CRegisterMap::GetRegister (0x200);
            CRegister  rc5lsb = CRegisterMap::GetRegister (0x21005);



            Assert::IsTrue   (xlsb.kind == CRegisterKind::X);
            Assert::IsTrue   (xlsb.isBit);
            Assert::AreEqual (0u, xlsb.bit);

            Assert::IsTrue   (v.kind == CRegisterKind::P, L"V, the overflow flag");
            Assert::IsTrue   (v.isBit);
            Assert::AreEqual (6u, v.bit);

            Assert::IsTrue   (c.kind == CRegisterKind::P);
            Assert::AreEqual (0u, c.bit);

            Assert::IsTrue   (rc5lsb.kind == CRegisterKind::Rc);
            Assert::AreEqual (5u, rc5lsb.index);
            Assert::IsTrue   (rc5lsb.isBit);
            Assert::AreEqual (1u, CRegisterMap::GetSize (v));
        }



        TEST_METHOD (UnmappedNumbersAreUnmapped)
        {
            Assert::IsFalse (CRegisterMap::GetRegister (4).IsMapped(),       L"S, the stack pointer");
            Assert::IsFalse (CRegisterMap::GetRegister (0x202).IsMapped());
            Assert::IsFalse (CRegisterMap::GetRegister (0x20100).IsMapped(), L"past RC255");
            Assert::IsFalse (CRegisterMap::GetRegister (0x30080).IsMapped(), L"past RS127");
            Assert::IsFalse (CRegisterMap::GetRegister (0x300).IsMapped());
        }



        TEST_METHOD (ImaginaryRegistersAreAtRc0)
        {
            CRegisterMap  map;
            Word          address = 0;



            map.SetRc0 (0x80);

            Assert::IsTrue   (map.TryGetAddress (CRegisterMap::GetRegister (0x20005), address));
            Assert::AreEqual ((Word) 0x85, address);
            Assert::IsTrue   (map.TryGetAddress (CRegisterMap::GetRegister (0x30003), address));
            Assert::AreEqual ((Word) 0x86, address, L"RS3 is the pair RC6 and RC7");
            Assert::IsFalse  (map.TryGetAddress (CRegisterMap::GetRegister (0), address));
        }



        TEST_METHOD (Rc0ComesFromTheSymbol)
        {
            DwarfImageBuilder  builder;
            std::vector<Byte>  bytes;
            ElfImage           image;
            ElfImage           bare;
            std::string        error;
            CRegisterMap       map;



            builder.AddSymbol ("__rc0", 0x40, 0, 0, 1);
            bytes = builder.Build();
            Assert::AreEqual (S_OK, ElfImage::Parse (bytes, image, error));

            Assert::IsTrue   (map.TrySetRc0FromElf (image));
            Assert::AreEqual ((Word) 0x40, map.GetRc0());

            bytes = DwarfImageBuilder().Build();
            Assert::AreEqual (S_OK, ElfImage::Parse (bytes, bare, error));
            Assert::IsFalse  (map.TrySetRc0FromElf (bare));
            Assert::AreEqual ((Word) 0, map.GetRc0());
        }



        TEST_METHOD (RegisterNamesSpecifyRcAndRs)
        {
            CRegister  reg;



            Assert::IsTrue   (CRegisterMap::TryParseName ("RC0", reg));
            Assert::IsTrue   (reg.kind == CRegisterKind::Rc && reg.index == 0);

            Assert::IsTrue   (CRegisterMap::TryParseName ("RC31", reg));
            Assert::AreEqual ((uint32_t) 31, reg.index);

            Assert::IsTrue   (CRegisterMap::TryParseName ("RS15", reg));
            Assert::IsTrue   (reg.kind == CRegisterKind::Rs);
            Assert::AreEqual ((uint32_t) 15, reg.index);
        }



        TEST_METHOD (OtherTextIsNotARegisterName)
        {
            CRegister  reg;



            Assert::IsFalse (CRegisterMap::TryParseName ("RC32", reg),  L"one past RC31");
            Assert::IsFalse (CRegisterMap::TryParseName ("RS16", reg),  L"one past RS15");
            Assert::IsFalse (CRegisterMap::TryParseName ("RC",   reg),  L"no number");
            Assert::IsFalse (CRegisterMap::TryParseName ("RC04", reg),  L"a leading zero");
            Assert::IsFalse (CRegisterMap::TryParseName ("RC4x", reg),  L"trailing text");
            Assert::IsFalse (CRegisterMap::TryParseName ("rc4",  reg),  L"lower case");
            Assert::IsFalse (CRegisterMap::TryParseName ("PC",   reg));
            Assert::IsFalse (CRegisterMap::TryParseName ("",     reg));
        }
    };
}
