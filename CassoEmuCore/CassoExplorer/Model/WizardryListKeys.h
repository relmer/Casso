#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryListKeys
//
//  Keyboard movement in a list of items under headings, as the character
//  editor's roster and the spell book's pages have: the arrows, Home, End,
//  Page Up and Page Down move between items and pass over the headings.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryListKeys
{
public:
    //  True for the keys GetTargetRow moves on.
    static bool  IsMoveKey    (WPARAM vk);

    //  The item row the key moves to from `current`, or -1 for a list with
    //  no items or a key that doesn't move. At either end the key stays on
    //  the current item. `isItem` has one entry for each row.
    static int   GetTargetRow (const std::vector<bool> & isItem, int current, WPARAM vk, int pageRows);

private:
    static int   FindItem     (const std::vector<bool> & isItem, int from, int step);
};
