#pragma once

#include "Ca65Expr.h"





struct Ca65Context;
class  Ca65ExprParser;
enum class Ca65Keyword;
enum class Ca65DataKind;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataDirectives
//
//  The directives that emit bytes, and .charmap, which translates them.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65DataDirectives
{
public:
    Ca65DataDirectives (Ca65Context & context, Ca65ExprParser & exprs);

    static bool          IsData      (Ca65Keyword directive);
    static Ca65DataKind  GetDataKind (Ca65Keyword directive);

    //  Starts after the directive.
    void  Run                 (Ca65Keyword directive);

    bool  HasSavedCharMap() const { return !m_savedCharMaps.empty(); }

private:
    void  EmitBytes      (bool isTranslated);
    void  EmitStrings    ();
    void  EmitValues     (uint32_t size, Ca65ExprOp mask, bool isSwapped);
    void  EmitParts      (Ca65ExprOp part);
    void  Reserve        ();
    void  Align          ();
    void  EmitTag        ();
    void  MapCharacter   ();
    void  RestoreCharMap ();

    //  False, with an error, when the value does not fit in a byte.
    bool  TryParseByte        (Byte & value);

    Ca65Context                          & m_context;
    Ca65ExprParser                       & m_exprs;
    std::vector<std::array<Byte, 256>>     m_savedCharMaps;
};
