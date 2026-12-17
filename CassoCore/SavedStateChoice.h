#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  SavedStateChoice
//
//  Whether closing a machine that started with media from the command line
//  replaces the automatic state saved by an earlier session: after a prompt,
//  never, or with no prompt. In CassoCore because the command line parses it
//  and the emulator's automatic state policy acts on it.
//
////////////////////////////////////////////////////////////////////////////////

enum class SavedStateChoice
{
    Ask,
    Keep,
    Replace,
};
