#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/DwarfConstants.h"
#include "Debugger/CDebug/DwarfInfoReader.h"
#include "Debugger/CDebug/DwarfSections.h"
#include "DebuggerTests/CDebug/DwarfImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CDebugInfoTests
//
//  The DIE tree of a two-unit program built in memory, read by
//  DwarfInfoReader, and the lookups CDebugInfo makes at a stop.
//
//  calls.c, $2000-$20FF:
//      types: int, unsigned char, typedef uint8_t and byte_t over it, struct
//      flags with bit fields, union cell, enum color, struct node pointing to
//      itself, a function pointer type, and a const int[2][3]
//      globals: counter ($60), handler, grid, weird (a type of an unread tag),
//      and the file static count ($62)
//      main ($2000-$20FF, frame base RS0): parameter argc in A, local total in
//      Y over $2004-$201F, a block $2010-$201F with local inner, and an
//      inlined call to square over $2030-$203F and $2050-$2057, called from
//      line 20, which inlines twice over $2034-$2037, called from line 7
//  area.c, $2100-$211F: the file static count ($64) and area()
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    using Value = DwarfImageBuilder::Value;



    enum CDebugInfoTestAbbrev : uint64_t
    {
        kUnit = 1, kBase, kTypedef, kConst, kPointer, kStruct, kMember, kBitField, kUnion,
        kEnum, kEnumerator, kSubroutineType, kTypeParameter, kArray, kSubrange, kGlobal,
        kStatic, kFunction, kParameter, kListLocal, kBlock, kAbstractFunction,
        kAbstractParameter, kAbstractVariable, kInlinedRanges, kInlinedPc, kConcreteParameter,
        kConcreteVariable, kUnsupportedType, kCallSite, kBlockLocal, kVolatile, kAbstractBlock, kConcreteBlock,
    };



    TEST_CLASS (CDebugInfoTests)
    {
    public:

        static Value N (uint64_t n)                { return Value::MakeNumber (n); }
        static Value R (int die)                   { return Value::MakeRef (die); }
        static Value B (std::vector<Byte> bytes)   { return Value::MakeBlock (std::move (bytes)); }
        static Value F()                           { return Value::MakeNone(); }

        static void AddAbbrevs (DwarfImageBuilder & b)
        {
            b.AddAbbrev (kUnit, DW_TAG_compile_unit, true, {
                { DW_AT_name, DW_FORM_strx1 }, { DW_AT_producer, DW_FORM_strx1 }, { DW_AT_stmt_list, DW_FORM_sec_offset },
                { DW_AT_str_offsets_base, DW_FORM_sec_offset }, { DW_AT_addr_base, DW_FORM_sec_offset },
                { DW_AT_rnglists_base, DW_FORM_sec_offset }, { DW_AT_loclists_base, DW_FORM_sec_offset },
                { DW_AT_low_pc, DW_FORM_addrx }, { DW_AT_high_pc, DW_FORM_data4 } });
            b.AddAbbrev (kBase,      DW_TAG_base_type, false, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_encoding, DW_FORM_data1 }, { DW_AT_byte_size, DW_FORM_data1 } });
            b.AddAbbrev (kTypedef,   DW_TAG_typedef, false, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_type, DW_FORM_ref4 } });
            b.AddAbbrev (kConst,     DW_TAG_const_type, false, { { DW_AT_type, DW_FORM_ref4 } });
            b.AddAbbrev (kVolatile,  DW_TAG_volatile_type, false, { { DW_AT_type, DW_FORM_ref4 } });
            b.AddAbbrev (kPointer,   DW_TAG_pointer_type, false, { { DW_AT_type, DW_FORM_ref4 } });
            b.AddAbbrev (kStruct,    DW_TAG_structure_type, true, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_byte_size, DW_FORM_data1 } });
            b.AddAbbrev (kMember,    DW_TAG_member, false, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_type, DW_FORM_ref4 }, { DW_AT_data_member_location, DW_FORM_data1 } });
            b.AddAbbrev (kBitField,  DW_TAG_member, false, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_type, DW_FORM_ref4 }, { DW_AT_bit_size, DW_FORM_data1 }, { DW_AT_data_bit_offset, DW_FORM_data1 } });
            b.AddAbbrev (kUnion,     DW_TAG_union_type, true, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_byte_size, DW_FORM_data1 } });
            b.AddAbbrev (kEnum,      DW_TAG_enumeration_type, true, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_type, DW_FORM_ref4 }, { DW_AT_byte_size, DW_FORM_data1 } });
            b.AddAbbrev (kEnumerator, DW_TAG_enumerator, false, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_const_value, DW_FORM_sdata } });
            b.AddAbbrev (kSubroutineType, DW_TAG_subroutine_type, true, { { DW_AT_type, DW_FORM_ref4 }, { DW_AT_prototyped, DW_FORM_flag_present } });
            b.AddAbbrev (kTypeParameter, DW_TAG_formal_parameter, false, { { DW_AT_type, DW_FORM_ref4 } });
            b.AddAbbrev (kArray,     DW_TAG_array_type, true, { { DW_AT_type, DW_FORM_ref4 } });
            b.AddAbbrev (kSubrange,  DW_TAG_subrange_type, false, { { DW_AT_count, DW_FORM_data1 } });
            b.AddAbbrev (kGlobal,    DW_TAG_variable, false, {
                { DW_AT_name, DW_FORM_strx1 }, { DW_AT_type, DW_FORM_ref4 }, { DW_AT_external, DW_FORM_flag_present },
                { DW_AT_decl_file, DW_FORM_data1 }, { DW_AT_decl_line, DW_FORM_data1 }, { DW_AT_location, DW_FORM_exprloc } });
            b.AddAbbrev (kStatic,    DW_TAG_variable, false, {
                { DW_AT_name, DW_FORM_strx1 }, { DW_AT_type, DW_FORM_ref4 },
                { DW_AT_decl_file, DW_FORM_data1 }, { DW_AT_decl_line, DW_FORM_data1 }, { DW_AT_location, DW_FORM_exprloc } });
            b.AddAbbrev (kFunction,  DW_TAG_subprogram, true, {
                { DW_AT_low_pc, DW_FORM_addrx }, { DW_AT_high_pc, DW_FORM_data4 }, { DW_AT_frame_base, DW_FORM_exprloc },
                { DW_AT_name, DW_FORM_strx1 }, { DW_AT_decl_file, DW_FORM_data1 }, { DW_AT_decl_line, DW_FORM_data1 },
                { DW_AT_external, DW_FORM_flag_present } });
            b.AddAbbrev (kParameter, DW_TAG_formal_parameter, false, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_type, DW_FORM_ref4 }, { DW_AT_location, DW_FORM_exprloc } });
            b.AddAbbrev (kListLocal, DW_TAG_variable, false, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_type, DW_FORM_ref4 }, { DW_AT_location, DW_FORM_loclistx } });
            b.AddAbbrev (kBlockLocal, DW_TAG_variable, false, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_type, DW_FORM_ref4 }, { DW_AT_location, DW_FORM_exprloc } });
            b.AddAbbrev (kBlock,     DW_TAG_lexical_block, true, { { DW_AT_low_pc, DW_FORM_addrx }, { DW_AT_high_pc, DW_FORM_data4 } });
            b.AddAbbrev (kAbstractFunction, DW_TAG_subprogram, true, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_inline, DW_FORM_data1 } });
            b.AddAbbrev (kAbstractParameter, DW_TAG_formal_parameter, false, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_type, DW_FORM_ref4 } });
            b.AddAbbrev (kAbstractVariable, DW_TAG_variable, false, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_type, DW_FORM_ref4 } });
            b.AddAbbrev (kInlinedRanges, DW_TAG_inlined_subroutine, true, {
                { DW_AT_abstract_origin, DW_FORM_ref4 }, { DW_AT_ranges, DW_FORM_rnglistx },
                { DW_AT_call_file, DW_FORM_data1 }, { DW_AT_call_line, DW_FORM_data1 }, { DW_AT_call_column, DW_FORM_data1 } });
            b.AddAbbrev (kInlinedPc, DW_TAG_inlined_subroutine, true, {
                { DW_AT_abstract_origin, DW_FORM_ref4 }, { DW_AT_low_pc, DW_FORM_addrx }, { DW_AT_high_pc, DW_FORM_data4 },
                { DW_AT_call_file, DW_FORM_data1 }, { DW_AT_call_line, DW_FORM_data1 }, { DW_AT_call_column, DW_FORM_data1 } });
            b.AddAbbrev (kConcreteParameter, DW_TAG_formal_parameter, false, { { DW_AT_abstract_origin, DW_FORM_ref4 }, { DW_AT_location, DW_FORM_exprloc } });
            b.AddAbbrev (kConcreteVariable, DW_TAG_variable, false, { { DW_AT_abstract_origin, DW_FORM_ref4 }, { DW_AT_location, DW_FORM_exprloc } });
            b.AddAbbrev (kUnsupportedType, 0x42, false, { { DW_AT_type, DW_FORM_ref4 } });
            b.AddAbbrev (kCallSite, DW_TAG_call_site, false, {});
            b.AddAbbrev (kAbstractBlock, DW_TAG_lexical_block, true, {});
            b.AddAbbrev (kConcreteBlock, DW_TAG_lexical_block, true, { { DW_AT_abstract_origin, DW_FORM_ref4 }, { DW_AT_low_pc, DW_FORM_addrx }, { DW_AT_high_pc, DW_FORM_data4 } });
        }

        static uint64_t S (DwarfImageBuilder & b, const char * text)
        {
            return b.AddString (text);
        }

        static void AddLines (DwarfImageBuilder & b, uint64_t & callsLines, uint64_t & areaLines)
        {
            DwarfImageBuilder::LineProgramSpec  spec;



            spec.directories = { "." };
            spec.files       = { { "calls.c", 0 } };
            callsLines       = b.AddLineProgram (spec);
            spec.files       = { { "area.c", 0 } };
            areaLines        = b.AddLineProgram (spec);
        }

        static void AddCallsTypes (DwarfImageBuilder & b, int unit, int & intType, int & ucharType, int & nodeType)
        {
            int  uint8   = 0;
            int  flags   = 0;
            int  cell    = 0;
            int  color   = 0;
            int  fn      = 0;
            int  array   = 0;



            intType   = b.AddDie (unit, kBase, { N (S (b, "int")),           N (DW_ATE_signed),        N (2) });
            ucharType = b.AddDie (unit, kBase, { N (S (b, "unsigned char")), N (DW_ATE_unsigned_char), N (1) });
            uint8     = b.AddDie (unit, kTypedef, { N (S (b, "uint8_t")), R (ucharType) });
            b.AddDie (unit, kTypedef, { N (S (b, "byte_t")), R (uint8) });

            flags = b.AddDie (unit, kStruct, { N (S (b, "flags")), N (3) });
            b.AddDie (flags, kBitField, { N (S (b, "a")), R (intType), N (3), N (0) });
            b.AddDie (flags, kBitField, { N (S (b, "b")), R (intType), N (5), N (3) });
            b.AddDie (flags, kMember,   { N (S (b, "c")), R (intType), N (1) });

            cell = b.AddDie (unit, kUnion, { N (S (b, "cell")), N (2) });
            b.AddDie (cell, kMember, { N (S (b, "i")), R (intType),   N (0) });
            b.AddDie (cell, kMember, { N (S (b, "c")), R (ucharType), N (0) });

            color = b.AddDie (unit, kEnum, { N (S (b, "color")), R (intType), N (2) });
            b.AddDie (color, kEnumerator, { N (S (b, "red")),   Value::MakeSigned (0) });
            b.AddDie (color, kEnumerator, { N (S (b, "green")), Value::MakeSigned (1) });
            b.AddDie (color, kEnumerator, { N (S (b, "blue")),  Value::MakeSigned (-1) });

            nodeType = b.AddDie (unit, kStruct, { N (S (b, "node")), N (4) });
            b.AddDie (nodeType, kMember, { N (S (b, "v")),    R (intType), N (0) });
            b.AddDie (nodeType, kMember, { N (S (b, "next")), R (b.AddDie (unit, kPointer, { R (nodeType) })), N (2) });

            fn = b.AddDie (unit, kSubroutineType, { R (intType), F() });
            b.AddDie (fn, kTypeParameter, { R (intType) });
            b.AddDie (fn, kTypeParameter, { R (ucharType) });
            b.AddDie (unit, kTypedef, { N (S (b, "handler_t")), R (b.AddDie (unit, kPointer, { R (fn) })) });

            array = b.AddDie (unit, kArray, { R (intType) });
            b.AddDie (array, kSubrange, { N (2) });
            b.AddDie (array, kSubrange, { N (3) });
            b.AddDie (unit, kTypedef, { N (S (b, "grid_t")), R (b.AddDie (unit, kConst, { R (array) })) });
            b.AddDie (unit, kTypedef, { N (S (b, "port_t")), R (b.AddDie (unit, kVolatile, { R (ucharType) })) });
        }

        static void AddMain (DwarfImageBuilder & b, int unit, int intType)
        {
            int  square    = 0;
            int  squareX   = 0;
            int  twice     = 0;
            int  twiceT    = 0;
            int  main      = 0;
            int  block     = 0;
            int  call      = 0;
            int  inner     = 0;
            int  twiceK    = 0;



            square  = b.AddDie (unit, kAbstractFunction, { N (S (b, "square")), N (1) });
            squareX = b.AddDie (square, kAbstractParameter, { N (S (b, "x")), R (intType) });
            twice   = b.AddDie (unit, kAbstractFunction, { N (S (b, "twice")), N (1) });
            twiceT  = b.AddDie (twice, kAbstractVariable, { N (S (b, "t")), R (intType) });
            twiceK  = b.AddDie (twice, kAbstractBlock, {});
            b.AddDie (twiceK, kAbstractVariable, { N (S (b, "k")), R (intType) });

            main = b.AddDie (unit, kFunction, { N (0), N (0x100), B ({ DW_OP_regx, 0x80, 0x80, 0x0c }), N (S (b, "main")), N (0), N (10), F() });
            b.AddDie (main, kParameter, { N (S (b, "argc")), R (intType), B ({ DW_OP_reg0 }) });
            b.AddDie (main, kListLocal, { N (S (b, "total")), R (intType), N (0) });
            b.AddDie (main, kCallSite, {});

            block = b.AddDie (main, kBlock, { N (1), N (0x10) });
            b.AddDie (block, kBlockLocal, { N (S (b, "inner")), R (intType), B ({ DW_OP_fbreg, 4 }) });

            call  = b.AddDie (main, kInlinedRanges, { R (square), N (0), N (0), N (20), N (5) });
            b.AddDie (call, kConcreteParameter, { R (squareX), B ({ DW_OP_reg1 }) });
            inner = b.AddDie (call, kInlinedPc, { R (twice), N (4), N (4), N (0), N (7), N (9) });
            b.AddDie (inner, kConcreteVariable, { R (twiceT), B ({ DW_OP_reg2 }) });
            b.AddDie (inner, kConcreteBlock, { R (twiceK), N (4), N (1) });
        }

        static CDebugInfo Build()
        {
            DwarfImageBuilder                         b;
            std::map<std::string, std::vector<Byte>>  built;
            DwarfSections                             sections;
            CDebugInfo                                info;
            std::string                               error;
            uint64_t                                  callsLines = 0;
            uint64_t                                  areaLines  = 0;
            int                                       calls      = 0;
            int                                       area       = 0;
            int                                       intType    = 0;
            int                                       ucharType  = 0;
            int                                       nodeType   = 0;
            int                                       areaInt    = 0;



            AddAbbrevs (b);
            AddLines (b, callsLines, areaLines);

            for (uint32_t address : { 0x2000u, 0x2010u, 0x60u, 0x62u, 0x2034u, 0x64u, 0x2100u })
            {
                b.AddAddress (address);
            }

            b.AddLocationList ({ DW_LLE_offset_pair, 0x04, 0x20, 1, DW_OP_reg2, DW_LLE_end_of_list });
            b.AddRangeList ({ DW_RLE_base_addressx, 0, DW_RLE_offset_pair, 0x30, 0x40, DW_RLE_offset_pair, 0x50, 0x58, DW_RLE_end_of_list });

            calls = b.AddUnit (kUnit, { N (S (b, "calls.c")), N (S (b, "clang")), N (callsLines), N (DwarfImageBuilder::kStrOffsetsBase),
                                        N (DwarfImageBuilder::kAddrBase), N (DwarfImageBuilder::kListsBase), N (DwarfImageBuilder::kListsBase), N (0), N (0x100) });
            AddCallsTypes (b, calls, intType, ucharType, nodeType);

            b.AddDie (calls, kGlobal, { N (S (b, "counter")), R (intType), F(), N (0), N (3), B ({ DW_OP_addrx, 2 }) });
            b.AddDie (calls, kStatic, { N (S (b, "count")),   R (intType), N (0), N (4), B ({ DW_OP_addrx, 3 }) });
            b.AddDie (calls, kStatic, { N (S (b, "weird")),   R (b.AddDie (calls, kUnsupportedType, { R (intType) })), N (0), N (5), B ({ DW_OP_addrx, 3 }) });
            AddMain (b, calls, intType);

            area    = b.AddUnit (kUnit, { N (S (b, "area.c")), N (S (b, "clang")), N (areaLines), N (DwarfImageBuilder::kStrOffsetsBase),
                                          N (DwarfImageBuilder::kAddrBase), N (DwarfImageBuilder::kListsBase), N (DwarfImageBuilder::kListsBase), N (6), N (0x20) });
            areaInt = b.AddDie (area, kBase, { N (S (b, "int")), N (DW_ATE_signed), N (2) });
            b.AddDie (area, kStatic, { N (S (b, "count")), R (areaInt), N (0), N (2), B ({ DW_OP_addrx, 5 }) });
            b.AddDie (area, kFunction, { N (6), N (0x20), B ({ DW_OP_regx, 0x80, 0x80, 0x0c }), N (S (b, "area")), N (0), N (4), F() });

            built = b.BuildSections();
            DwarfImageBuilder::FillSections (built, sections);

            Assert::AreEqual (S_OK, DwarfInfoReader::Read (sections, info, error));
            return info;
        }

        static const CType & Resolve (const CDebugInfo & info, int type)
        {
            while (info.types[type].kind == CType::Kind::Typedef)
            {
                type = info.types[type].target;
            }

            return info.types[type];
        }

        static std::string GetFunctionName (const CDebugInfo & info, int call)
        {
            return info.functions[info.inlinedCalls[call].function].name;
        }

        static std::vector<std::string> GetNames (const CDebugInfo & info, const std::vector<int> & variables)
        {
            std::vector<std::string>  names;



            for (int v : variables)
            {
                names.push_back (info.variables[v].name);
            }

            return names;
        }



        TEST_METHOD (UnitsHaveTheirNamesFilesAndRanges)
        {
            CDebugInfo  info = Build();



            Assert::AreEqual ((size_t) 2, info.units.size());
            Assert::AreEqual (std::string ("calls.c"), info.units[0].name);
            Assert::AreEqual (std::string ("clang"),   info.units[0].producer);
            Assert::AreEqual (std::string ("area.c"),  info.files[info.units[1].file]);
            Assert::AreEqual (0x2100u, info.units[1].ranges[0].begin);
            Assert::AreEqual (0x2120u, info.units[1].ranges[0].end);
        }



        TEST_METHOD (StructHasMembersAndBitFields)
        {
            CDebugInfo  info  = Build();
            int         flags = info.FindType ("flags", CType::Kind::Struct);



            Assert::IsTrue   (flags >= 0);
            Assert::AreEqual (3u, info.types[flags].byteSize);
            Assert::AreEqual ((size_t) 3, info.types[flags].members.size());

            Assert::AreEqual (std::string ("b"), info.types[flags].members[1].name);
            Assert::AreEqual (5u, info.types[flags].members[1].bitSize);
            Assert::AreEqual (3u, info.types[flags].members[1].bitOffset);
            Assert::AreEqual (0u, info.types[flags].members[1].offset);

            Assert::AreEqual (0u, info.types[flags].members[2].bitSize, L"c is not a bit field");
            Assert::AreEqual (1u, info.types[flags].members[2].offset);
            Assert::AreEqual (std::string ("int"), info.types[info.types[flags].members[2].type].name);
        }



        TEST_METHOD (UnionHasOverlappingMembers)
        {
            CDebugInfo  info = Build();
            int         cell = info.FindType ("cell");



            Assert::IsTrue   (info.types[cell].kind == CType::Kind::Union);
            Assert::AreEqual (2u, info.types[cell].byteSize);
            Assert::AreEqual (0u, info.types[cell].members[1].offset);
        }



        TEST_METHOD (EnumHasItsEnumerators)
        {
            CDebugInfo  info  = Build();
            int         color = info.FindType ("color");



            Assert::IsTrue   (info.types[color].kind == CType::Kind::Enum);
            Assert::AreEqual ((size_t) 3, info.types[color].enumerators.size());
            Assert::AreEqual (std::string ("blue"), info.types[color].enumerators[2].name);
            Assert::AreEqual ((int64_t) -1, info.types[color].enumerators[2].value);
        }



        TEST_METHOD (FunctionPointerPointsToAFunctionType)
        {
            CDebugInfo     info    = Build();
            const CType  & pointer = Resolve (info, info.FindType ("handler_t"));
            const CType  * fn      = nullptr;



            Assert::IsTrue   (pointer.kind == CType::Kind::Pointer);
            Assert::AreEqual (2u, pointer.byteSize, L"a pointer without a byte size is 2 bytes");

            fn = &info.types[pointer.target];
            Assert::IsTrue   (fn->kind == CType::Kind::Function);
            Assert::AreEqual (std::string ("int"), info.types[fn->target].name);
            Assert::AreEqual ((size_t) 2, fn->parameterTypes.size());
            Assert::AreEqual (std::string ("unsigned char"), info.types[fn->parameterTypes[1]].name);
        }



        TEST_METHOD (ConstArrayHasTwoDimensions)
        {
            CDebugInfo     info   = Build();
            const CType  & cnst   = Resolve (info, info.FindType ("grid_t"));
            const CType  * array  = nullptr;



            Assert::IsTrue (cnst.kind == CType::Kind::Const);

            array = &info.types[cnst.target];
            Assert::IsTrue   (array->kind == CType::Kind::Array);
            Assert::IsTrue   (array->dimensions == std::vector<uint32_t> { 2, 3 });
            Assert::AreEqual (12u, array->byteSize, L"six 2-byte ints");
        }



        TEST_METHOD (VolatileWrapsItsType)
        {
            CDebugInfo     info = Build();
            const CType  & port = Resolve (info, info.FindType ("port_t"));



            Assert::IsTrue   (port.kind == CType::Kind::Volatile);
            Assert::AreEqual (std::string ("unsigned char"), info.types[port.target].name);
        }



        TEST_METHOD (TypedefChainEndsAtItsBaseType)
        {
            CDebugInfo     info   = Build();
            int            byteT  = info.FindType ("byte_t");
            const CType  & uint8  = info.types[info.types[byteT].target];
            const CType  & base   = Resolve (info, byteT);



            Assert::IsTrue   (info.types[byteT].kind == CType::Kind::Typedef);
            Assert::AreEqual (std::string ("uint8_t"), uint8.name);
            Assert::IsTrue   (base.kind == CType::Kind::Base);
            Assert::IsTrue   (base.encoding == CBaseEncoding::UnsignedChar);
            Assert::AreEqual (1u, base.byteSize);
        }



        TEST_METHOD (StructCanPointToItself)
        {
            CDebugInfo  info = Build();
            int         node = info.FindType ("node");
            int         next = info.types[node].members[1].type;



            Assert::IsTrue   (info.types[next].kind == CType::Kind::Pointer);
            Assert::AreEqual (node, info.types[next].target);
        }



        TEST_METHOD (GlobalHasItsAddressAndDeclaration)
        {
            CDebugInfo  info    = Build();
            int         counter = info.FindGlobal ("counter");



            Assert::IsTrue   (counter >= 0);
            Assert::IsTrue   (info.variables[counter].scope == CVariableScope::Global);
            Assert::AreEqual (std::string ("calls.c"), info.files[info.variables[counter].file]);
            Assert::AreEqual (3u, info.variables[counter].line);
            Assert::IsTrue   (info.variables[counter].location.kind == CLocationKind::Expression);
            Assert::IsTrue   (info.variables[counter].location.expression.pieces[0].kind == CPieceKind::Address);
            Assert::AreEqual (0x60u, info.variables[counter].location.expression.pieces[0].address);
        }



        TEST_METHOD (FileStaticInEachUnitIsFoundByFile)
        {
            CDebugInfo  info  = Build();
            int         calls = info.FindGlobal ("calls.c", "count");
            int         area  = info.FindGlobal ("src\\area.c", "count");



            Assert::IsTrue   (calls >= 0);
            Assert::AreEqual (-1, area, L"a longer path than the unit's does not match");

            area = info.FindGlobal ("area.c", "count");
            Assert::IsTrue   (area >= 0 && area != calls);
            Assert::IsTrue   (info.variables[area].scope == CVariableScope::FileStatic);
            Assert::AreEqual (0x62u, info.variables[calls].location.expression.pieces[0].address);
            Assert::AreEqual (0x64u, info.variables[area].location.expression.pieces[0].address);
            Assert::IsTrue   (info.FindGlobal ("count") >= 0, L"by name alone, the first file static");
            Assert::AreEqual (-1, info.FindGlobal ("total"), L"a local is not a global");
        }



        TEST_METHOD (FunctionHasItsRangeFrameBaseAndParameters)
        {
            CDebugInfo  info = Build();
            int         main = info.FindFunctionAt (0x2005);



            Assert::IsTrue   (main >= 0);
            Assert::AreEqual (std::string ("main"), info.functions[main].name);
            Assert::IsTrue   (info.functions[main].isExternal);
            Assert::IsTrue   (info.functions[main].frameBase.pieces[0].reg.kind == CRegisterKind::Rs);
            Assert::AreEqual ((size_t) 1, info.functions[main].parameters.size());
            Assert::AreEqual (std::string ("argc"), info.variables[info.functions[main].parameters[0]].name);
            Assert::AreEqual (std::string ("area"), info.functions[info.FindFunctionAt (0x2110)].name);
            Assert::AreEqual (-1, info.FindFunctionAt (0x2200));
        }



        TEST_METHOD (ParametersComeFirstThenLocalsInScope)
        {
            CDebugInfo  info = Build();



            Assert::IsTrue (GetNames (info, info.GetVariablesInScopeAt (0x2005)) == std::vector<std::string> { "argc", "total" });
        }



        TEST_METHOD (LocalInANestedBlockIsInScopeOnlyInTheBlock)
        {
            CDebugInfo  info = Build();



            Assert::IsTrue (GetNames (info, info.GetVariablesInScopeAt (0x2015)) == std::vector<std::string> { "argc", "total", "inner" });
            Assert::IsTrue (GetNames (info, info.GetVariablesInScopeAt (0x2025)) == std::vector<std::string> { "argc", "total" });
        }



        TEST_METHOD (LocalWithALocationListHasItsEntries)
        {
            CDebugInfo  info  = Build();
            int         total = info.GetVariablesInScopeAt (0x2005)[1];



            Assert::IsTrue   (info.variables[total].location.kind == CLocationKind::List);
            Assert::AreEqual ((size_t) 1, info.variables[total].location.list.entries.size());
            Assert::AreEqual (0x2004u, info.variables[total].location.list.entries[0].begin, L"offset from the unit's low_pc");
            Assert::AreEqual (0x2020u, info.variables[total].location.list.entries[0].end);
        }



        TEST_METHOD (InlinedCallInsideAnInlinedCall)
        {
            CDebugInfo        info  = Build();
            std::vector<int>  chain = info.GetInlineChainAt (0x2035);



            Assert::AreEqual ((size_t) 2, chain.size());
            Assert::AreEqual (std::string ("square"), GetFunctionName (info, chain[0]));
            Assert::AreEqual (std::string ("twice"),  GetFunctionName (info, chain[1]));
            Assert::AreEqual (20u, info.inlinedCalls[chain[0]].callLine);
            Assert::AreEqual (5u,  info.inlinedCalls[chain[0]].callColumn);
            Assert::AreEqual (7u,  info.inlinedCalls[chain[1]].callLine);
            Assert::AreEqual (std::string ("calls.c"), info.files[info.inlinedCalls[chain[1]].callFile]);

            Assert::IsTrue (GetNames (info, info.GetVariablesInScopeAt (0x2035, chain[0])) == std::vector<std::string> { "x" });
            Assert::IsTrue (GetNames (info, info.GetVariablesInScopeAt (0x2035, chain[1])) == std::vector<std::string> { "t" });
            Assert::IsTrue (info.variables[info.GetVariablesInScopeAt (0x2035, chain[1])[0]].location.expression.pieces[0].reg.kind == CRegisterKind::Y);
        }



        //  llvm-mos writes no concrete DIE for a local the optimizer removed,
        //  so the concrete block has none; the abstract block's local is in
        //  scope with no location.
        TEST_METHOD (AnInlinedLocalWithNoConcreteDieIsOptimizedOut)
        {
            CDebugInfo        info  = Build();
            std::vector<int>  chain = info.GetInlineChainAt (0x2034);
            std::vector<int>  scope;



            Assert::AreEqual ((size_t) 2, chain.size());
            scope = info.GetVariablesInScopeAt (0x2034, chain[1]);

            Assert::IsTrue (GetNames (info, scope) == std::vector<std::string> { "t", "k" });
            Assert::IsTrue (info.variables[scope[1]].location.kind == CLocationKind::None, L"no location: optimized out");
            Assert::IsTrue (GetNames (info, info.GetVariablesInScopeAt (0x2035, chain[1])) == std::vector<std::string> { "t" }, L"outside the block");
        }



        TEST_METHOD (InlineChainFollowsTheRangeList)
        {
            CDebugInfo        info = Build();
            std::vector<int>  chain;



            chain = info.GetInlineChainAt (0x2052);
            Assert::AreEqual ((size_t) 1, chain.size(), L"in square's second range, outside twice");
            Assert::AreEqual ((size_t) 2, info.inlinedCalls[chain[0]].ranges.size());
            Assert::AreEqual (0x2050u, info.inlinedCalls[chain[0]].ranges[1].begin);
            Assert::AreEqual (0x2058u, info.inlinedCalls[chain[0]].ranges[1].end);

            Assert::IsTrue (info.GetInlineChainAt (0x2045).empty(), L"between the ranges");
        }



        TEST_METHOD (UnsupportedTagBecomesAnUnsupportedTypeAndIsCounted)
        {
            CDebugInfo  info  = Build();
            int         weird = info.FindGlobal ("weird");



            Assert::IsTrue   (info.types[info.variables[weird].type].kind == CType::Kind::Unsupported);
            Assert::AreEqual (0x42u, info.types[info.variables[weird].type].dwarfTag);
            Assert::AreEqual ((size_t) 1, info.GetSkippedCount(), L"the call site is not counted");
        }



        TEST_METHOD (TypeByName)
        {
            CDebugInfo  info = Build();



            Assert::IsTrue   (info.FindType ("int") >= 0);
            Assert::AreEqual (-1, info.FindType ("long"));
            Assert::AreEqual (-1, info.FindType ("flags", CType::Kind::Union));
        }



        TEST_METHOD (NoDebugInfoFails)
        {
            HRESULT        hr       = S_OK;
            DwarfSections  sections;
            CDebugInfo     info;
            std::string    error;



            hr = DwarfInfoReader::Read (sections, info, error);
            Assert::IsTrue (FAILED (hr));
            Assert::IsFalse (error.empty());
        }
    };
}
