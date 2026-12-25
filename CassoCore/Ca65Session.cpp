#include "Pch.h"

#include "Ca65Session.h"
#include "Ca65ObjectBuilder.h"
#include "Utils.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::Ca65Session
//
////////////////////////////////////////////////////////////////////////////////

Ca65Session::Ca65Session (const InstructionSetProvider & instructionSets, const AssemblerOptions & options) :
    m_context      (instructionSets, options),
    m_exprs        (m_context),
    m_macros       (m_context, m_exprs),
    m_functions    (m_context, m_exprs),
    m_conditionals (m_context, m_exprs),
    m_files        (m_context, m_exprs),
    m_instructions (m_context, m_exprs),
    m_data         (m_context, m_exprs),
    m_structs      (m_context, m_exprs, m_macros, m_conditionals),
    m_directives   (m_context, m_exprs, m_macros, m_files)
{
    m_context.tokens.SetHooks (this);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::Run
//
////////////////////////////////////////////////////////////////////////////////

AssemblyResult Ca65Session::Run (const std::string & source)
{
    AssemblyResult     result = {};
    Ca65ObjectBuilder  object (m_context);



    DefineConstants();
    ApplySettings();
    m_files.OpenMain (source);
    m_context.tokens.Advance();

    while (!m_context.tokens.Is (Ca65TokenKind::EndOfFile))
    {
        RunStatement();
    }

    CheckLeftovers();
    m_context.symbols.ResolveReferences();
    m_context.labels.Finish (m_context.diagnostics);
    object.Build (result);

    if (m_context.options.ca65.warningsAsErrors && m_context.diagnostics.HasWarnings() && !m_context.diagnostics.HasErrors())
    {
        m_context.diagnostics.AddError ({}, "Warnings are treated as errors");
    }

    m_context.diagnostics.CopyTo (result);

    result.messages                    = m_context.messages;
    result.sourceFiles                 = GetSourceFiles();
    result.linesAssembled              = (size_t) m_context.lines.GetCount();
    result.extendedSetSelectedInSource = m_context.processor.HasUsedCmos();

    return result;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::GetSourceFiles
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> Ca65Session::GetSourceFiles() const
{
    std::vector<std::string>  files = { m_context.options.ca65.sourceName };



    for (const Ca65Context::IncludedFile & file : m_context.files)
    {
        if (!file.name.starts_with (Ca65SourceLines::kPackagePrefix))
        {
            files.push_back (file.name);
        }
    }

    return files;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::DefineConstants
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Session::DefineConstants()
{
    for (const Ca65Processor::Constant & constant : Ca65Processor::GetConstants())
    {
        DefineConstant (constant.name, constant.value, true);
    }

    for (const std::pair<const std::string, int32_t> & symbol : m_context.options.predefinedSymbols)
    {
        DefineConstant (symbol.first, symbol.second, false);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::ApplySettings
//
//  The target's processor applies when --cpu is absent, as in ca65.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Session::ApplySettings()
{
    const Ca65Settings    & settings   = m_context.options.ca65;
    bool                    isEnhanced = settings.target == "apple2enh";
    std::string             cpu        = !settings.cpu.empty() ? settings.cpu : isEnhanced ? "65C02" : "6502";
    Ca65Processor::Model    model      = Ca65Processor::Model::Mos6502;



    for (const std::string & feature : settings.features)
    {
        m_context.features.TrySet (feature, true);
    }

    m_context.features.ignoreCase = settings.ignoreCase;
    m_context.symbols.SetAutoImport (settings.autoImport);

    if (Ca65Processor::TryParse (Utils::ToUpperCase (cpu), model))
    {
        m_context.processor.Select (model);
    }

    if (settings.target.starts_with ("apple2"))
    {
        DefineConstant ("__APPLE2__", 1, true);
    }

    if (isEnhanced)
    {
        DefineConstant ("__APPLE2ENH__", 1, true);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::DefineConstant
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Session::DefineConstant (const std::string & name, int32_t value, bool isBuiltIn)
{
    Ca65Symbol  & symbol = m_context.symbols.GetOrAdd (m_context.symbols.GetRoot(), name);



    m_context.Define (symbol, Ca65Expr::MakeLiteral (value), Ca65AddressSize::Unknown, false, false, {});
    symbol.isBuiltIn = isBuiltIn;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::TryExpandDefine
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Session::TryExpandDefine()
{
    return m_macros.TryExpandText();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::RunTokenFunction
//
//  Source that a condition skips is not evaluated.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Session::RunTokenFunction()
{
    if (m_context.conditions.IsActive())
    {
        m_functions.Run();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::OnEndOfFile
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Session::OnEndOfFile (size_t depth)
{
    for (const Ca65Position & position : m_context.conditions.CloseFile (depth))
    {
        m_context.diagnostics.AddError (position, ".if has no .endif");
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::RunStatement
//
//  Any label, then a symbol definition, directive, macro call, or instruction.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Session::RunStatement()
{
    Ca65TokenStream  & tokens = m_context.tokens;
    Label              label;



    if (!tokens.IsExpanding())
    {
        m_context.listing.BeginStatement();
    }

    m_context.segments.SetSource (tokens.Current().position);
    RunUnnamedLabels();

    if (IsOperation() || TryRunSymbol (label))
    {
        RunOperation();
    }

    if (label.symbol != nullptr && label.segment == m_context.segments.GetActiveIndex())
    {
        label.symbol->byteSize = (int32_t) (m_context.segments.GetActive().size - label.offset);
    }

    tokens.ConsumeEndOfLine();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::DefineUnnamedLabel
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Session::DefineUnnamedLabel()
{
    Ca65Position  position = m_context.tokens.Current().position;



    position.lineSet = m_context.lineInfos.GetActiveSet();

    m_context.labels.Define (m_context.segments.MakeProgramCounter(), position);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::RunUnnamedLabels
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Session::RunUnnamedLabels()
{
    Ca65TokenStream  & tokens = m_context.tokens;



    if (tokens.TryAccept (Ca65TokenKind::Colon))
    {
        DefineUnnamedLabel();
    }

    if (tokens.Is (Ca65TokenKind::UnnamedReference))
    {
        if (tokens.Current().value != 0)
        {
            tokens.ReportHere ("An unnamed label is a colon by itself");
        }

        DefineUnnamedLabel();
        tokens.Advance();

        if (!m_context.features.labelsWithoutColons || tokens.Is (Ca65TokenKind::Colon))
        {
            tokens.TryConsume (Ca65TokenKind::Colon, "a colon");
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::IsOperation
//
//  True for an instruction or a macro call. Anything else that starts with an
//  identifier is a symbol.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Session::IsOperation() const
{
    const Ca65Token  & token = m_context.tokens.Current();



    return !token.Is (Ca65TokenKind::CheapLocal) && !token.Is (Ca65TokenKind::Scope) &&
           (!token.Is (Ca65TokenKind::Identifier) ||
            m_context.processor.IsInstruction (token.text) ||
            m_context.macros.Find (token.text, false) != nullptr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::TryRunSymbol
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Session::TryRunSymbol (Label & label)
{
    Ca65TokenStream  & tokens   = m_context.tokens;
    Ca65Token          first    = tokens.Current();
    Ca65Symbol       * symbol   = m_exprs.ParseSymbol();
    bool               isAssign = tokens.Is (Ca65TokenKind::Assign);
    bool               isLabel  = false;



    if (symbol == nullptr)
    {
        tokens.SkipToEndOfLine();
    }
    else if (isAssign || tokens.Is (Ca65TokenKind::Equal))
    {
        tokens.Advance();
        m_context.Define (*symbol, m_exprs.Parse(), Ca65AddressSize::Unknown, isAssign, false, first.position);
    }
    else if (tokens.Is (Ca65Keyword::Set))
    {
        tokens.Advance();
        m_context.Define (*symbol, Ca65Expr::MakeLiteral (m_exprs.ParseConstant()), Ca65AddressSize::Unknown, false, true, first.position);
    }
    else
    {
        isLabel = tokens.TryAccept (Ca65TokenKind::Colon) || (m_context.features.labelsWithoutColons && !first.hasSpaceBefore);

        if (!isLabel)
        {
            m_context.diagnostics.AddError (first.position, first.text + " is not an instruction, a directive, or a macro. A label needs a colon after it");
            tokens.SkipToEndOfLine();
        }
    }

    if (isLabel)
    {
        label = { symbol, m_context.segments.GetActiveIndex(), m_context.segments.GetActive().size };
        m_context.Define (*symbol, m_context.segments.MakeProgramCounter(), Ca65AddressSize::Unknown, true, false, first.position);
    }

    return isLabel;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::RunOperation
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Session::RunOperation()
{
    Ca65TokenStream           & tokens        = m_context.tokens;
    const std::string           text          = tokens.Current().text;
    bool                        isIdentifier  = tokens.Is (Ca65TokenKind::Identifier);
    bool                        isInstruction = isIdentifier && m_context.processor.IsInstruction (text);
    Ca65MacroTable::MacroPtr    macro;



    if (isIdentifier && (!isInstruction || m_context.features.ubiquitousIdentifiers))
    {
        macro = m_context.macros.Find (text, false);
    }

    if (tokens.IsEndOfLine())
    {
        return;
    }

    if (macro != nullptr)
    {
        m_macros.Expand (macro);
    }
    else if (isInstruction)
    {
        m_instructions.Assemble();
    }
    else if (tokens.Is (Ca65TokenKind::Keyword))
    {
        RunKeyword();
    }
    else if (m_context.features.pcAssignment && (tokens.Is (Ca65TokenKind::Star) || tokens.Is (Ca65TokenKind::ProgramCounter)))
    {
        tokens.Advance();

        if (tokens.TryConsume (Ca65TokenKind::Equal, "="))
        {
            m_directives.SetOrigin();
        }
        else
        {
            tokens.SkipToEndOfLine();
        }
    }
    else
    {
        tokens.ReportExpected ("an instruction or a directive");
        tokens.SkipToEndOfLine();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::RunKeyword
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Session::RunKeyword()
{
    Ca65TokenStream  & tokens    = m_context.tokens;
    Ca65Token          directive = tokens.Current();



    if (m_conditionals.TryRun())
    {
        return;
    }

    if (Ca65DataDirectives::IsData (directive.keyword))
    {
        tokens.Advance();
        m_data.Run (directive.keyword);
    }
    else if (Ca65Structs::IsBlock (directive.keyword))
    {
        tokens.Advance();
        m_structs.Run (directive.keyword);
    }
    else
    {
        m_directives.Run (directive);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Session::CheckLeftovers
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Session::CheckLeftovers()
{
    Ca65Position  end = m_context.tokens.Current().position;



    if (m_context.segments.TryPop())
    {
        m_context.diagnostics.AddWarning (end, ".pushseg has no .popseg", 1);
    }

    if (m_context.processor.TryPop())
    {
        m_context.diagnostics.AddWarning (end, ".pushcpu has no .popcpu", 1);
    }

    if (m_data.HasSavedCharMap())
    {
        m_context.diagnostics.AddWarning (end, ".pushcharmap has no .popcharmap", 1);
    }
}
