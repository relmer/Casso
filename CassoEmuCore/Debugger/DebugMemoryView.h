#pragma once

#include "Debugger/DebugAddress.h"
#include "Debugger/Reply.h"

struct DebugMemorySpace;
struct DebugSpaceImage;

class MachineHost;
class PremiumSoftCard;
struct DebugMemoryImage;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugMemoryView
//
//  The machine's address space as the CPU would see it under the current
//  banking, read and written without side effects. Nothing here reads a soft
//  switch, latches the Cxxx ROM router, or touches a device.
//
//  The Z80's space has Z80 addresses. A SoftCard's or a Z-RAM's Z80 reads the
//  Apple's memory under the current banking, at the address Z80AddressMap
//  returns. A Premium SoftCard IIe's reads the 64 KB on its card.
//
////////////////////////////////////////////////////////////////////////////////

class DebugMemoryView
{
public:
    explicit DebugMemoryView (MachineHost & host);

    bool          TryPeek        (Word address, Byte & value) const;
    bool          TryPeekZ80     (Word address, Byte & value) const;
    bool          TryPeekIo      (Word address, Byte & value) const;
    bool          TryPeekRom     (Word address, Byte & value) const;
    bool          TryPoke        (Word address, Byte value);
    bool          TryPatch       (Word address, Byte value);
    MemoryRegion  GetRegion      (Word address) const;

    //  The slot whose expansion ROM is selected, 0 with none; false on a
    //  machine with no slots.
    bool          TryGetExpansionRomSlot (int & slot) const;

    //  A key for what is mapped at an address, for a call frame's site: the
    //  region, and for slot ROM in $C800-$CFFF the slot whose expansion ROM
    //  is selected. Never 0, which is unknown.
    uint16_t         GetSourceKey   (Word address) const;
    //  The bank a source key is for, and the current view for a key that is
    //  0 or is for memory no bank has.
    static DebugAddress  GetSourceSpace (uint16_t source);
    static uint16_t      MakeSourceKey  (MemoryRegion region, Word address, int slot);
    void                 CopyAll        (DebugMemoryImage & image) const;
    void                 GetSpaces      (std::vector<DebugMemorySpace> & spaces) const;
    void                 CopySpaces     (std::vector<DebugSpaceImage> & images) const;
    bool                 TrySelectSpace (const std::string & word);

    //  An address in a given space, read and written without side effects.
    bool          TryPeek             (const DebugAddress & address, Byte & value) const;
    bool          TryPoke             (const DebugAddress & address, Byte value);
    bool          TryPatch            (const DebugAddress & address, Byte value);
    bool          TryGetRegion        (const DebugAddress & address, MemoryRegion & region) const;
    DebugAddress  ResolveCurrentView  (Word address) const;
    DebugAddress  ResolveSelectedView (Word address) const;

private:
    static constexpr Word    kIoFirst      = 0xC000;
    static constexpr Word    kIoLast       = 0xC0FF;
    static constexpr Word    kSlotRomFirst = 0xC100;
    static constexpr Word    kSlotRomLast  = 0xCFFF;
    static constexpr Word    kLcFirst      = 0xD000;
    static constexpr Word    kLcHighFirst  = 0xE000;
    static constexpr Word    kLcLast       = 0xFFFF;
    static constexpr Word    kPageMask     = 0x00FF;
    static constexpr size_t  kAuxRamSize   = 0x10000;
    static constexpr Word    kLowRamLast   = 0xBFFF;
    static constexpr Byte    kNoRamByte    = 0xFF;

    //  The same for an Apple address, with no space selected or one of the
    //  Apple's.
    bool          TryPeekApple       (Word address, Byte & value) const;
    bool          TryPokeApple       (Word address, Byte value);
    bool          TryPatchApple      (Word address, Byte value);
    MemoryRegion  GetAppleRegion     (Word address) const;

    //  The Premium SoftCard IIe while its memory is the selected space, else
    //  null; and the Apple address for an address in the selected space.
    PremiumSoftCard  * GetSpaceCard () const;
    Word               ToApple      (Word address) const;

    void          CopyFetched          (DebugMemoryImage & image) const;
    bool          TryPeekRomDevice     (Word address, Byte & value) const;
    bool          TryPatchRom          (Word address, Byte value);
    bool          TryPokeShown         (Word address, Byte value);
    bool          IsAuxPage            (const Byte * page) const;
    bool          IsInSpace            (Word address) const;
    Byte        * GetSpaceByte         (Word address) const;
    void          WriteSpace           (Word address, Byte value);
    bool          TrySelectLcSpace     (const std::string & word);
    bool          TrySelectApple3Space (const std::string & word);
    DebugAddress  GetInSpace           (Word address) const;
    Byte        * GetApple3Cell        (const DebugAddress & address) const;

    static MemoryRegion  GetSpaceRegion (const DebugAddress & address);

    MachineHost   & m_host;
    Byte          * m_spaceBase    = nullptr;   // the selected space's byte at m_spaceFirst, or null for the current view
    Byte          * m_spaceHigh    = nullptr;   // a language card space's byte at $E000, or null for a space in one piece
    Word            m_spaceFirst   = 0;
    Word            m_spaceLast    = 0;
    MemoryRegion    m_spaceRegion  = MemoryRegion::MainRam;
    bool            m_isSpaceEmpty = false;     // whether the space is a memory board's bank that isn't installed
    bool            m_isZ80Space   = false;
    DebugAddress    m_apple3Space;              // the selected Apple /// space, or the current view for none
};
