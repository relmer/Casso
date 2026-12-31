#include "Pch.h"

#include "Ca65Features.h"



struct Ca65FeatureName
{
    const char          * name;
    bool Ca65Features::*  flag;
};



static constexpr Ca65FeatureName  s_kFeatureNames[] =
{
    { "dollar_is_pc",               &Ca65Features::dollarIsPc              },
    { "labels_without_colons",      &Ca65Features::labelsWithoutColons     },
    { "loose_string_term",          &Ca65Features::looseStringTerm         },
    { "loose_char_term",            &Ca65Features::looseCharTerm           },
    { "at_in_identifiers",          &Ca65Features::atInIdentifiers         },
    { "dollar_in_identifiers",      &Ca65Features::dollarInIdentifiers     },
    { "leading_dot_in_identifiers", &Ca65Features::leadingDotInIdentifiers },
    { "org_per_seg",                &Ca65Features::orgPerSegment           },
    { "pc_assignment",              &Ca65Features::pcAssignment            },
    { "missing_char_term",          &Ca65Features::missingCharTerm         },
    { "ubiquitous_idents",          &Ca65Features::ubiquitousIdentifiers   },
    { "c_comments",                 &Ca65Features::cComments               },
    { "force_range",                &Ca65Features::forceRange              },
    { "underline_in_numbers",       &Ca65Features::underlineInNumbers      },
    { "addrsize",                   &Ca65Features::addressSize             },
    { "bracket_as_indirect",        &Ca65Features::bracketAsIndirect       },
    { "string_escapes",             &Ca65Features::stringEscapes           },
    { "long_jsr_jmp_rts",           &Ca65Features::longJumps               },
    { "line_continuations",         &Ca65Features::lineContinuations       },
    { "merge_scopes",               &Ca65Features::mergeScopes             },
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Features::TrySet
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Features::TrySet (const std::string & name, bool isOn)
{
    bool  isFound = false;



    for (const Ca65FeatureName & entry : s_kFeatureNames)
    {
        if (name == entry.name)
        {
            this->*entry.flag = isOn;
            isFound           = true;
            break;
        }
    }

    return isFound;
}
