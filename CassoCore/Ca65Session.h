#pragma once

#include "AssemblerTypes.h"
#include "Ca65Conditionals.h"
#include "Ca65Context.h"
#include "Ca65DataDirectives.h"
#include "Ca65Directives.h"
#include "Ca65ExprParser.h"
#include "Ca65Files.h"
#include "Ca65Instructions.h"
#include "Ca65Macros.h"
#include "Ca65Structs.h"
#include "Ca65TokenFunctions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session
//
//  One assembly of ca65 source, from text to bytes.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Session : private ICa65TokenHooks
{
public:
    Ca65Session (const InstructionSetProvider & instructionSets, const AssemblerOptions & options);

    AssemblyResult  Run (const std::string & source);

private:
    //  A label and where it is, for its size.
    struct Label
    {
        Ca65Symbol  * symbol  = nullptr;
        int           segment = 0;
        uint32_t      offset  = 0;
    };

    bool  TryExpandDefine  () override;
    void  RunTokenFunction () override;
    void  OnEndOfFile      (size_t depth) override;

    void  DefineConstants ();

    std::vector<std::string>  GetSourceFiles () const;

    void  ApplySettings   ();
    void  DefineConstant  (const std::string & name, int32_t value, bool isBuiltIn);

    void  RunStatement       ();
    void  RunUnnamedLabels   ();
    void  DefineUnnamedLabel ();
    bool  IsOperation        () const;

    //  False when the statement ends with the symbol, as in name = value.
    bool  TryRunSymbol   (Label & label);
    void  RunOperation   ();
    void  RunKeyword     ();
    void  CheckLeftovers ();

    Ca65Context         m_context;
    Ca65ExprParser      m_exprs;
    Ca65Macros          m_macros;
    Ca65TokenFunctions  m_functions;
    Ca65Conditionals    m_conditionals;
    Ca65Files           m_files;
    Ca65Instructions    m_instructions;
    Ca65DataDirectives  m_data;
    Ca65Structs         m_structs;
    Ca65Directives      m_directives;
};
