#pragma once

#include "Debugger/Pascal/PascalUserLabels.h"

class JsonValue;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLabelJson
//
//  The user's Pascal labels in a debug project: a list of code files, each with its
//  hash and its labels.
//
////////////////////////////////////////////////////////////////////////////////

class PascalLabelJson
{
public:
    static JsonValue              Make (const PascalUserLabels::Map & labels);

    //  A label that isn't complete is left out.
    static PascalUserLabels::Map  Read (const JsonValue & list);
};
