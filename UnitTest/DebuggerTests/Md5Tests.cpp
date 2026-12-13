#include "Pch.h"

#include "Md5.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Md5Tests
//
//  The hash a DWARF line table records for each source file, so a file found
//  on disk can be told to be the one the program was compiled from. The
//  digests are RFC 1321's test vectors; the line-ending rule matches Sha1's.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (Md5Tests)
    {
    public:

        static std::string HashOf (std::string_view text)
        {
            std::span<const uint8_t>  bytes ((const uint8_t *) text.data(), text.size());



            return Md5::ToHex (Md5::Compute (bytes));
        }



        TEST_METHOD (Rfc1321_EmptyInput)
        {
            Assert::AreEqual (std::string ("d41d8cd98f00b204e9800998ecf8427e"), HashOf (""));
        }


        TEST_METHOD (Rfc1321_Abc)
        {
            Assert::AreEqual (std::string ("900150983cd24fb0d6963f7d28e17f72"), HashOf ("abc"));
        }


        TEST_METHOD (Rfc1321_MessageDigest)
        {
            Assert::AreEqual (std::string ("f96b697d7cb7938d525a2f31aaf161d0"), HashOf ("message digest"));
        }


        TEST_METHOD (Rfc1321_Alphabet)
        {
            Assert::AreEqual (std::string ("c3fcd3d76192e4007dfb496cca67e13b"), HashOf ("abcdefghijklmnopqrstuvwxyz"));
        }


        TEST_METHOD (Rfc1321_EightyDigitsTakeTwoBlocks)
        {
            Assert::AreEqual (std::string ("57edf4a22be3c955ac49da2e2107b67a"),
                              HashOf ("12345678901234567890123456789012345678901234567890123456789012345678901234567890"));
        }


        TEST_METHOD (OneMillionAs)
        {
            std::string  text (1000000, 'a');



            Assert::AreEqual (std::string ("7707d6ae4e027c70eea2a935c2296f21"), HashOf (text));
        }


        TEST_METHOD (TextHashIgnoresLineEndings)
        {
            Assert::AreEqual (Md5::ComputeTextHex ("int x;\nint y;\n"), Md5::ComputeTextHex ("int x;\r\nint y;\r\n"));
            Assert::AreNotEqual (Md5::ComputeTextHex ("int x;\n"), Md5::ComputeTextHex ("int y;\n"));
        }
    };
}
