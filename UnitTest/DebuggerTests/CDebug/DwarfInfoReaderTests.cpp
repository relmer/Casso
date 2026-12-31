#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/DwarfConstants.h"
#include "Debugger/CDebug/DwarfInfoReader.h"
#include "Debugger/CDebug/DwarfSections.h"
#include "DebuggerTests/CDebug/DwarfImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfInfoReaderTests
//
//  Malformed .debug_info, with the DIEs written byte by byte: nesting and
//  type chains deep enough to overflow a recursive reader's stack, sizes
//  larger than the address space, and units that cannot be decoded next to ones that
//  can.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (DwarfInfoReaderTests)
    {
    public:

        static constexpr Byte      kUnit         = 1;
        static constexpr Byte      kPointer      = 2;
        static constexpr Byte      kFunction     = 3;
        static constexpr Byte      kBlock        = 4;
        static constexpr Byte      kBase         = 5;
        static constexpr Byte      kArray        = 6;
        static constexpr Byte      kSubrange     = 7;
        static constexpr Byte      kManyFlags    = 8;
        static constexpr Byte      kLongLocation = 9;
        static constexpr Byte      kStruct       = 10;
        static constexpr Byte      kBitField     = 11;
        static constexpr Byte      kInlined      = 12;
        static constexpr uint32_t  kFirstChild   = DwarfImageBuilder::kUnitHeaderSize + 1;
        static constexpr uint32_t  kPointerSize  = 1 + sizeof (uint32_t);

        static std::vector<Byte> BuildAbbrevs()
        {
            constexpr size_t                               kFlags  = 1000;
            DwarfImageBuilder                              builder;
            std::vector<DwarfImageBuilder::AttributeSpec>  flags (kFlags, { DW_AT_external, DW_FORM_flag_present });



            builder.AddAbbrev (kUnit,         DW_TAG_compile_unit,   true,  {});
            builder.AddAbbrev (kPointer,      DW_TAG_pointer_type,   false, { { DW_AT_type, DW_FORM_ref4 } });
            builder.AddAbbrev (kFunction,     DW_TAG_subprogram,     true,  {});
            builder.AddAbbrev (kBlock,        DW_TAG_lexical_block,  true,  {});
            builder.AddAbbrev (kBase,         DW_TAG_base_type,      false, { { DW_AT_byte_size, DW_FORM_data4 } });
            builder.AddAbbrev (kArray,        DW_TAG_array_type,     true,  { { DW_AT_type, DW_FORM_ref4 } });
            builder.AddAbbrev (kSubrange,     DW_TAG_subrange_type,  false, { { DW_AT_count, DW_FORM_data4 } });
            builder.AddAbbrev (kManyFlags,    DW_TAG_base_type,      false, flags);
            builder.AddAbbrev (kLongLocation, DW_TAG_variable,       false, { { DW_AT_location, DW_FORM_block4 } });
            builder.AddAbbrev (kStruct,       DW_TAG_structure_type, true,  {});
            builder.AddAbbrev (kBitField,     DW_TAG_member,         false, { { DW_AT_bit_size, DW_FORM_data4 } });
            builder.AddAbbrev (kInlined,      DW_TAG_inlined_subroutine, false, { { DW_AT_abstract_origin, DW_FORM_ref4 } });
            return builder.BuildSections()[".debug_abbrev"];
        }



        static void AppendDie (std::vector<Byte> & dies, Byte code, uint32_t value)
        {
            dies.push_back (code);
            DwarfImageBuilder::AppendUnsigned (dies, value, sizeof (uint32_t));
        }



        static void AppendUnit (std::vector<Byte> & info, const std::vector<Byte> & dies)
        {
            constexpr size_t  kLengthSize = sizeof (uint32_t);



            DwarfImageBuilder::AppendUnsigned (info, DwarfImageBuilder::kUnitHeaderSize - kLengthSize + 1 + dies.size(), kLengthSize);
            DwarfImageBuilder::AppendUnsigned (info, 5, sizeof (uint16_t));
            info.push_back (DW_UT_compile);
            info.push_back (sizeof (uint32_t));
            DwarfImageBuilder::AppendUnsigned (info, 0, sizeof (uint32_t));
            info.push_back (kUnit);
            info.insert (info.end(), dies.begin(), dies.end());
        }



        static HRESULT ReadInfo (const std::vector<Byte> & info, CDebugInfo & out)
        {
            std::vector<Byte>  abbrevs  = BuildAbbrevs();
            DwarfSections      sections;
            std::string        error;



            sections.info   = info;
            sections.abbrev = abbrevs;
            return DwarfInfoReader::Read (sections, out, error);
        }



        TEST_METHOD (LongTypeChainLoadsWhole)
        {
            constexpr uint32_t  kLinks = 20000;
            std::vector<Byte>   dies;
            std::vector<Byte>   info;
            CDebugInfo          out;
            int                 type   = 0;
            uint32_t            links  = 0;



            for (uint32_t i = 0; i < kLinks; i++)
            {
                AppendDie (dies, kPointer, kFirstChild + (i + 1) * kPointerSize);
            }

            AppendDie (dies, kBase, 2);
            AppendUnit (info, dies);

            Assert::AreEqual (S_OK, ReadInfo (info, out));
            Assert::AreEqual ((size_t) kLinks + 1, out.types.size());

            while (out.types[type].kind == CType::Kind::Pointer && links <= kLinks)
            {
                type = out.types[type].target;
                links++;
            }

            Assert::AreEqual (kLinks, links);
            Assert::IsTrue   (out.types[type].kind == CType::Kind::Base);
            Assert::AreEqual (2u, out.types[type].byteSize);
        }



        TEST_METHOD (TypeThatPointsToItselfLoads)
        {
            std::vector<Byte>  dies;
            std::vector<Byte>  info;
            CDebugInfo         out;



            AppendDie (dies, kPointer, kFirstChild);
            AppendUnit (info, dies);

            Assert::AreEqual (S_OK, ReadInfo (info, out));
            Assert::AreEqual ((size_t) 1, out.types.size());
            Assert::AreEqual (0, out.types[0].target);
        }



        TEST_METHOD (BlocksNestedTooDeepAreSkippedAndListed)
        {
            constexpr size_t   kDepth = 20000;
            std::vector<Byte>  dies   = { kFunction };
            std::vector<Byte>  info;
            CDebugInfo         out;



            dies.insert (dies.end(), kDepth, kBlock);
            AppendUnit (info, dies);

            Assert::AreEqual (S_OK, ReadInfo (info, out));
            Assert::AreEqual ((size_t) 1, out.functions.size());
            Assert::AreEqual ((size_t) 1, out.GetSkippedCount());
            Assert::IsTrue   (out.blocks.size() < kDepth);
        }



        //  C requires a compiler to accept 127 nested blocks.
        TEST_METHOD (BlocksNestedAsDeepAsCAllowsLoad)
        {
            constexpr size_t   kDepth = 127;
            std::vector<Byte>  dies   = { kFunction };
            std::vector<Byte>  info;
            CDebugInfo         out;



            dies.insert (dies.end(), kDepth, kBlock);
            AppendUnit (info, dies);

            Assert::AreEqual (S_OK, ReadInfo (info, out));
            Assert::AreEqual (kDepth + 1, out.blocks.size());
            Assert::AreEqual ((size_t) 0, out.GetSkippedCount());
        }



        //  Each function has an inlined call to the next one.
        TEST_METHOD (LongChainOfInlinedCallsLoads)
        {
            constexpr uint32_t  kFunctions    = 20000;
            constexpr uint32_t  kFunctionSize = 7;
            std::vector<Byte>   dies;
            std::vector<Byte>   info;
            CDebugInfo          out;



            for (uint32_t i = 0; i < kFunctions; i++)
            {
                dies.push_back (kFunction);
                AppendDie (dies, kInlined, kFirstChild + (i + 1) % kFunctions * kFunctionSize);
                dies.push_back (0);
            }

            AppendUnit (info, dies);

            Assert::AreEqual (S_OK, ReadInfo (info, out));
            Assert::AreEqual ((size_t) kFunctions, out.functions.size());
            Assert::IsTrue   (out.GetSkippedCount() > 0);
        }



        TEST_METHOD (SizesAreCappedAtTheAddressSpaceAndListed)
        {
            std::vector<Byte>  dies;
            std::vector<Byte>  info;
            CDebugInfo         out;



            AppendDie (dies, kBase, 0xffffffff);
            AppendDie (dies, kArray, kFirstChild);
            AppendDie (dies, kSubrange, 0x10000);
            AppendDie (dies, kSubrange, 0x10000);
            dies.push_back (0);
            dies.push_back (kStruct);
            AppendDie (dies, kBitField, 0xffffffff);
            AppendUnit (info, dies);

            Assert::AreEqual (S_OK, ReadInfo (info, out));
            Assert::AreEqual ((size_t) 3, out.types.size());
            Assert::AreEqual (CValueBytes::kMaxSize, out.types[0].byteSize);
            Assert::AreEqual (CValueBytes::kMaxSize, out.types[1].byteSize, L"the product does not wrap to 0");
            Assert::AreEqual (64u, out.types[2].members[0].bitSize);
            Assert::AreEqual ((size_t) 3, out.GetSkippedCount());
        }



        //  1000 attributes of no bytes each turn a one-byte DIE into 1000
        //  stored values.
        TEST_METHOD (UnitWithTooManyEmptyValuesIsSkipped)
        {
            std::vector<Byte>  dies (100, kManyFlags);
            std::vector<Byte>  info;
            std::vector<Byte>  good;
            CDebugInfo         out;



            AppendDie (good, kBase, 2);
            AppendUnit (info, dies);
            AppendUnit (info, good);

            Assert::AreEqual (S_OK, ReadInfo (info, out));
            Assert::AreEqual ((size_t) 1, out.units.size());
            Assert::AreEqual ((size_t) 1, out.GetSkippedCount());
        }



        TEST_METHOD (UnitWithALengthPastTheSectionDoesNotEndTheLoad)
        {
            std::vector<Byte>  dies;
            std::vector<Byte>  info;
            std::vector<Byte>  good;
            CDebugInfo         out;



            AppendDie (dies, kLongLocation, 0xffffff);
            AppendDie (good, kBase, 2);
            AppendUnit (info, dies);
            AppendUnit (info, good);

            Assert::AreEqual (S_OK, ReadInfo (info, out));
            Assert::AreEqual ((size_t) 1, out.units.size());
            Assert::AreEqual ((size_t) 1, out.types.size());
            Assert::AreEqual ((size_t) 1, out.GetSkippedCount());
        }
    };
}
