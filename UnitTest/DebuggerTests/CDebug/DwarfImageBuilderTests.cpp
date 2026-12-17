#include "Pch.h"

#include "Debugger/CDebug/DwarfConstants.h"
#include "DebuggerTests/CDebug/DwarfImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfImageBuilderTests
//
//  The test-only image builder writes the bytes each call was given, in the
//  layout the DWARF 5 and ELF32 formats specify.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (DwarfImageBuilderTests)
    {
    public:

        static bool Contains (const std::vector<Byte> & haystack, const std::vector<Byte> & needle)
        {
            return std::search (haystack.begin(), haystack.end(), needle.begin(), needle.end()) != haystack.end();
        }



        TEST_METHOD (UlebAndSlebEncodeTheStandardExamples)
        {
            std::vector<Byte>  u;
            std::vector<Byte>  s;



            DwarfImageBuilder::AppendUleb (u, 624485);
            DwarfImageBuilder::AppendSleb (s, -123456);

            Assert::IsTrue (u == std::vector<Byte> { 0xe5, 0x8e, 0x26 });
            Assert::IsTrue (s == std::vector<Byte> { 0xc0, 0xbb, 0x78 });
        }



        TEST_METHOD (StringsGoToDebugStrAndTheirOffsetsAfterTheHeader)
        {
            DwarfImageBuilder                          builder;
            std::map<std::string, std::vector<Byte>>   sections;
            uint64_t                                   first  = builder.AddString ("main");
            uint64_t                                   second = builder.AddString ("x");



            sections = builder.BuildSections();

            Assert::AreEqual ((uint64_t) 0, first);
            Assert::AreEqual ((uint64_t) 1, second);
            Assert::IsTrue (sections[".debug_str"] == std::vector<Byte> { 'm', 'a', 'i', 'n', 0, 'x', 0 });
            Assert::IsTrue (sections[".debug_str_offsets"] == std::vector<Byte> { 12, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, 0, 5, 0, 0, 0 });
        }



        TEST_METHOD (AddressesGoToDebugAddrAtTheAddressSize)
        {
            DwarfImageBuilder                          builder;
            std::map<std::string, std::vector<Byte>>   sections;



            builder.SetAddressSize (2);
            builder.AddAddress (0x2003);
            sections = builder.BuildSections();

            Assert::IsTrue (sections[".debug_addr"] == std::vector<Byte> { 6, 0, 0, 0, 5, 0, 2, 0, 0x03, 0x20 });
        }



        TEST_METHOD (AbbreviationAndDieBytesFollowTheirCalls)
        {
            DwarfImageBuilder                          builder;
            std::map<std::string, std::vector<Byte>>   sections;
            std::vector<Byte>                          expectedInfo;
            int                                        unit = 0;



            builder.AddAbbrev (1, DW_TAG_compile_unit, true, { { DW_AT_name, DW_FORM_string } });
            builder.AddAbbrev (2, DW_TAG_base_type, false, { { DW_AT_byte_size, DW_FORM_data1 }, { DW_AT_encoding, DW_FORM_implicit_const, DW_ATE_signed } });

            unit = builder.AddUnit (1, { DwarfImageBuilder::Value::MakeText ("a.c") });
            builder.AddDie (unit, 2, { DwarfImageBuilder::Value::MakeNumber (2), DwarfImageBuilder::Value::MakeNone() });

            sections = builder.BuildSections();

            Assert::IsTrue (sections[".debug_abbrev"] == std::vector<Byte> {
                1, DW_TAG_compile_unit, 1, DW_AT_name, DW_FORM_string, 0, 0,
                2, DW_TAG_base_type, 0, DW_AT_byte_size, DW_FORM_data1, DW_AT_encoding, DW_FORM_implicit_const, DW_ATE_signed, 0, 0,
                0 });

            expectedInfo = { 16, 0, 0, 0, 5, 0, DW_UT_compile, 4, 0, 0, 0, 0,
                             1, 'a', '.', 'c', 0,
                             2, 2,
                             0 };
            Assert::IsTrue (sections[".debug_info"] == expectedInfo);
        }



        TEST_METHOD (ReferencesResolveToUnitOffsets)
        {
            DwarfImageBuilder                          builder;
            std::map<std::string, std::vector<Byte>>   sections;
            int                                        unit = 0;
            int                                        base = 0;



            builder.AddAbbrev (1, DW_TAG_compile_unit, true, {});
            builder.AddAbbrev (2, DW_TAG_base_type, false, {});
            builder.AddAbbrev (3, DW_TAG_typedef, false, { { DW_AT_type, DW_FORM_ref4 } });

            unit = builder.AddUnit (1, {});
            base = builder.AddDie (unit, 2, {});
            builder.AddDie (unit, 3, { DwarfImageBuilder::Value::MakeRef (base) });

            sections = builder.BuildSections();

            Assert::AreEqual (13u, builder.GetUnitOffsetOf (base));
            Assert::IsTrue (Contains (sections[".debug_info"], { 3, 13, 0, 0, 0 }));
        }



        TEST_METHOD (ListsHaveAnOffsetTableThenTheirEntries)
        {
            DwarfImageBuilder                          builder;
            std::map<std::string, std::vector<Byte>>   sections;



            builder.AddRangeList ({ DW_RLE_offset_pair, 0, 4, DW_RLE_end_of_list });
            builder.AddLocationList ({ DW_LLE_end_of_list });
            sections = builder.BuildSections();

            Assert::IsTrue (sections[".debug_rnglists"] == std::vector<Byte> { 16, 0, 0, 0, 5, 0, 4, 0, 1, 0, 0, 0, 4, 0, 0, 0, DW_RLE_offset_pair, 0, 4, DW_RLE_end_of_list });
            Assert::IsTrue (sections[".debug_loclists"] == std::vector<Byte> { 13, 0, 0, 0, 5, 0, 4, 0, 1, 0, 0, 0, 4, 0, 0, 0, DW_LLE_end_of_list });
        }



        TEST_METHOD (LineProgramHasItsTablesAndProgramBytes)
        {
            DwarfImageBuilder                          builder;
            DwarfImageBuilder::LineProgramSpec         spec;
            std::map<std::string, std::vector<Byte>>   sections;



            spec.directories = { "." };
            spec.files       = { { "a.c", 0 } };
            spec.program     = { DW_LNS_copy, 0x5a };
            builder.AddLineProgram (spec);
            sections = builder.BuildSections();

            Assert::IsTrue (sections[".debug_line_str"] == std::vector<Byte> { '.', 0, 'a', '.', 'c', 0 });
            Assert::IsTrue (Contains (sections[".debug_line"], { 5, 0, 4, 0 }));
            Assert::AreEqual ((Byte) DW_LNS_copy, sections[".debug_line"][sections[".debug_line"].size() - 2]);
            Assert::AreEqual ((Byte) 0x5a, sections[".debug_line"].back());
        }



        TEST_METHOD (ElfHasTheMagicMachineEntryAndSegmentBytes)
        {
            DwarfImageBuilder  builder;
            std::vector<Byte>  image;



            builder.SetEntry (0x2003);
            builder.AddSegment (0x2000, { 0x4c, 0x03, 0x20 }, 3, 5);
            builder.AddSection (".text", { 0xea, 0x60 });
            image = builder.Build();

            Assert::IsTrue (std::equal (image.begin(), image.begin() + 4, std::vector<Byte> { 0x7f, 'E', 'L', 'F' }.begin()));
            Assert::AreEqual ((Byte) 0x66, image[18], L"e_machine low byte, 6502 = 0x1966");
            Assert::AreEqual ((Byte) 0x19, image[19]);
            Assert::AreEqual ((Byte) 0x03, image[24]);
            Assert::AreEqual ((Byte) 0x20, image[25]);
            Assert::IsTrue (Contains (image, { 0x4c, 0x03, 0x20 }));
            Assert::IsTrue (Contains (image, { 0xea, 0x60 }));
            Assert::IsTrue (Contains (image, { '.', 't', 'e', 'x', 't', 0 }));
        }
    };
}
