#include "Pch.h"

#include "Ca65Fixture.h"
#include "Cc65/Cc65ExprOp.h"
#include "Cc65/Cc65ObjectReader.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ca65ObjectTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ca65ObjectTests
    //
    //  The object file ca65 assembles to: imports, exports, sections, tables
    //  and assertions, read back with the object reader.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ca65ObjectTests)
    {
    public:

        TEST_METHOD (AnImportIsInTheObject)
        {
            Cc65Object  object = AssembleObject (" .import cout\n .importzp ptr\n jsr cout\n sta ptr\n");



            Assert::AreEqual ((size_t) 2, object.imports.size());
            Assert::AreEqual (std::string ("cout"), object.GetString (object.imports[0].name));
            Assert::AreEqual (Cc65Format::kAddressAbsolute, object.imports[0].addressSize);
            Assert::AreEqual (std::string ("ptr"), object.GetString (object.imports[1].name));
            Assert::AreEqual (Cc65Format::kAddressZeroPage, object.imports[1].addressSize);
        }



        TEST_METHOD (AnImportThatIsNotUsedIsLeftOut)
        {
            Cc65Object  object = AssembleObject (" .import unused\n .forceimport forced\n nop\n");



            Assert::AreEqual ((size_t) 1, object.imports.size());
            Assert::AreEqual (std::string ("forced"), object.GetString (object.imports[0].name));
        }



        TEST_METHOD (AGlobalThatIsNotDefinedIsAnImport)
        {
            Cc65Object  object = AssembleObject (" .global there\n jmp there\n");



            Assert::AreEqual ((size_t) 1, object.imports.size());
            Assert::IsTrue (object.exports.empty());
        }



        TEST_METHOD (ALabelIsExportedAsASectionOffset)
        {
            Cc65Object            object = AssembleObject (" .export start\n nop\nstart: rts\n");
            const Cc65Symbol    & symbol = object.exports.at (0);
            const Cc65ExprNode  & root   = object.exprs.at ((size_t) symbol.expr);



            Assert::AreEqual (std::string ("start"), object.GetString (symbol.name));
            Assert::IsTrue ((symbol.flags & Cc65Format::kSymbolIsExpr) != 0);
            Assert::IsTrue ((symbol.flags & Cc65Format::kSymbolIsLabel) != 0);
            Assert::AreEqual ((Byte) 0x01, root.op);
            Assert::AreEqual (Cc65Format::kExprSection, object.exprs.at ((size_t) root.left).op);
            Assert::AreEqual ((uint32_t) 0, object.exprs.at ((size_t) root.left).number);
            Assert::AreEqual (1, object.exprs.at ((size_t) root.right).value);
        }



        TEST_METHOD (AConstantIsExportedAsAValue)
        {
            Cc65Object  object = AssembleObject (" .export limit = $1234\n");



            Assert::AreEqual ((size_t) 1, object.exports.size());
            Assert::IsTrue ((object.exports[0].flags & Cc65Format::kSymbolIsExpr) == 0);
            Assert::AreEqual ((uint32_t) 0x1234, object.exports[0].value);
        }



        TEST_METHOD (AnExportHasTheAddressSizeAfterItsName)
        {
            Cc65Object  object = AssembleObject (" .export wide: abs, plain, set: abs = 1\n .global shared: abs\nwide = $45\nplain = $45\nshared = $45\n");



            Assert::AreEqual ((size_t) 4, object.exports.size());

            for (const Cc65Symbol & symbol : object.exports)
            {
                Assert::AreEqual (object.GetString (symbol.name) == "plain" ? Cc65Format::kAddressZeroPage : Cc65Format::kAddressAbsolute,
                                  symbol.addressSize,
                                  TextEncoding::NarrowToWide (object.GetString (symbol.name)).c_str());
            }
        }



        TEST_METHOD (AnAbsoluteSymbolExportedAsZeroPageIsAWarning)
        {
            AssemblerOptions  options = {};
            AssemblyResult    result;



            result                   = Ca65Fixture::AssembleObject (" .exportzp far\nfar = $1234\n", options);

            Assert::IsTrue (result.success);
            Assert::AreEqual ((size_t) 1, result.warnings.size());
            Assert::AreEqual (std::string ("Symbol is absolute but is exported as zero page: far"), result.warnings[0].message);
        }



        TEST_METHOD (AnyOtherSegmentIsASectionAfterTheStandardOnes)
        {
            Cc65Object  object = AssembleObject (" .segment \"HGR\": zeropage\n .word 1\n");



            Assert::AreEqual ((size_t) 7, object.sections.size());
            Assert::AreEqual (std::string ("BSS"),  object.GetString (object.sections[2].name));
            Assert::AreEqual (std::string ("DATA"), object.GetString (object.sections[3].name));
            Assert::AreEqual (std::string ("NULL"), object.GetString (object.sections[5].name));
            Assert::AreEqual (std::string ("HGR"),  object.GetString (object.sections[6].name));
            Assert::AreEqual ((uint32_t) 2, object.sections[6].size);
            Assert::AreEqual (Cc65Format::kAddressZeroPage, object.sections[6].addressSize);
        }



        TEST_METHOD (AnAddressInAnotherSegmentIsAnExpression)
        {
            Cc65Object            object  = AssembleObject (" .data\nvalue: .byte 1\n .code\n lda value\n");
            const Cc65Fragment  & operand = object.sections[0].fragments.at (1);



            Assert::AreEqual (Cc65Format::kFragmentExpr, operand.type);
            Assert::AreEqual ((Byte) 2, operand.exprBytes);
            Assert::AreEqual (Cc65Format::kExprSection, object.exprs.at ((size_t) operand.expr).op);
            Assert::AreEqual ((uint32_t) 3, object.exprs.at ((size_t) operand.expr).number);
        }



        TEST_METHOD (ABranchInOneSegmentIsBytes)
        {
            Cc65Object            object = AssembleObject ("loop: nop\n bne loop\n");
            const Cc65Fragment  & branch = object.sections[0].fragments.at (1);



            Assert::AreEqual (Cc65Format::kFragmentLiteral, branch.type);
            Assert::IsTrue (std::vector<Byte> { 0xD0, 0xFD } == branch.bytes);
        }



        TEST_METHOD (ReservedBytesAreAFillFragment)
        {
            Cc65Object  object = AssembleObject (" .bss\n .res 16\n .res 2, $FF\n");



            Assert::AreEqual (Cc65Format::kFragmentFill, object.sections[2].fragments.at (0).type);
            Assert::AreEqual ((uint32_t) 16, object.sections[2].fragments[0].fillCount);
            Assert::AreEqual (Cc65Format::kFragmentLiteral, object.sections[2].fragments.at (1).type);
            Assert::AreEqual ((size_t) 2, object.sections[2].fragments[1].bytes.size());
        }



        TEST_METHOD (AnAlignmentIsOnTheSection)
        {
            Cc65Object  object = AssembleObject (" .rodata\n .byte 1\n .align 8\n");



            Assert::AreEqual ((uint32_t) 8, object.sections[1].alignment);
            Assert::AreEqual (Cc65Format::kFragmentFill, object.sections[1].fragments.at (1).type);
            Assert::AreEqual ((uint32_t) 7, object.sections[1].fragments[1].fillCount);
        }



        TEST_METHOD (AlignmentsInOneSegmentCombine)
        {
            Assert::AreEqual ((uint32_t) 24, AssembleObject (" .align 3\n .align 8\n nop\n").sections[0].alignment);
            Ca65Fixture::AssertError (" .align 3\n nop\n .align $8000\n", 3, "combine to 98304");
        }



        TEST_METHOD (AConstructorIsAnExportWithItsTable)
        {
            Cc65Object  object = AssembleObject ("init: rts\n .constructor init, 5\n");



            Assert::AreEqual ((size_t) 1, object.exports.size());
            Assert::AreEqual ((uint32_t) 1, object.exports[0].flags & Cc65Format::kSymbolCondesMask);
            Assert::IsTrue (std::vector<Byte> { 0x04 } == object.exports[0].condes);
        }



        TEST_METHOD (CondesTakesATypeAndAPriority)
        {
            Cc65Object  object = AssembleObject ("init: rts\n .condes init, destructor\n .condes init, 2, 1\n");



            Assert::IsTrue (std::vector<Byte> { 0x26, 0x40 } == object.exports.at (0).condes);
        }



        TEST_METHOD (EveryAssertionIsInTheObject)
        {
            Cc65Object  object = AssembleObject (" .import far\n .assert far < 9, error, \"first\"\n .assert 0, ldwarning\n .assert 1, warning\n");



            Assert::AreEqual ((size_t) 3, object.assertions.size());
            Assert::AreEqual (std::string ("first"), object.GetString (object.assertions[0].message));
            Assert::AreEqual ((uint32_t) 1, object.assertions[0].action);
            Assert::AreEqual (std::string ("Assertion failed"), object.GetString (object.assertions[1].message));
            Assert::AreEqual ((uint32_t) 2, object.assertions[1].action);
            Assert::AreEqual ((uint32_t) 0, object.assertions[2].action);
        }



        TEST_METHOD (AFragmentHasItsSourceLine)
        {
            Cc65Object  object = AssembleObject (" nop\n\n rts\n");



            Assert::AreEqual ((size_t) 2, object.sections[0].fragments.size());
            Assert::AreEqual ((uint32_t) 3, object.lineInfos.at (object.sections[0].fragments[1].lineInfos.at (0)).line);
            Assert::AreEqual (std::string ("game.s"), object.GetString (object.files.at (0).name));
        }



        TEST_METHOD (AFailedConstantAssertionIsReportedHereToo)
        {
            AssemblerOptions  options = {};
            AssemblyResult    result;



            result                   = Ca65Fixture::AssembleObject (" .assert 0, error, \"never\"\n", options);

            Assert::IsFalse (result.success);
            Assert::AreEqual (std::string ("Assertion failed: never"), result.errors.at (0).message);
        }



        TEST_METHOD (AnAddressDoesNotFitInOneByte)
        {
            AssemblerOptions  options = {};
            AssemblyResult    result;



            result                   = Ca65Fixture::AssembleObject (" .import far\n lda #far\n", options);

            Assert::IsFalse (result.success);
        }



        TEST_METHOD (ABankIsAnExpressionForTheLinker)
        {
            Cc65Object            object  = AssembleObject ("here: nop\n .word .bank (here)\n .byte .bank (5)\n");
            const Cc65Fragment  & address = object.sections[0].fragments.at (1);
            const Cc65Fragment  & number  = object.sections[0].fragments.at (2);



            Assert::AreEqual (Cc65Format::kFragmentExpr, address.type);
            Assert::AreEqual (Cc65ExprOp::kBank, object.exprs.at ((size_t) address.expr).op);
            Assert::AreEqual (Cc65ExprOp::kBank, object.exprs.at ((size_t) number.expr).op);
        }



        TEST_METHOD (DebugInfoIsInTheObjectWhenAskedFor)
        {
            Cc65Object  plain = AssembleObject (kDebugSource);
            Cc65Object  debug = AssembleObject (kDebugSource, true);



            Assert::IsTrue ((plain.flags & Cc65Format::kFlagDebugInfo) == 0);
            Assert::IsTrue (plain.debugSymbols.empty());
            Assert::IsTrue (plain.scopes.empty());
            Assert::IsTrue (plain.spans.empty());

            Assert::IsTrue ((debug.flags & Cc65Format::kFlagDebugInfo) != 0);
            Assert::IsFalse (debug.debugSymbols.empty());
            Assert::IsFalse (debug.spans.empty());
        }



        TEST_METHOD (ALabelIsADebugSymbol)
        {
            Cc65Object          object = AssembleObject (kDebugSource, true);
            const Cc65Symbol  & start  = FindDebugSymbol (object, "start");
            const Cc65Symbol  & sub    = FindDebugSymbol (object, "sub");



            Assert::IsTrue ((start.flags & Cc65Format::kSymbolIsLabel) != 0);
            Assert::IsTrue ((start.flags & Cc65Format::kSymbolIsExport) != 0);
            Assert::AreEqual ((uint32_t) 0, start.exportId);
            Assert::AreEqual ((size_t) 1, start.definitionLines.size());
            Assert::AreEqual ((uint32_t) 6, object.lineInfos.at (start.definitionLines[0]).line);

            Assert::IsTrue ((sub.flags & Cc65Format::kSymbolIsExport) == 0);
            Assert::IsTrue ((sub.flags & Cc65Format::kSymbolHasSize) != 0);
            Assert::AreEqual ((uint32_t) 3, sub.size);
        }



        TEST_METHOD (AProcIsAScopeWithItsSize)
        {
            Cc65Object  object = AssembleObject (kDebugSource, true);



            Assert::AreEqual ((size_t) 2, object.scopes.size());
            Assert::AreEqual (Cc65Format::kScopeFile, object.scopes[0].type);
            Assert::AreEqual ((uint32_t) 9, object.scopes[0].size);

            Assert::AreEqual (Cc65Format::kScopeScope, object.scopes[1].type);
            Assert::AreEqual (std::string ("sub"), object.GetString (object.scopes[1].name));
            Assert::AreEqual (Cc65Format::kScopeHasSize | Cc65Format::kScopeHasLabel, object.scopes[1].flags);
            Assert::AreEqual ((uint32_t) 3, object.scopes[1].size);
            Assert::AreEqual ((uint32_t) 1, object.scopes[1].lexicalLevel);
            Assert::AreEqual ((size_t) 1, object.scopes[1].spans.size());
            Assert::AreEqual ((uint32_t) 2, object.spans.at (object.scopes[1].spans[0]).offset);
            Assert::AreEqual ((uint32_t) 3, object.spans.at (object.scopes[1].spans[0]).size);
        }



        TEST_METHOD (AScopeWithNoBytesHasNoSize)
        {
            Cc65Object  object = AssembleObject (" .scope empty\nlimit = 4\n .endscope\n nop\n", true);



            Assert::AreEqual ((size_t) 2, object.scopes.size());
            Assert::AreEqual ((uint32_t) 0, object.scopes[1].flags);
            Assert::IsTrue (object.scopes[1].spans.empty());
        }



        TEST_METHOD (ALineHasTheColumnOfItsFirstToken)
        {
            Cc65Object            object = AssembleObject (kDebugSource, true);
            const Cc65LineInfo  & label  = FindLine (object, 6, Cc65Format::kLineAssembler);
            const Cc65LineInfo  & data   = FindLine (object, 11, Cc65Format::kLineAssembler);



            Assert::AreEqual ((uint32_t) 0, label.column);
            Assert::AreEqual ((uint32_t) 2, data.column);
            Assert::AreEqual ((size_t) 1, label.spans.size());
            Assert::AreEqual ((uint32_t) 2, object.spans.at (label.spans[0]).size);
        }



        TEST_METHOD (ALineOfAMacroBodyHasTheMacroType)
        {
            Cc65Object            object = AssembleObject (kDebugSource, true);
            const Cc65LineInfo  & body   = FindLine (object, 3, Cc65Format::kLineMacro | (1u << Cc65Format::kLineDepthShift));
            const Cc65LineInfo  & call   = FindLine (object, 8, Cc65Format::kLineAssembler);



            Assert::AreEqual ((size_t) 1, body.spans.size());
            Assert::AreEqual ((uint32_t) 1, object.spans.at (body.spans[0]).size);
            Assert::AreEqual ((uint32_t) 2, object.spans.at (call.spans[0]).size);
        }



        TEST_METHOD (ADataLineHasTheTypeOfItsValues)
        {
            static constexpr char  kTwoWords[] = { (char) 0x80, 0x02, 0x21 };
            Cc65Object             object      = AssembleObject (kDebugSource, true);
            const Cc65LineInfo   & data        = FindLine (object, 11, Cc65Format::kLineAssembler);
            const Cc65Span       & span        = object.spans.at (data.spans.at (0));



            Assert::AreEqual ((uint32_t) 4, span.size);
            Assert::AreEqual (std::string (kTwoWords, sizeof (kTwoWords)), object.GetString (span.type));
        }



        TEST_METHOD (AFileOptionIsInTheObject)
        {
            static constexpr Byte  kAuthor = 1;
            Cc65Object             object  = AssembleObject (" .fileopt author, \"Somebody\"\n nop\n");
            bool                   found   = false;



            for (const Cc65Option & option : object.options)
            {
                found = found || (option.type == kAuthor && object.GetString (option.value) == "Somebody");
            }

            Assert::IsTrue (found);
        }



        TEST_METHOD (AFileOptionNeedsItsText)
        {
            AssemblerOptions  options = {};




            Assert::IsFalse (Ca65Fixture::AssembleObject (" .fileopt author\n", options).success);
            Assert::IsFalse (Ca65Fixture::AssembleObject (" .fileopt 256, \"text\"\n", options).success);
        }



        TEST_METHOD (TheListingHasRelocatableAddresses)
        {
            AssemblerOptions  options = {};
            AssemblyResult    result;



            options.ca65.sourceName  = "game.s";
            options.generateListing  = true;

            result = Ca65Fixture::AssembleObject (" .import there\n lda #1\n jmp there\n .res 2\n .org $300\nhere: rts\n", options);

            Assert::IsTrue (result.success, TextEncoding::NarrowToWide (Ca65Fixture::FormatErrors (result)).c_str());
            Assert::AreEqual ((size_t) 11, result.listingRows.size());
            Assert::AreEqual (std::string ("Main file   : game.s"),               result.listingRows[1]);
            Assert::AreEqual (std::string ("000000r 1                .import there"), result.listingRows[4]);
            Assert::AreEqual (std::string ("000000r 1  A9 01         lda #1"),     result.listingRows[5]);
            Assert::AreEqual (std::string ("000002r 1  4C rr rr      jmp there"),  result.listingRows[6]);
            Assert::AreEqual (std::string ("000005r 1  xx xx         .res 2"),     result.listingRows[7]);
            Assert::AreEqual (std::string ("000300  1  60           here: rts"),   result.listingRows[9]);
        }



        TEST_METHOD (AListingLineHasAtMostTwelveBytes)
        {
            AssemblerOptions  options = {};
            AssemblyResult    result;



            options.generateListing  = true;

            result = Ca65Fixture::AssembleObject (" .byte 1,2,3,4,5,6,7,8,9,10,11,12,13,14\n", options);

            Assert::IsTrue (result.success);
            Assert::AreEqual ((size_t) 8, result.listingRows.size());
            Assert::AreEqual (std::string ("000004r 1  05 06 07 08  "), result.listingRows[5]);
            Assert::AreEqual (std::string ("000008r 1  09 0A 0B 0C  "), result.listingRows[6]);
            Assert::AreEqual (std::string ("00000Dr 1               "), result.listingRows[7]);
        }



        TEST_METHOD (TheLastExportSetsTheSize)
        {
            Cc65Object  object = AssembleObject (" .export one\none = $45\n .export one: abs\n .export two: abs\ntwo = $45\n .export two\n");



            Assert::AreEqual ((size_t) 2, object.exports.size());
            Assert::AreEqual (Cc65Format::kAddressAbsolute, object.exports[0].addressSize);
            Assert::AreEqual (Cc65Format::kAddressZeroPage, object.exports[1].addressSize);
        }



        TEST_METHOD (OneSymbolHasOneAddressSize)
        {
            static constexpr const char  * kSources[] =
            {
                " .import one: zp\n .import one: abs\n",
                " .export one: abs\n .export one\none = 1\n",
                " .global one\n .export one: zp\none = 1\n",
                " .global one: zp\n .global one: abs\n",
                " .import one\n .global one: zp\n",
                " .segment \"ZEROPAGE\"\n .import one\n .code\n .import one\n",
                " .export one: abs\n .constructor one\none: nop\n",
            };



            for (const char * source : kSources)
            {
                AssemblyResult  result = Ca65Fixture::AssembleObject (source);

                Assert::IsFalse (result.success, TextEncoding::NarrowToWide (source).c_str());
                Assert::AreEqual (std::string ("Symbol was declared with another address size: one"), result.errors.at (0).message);
            }
        }



        TEST_METHOD (AnImportHasTheAddressSizeOfItsSegment)
        {
            Cc65Object  object = AssembleObject (" .zeropage\n .import one\n .code\n lda one\n");



            Assert::AreEqual ((size_t) 1, object.imports.size());
            Assert::AreEqual (Cc65Format::kAddressZeroPage, object.imports[0].addressSize);
        }



        TEST_METHOD (AnExportHasTheSizeOfASymbolDefinedLater)
        {
            Cc65Object  object = AssembleObject (" .export one\none = two\ntwo = 5\n");



            Assert::AreEqual ((size_t) 1, object.exports.size());
            Assert::AreEqual (Cc65Format::kAddressZeroPage, object.exports[0].addressSize);
        }



        TEST_METHOD (AnIncludedFileHasItsSizeAndTime)
        {
            AssemblerOptions  options = {};
            MockFileReader    reader;
            Cc65Object        object;



            reader.files["one.inc"]  = " nop\n";
            reader.files["two.bin"]  = "12345";
            reader.modified          = 1000;
            options.fileReader       = &reader;
            object                   = AssembleObject (" .include \"one.inc\"\n .incbin \"two.bin\"\n", false, options);

            Assert::AreEqual ((size_t) 3, object.files.size());
            Assert::AreEqual (std::string ("one.inc"), object.GetString (object.files[1].name));
            Assert::AreEqual ((uint32_t) 5,            object.files[1].size);
            Assert::AreEqual ((uint32_t) 1000,         object.files[1].modified);
            Assert::AreEqual (std::string ("two.bin"), object.GetString (object.files[2].name));
            Assert::AreEqual ((uint32_t) 5,            object.files[2].size);
            Assert::AreEqual ((uint32_t) 1000,         object.files[2].modified);
        }



        //  ca65 has an entry for each time too, and separate lines.
        TEST_METHOD (AFileHasAnEntryForEachTimeItIsIncluded)
        {
            AssemblerOptions       options = {};
            MockFileReader         reader;
            Cc65Object             object;
            std::vector<uint32_t>  files;



            reader.files["one.inc"] = " nop\n";
            reader.files["two.bin"] = "12";
            options.fileReader      = &reader;
            object                  = AssembleObject (" .include \"one.inc\"\n .incbin \"two.bin\"\n .include \"one.inc\"\n", true, options);

            Assert::AreEqual ((size_t) 4, object.files.size());
            Assert::AreEqual (std::string ("one.inc"), object.GetString (object.files[1].name));
            Assert::AreEqual (std::string ("two.bin"), object.GetString (object.files[2].name));
            Assert::AreEqual (std::string ("one.inc"), object.GetString (object.files[3].name));

            for (const Cc65LineInfo & line : object.lineInfos)
            {
                if (line.file != 0)
                {
                    files.push_back (line.file);
                    Assert::AreEqual ((size_t) 1, line.spans.size());
                }
            }

            Assert::IsTrue (files == std::vector<uint32_t> { 1, 3 });
        }



        TEST_METHOD (DebuginfoTurnsDebugInfoOnAndOff)
        {
            Assert::IsTrue ((AssembleObject (" .debuginfo on\n nop\n").flags & Cc65Format::kFlagDebugInfo) != 0);
            Assert::IsTrue ((AssembleObject (" .debuginfo off\n nop\n", true).flags & Cc65Format::kFlagDebugInfo) == 0);
        }



        TEST_METHOD (ALineOfARepeatHasItsBytes)
        {
            Cc65Object            object = AssembleObject (" .repeat 2\n nop\n .endrepeat\n rts\n", true);
            const Cc65LineInfo  & body   = FindLine (object, 2, 1u << Cc65Format::kLineDepthShift);
            const Cc65LineInfo  & end    = FindLine (object, 3, Cc65Format::kLineAssembler);



            Assert::AreEqual ((size_t) 2, body.spans.size());
            Assert::AreEqual ((uint32_t) 2, object.spans.at (end.spans.at (0)).size);
        }



        TEST_METHOD (AMacroLineCanStartWithAParameter)
        {
            Cc65Object            object = AssembleObject (".macro run code\n code\n.endmacro\n run nop\n", true);
            const Cc65LineInfo  & body   = FindLine (object, 2, Cc65Format::kLineMacro | (1u << Cc65Format::kLineDepthShift));



            Assert::AreEqual ((uint32_t) 1, object.spans.at (body.spans.at (0)).size);
        }

    private:

        static constexpr char  kDebugSource[] =
            " .export start\n"
            ".macro two\n"
            " nop\n"
            " nop\n"
            ".endmacro\n"
            "start: lda #1\n"
            ".proc sub\n"
            " two\n"
            " rts\n"
            ".endproc\n"
            "  .word start, sub\n";

        static const Cc65Symbol & FindDebugSymbol (const Cc65Object & object, const std::string & name)
        {
            const Cc65Symbol  * found = nullptr;



            for (const Cc65Symbol & symbol : object.debugSymbols)
            {
                if (object.GetString (symbol.name) == name)
                {
                    found = &symbol;
                }
            }

            Assert::IsNotNull (found, TextEncoding::NarrowToWide (name).c_str());

            return *found;
        }



        static const Cc65LineInfo & FindLine (const Cc65Object & object, uint32_t line, uint32_t type)
        {
            const Cc65LineInfo  * found = nullptr;



            for (const Cc65LineInfo & info : object.lineInfos)
            {
                if (info.line == line && info.type == type)
                {
                    found = &info;
                }
            }

            Assert::IsNotNull (found);

            return *found;
        }



        static Cc65Object AssembleObject (const std::string & source, bool hasDebugInfo = false, AssemblerOptions options = {})
        {
            AssemblyResult  result;
            Cc65Object      object;
            std::string     error;



            options.ca65.sourceName  = "game.s";
            options.debugInfo        = hasDebugInfo;

            result = Ca65Fixture::AssembleObject (source, options);

            Assert::IsTrue (result.success, TextEncoding::NarrowToWide (Ca65Fixture::FormatErrors (result)).c_str());
            Assert::IsTrue (Cc65ObjectReader::TryRead (result.bytes, object, error), TextEncoding::NarrowToWide (error).c_str());

            return object;
        }
    };
}
