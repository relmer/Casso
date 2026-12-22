#pragma once

#include "Pch.h"

#include "Devices/Printer/ImageWriterInterpreter.h"
#include "Devices/Printer/PrintRaster.h"

class PrinterByteRing;





////////////////////////////////////////////////////////////////////////////////
//
//  PrinterJob
//
//  The consumer half of the printer pipeline: owns one strip's interpreter and
//  raster and drains raw bytes out of the card's SPSC ring into them. Pure and
//  system-free (FR-017) so the whole drain is unit-testable -- the Casso shell
//  supplies only the worker thread that calls Drain on a cadence and the
//  platform sinks that render/deliver the finished strip.
//
//  Drain is the single-consumer side of the ring contract: exactly one thread
//  (the printer worker) may call it. Interpreter state persists across calls,
//  so a command split across two drains completes correctly.
//
//  An optional byte observer sees every drained byte in order -- the seam the
//  shell uses for the temporary T011 capture tap and future FR-009 diagnostics,
//  without pulling file I/O into the core.
//
////////////////////////////////////////////////////////////////////////////////

class PrinterJob
{
public:
    explicit PrinterJob (PrinterByteRing & ring) : m_ring (ring) {}

    // Power-on / discard: interpreter back to defaults, paper cleared.
    void    Reset ();

    // Pops every byte currently available and feeds it through the interpreter
    // into the raster, appending presentation events. Returns bytes drained.
    size_t  Drain (vector<PrinterEvent> & outEvents);

    // Same, but consumes at most `maxBytes` -- the worker paces this to real
    // ImageWriter speed so the ring backs up and the card's ready line throttles
    // the guest (backpressure). 0 consumes nothing; leftover bytes stay queued.
    size_t  Drain (vector<PrinterEvent> & outEvents, size_t maxBytes);

    // Approximate bytes still queued in the card's ring. The worker uses this to
    // tell "printing" from "idle" so an idle gap never accrues a paced burst.
    uint32_t  GetPendingBytes () const;

    // Host-initiated form feed (the preview's Form feed button): identical to
    // the guest sending $0C. The caller must only invoke this while the
    // printer is idle so it can't interleave with an in-flight command.
    void    FormFeed (vector<PrinterEvent> & outEvents);

    bool                 HasContent () const { return m_raster.GetRowsUsed () > 0; }
    const PrintRaster &  GetRaster  () const { return m_raster; }
    PrintRaster &        GetRaster  ()       { return m_raster; }

    // The print head's position for the FR-034 ink reveal: the raster's paper
    // row (top of the current pin band) plus the interpreter's dot column.
    int                  GetHeadRow        () const { return m_raster.GetPaperRow (); }
    int                  GetHeadColumnDots () const { return m_interpreter.GetHeadColumnDots (); }
    PrintQuality         GetPrintQuality   () const { return m_interpreter.GetPrintQuality (); }

    void    SetByteObserver (function<void (const Byte *, size_t)> observer) { m_observer = move (observer); }

private:
    PrinterByteRing &                        m_ring;
    ImageWriterInterpreter                   m_interpreter;
    PrintRaster                              m_raster;
    function<void (const Byte *, size_t)>    m_observer;
};
