#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Features
//
//  The switches .feature, .case, .linecont and .localchar set.
//
////////////////////////////////////////////////////////////////////////////////

struct Ca65Features
{
    bool  dollarIsPc              = false;
    bool  labelsWithoutColons     = false;
    bool  looseStringTerm         = false;
    bool  looseCharTerm           = false;
    bool  atInIdentifiers         = false;
    bool  dollarInIdentifiers     = false;
    bool  leadingDotInIdentifiers = false;
    bool  orgPerSegment           = false;
    bool  pcAssignment            = false;
    bool  missingCharTerm         = false;
    bool  ubiquitousIdentifiers   = false;
    bool  cComments               = false;
    bool  forceRange              = false;
    bool  underlineInNumbers      = false;
    bool  addressSize             = false;
    bool  bracketAsIndirect       = false;
    bool  stringEscapes           = false;
    bool  longJumps               = false;
    bool  lineContinuations       = false;
    bool  mergeScopes             = false;

    bool  ignoreCase              = false;
    char  localPrefix             = '@';

    //  False when ca65 has no feature called `name`.
    bool  TrySet (const std::string & name, bool isOn);
};
