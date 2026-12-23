#include "Pch.h"

#include "Cc65/Cc65ExprOp.h"
#include "Cc65/Configs/Ld65BuiltInConfigs.h"
#include "Cc65/Ld65ConfigParser.h"
#include "Cc65/Ld65Report.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ld65ConfigTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ld65ConfigTests
    //
    //  The linker configuration's blocks and attributes, and the errors with
    //  their lines.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ld65ConfigTests)
    {
    public:

        TEST_METHOD (AMemoryAreaHasEachAttribute)
        {
            Ld65Config              config = Parse ("MEMORY { MAIN: start=$0803, size=$9600 - $803, type=ro, file=%O, fill=yes, fillval=$EA, define=yes, bank=3; }");
            const Ld65MemoryArea  & area   = config.areas.at (0);



            Assert::AreEqual (std::string ("MAIN"), area.name);
            Assert::AreEqual (0x803,  GetConstant (config, area.start));
            Assert::AreEqual (0x8DFD, GetConstant (config, area.size));
            Assert::AreEqual (3,      GetConstant (config, area.bank));
            Assert::AreEqual ((Byte) 0xEA, area.fillValue);
            Assert::AreEqual (std::string ("game"), config.files.at (area.file));
            Assert::IsTrue (area.isReadOnly);
            Assert::IsTrue (area.isFilled);
            Assert::IsTrue (area.isDefined);
        }



        TEST_METHOD (ASegmentHasEachAttribute)
        {
            Ld65Config                    config = Parse ("MEMORY { A: start=0, size=9; B: start=9, size=9; }\n"
                                                          "SEGMENTS { DATA: load=A, run=B, type=rw, align=$100, align_load=4, define=yes, optional=yes, fillval=7;\n"
                                                          "           BSS:  load=B, type=bss, start=$12;\n"
                                                          "           TAIL: load=B, type=overwrite, offset=3; }");
            const Ld65SegmentPlacement  & data   = config.segments.at (0);
            const Ld65SegmentPlacement  & bss    = config.segments.at (1);
            const Ld65SegmentPlacement  & tail   = config.segments.at (2);



            Assert::AreEqual ((size_t) 0, data.loadArea);
            Assert::AreEqual ((size_t) 1, data.runArea);
            Assert::AreEqual ((uint32_t) 0x100, data.align);
            Assert::AreEqual ((uint32_t) 4,     data.loadAlign);
            Assert::AreEqual ((Byte) 7,         data.fillValue);
            Assert::IsTrue (data.hasAlign && data.hasLoadAlign && data.hasFillValue && data.isDefined && data.isOptional);
            Assert::IsTrue (data.type == Ld65SegmentType::ReadWrite);
            Assert::IsTrue (bss.type == Ld65SegmentType::Bss && bss.hasStart);
            Assert::AreEqual ((uint32_t) 0x12, bss.address);
            Assert::AreEqual ((size_t) 1, bss.runArea);
            Assert::IsTrue (tail.type == Ld65SegmentType::Overwrite && tail.hasOffset);
            Assert::AreEqual ((uint32_t) 3, tail.address);
        }



        TEST_METHOD (KeywordsHaveAnyCaseAndSeparatorsAreOptional)
        {
            Ld65Config  config = Parse ("memory { # the areas\n Main: Start $10 Size = 5 FILL = True; }\nSegments { Code: LOAD = Main; }");



            Assert::AreEqual (std::string ("Main"), config.areas.at (0).name);
            Assert::IsTrue (config.areas.at (0).isFilled);
            Assert::AreEqual ((size_t) 1, config.segments.size());
        }



        TEST_METHOD (AreasWithOnePathShareAFile)
        {
            Ld65Config  config = Parse ("MEMORY { A: start=0, size=9, file=%O; B: start=0, size=9, file=\"%O.b\"; C: start=0, size=9; D: start=0, size=9, file=\"\"; }\n"
                                        "FILES { %O: format=bin; \"%O.b\": format=binary; }");



            Assert::AreEqual (config.areas[0].file, config.areas[2].file);
            Assert::AreEqual (std::string ("game.b"), config.files.at (config.areas[1].file));
            Assert::AreEqual (std::string(), config.files.at (config.areas[3].file));
        }



        TEST_METHOD (TheStartAddressIsFromTheCommandLineOrTheDefault)
        {
            const char                  * text     = "FEATURES { STARTADDRESS: default=$2000; }\nMEMORY { A: start=%S, size=$BF00-%S; }";
            Ld65Config                    config   = Parse (text);
            Ld65ConfigParser::Settings    settings = GetSettings();
            Ld65Report                    report;



            Assert::AreEqual (0x2000, GetConstant (config, config.areas.at (0).start));
            Assert::AreEqual (0x9F00, GetConstant (config, config.areas.at (0).size));

            settings.hasStartAddress = true;
            settings.startAddress    = 0x4000;
            config                   = Ld65Config();

            Assert::IsTrue (Ld65ConfigParser::TryParse (text, settings, config, report));
            Assert::AreEqual (0x4000, GetConstant (config, config.areas.at (0).start));
        }



        TEST_METHOD (ACondesEntryHasEachAttribute)
        {
            Ld65Config               config = Parse ("FEATURES { CONDES: type=destructor, label=table, count=total, segment=ONCE, order=decreasing, import=caller; }");
            const Ld65CondesTable  & table  = config.condes.at (1);



            Assert::AreEqual (std::string ("table"),  table.label);
            Assert::AreEqual (std::string ("total"),  table.countLabel);
            Assert::AreEqual (std::string ("ONCE"),   table.segment);
            Assert::AreEqual (std::string ("caller"), table.import);
            Assert::IsTrue (table.isDecreasing);
        }



        TEST_METHOD (SymbolsAreExportsWeakSymbolsAndImports)
        {
            Ld65Config  config = Parse ("SYMBOLS { stack: type=weak, value=$800; ptr: type=export, value=stack+2, addrsize=zp; start: type=import; }");



            Assert::AreEqual ((size_t) 2, config.symbols.size());
            Assert::IsTrue (config.symbols[0].isWeak);
            Assert::IsFalse (config.symbols[1].isWeak);
            Assert::AreEqual (Cc65Format::kAddressZeroPage, config.symbols[1].addressSize);
            Assert::AreEqual (std::string ("start"), config.module.GetString (config.module.imports.back().name));
        }



        TEST_METHOD (EachErrorHasItsLine)
        {
            struct Case
            {
                const char  * text;
                int           line;
                const char  * message;
            };

            static constexpr Case  kCases[] =
            {
                { "",                                                                               1, "Expected one of MEMORY" },
                { "OTHER { }",                                                                      1, "Expected one of MEMORY" },
                { "MEMORY { }",                                                                     1, "The configuration has no memory areas" },
                { "SEGMENTS { A: load=B; }",                                                        1, "SEGMENTS must be after MEMORY" },
                { "MEMORY {\n A: start=1;\n}",                                                      2, "\"A\" has no SIZE attribute" },
                { "MEMORY {\n A: size=1;\n}",                                                       2, "\"A\" has no START attribute" },
                { "MEMORY {\n A: start=1, size=1;\n A: start=1, size=1;\n}",                        3, "The memory area \"A\" is defined twice" },
                { "MEMORY {\n A: start=1, start=2;\n}",                                             2, "The attribute \"START\" is given twice" },
                { "MEMORY {\n A: color=1;\n}",                                                      2, "Unknown attribute \"COLOR\" of a memory area" },
                { "MEMORY {\n A: start=1, size=1, fillval=256;\n}",                                 2, "The value must be from $0 to $FF" },
                { "MEMORY {\n A: start=1, size=1, fill=x;\n}",                                      2, "Expected one of" },
                { "MEMORY {\n A: start=1, size=1, file=x;\n}",                                      2, "Expected a file in quotes, or %O" },
                { "MEMORY {\n A: start=1, size=1, file=\"x;\n}",                                    2, "The text has no closing quote" },
                { "MEMORY {\n A: start=1/0, size=1;\n}",                                            2, "Division by zero" },
                { "MEMORY {\n A: start=$123456789, size=1;\n}",                                     2, "The number is larger than 32 bits" },
                { "MEMORY {\n A: start=%X, size=1;\n}",                                             2, "Expected %O or %S" },
                { "MEMORY {\n A: start=(1, size=1;\n}",                                             2, "Expected \")\"" },
                { "MEMORY {\n A: start=, size=1;\n}",                                               2, "Expected a number or a symbol" },
                { "MEMORY {\n A: start=1 size=1 @;\n}",                                             2, "Unexpected character '@'" },
                { "MEMORY { A: start=1, size=1; }\nFILES { \"b\": format=bin; }",                   2, "No memory area writes to the file \"b\"" },
                { "MEMORY { A: start=1, size=1; }\nFILES { %O: format=o65; }",                      2, "The output format \"o65\" is not supported" },
                { "MEMORY { A: start=1, size=1; }\nFILES { %O: format=atari; }",                    2, "The output format \"atari\" is not supported" },
                { "MEMORY { A: start=1, size=1; }\nSEGMENTS {\n B: load=C;\n}",                     3, "There is no memory area \"C\"" },
                { "MEMORY { A: start=1, size=1; }\nSEGMENTS {\n B: type=rw;\n}",                    3, "\"B\" has no LOAD attribute" },
                { "MEMORY { A: start=1, size=1; }\nSEGMENTS {\n B: load=A;\n B: load=A;\n}",        4, "The segment \"B\" is defined twice" },
                { "MEMORY { A: start=1, size=1; }\nSEGMENTS {\n B: load=A, align=2, start=1;\n}",   3, "more than one of ALIGN, START and OFFSET" },
                { "MEMORY { A: start=1, size=1; }\nSEGMENTS {\n B: load=A, align=0;\n}",            3, "The value must be from $1 to $10000" },
                { "MEMORY { A: start=1, size=1, type=ro; }\nSEGMENTS {\n B: load=A, type=rw;\n}",   3, "is writable, and its memory area \"A\" is read-only" },
                { "MEMORY { A: start=1, size=1; }\nSEGMENTS {\n B: load=A, x=1;\n}",                3, "Unknown attribute \"X\" of a segment" },
                { "MEMORY { A: start=1, size=1; }\nSEGMENTS {\n B: load=A, start=c;\n}",            3, "Expected a constant" },
                { "FEATURES {\n CONDES: type=0, label=a, segment=B;\n CONDES: type=0, label=c, segment=B;\n}", 3, "Two CONDES entries have the same type" },
                { "FEATURES {\n CONDES: type=7, label=a, segment=B;\n}",                            2, "The value must be from $0 to $6" },
                { "SYMBOLS {\n a: type=import, value=1;\n}",                                        2, "The import \"a\" can't have a VALUE" },
                { "SYMBOLS {\n a: type=export, value=1, addrsize=huge;\n}",                         2, "Expected an address size" },
            };



            for (const Case & one : kCases)
            {
                Ld65Config   config;
                Ld65Report   report;
                std::string  place = std::format ("In game.cfg({})", one.line);

                Assert::IsFalse (Ld65ConfigParser::TryParse (one.text, GetSettings(), config, report), Widen (one.text).c_str());
                Assert::IsTrue (report.GetText().find (one.message) != std::string::npos, Widen (std::string (one.message) + "\n" + report.GetText()).c_str());
                Assert::IsTrue (report.GetText().find (place) != std::string::npos, Widen (place + "\n" + report.GetText()).c_str());
            }
        }



        //  Cut off at each character, a configuration is an error or a shorter
        //  configuration. The text has every block and every kind of token.
        TEST_METHOD (ACutOffConfigurationEndsTheParse)
        {
            const std::string  text = "FEATURES {  # the start\n"
                                      "    STARTADDRESS: default = $0803;\n"
                                      "    CONDES: type = constructor, label = table, count = total, segment = ONCE, order = increasing;\n"
                                      "}\n"
                                      "SYMBOLS {\n"
                                      "    top: type = weak, value = $9600; end: type = export, value = -(top - 2) * 3 / 4, addrsize = abs;\n"
                                      "    start: type = import;\n"
                                      "}\n"
                                      "MEMORY {\n"
                                      "    ZP: start = 0, size = 26, file = \"\";\n"
                                      "    MAIN: start = %S, size = top - %S, file = %O, define = yes, fillval = $EA;\n"
                                      "    OVL: start = %S, size = $1000, file = \"%O.1\";\n"
                                      "}\n"
                                      "FILES { %O: format = bin; }\n"
                                      "FORMATS { bin:; }\n"
                                      "SEGMENTS {\n"
                                      "    CODE: load = MAIN, type = ro, optional = yes;\n"
                                      "    DATA: load = MAIN, run = OVL, type = rw, align = $100, define = yes;\n"
                                      "}\n";



            Assert::AreEqual ((size_t) 2, Parse (text).segments.size());

            for (size_t length = 0; length < text.size(); length++)
            {
                Ld65Config  config;
                Ld65Report  report;
                bool        isParsed = Ld65ConfigParser::TryParse (text.substr (0, length), GetSettings(), config, report);

                Assert::AreNotEqual (isParsed, report.HasErrors());
            }
        }



        TEST_METHOD (DeepParenthesesAreAnError)
        {
            constexpr size_t  kDepth = 100000;
            Ld65Config        config;
            Ld65Report        report;



            Assert::IsFalse (Ld65ConfigParser::TryParse ("MEMORY { A: start=" + std::string (kDepth, '('), GetSettings(), config, report));
            Assert::IsFalse (Ld65ConfigParser::TryParse ("MEMORY { A: start=" + std::string (kDepth, '-'), GetSettings(), config, report));
        }



        TEST_METHOD (EachBuiltInConfigurationParses)
        {
            for (const char * title : { "none.cfg",
                                        "apple2.cfg",    "apple2-asm.cfg",    "apple2-hgr.cfg",    "apple2-overlay.cfg",    "apple2-system.cfg",
                                        "apple2enh.cfg", "apple2enh-asm.cfg", "apple2enh-hgr.cfg", "apple2enh-overlay.cfg", "apple2enh-system.cfg" })
            {
                const std::string  * text = Ld65BuiltInConfigs::Find (title);

                Assert::IsNotNull (text, Widen (title).c_str());
                Assert::IsFalse (Parse (*text).segments.empty(), Widen (title).c_str());
            }

            Assert::IsNull (Ld65BuiltInConfigs::Find ("c64.cfg"));
        }



    private:

        static std::wstring Widen (const std::string & text)
        {
            return TextEncoding::NarrowToWide (text);
        }



        static Ld65ConfigParser::Settings GetSettings()
        {
            Ld65ConfigParser::Settings  settings;



            settings.title      = "game.cfg";
            settings.outputFile = "game";

            return settings;
        }



        //  A block without memory areas has one added after it.
        static Ld65Config Parse (std::string text)
        {
            Ld65Config  config;
            Ld65Report  report;



            if (text.find ("MEMORY") == std::string::npos && text.find ("memory") == std::string::npos)
            {
                text += "\nMEMORY { ANY: start=0, size=1; }";
            }

            Assert::IsTrue (Ld65ConfigParser::TryParse (text, GetSettings(), config, report), Widen (report.GetText()).c_str());

            return config;
        }



        static int32_t GetConstant (const Ld65Config & config, int32_t expr)
        {
            const Cc65ExprNode  & node = config.module.exprs.at ((size_t) expr);



            Assert::AreEqual (Cc65Format::kExprLiteral, node.op);

            return node.value;
        }
    };
}
