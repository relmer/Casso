#pragma once

#include "Debugger/Pascal/PCodeTouches.h"
#include "Debugger/Pascal/PCodeDialect.h"

struct PascalView;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect
//
//  What the p-code instruction at a stop takes, with its values, and its result:
//  the words it pushes, the variable or the memory it writes, and where it jumps.
//  The values are worked out from the stack and the memory, and nothing runs.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeEffect
{
public:
    using Kind     = PCodeTouches::Item::Kind;
    using ReadWord = PCodeTouches::ReadWord;

    enum class Format
    {
        Integer,
        Address,
        Boolean,
        Byte,
        Real,
        Set,         // its words, without the count that is over them on the stack
        String,      // its words in memory, the length first
        Words,
    };

    //  The words are in the order of their addresses. On the stack that is the word
    //  pushed last first, and `number` is the place of that one.
    struct Value
    {
        Kind               kind    = Kind::Stack;
        int                number  = 0;
        Word               address = 0;
        Format             format  = Format::Integer;
        std::vector<Word>  words;

        //  A variable's address, when the value is from there or goes there, so it
        //  has the variable's type.
        std::optional<Word>  typeAddress;

        std::vector<Word>  GetStackWords() const;
    };

    struct Result
    {
        std::vector<Value>  inputs;                // the stack's in the order they were pushed, and then the memory's
        std::vector<Value>  results;
        std::optional<int>  target;                // the offset a jump goes to
        std::optional<int>  passedTarget;          // the offset a jump that isn't taken would go to
        bool                isJump  = false;       // a jump that can go on to the next instruction
        bool                isKnown = false;       // false when only the inputs are
    };

    //  Absent between two instructions' parts, and for code that is not in memory.
    static std::optional<Result>  Find (const PascalView & view, const ReadWord & readWord);

private:
    enum class Relation { Equal, NotEqual, Less, LessOrEqual, Greater, GreaterOrEqual };

    static constexpr int  kWordBytes   = 2;
    static constexpr int  kWordBits    = 16;
    static constexpr int  kMaxSetWords = 255;
    static constexpr int  kByteValues  = 256;
    static constexpr Word kBitMask     = 0xFF;    // the first bit of a packed field is a byte

    PCodeEffect (const PascalView & view, const std::vector<PCodeLine> & lines, size_t at, const PCodeTouches::Result & touches, const ReadWord & readWord);

    void  Run          ();
    bool  RunLoad      (PCodeOp op);
    bool  RunStore     (PCodeOp op);
    bool  RunIndex     (PCodeOp op);
    bool  RunInteger   (PCodeOp op);
    bool  RunReal      (PCodeOp op);
    bool  RunSet       (PCodeOp op);
    bool  RunCompare   (PCodeOp op);
    bool  RunJump      (PCodeOp op);
    void  RunUnknown   ();
    void  RunCaseJump  ();

    Word               Take       (Format format);
    Word               TakeBit    ();
    std::vector<Word>  TakeWords  (Format format, int count);
    std::vector<Word>  TakeSet    ();
    float              TakeReal   ();
    void               Push       (Format format, std::vector<Word> words, std::optional<Word> typeAddress = std::nullopt);
    void               PushWord   (Format format, int value)  { Push (format, { (Word) value }); }
    void               PushReal   (float value);
    std::vector<Word>  ReadWords  (Word address, int count);
    std::vector<Byte>  ReadBytes  (Word address, int count);
    std::vector<Byte>  ReadString (Word address);
    std::vector<Word>  LoadWords  (Kind kind, int number, Word address, int count);
    Byte               LoadByte   (Word address);
    void               Write      (Kind kind, int number, Word address, Format format, std::vector<Word> words);
    void               SetNumbers ();

    static bool         IsTrue     (Relation relation, int order);
    static int          GetOrder   (const std::vector<Byte> & first, const std::vector<Byte> & second);
    static Relation     GetRelation (PCodeOp op);

    const PascalView              & m_view;
    const std::vector<PCodeLine>  & m_lines;
    size_t                          m_at    = 0;
    const PCodeLine               & m_line;
    const PCodeTouches::Result    & m_touches;
    const ReadWord                & m_readWord;
    size_t                          m_taken = 0;     // the words taken from the stack
    Result                          m_result;
};
