#include "Pch.h"

#include "Ui/Debugger/WalkthroughSamples.h"

#include "ApplesoftTokenizer.h"
#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/Pascal/PascalViewBuilder.h"
#include "Debugger/RoutineProfile.h"
#include "Ui/Debugger/CodeAnnotations.h"
#include "Ui/Debugger/SoftRegisterRows.h"





//  The C sample: a player moving across a row of coins.
static constexpr const char  * s_kpszCName       = "coins.c";
static constexpr const char  * s_kpszCStop       = "player->score += 10;";
static constexpr const char  * s_kpszCBreakpoint = "coin       = FindCoin (player->x);";
static constexpr const char  * s_kpszCCall       = "MovePlayer (&g_player, 4);";
static constexpr const char  * s_kpszCText       =
    "#include <stdint.h>\n"
    "\n"
    "#define COINS  8\n"
    "\n"
    "typedef struct\n"
    "{\n"
    "    uint8_t   x;\n"
    "    uint8_t   y;\n"
    "    int8_t    dx;\n"
    "    uint16_t  score;\n"
    "} Player;\n"
    "\n"
    "static Player   g_player       = { 18, 12, 1, 0 };\n"
    "static uint8_t  g_coins[COINS] = { 3, 7, 12, 20, 21, 27, 33, 38 };\n"
    "\n"
    "\n"
    "// The coin at a column, or COINS for none.\n"
    "static uint8_t FindCoin (uint8_t x)\n"
    "{\n"
    "    uint8_t  i;\n"
    "\n"
    "    for (i = 0; i < COINS; i++)\n"
    "    {\n"
    "        if (g_coins[i] == x)\n"
    "        {\n"
    "            break;\n"
    "        }\n"
    "    }\n"
    "\n"
    "    return i;\n"
    "}\n"
    "\n"
    "\n"
    "// Moves the player, taking any coin it lands on.\n"
    "static void MovePlayer (Player *player, uint8_t steps)\n"
    "{\n"
    "    uint8_t  step;\n"
    "    uint8_t  coin;\n"
    "\n"
    "    for (step = 0; step < steps; step++)\n"
    "    {\n"
    "        player->x += player->dx;\n"
    "        coin       = FindCoin (player->x);\n"
    "\n"
    "        if (coin < COINS)\n"
    "        {\n"
    "            player->score += 10;\n"
    "            g_coins[coin]  = 0;\n"
    "        }\n"
    "    }\n"
    "}\n"
    "\n"
    "\n"
    "int main (void)\n"
    "{\n"
    "    for (;;)\n"
    "    {\n"
    "        MovePlayer (&g_player, 4);\n"
    "    }\n"
    "}\n";

//  The assembly sample, in ca65's syntax.
static constexpr const char  * s_kpszAssemblyName       = "hello.s";
static constexpr const char  * s_kpszAssemblyStop       = "jsr     COUT";
static constexpr const char  * s_kpszAssemblyBreakpoint = "lda     message,x";
static constexpr const char  * s_kpszAssemblyText       =
    "; Prints a message on the text screen.\n"
    "\n"
    "        .org    $0300\n"
    "\n"
    "HOME    =       $FC58           ; clears the screen\n"
    "COUT    =       $FDED           ; prints the character in A\n"
    "\n"
    "\n"
    "start:  jsr     HOME\n"
    "        ldx     #0\n"
    "\n"
    "loop:   lda     message,x\n"
    "        beq     done            ; a zero ends the message\n"
    "        ora     #$80            ; normal video\n"
    "        jsr     COUT\n"
    "        inx\n"
    "        bne     loop\n"
    "\n"
    "done:   rts\n"
    "\n"
    "\n"
    "message:\n"
    "        .asciiz \"HELLO FROM CASSO\"\n";

//  The assembly sample's code: the bytes each line assembled to, what the
//  disassembly has for them with the L of HELLO in A, and how often the line
//  ran, as a heat level.
struct SampleCode
{
    Word          address      = 0;
    const char  * bytes        = "";
    const char  * label        = "";
    const char  * mnemonic     = "";
    const char  * operand      = "";
    const char  * shown        = "";
    const char  * source       = "";
    const char  * registers    = "";
    const char  * operandValue = "";
    const char  * flags        = "";
    Byte          heat         = 0;
};

static constexpr const char  * s_kpszAssemblyEffect = "PC=$FDED; 6 cycles";
static constexpr Word          s_kAssemblyMessage   = 0x0313;
static constexpr int           s_kMessageRead       = 3;
static constexpr SampleCode    s_kAssemblyCode[]    =
{
    { 0x0300, "20 58 FC", "start",   "JSR", "$FC58",               "HOME",      "start:  jsr", "",     "",         "",    70  },
    { 0x0303, "A2 00",    "",        "LDX", "#$00",                "",          "ldx     #0",  "",     "",         "",    70  },
    { 0x0305, "BD 13 03", "loop",    "LDA", "$0313,X",             "message,X", "loop:   lda", "X=02", "$0315=4C", "",    210 },
    { 0x0308, "F0 08",    "",        "BEQ", "$0312",               "done",      "beq",         "",     "",         "Z=0", 210 },
    { 0x030A, "09 80",    "",        "ORA", "#$80",                "",          "ora",         "A=CC", "",         "",    210 },
    { 0x030C, "20 ED FD", "",        "JSR", "$FDED",               "COUT",      "jsr     COUT", "",   "",         "",    210 },
    { 0x030F, "E8",       "",        "INX", "",                    "",          "inx",         "X=02", "",         "",    170 },
    { 0x0310, "D0 F3",    "",        "BNE", "$0305",               "loop",      "bne",         "",     "",         "Z=0", 170 },
    { 0x0312, "60",       "done",    "RTS", "",                    "",          "done:   rts", "",     "",         "",    0   },
    { 0x0313, "48 45 4C 4C 4F 20 46 52 4F 4D 20 43 41 53 53 4F", "message", "ASC", "\"HELLO FROM CASSO\"", "", ".asciiz", "", "", "", 0 },
    { 0x0323, "00",       "",        "DB",  "$00",                 "",          ".asciiz",     "",     "",         "",    0   },
};

//  The BASIC sample: a table of scores, stopped as it prints the third.
static constexpr Word          s_kBasicStop         = 220;
static constexpr Word          s_kBasicBreakpoint   = 210;
static constexpr Word          s_kBasicNewStatement = 0xD820;
static constexpr const char  * s_kpszBasicText      =
    "10 REM  HIGH SCORES\n"
    "20 DIM N$(5),S(5)\n"
    "30 HOME : PRINT \"HIGH SCORES\": PRINT\n"
    "40 FOR I = 1 TO 5\n"
    "50 READ N$(I),S(I)\n"
    "60 GOSUB 200\n"
    "70 NEXT I\n"
    "80 PRINT : PRINT \"THE BEST IS \";W$\n"
    "90 PRINT \"THE AVERAGE IS \";T / 5\n"
    "100 END\n"
    "200 REM  ADD AND PRINT ONE SCORE\n"
    "210 T = T + S(I)\n"
    "220 IF S(I) > H THEN H = S(I):W$ = N$(I)\n"
    "230 PRINT I;\". \";N$(I); TAB( 20);S(I)\n"
    "240 RETURN\n"
    "300 DATA  KIM,4200,LEE,8750,ROZ,9100,SAM,3300,TY,6400\n";

//  The profile sample: a game's routines, five seconds of it from the title
//  screen through building a level to a busy one. Frame 0 is the first.
static constexpr int       s_kFrames       = 300;
static constexpr int       s_kBuildFrame   = 50;
static constexpr int       s_kPlayFrame    = 66;
static constexpr int       s_kBlastFrames  = 16;
static constexpr int       s_kBlasts[]     = { 118, 176, 243 };
static constexpr uint64_t  s_kFirstFrame   = 1200;


//  A routine under its caller: its cycles in a frame of the title screen, of
//  a level being built, and of a game; the cycles each enemy and an explosion
//  add; and its calls a frame.
struct SampleNode
{
    int            parent  = -1;
    const char   * symbol  = "";
    Word           address = 0;
    RoutineKind    kind    = RoutineKind::Call;
    int            title   = 0;
    int            build   = 0;
    int            play    = 0;
    int            enemy   = 0;
    int            blast   = 0;
    int            calls   = 1;
};


static constexpr SampleNode  s_kNodes[] =
{
    { -1, "",             0x0000, RoutineKind::Top,       300,  200,  400,   0,    0,  0 },
    {  0, "READKEYS",     0x6120, RoutineKind::Call,      180,   60,  180,   0,    0,  1 },
    {  0, "MOVEPLAYER",   0x61A4, RoutineKind::Call,        0,    0,  420,   0,    0,  1 },
    {  0, "MOVEENEMIES",  0x6230, RoutineKind::Call,        0,    0,  150, 140,    0,  1 },
    {  3, "RANDOM",       0x6E10, RoutineKind::Call,        0,    0,   60,  45,    0,  4 },
    {  3, "HITTEST",      0x62D8, RoutineKind::Call,        0,    0,   80, 170,    0,  6 },
    {  0, "DRAWFRAME",    0x6400, RoutineKind::Call,      250,    0,  300,  40,    0,  1 },
    {  6, "ERASESPRITE",  0x6480, RoutineKind::Call,      300,    0,  250, 260,    0,  7 },
    {  6, "DRAWSPRITE",   0x6510, RoutineKind::Call,      900,    0,  500, 420,    0,  7 },
    {  8, "SHIFTROW",     0x65C0, RoutineKind::Call,     1500,    0,  600, 640,    0, 56 },
    {  8, "GETROWADDR",   0x6640, RoutineKind::Call,      240,    0,  150, 110,    0, 56 },
    {  6, "DRAWSTATUS",   0x6700, RoutineKind::Call,        0,    0,  260,   0,    0,  1 },
    { 11, "PRINTNUM",     0x6780, RoutineKind::Call,        0,    0,  420,   0,    0,  2 },
    { 12, "DIVIDE10",     0x67E4, RoutineKind::Call,        0,    0,  610,   0,    0, 10 },
    {  0, "BUILDLEVEL",   0x6900, RoutineKind::Call,        0,  900,    0,   0,    0,  1 },
    { 14, "CLEARSCREEN",  0x6980, RoutineKind::Call,        0, 4200,    0,   0,    0,  1 },
    { 14, "DRAWTILE",     0x69F0, RoutineKind::Call,        0, 7600,    0,   0,    0, 40 },
    { 16, "GETROWADDR",   0x6640, RoutineKind::Call,        0, 2100,    0,   0,    0, 40 },
    {  0, "EXPLODE",      0x6B00, RoutineKind::Call,        0,    0,    0,   0, 1400,  1 },
    { 18, "CLICKSPEAKER", 0x6B60, RoutineKind::Call,        0,    0,    0,   0, 6200, 30 },
    { 18, "RANDOM",       0x6E10, RoutineKind::Call,        0,    0,    0,   0,  500,  8 },
    {  0, "PLAYMUSIC",    0x6C00, RoutineKind::Interrupt, 380,  380,  520,   0,    0,  1 },
    { 21, "SETVOICE",     0x6C80, RoutineKind::Call,      160,  160,  310,   0,    0,  3 },
    {  0, "WAITVBL",      0x6040, RoutineKind::Call,        0,    0,    0,   0,    0,  1 },
};

static constexpr size_t  s_kNodeCount = std::size (s_kNodes);
static constexpr size_t  s_kWaitNode  = s_kNodeCount - 1;


//  The opcodes' parts of the profile's cycles, in thousandths, with the
//  cycles each takes.
struct SampleOpcode
{
    const char  * mnemonic = "";
    const char  * mode     = "";
    int           share    = 0;
    int           cycles   = 0;
};

static constexpr SampleOpcode  s_kOpcodes[] =
{
    { "LDA", "(Zero Page), Y", 168, 5 }, { "STA", "(Zero Page), Y", 142, 6 }, { "BNE", "Relative",     121, 3 },
    { "DEY", "[No Operand]",    92, 2 }, { "LDA", "Absolute, X",     87, 4 }, { "BIT", "Absolute",      74, 4 },
    { "ORA", "Zero Page",       61, 3 }, { "JSR", "Jump Absolute",   58, 6 }, { "RTS", "[No Operand]",  57, 6 },
    { "BPL", "Relative",        49, 3 }, { "INC", "Zero Page",       41, 5 }, { "ADC", "Zero Page",     29, 3 },
    { "CLC", "[No Operand]",    21, 2 },
};





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::IsNeeded
//
////////////////////////////////////////////////////////////////////////////////

bool WalkthroughSamples::IsNeeded (const DebuggerViewSnapshot & machine, DebuggerSample sample)
{
    switch (sample)
    {
        case DebuggerSample::Profile:  return true;
        case DebuggerSample::Basic:    return !machine.basic.has_value() || !machine.basic->hasProgram || !machine.basic->hasValues || !machine.basic->line.has_value();
        case DebuggerSample::C:        return machine.cInfo == nullptr || machine.cFrames.empty();
        case DebuggerSample::Pascal:   return machine.pascalView == nullptr || !PascalViewBuilder::HasProgram (*machine.pascalView);
        case DebuggerSample::Assembly: return !machine.source.has_value() || machine.source->files.empty() || machine.source->IsPascalFile (machine.source->files.front().id);
        case DebuggerSample::None:     break;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::Apply
//
////////////////////////////////////////////////////////////////////////////////

WalkthroughSamples::Snapshot WalkthroughSamples::Apply (const Snapshot & machine, DebuggerSample sample)
{
    std::shared_ptr<DebuggerViewSnapshot>  snapshot;



    if (machine == nullptr || !IsNeeded (*machine, sample))
    {
        return machine;
    }

    snapshot = std::make_shared<DebuggerViewSnapshot> (*machine);

    switch (sample)
    {
        case DebuggerSample::Profile:  AddProfile  (*snapshot); break;
        case DebuggerSample::Basic:    AddBasic    (*snapshot); break;
        case DebuggerSample::C:        AddC        (*snapshot); break;
        case DebuggerSample::Pascal:   AddPascal   (*snapshot); break;
        case DebuggerSample::Assembly: AddAssembly (*snapshot); break;
        case DebuggerSample::None:                              break;
    }

    return snapshot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::AddProfile
//
////////////////////////////////////////////////////////////////////////////////

void WalkthroughSamples::AddProfile (DebuggerViewSnapshot & snapshot)
{
    if (!m_profile.has_value())
    {
        m_profile          = MakeProfile();
        m_profileByAddress = m_profile;

        m_profileByAddress->list = ProfileList::Addresses;
        AddAddresses (*m_profileByAddress);
    }

    snapshot.isSampleProfile  = true;
    snapshot.profile          = m_profile;
    snapshot.profileByAddress = m_profileByAddress;
    snapshot.profileProgress.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::GetNodeCycles
//
//  A routine's cycles in a frame, before the frame is filled by waiting or
//  cut to what a frame has. The enemies grow in number until an explosion
//  takes some, and each routine's cycles vary a little from frame to frame.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t WalkthroughSamples::GetNodeCycles (size_t node, int frame)
{
    const SampleNode  & each    = s_kNodes[node];
    double              enemies = 0.0;
    double              cycles  = 0.0;
    bool                isBlast = false;



    if (frame < s_kBuildFrame)
    {
        cycles = each.title;
    }
    else if (frame < s_kPlayFrame)
    {
        cycles = each.build;
    }
    else
    {
        enemies = 2.0 + (double) (frame - s_kPlayFrame) / 18.0;

        for (int blast : s_kBlasts)
        {
            isBlast  = isBlast || (frame >= blast && frame < blast + s_kBlastFrames);
            enemies -= (frame >= blast) ? 2.5 : 0.0;
        }

        cycles = each.play + each.enemy * enemies + (isBlast ? each.blast : 0);
    }

    return (uint64_t) (cycles * (1.0 + 0.16 * std::sin ((double) frame * 0.7 + (double) node * 1.7)));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::MakeProfile
//
//  Each frame's cycles by routine, then the tree and the routines from their
//  sums, in the orders ExecutionHandlers::BuildRoutines puts them in: the
//  routines by self cycles, and each node's callees by their totals.
//
////////////////////////////////////////////////////////////////////////////////

ProfileData WalkthroughSamples::MakeProfile()
{
    constexpr uint64_t                                 kFrame     = RoutineProfile::kCyclesPerFrame;
    constexpr uint64_t                                 kPerCall   = 4;     // the average cycles of an instruction
    ProfileData                                        profile;
    std::array<uint64_t, s_kNodeCount>                 self       = {};
    std::array<uint64_t, s_kNodeCount>                 total      = {};
    std::array<uint64_t, s_kNodeCount>                 calls      = {};
    std::array<size_t, s_kNodeCount>                   routineOf  = {};
    std::vector<size_t>                                order;
    std::vector<size_t>                                place;
    std::vector<ProfileRoutineEntry>                   routines;
    std::vector<std::pair<size_t, int>>                pending    = { { 0, 0 } };
    std::vector<std::array<uint64_t, s_kNodeCount>>    frames ((size_t) s_kFrames);



    for (int frame = 0; frame < s_kFrames; frame++)
    {
        std::array<uint64_t, s_kNodeCount>  & cycles = frames[(size_t) frame];
        uint64_t                              busy   = 0;

        for (size_t node = 0; node < s_kNodeCount; node++)
        {
            cycles[node] = GetNodeCycles (node, frame);
            busy        += cycles[node];
        }

        //  A frame with cycles to spare waits for the vertical blank, and
        //  one with too many runs over into the next.
        for (size_t node = 0; node < s_kNodeCount && busy > kFrame; node++)
        {
            cycles[node] = cycles[node] * kFrame / busy;
        }

        cycles[s_kWaitNode] += (busy < kFrame) ? kFrame - busy : 0;

        for (size_t node = 0; node < s_kNodeCount; node++)
        {
            self [node] += cycles[node];
            calls[node] += (cycles[node] > 0) ? (uint64_t) s_kNodes[node].calls : 0;
        }
    }

    //  Callers come before what they call, so sums go up the tree in reverse.
    total = self;

    for (size_t node = s_kNodeCount - 1; node > 0; node--)
    {
        total[(size_t) s_kNodes[node].parent] += total[node];
    }

    for (size_t node = 0; node < s_kNodeCount; node++)
    {
        const SampleNode  & each  = s_kNodes[node];
        auto                found = std::ranges::find_if (routines, [&each] (const ProfileRoutineEntry & entry) { return entry.address == each.address && entry.kind == each.kind; });

        if (found == routines.end())
        {
            found = routines.insert (routines.end(), ProfileRoutineEntry { each.address, each.kind, each.symbol });
        }

        found->self     += self [node];
        found->total    += total[node];
        found->calls    += calls[node];
        routineOf[node]  = (size_t) (found - routines.begin());
    }

    order.resize (routines.size());
    place.resize (routines.size());
    std::iota (order.begin(), order.end(), (size_t) 0);
    std::ranges::stable_sort (order, [&routines] (size_t a, size_t b) { return routines[a].self > routines[b].self; });

    for (size_t i = 0; i < order.size(); i++)
    {
        place[order[i]] = i;
        profile.routines.push_back (routines[order[i]]);
    }

    while (!pending.empty())
    {
        size_t               node  = pending.back().first;
        int                  depth = pending.back().second;
        std::vector<size_t>  callees;



        pending.pop_back();
        profile.tree.push_back (ProfileTreeEntry { place[routineOf[node]], depth, self[node], total[node], calls[node] });

        for (size_t callee = node + 1; callee < s_kNodeCount; callee++)
        {
            if (s_kNodes[callee].parent == (int) node)
            {
                callees.push_back (callee);
            }
        }

        //  The hottest callee goes on last, so it comes off first.
        std::ranges::stable_sort (callees, [&total] (size_t a, size_t b) { return total[a] < total[b]; });

        for (size_t callee : callees)
        {
            pending.push_back ({ callee, depth + 1 });
        }
    }

    for (int frame = 0; frame < s_kFrames; frame++)
    {
        ProfileFrameEntry           entry;
        std::map<size_t, uint64_t>  shares;

        entry.index = s_kFirstFrame + (uint64_t) frame;

        for (size_t node = 0; node < s_kNodeCount; node++)
        {
            shares[place[routineOf[node]]] += frames[(size_t) frame][node];
        }

        for (const auto & [routine, cycles] : shares)
        {
            if (cycles > 0)
            {
                entry.shares.push_back ({ routine, cycles });
            }
        }

        std::ranges::stable_sort (entry.shares, [] (const auto & a, const auto & b) { return a.second > b.second; });

        while (entry.shares.size() > RoutineProfile::kSharesPerFrame)
        {
            entry.other += entry.shares.back().second;
            entry.shares.pop_back();
        }

        profile.frames.push_back (std::move (entry));
    }

    profile.isOn         = true;
    profile.cycles       = total[0];
    profile.instructions = total[0] / kPerCall;
    profile.pageCross    = total[0] / 210;
    profile.branchTaken  = total[0] / 26;
    profile.branchCross  = total[0] / 900;
    profile.historyRange = CycleRange { s_kFirstFrame * kFrame, (s_kFirstFrame + s_kFrames) * kFrame - 1 };
    profile.topAddresses = { { 0x6012, "MAINLOOP", self[0] } };

    AddOpcodes (profile);
    return profile;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::AddOpcodes
//
////////////////////////////////////////////////////////////////////////////////

void WalkthroughSamples::AddOpcodes (ProfileData & profile)
{
    for (const SampleOpcode & each : s_kOpcodes)
    {
        uint64_t  cycles = profile.cycles * (uint64_t) each.share / 1000;

        profile.opcodes.push_back ({ each.mnemonic, each.mode, cycles / (uint64_t) each.cycles, cycles });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::AddAddresses
//
//  Each routine's self cycles spread over the first few of its instructions,
//  most of them in its loop, the hottest addresses first.
//
////////////////////////////////////////////////////////////////////////////////

void WalkthroughSamples::AddAddresses (ProfileData & profile)
{
    struct Part
    {
        Word  offset = 0;
        int   share  = 0;     // in hundredths
    };

    static constexpr Part  kParts[] = { { 0, 4 }, { 6, 27 }, { 8, 31 }, { 11, 14 }, { 12, 24 } };



    for (const ProfileRoutineEntry & routine : profile.routines)
    {
        for (const Part & part : kParts)
        {
            if (routine.kind != RoutineKind::Top)
            {
                profile.addresses.push_back ({ (Word) (routine.address + part.offset), part.offset == 0 ? routine.symbol : std::string(),
                                               routine.self * (uint64_t) part.share / 100 });
            }
        }
    }

    std::ranges::stable_sort (profile.addresses, [] (const ProfileAddressEntry & a, const ProfileAddressEntry & b) { return a.cycles > b.cycles; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::MakeBasic
//
//  The listing is the tokenized program's, read as the machine's is. The
//  variables are what the program has set by its third GOSUB.
//
////////////////////////////////////////////////////////////////////////////////

DebuggerViewSnapshot::BasicState WalkthroughSamples::MakeBasic()
{
    HRESULT                           hr        = S_OK;
    DebuggerViewSnapshot::BasicState  basic;
    std::vector<Byte>                 tokenized;
    std::vector<Byte>                 memory    = std::vector<Byte> (0x10000, 0);
    ApplesoftListingError             error;
    auto                              peek      = [&memory] (Word address) { return memory[address]; };
    ApplesoftProgram                  program (peek);



    hr = ApplesoftTokenizer::Tokenize (s_kpszBasicText, tokenized, error);
    CHRA (hr);

    for (const ApplesoftProgram::Write & write : ApplesoftProgram::MakeLoadWrites (tokenized, 0x9600))
    {
        std::ranges::copy (write.second, memory.begin() + write.first);
    }

    basic.isApplesoft = true;
    basic.hasProgram  = program.TryGetListing (basic.lines);
    basic.hasValues   = true;
    basic.line        = s_kBasicStop;
    basic.variables   = { { "I", BasicType::Real,   0, "3"     }, { "T",  BasicType::Real,   0, "22050" },
                          { "H", BasicType::Real,   0, "8750"  }, { "W$", BasicType::String, 0, "LEE"   } };
    basic.arrays      = { { "N$", BasicType::String, 0, { 6 }, { "", "KIM", "LEE", "ROZ", "", "" } },
                          { "S",  BasicType::Real,   0, { 6 }, { "0", "4200", "8750", "9100", "0", "0" } } };
    basic.frames      = { { BasicFrameKind::Gosub, 0x01F0, 60 }, { BasicFrameKind::For, 0x01DE, 40, "I", "5", "1" } };

    for (const BasicLine & line : basic.lines)
    {
        if (line.number == s_kBasicStop)
        {
            basic.textPointer = (Word) (line.address + 4);
        }
    }

Error:
    return basic;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::AddBasic
//
//  The program, and what the other panes have for it: two watches, a
//  breakpoint of each of BASIC's kinds, and the PC where Applesoft BASIC
//  starts a statement, so Autos lists the statement's variables.
//
////////////////////////////////////////////////////////////////////////////////

void WalkthroughSamples::AddBasic (DebuggerViewSnapshot & snapshot)
{
    DebuggerViewSnapshot::WatchLine       name;
    DebuggerViewSnapshot::WatchLine       score;
    DebuggerViewSnapshot::BreakpointLine  line;
    DebuggerViewSnapshot::BreakpointLine  variable;
    DebuggerViewSnapshot::BreakpointLine  error;



    if (!m_basic.has_value())
    {
        m_basic = MakeBasic();
    }

    name.id                 = 1;
    name.basicName          = "N$(I)";
    name.value              = "\"ROZ\"";
    score.id                = 2;
    score.basicName         = "S(3)";
    score.value             = "9100";

    line.id                 = 1;
    line.address            = s_kBasicBreakpoint;
    line.info.id            = line.id;
    line.info.kind          = BreakpointKind::BasicLine;
    line.info.address       = s_kBasicBreakpoint;
    line.info.hits          = 3;
    variable.id             = 2;
    variable.info.id        = variable.id;
    variable.info.kind      = BreakpointKind::BasicVariable;
    variable.info.basicName = "H";
    variable.info.hits      = 2;
    error.id                = 3;
    error.info.id           = error.id;
    error.info.kind         = BreakpointKind::BasicError;

    snapshot.pc          = s_kBasicNewStatement;
    snapshot.autoWatches.clear();
    snapshot.basic       = m_basic;
    snapshot.watches     = { name, score };
    snapshot.breakpoints = { line, variable, error };
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::FindLine
//
//  The 1-based line that contains a part of the text; 0 for none.
//
////////////////////////////////////////////////////////////////////////////////

int WalkthroughSamples::FindLine (const std::string & text, const std::string & part)
{
    size_t  at = text.find (part);



    return (at == std::string::npos) ? 0 : 1 + (int) std::count (text.begin(), text.begin() + (ptrdiff_t) at, '\n');
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::MakeSource
//
//  A debug file of one source file, stopped at the line that contains
//  `stoppedAt`. The program key distinguishes it from any debug file the
//  user loads.
//
////////////////////////////////////////////////////////////////////////////////

WalkthroughSamples::SourceState WalkthroughSamples::MakeSource (const char * name, const std::string & text, const char * stoppedAt, const char * breakpointAt)
{
    SourceState      source;
    DebugSourceFile  file;



    file.name              = name;
    file.size              = text.size();
    source.programKey      = std::string ("walkthrough sample ") + name;
    source.files           = { file };
    source.fileId          = file.id;
    source.line            = FindLine (text, stoppedAt);
    source.bodyFileId      = source.fileId;
    source.bodyLine        = source.line;
    source.stepBySource    = true;
    source.places          = { { source.fileId, source.line } };
    source.breakpointLines = { { source.fileId, FindLine (text, breakpointAt), 1 } };
    source.sampleText      = std::make_shared<const std::map<int, std::string>> (std::map<int, std::string> { { file.id, text } });

    return source;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::MakeRow
//
////////////////////////////////////////////////////////////////////////////////

CWatchRow WalkthroughSamples::MakeRow (const char * path, const char * name, const char * type, const char * value, int depth, bool isExpandable)
{
    CWatchRow  row;



    row.path         = path;
    row.name         = name;
    row.typeName     = type;
    row.value        = value;
    row.depth        = depth;
    row.isExpandable = isExpandable;

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::MakeFrame
//
////////////////////////////////////////////////////////////////////////////////

CFrame WalkthroughSamples::MakeFrame (const char * name, uint32_t pc, int line)
{
    CFrame  frame;



    frame.pc   = pc;
    frame.file = 0;
    frame.line = (uint32_t) line;
    frame.name = name;
    frame.path = s_kpszCName;

    return frame;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::AddC
//
//  A stop in MovePlayer, on the coin at column 20: the source, the frame's
//  variables, the statement's, two watches, the soft stack, and the
//  imaginary registers. A program's C debug info is left in place, so its
//  panes the user closed stay closed after the walkthrough.
//
////////////////////////////////////////////////////////////////////////////////

void WalkthroughSamples::AddC (DebuggerViewSnapshot & snapshot)
{
    const CWatchRow                             player  = MakeRow ("player",        "player", "Player *", "$2003", 0, true);
    const CWatchRow                             x       = MakeRow ("player->x",     "x",      "uint8_t",  "20", 1);
    const CWatchRow                             y       = MakeRow ("player->y",     "y",      "uint8_t",  "12", 1);
    const CWatchRow                             dx      = MakeRow ("player->dx",    "dx",     "int8_t",   "1",  1);
    const CWatchRow                             score   = MakeRow ("player->score", "score",  "uint16_t", "30", 1);
    const CWatchRow                             steps   = MakeRow ("steps",         "steps",  "uint8_t",  "4");
    const CWatchRow                             step    = MakeRow ("step",          "step",   "uint8_t",  "1");
    const CWatchRow                             coin    = MakeRow ("coin",          "coin",   "uint8_t",  "3");
    const CWatchRow                             points  = MakeRow ("player->score", "player->score", "uint16_t", "30");
    const CWatchRow                             taken   = MakeRow ("g_coins[coin]", "g_coins[coin]", "uint8_t",  "20");
    CSoftRegisters::Bytes                       bytes   = { 0xF4, 0xBE, 0x03, 0x20, 0x04, 0x01, 0x03, 0x14, 0x0E, 0x20 };
    DebuggerViewSnapshot::WatchLine             first;
    DebuggerViewSnapshot::WatchLine             second;



    if (!m_cSource.has_value())
    {
        m_cSource = MakeSource (s_kpszCName, s_kpszCText, s_kpszCStop, s_kpszCBreakpoint);
        m_cInfo   = std::make_shared<const CDebugInfo>();
    }

    first.id          = 1;
    first.expression  = points.path;
    first.value       = points.value;
    first.cRows       = { points };
    second.id         = 2;
    second.expression = taken.path;
    second.value      = taken.value;
    second.cRows      = { taken };

    snapshot.cInfo        = (snapshot.cInfo != nullptr) ? snapshot.cInfo : m_cInfo;
    snapshot.source       = m_cSource;
    snapshot.watches      = { first, second };
    snapshot.cLocals      = { player, x, y, dx, score, steps, step, coin };
    snapshot.cFrame       = 0;
    snapshot.cFrames      = { MakeFrame ("MovePlayer", 0x219C, m_cSource->line), MakeFrame ("main", 0x21F2, FindLine (s_kpszCText, s_kpszCCall)) };
    snapshot.isAtSourceLine   = true;
    snapshot.isAtPCode        = false;
    snapshot.cAutoWatches = { { points.path, { points }, false, {} },
                              { player.path, { player, x, y, dx, score }, false, {} },
                              { coin.path,   { coin },   true,  { coin.path } } };
    snapshot.softStack    = { { "MovePlayer", false, 0xBEF4, "03 20", "player" },
                              { "MovePlayer", true,  0xBEF6, "04",    "steps"  },
                              { "MovePlayer", true,  0xBEF7, "01",    "step"   },
                              { "MovePlayer", true,  0xBEF8, "03",    "coin"   },
                              { "main",       false, 0xBEF9, "00 1A", ""       } };

    snapshot.softRegisters.clear();
    SoftRegisterRows::AddRows (bytes, snapshot.softRegisters);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::AddPascal
//
////////////////////////////////////////////////////////////////////////////////

void WalkthroughSamples::AddPascal (DebuggerViewSnapshot & snapshot)
{
    if (m_pascal == nullptr)
    {
        m_pascal = std::make_shared<const PascalSample>();
    }

    m_pascal->AddTo (snapshot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::AddAssembly
//
////////////////////////////////////////////////////////////////////////////////

void WalkthroughSamples::AddAssembly (DebuggerViewSnapshot & snapshot)
{
    if (!m_assemblySource.has_value())
    {
        m_assemblySource = MakeSource (s_kpszAssemblyName, s_kpszAssemblyText, s_kpszAssemblyStop, s_kpszAssemblyBreakpoint);
    }

    snapshot.source = m_assemblySource;

    AddCode (snapshot, *m_assemblySource);
    AddHeat (snapshot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::AddCode
//
//  The assembly sample's code in place of the machine's in each open
//  disassembly, and the addresses of its source lines.
//
////////////////////////////////////////////////////////////////////////////////

void WalkthroughSamples::AddCode (DebuggerViewSnapshot & snapshot, const SourceState & source)
{
    std::vector<DebuggerViewSnapshot::CodeLine>           lines;
    std::map<std::pair<int, int>, Word>                   addresses;
    std::map<std::pair<int, int>, std::pair<Word, Word>>  ranges;



    for (const SampleCode & each : s_kAssemblyCode)
    {
        DebuggerViewSnapshot::CodeLine  line;
        std::string                     operand = (each.shown[0] != '\0') ? each.shown : each.operand;
        Word                            last    = (Word) (each.address + (std::strlen (each.bytes) + 1) / 3 - 1);
        std::pair<int, int>             place;

        line.address                      = each.address;
        line.bytes                        = each.bytes;
        line.label                        = each.label;
        line.instruction                  = operand.empty() ? each.mnemonic : each.mnemonic + (" " + operand);
        line.sourceFileId                 = source.fileId;
        line.sourceLine                   = FindLine (s_kpszAssemblyText, each.source);
        line.isCurrent                    = line.sourceLine == source.line;
        line.dataOrigin                   = (each.address >= s_kAssemblyMessage) ? DataOrigin::DebugFile : DataOrigin::None;
        line.annotationParts.registers    = each.registers;
        line.annotationParts.operandValue = each.operandValue;
        line.annotationParts.flags        = each.flags;
        line.annotation                   = CodeAnnotations::ComposeAnnotation (line.annotationParts, true, false);
        place                             = { line.sourceFileId, line.sourceLine };

        if (each.shown[0] != '\0')
        {
            line.memoryOperand = each.operand;
            line.shownOperand  = each.shown;
        }

        if (line.isCurrent)
        {
            line.effect = s_kpszAssemblyEffect;
        }

        for (const std::tuple<int, int, int> & breakpoint : source.breakpointLines)
        {
            line.hasBreakpoint = line.hasBreakpoint || std::get<1> (breakpoint) == line.sourceLine;
        }

        addresses.try_emplace (place, each.address);
        ranges.try_emplace    (place, each.address, last).first->second.second = last;
        lines.push_back       (std::move (line));
    }

    for (size_t view = 0; view < snapshot.codeViews.size(); view++)
    {
        if (view == 0 || !snapshot.codeViews[view].empty())
        {
            snapshot.codeViews[view] = lines;
        }
    }

    snapshot.source->lineAddresses = std::make_shared<const std::map<std::pair<int, int>, Word>>                  (std::move (addresses));
    snapshot.source->lineRanges    = std::make_shared<const std::map<std::pair<int, int>, std::pair<Word, Word>>> (std::move (ranges));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WalkthroughSamples::AddHeat
//
//  The assembly sample's heat, in place of the machine's at the sample's
//  addresses.
//
////////////////////////////////////////////////////////////////////////////////

void WalkthroughSamples::AddHeat (DebuggerViewSnapshot & snapshot)
{
    using Levels = DebuggerViewSnapshot::HeatColumnLevels;

    static constexpr size_t  kAddresses = 0x10000;
    std::shared_ptr<Levels>  levels     = (snapshot.heatColumns != nullptr) ? std::make_shared<Levels> (*snapshot.heatColumns) : std::make_shared<Levels>();



    for (std::vector<Byte> * each : { &levels->execute, &levels->read, &levels->write, &levels->statement })
    {
        each->resize (kAddresses);
    }

    for (std::vector<uint32_t> * each : { &levels->executeCount, &levels->readCount, &levels->writeCount, &levels->statementCount })
    {
        each->resize (kAddresses);
    }

    for (const SampleCode & each : s_kAssemblyCode)
    {
        size_t  size = (std::strlen (each.bytes) + 1) / 3;

        for (size_t address = each.address; address < each.address + size; address++)
        {
            levels->execute[address]      = each.heat;
            levels->executeCount[address] = 0;
            levels->read[address]         = 0;
            levels->readCount[address]    = 0;
            levels->write[address]        = 0;
            levels->writeCount[address]   = 0;
        }
    }

    for (int i = 0; i < s_kMessageRead; i++)
    {
        levels->read[(size_t) s_kAssemblyMessage + i]      = s_kAssemblyCode[2].heat;
        levels->readCount[(size_t) s_kAssemblyMessage + i] = 1;
    }

    snapshot.heatColumns = levels;
}
