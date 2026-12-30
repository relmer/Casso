#pragma once

#include "Pch.h"

class DebugSession;
struct Reply;
struct UserLabel;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelCommands
//
//  PASCAL LABEL adds or changes the user's label of a procedure, a variable, or a
//  field in a program with no listing, or lists the labels, and PASCAL UNLABEL
//  removes one.
//
////////////////////////////////////////////////////////////////////////////////

class PascalLabelCommands
{
public:
    //  `text` is what follows PASCAL, with its first word.
    static void  Label   (DebugSession & session, const std::string & text, Reply & reply);
    static void  Unlabel (DebugSession & session, const std::string & text, Reply & reply);

private:
    static void         List          (DebugSession & session, Reply & reply);
    static std::string  GetTargetText (DebugSession & session, const std::string & codeHash, const std::string & target, const UserLabel & label);
    static std::string  TakeWord      (std::string_view & ioText, std::string_view ends);
    static std::string  Join          (const UserLabel & label);
};
