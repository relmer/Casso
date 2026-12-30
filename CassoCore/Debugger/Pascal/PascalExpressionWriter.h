#pragma once

#include "Debugger/Pascal/PascalPlaceWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalExpressionWriter
//
//  The text of values, places, and calls. The text compiles to the code it was made
//  from: only the parentheses precedence needs, and ORD, CHR, and ODD, which are
//  no code, where a value isn't of the type its use has.
//
////////////////////////////////////////////////////////////////////////////////

class PascalExpressionWriter : public PascalPlaceWriter
{
public:
    using PascalPlaceWriter::PascalPlaceWriter;

    std::string   GetAssignment (const PascalStatement & statement);
    std::string   GetCondition  (const Expression & value)     { return GetWord (value, PascalTypes::kBoolean).text; }
    std::string   GetCall       (const Expression & call)      { return ((call.kind == Expression::Kind::Routine) ? GetRoutine (call) : GetProcedureCall (call)).text; }
    std::string   GetTransfer   (const PascalStatement & statement);      // a WRITE or a READ
    std::string   GetWith       (const PascalStatement & statement);
    std::string   GetFor        (const PascalStatement & statement);

    //  A CASE's selector, with the type of its labels.
    std::string   GetSelector   (const Expression & value, int & outType);
    std::string   GetOrdinal    (int type, int ordinal) const;

    //  The identifiers of constants the text uses, each by its value.
    const std::map<std::string, std::string>  & GetConstants () const { return m_constants; }

    //  A string that went to a VAR parameter of another length.
    bool              HasLooseString () const { return m_isLoose; }

private:
    static constexpr int  kLongDigits = 4;      // of each integer after the first in a long constant

    int                    GetType          (const Expression & value) override;
    Text                   GetWord          (const Expression & value, int want) override;
    Text                   GetNatural       (const Expression & value) override;
    Text                   GetNumber        (const Expression & number, int want);
    Text                   GetNegated       (const Expression & value);
    Text                   Convert          (Text text, int have, int want);
    Text                   GetReal          (const Expression & value);
    Text                   GetLong          (const Expression & value);
    Text                   GetString        (const Expression & value);
    Text                   GetSet           (const Expression & value, int element);
    std::string            GetSetElements   (const Expression & value, int element);
    int                    GetSetElement    (const Expression & value);
    Text                   GetCompare       (const Expression & value);
    Text                   GetStructure     (const Expression & value, const Want & want, int preferred);
    Text                   GetOperation     (const Expression & value, const std::function<Text (const Expression &)> & operand);
    Text                   GetValue         (const Expression & value, int type);
    Text                   GetChecked       (const Expression & value, int type);
    Text                   GetProcedureCall (const Expression & call);
    Text                   GetRoutine       (const Expression & call);
    std::string            GetArgument      (const Expression & argument, const PascalVariable & parameter);
    std::string            GetClassValue    (const Expression & value, Class type);
    std::string            GetExit          (const Expression & call) const;
    std::string            GetConstant      (std::string prefix, const std::string & text);

    static bool            TryFoldLong      (const Expression & value, std::string & outText);
    static std::string     GetLongDigits    (const Expression & value);
    static int             GetPower         (int digits);
    static std::string     GetRealText      (const std::vector<Word> & words);

    std::map<std::string, std::string>  m_constants;
    bool                                m_isLoose = false;
};
