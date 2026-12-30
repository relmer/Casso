#pragma once

#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalDecompiledText.h"
#include "Debugger/Pascal/PascalExpressionWriter.h"
#include "Debugger/Pascal/PascalTypeLayout.h"

class Microcode;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWriter
//
//  Writes a decompiled program. A unit in the code file is before the program that
//  uses it. The declarations are in the order that puts each variable at its word and
//  each procedure its number.
//
////////////////////////////////////////////////////////////////////////////////

class PascalWriter
{
public:
    //  With `first`, the writer of the same program before the user's labels, each
    //  part of the text is on the lines it has there.
    PascalWriter (const PascalCodeImage & image, const PascalTree & tree, const PascalTypeLayout & layout, const Microcode * instructionSet, PascalDecompiledText & outText, const PascalWriter * first = nullptr);

    void  Run();

private:
    using Statement = PascalStatement;
    using Kind      = PascalStatement::Kind;

    static constexpr int  kIndent    = 2;
    static constexpr int  kMostWidth = 78;
    static constexpr int  kWrapped   = 4;       // how much further in the rest of a long line is

    enum class Option { Range, Io, Count_ };

    //  Lines and their code, before they are put in the text.
    struct Lines
    {
        struct Range
        {
            int   procedure = 0;
            int   first     = 0;
            int   end       = 0;
            int   line      = 0;
            bool  isStart   = false;
        };

        std::vector<std::string>          text;
        std::vector<Range>                ranges;
        std::vector<DecompiledProcedure>  procedures;
        std::vector<int>                  inexact;
    };

    //  What a text's lines depend on besides the statements.
    struct Plan
    {
        struct Options
        {
            PascalOptionUse  range;
            PascalOptionUse  io;
            bool             isInexact = false;
        };

        std::vector<int>                                 counts;         // the lines each AddLine added
        std::vector<Options>                             options;        // of each SetOptions
        std::vector<std::vector<int>>                    types;          // that each document declares
        std::vector<std::map<std::string, std::string>>  constants;      // of each document
        std::vector<bool>                                looseStrings;
    };

    void   WriteDocument     (int body);
    void   WritePragmas      ();
    void   WriteConstants    ();
    void   WriteDeclarations (int body, bool isUnit);
    void   WriteInterface    (int body);
    void   WriteUses         (int body);
    void   WriteTypes        (const std::vector<int> & types);
    void   WriteType         (int type);
    void   WriteFields       (int type, int indent);
    void   WriteVariables    (int procedure, int indent, int from, int to);
    void   WriteLabels       (int procedure, int indent);

    void   WriteProcedures   (int parent, int indent);
    void   WriteProcedure    (int procedure, int indent, bool isDeclared);
    void   WriteHeading      (int procedure, int indent, bool isDeclared, const std::string & after);
    void   WriteCode         (int procedure, int indent, const std::string & after);
    void   WriteFailure      (int procedure, int indent);
    void   WriteAssembly     (int procedure, int indent);
    void   FillRanges        (int procedure, size_t first);

    void         WriteBody      (const std::vector<Statement> & body, int indent);
    void         WriteStatement (const Statement & statement, int indent, const std::string & before, const std::string & after);
    void         WriteNested    (const std::vector<Statement> & body, int indent, const std::string & after);
    void         WriteIf        (const Statement & statement, int indent, const std::string & before, const std::string & after);
    void         WriteCase      (const Statement & statement, int indent, const std::string & before, const std::string & after);
    std::string  GetHeader      (const Statement & statement);
    bool         SetOptions     (const Statement & statement, int indent);
    void         SetOption      (Option option, const PascalOptionUse & use, int indent);

    int                              AddLine    (int indent, const std::string & text);
    static std::vector<std::string>  Wrap       (int indent, const std::string & text, int width);
    static std::vector<std::string>  Wrap       (int indent, const std::string & text, int width, size_t count);
    void                             InsertLine (int line, int indent, const std::string & text);
    int                              AddCode    (int indent, const std::string & text, int first, int end, bool isStart = true);
    void                             AddRange   (int line, int first, int end, bool isStart);

    void              FindGlobals     ();
    void              FindUsers       (std::map<int, std::set<int>> & outUsers) const;
    void              FindCalls       (int procedure, std::set<int> & outCalled) const;
    int               FindFirstNested (int procedure) const;
    std::vector<int>  GetChildren     (int parent) const;
    bool              IsUnit          (int procedure) const { return procedure != m_program && m_tree.procedures[(size_t) procedure].unit == procedure; }
    void              FindTypes       (int type, std::set<int> & outTypes) const;

    static bool  IsSimple    (const Statement & statement);
    static bool  IsOpen      (const std::vector<Statement> & body);      // it ends with an IF an ELSE would go with
    static bool  HasGoto     (const std::vector<Statement> & body);
    static void  FindLabels  (const std::vector<Statement> & body, std::vector<int> & outLabels);

    const PascalCodeImage            & m_image;
    const PascalTree                 & m_tree;
    const PascalTypeLayout           & m_layout;
    const Microcode                  * m_instructionSet = nullptr;
    PascalDecompiledText             & m_text;
    PascalExpressionWriter             m_values;
    Lines                              m_lines;
    int                                m_program   = -1;
    int                                m_procedure = 0;
    std::map<int, int>                 m_labels;                     // of the procedure's GOTOs, by the offset
    bool                               m_isOff[(size_t) Option::Count_] = {};
    std::set<int>                      m_declared;                   // the procedures with a heading already
    std::set<int>                      m_types;                      // the types declared already
    std::map<int, std::pair<int, int>> m_unitWords;                  // the first and last of the program's words a unit's interface has, by the unit's body
    std::map<int, std::pair<int, int>> m_privateWords;               // and the ones its implementation has
    int                                m_firstOwn  = 0;              // the program's variables
    int                                m_lastOwn   = 0;
    const PascalWriter               * m_first     = nullptr;
    Plan                               m_plan;
};
