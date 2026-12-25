/**
 * @file BankSearch.h
 * @brief The index of the preset search (additiv/Search.h) for the panel: built once, on a thread of its own, when the
 *        browser or the palette opens for the first time (25.12.2026). It looks for the near recordings of every
 *        preset, so it may have to wait for a disk: never on the message thread.
 * @author Rene Weller
 */
#pragma once

#include "additiv/Search.h"

#include <juce_events/juce_events.h>

#include <atomic>
#include <memory>

/** @brief The index and the thread that builds it; tells its listeners (on the message thread) when it is there. */
class BankSearch final : public juce::ChangeBroadcaster, private juce::Thread
{
public:
    /** @brief Nothing yet: want() begins. */
    BankSearch() : juce::Thread( "Empyrean preset search" ) {}
    /** @brief Gives a half-built index up. */
    ~BankSearch() override { stopThread( 10000 ); }
    /** @brief Builds the index, unless it is there or on its way (message thread). */
    void want()
    {
        if ( !m_done.load( std::memory_order_acquire ) && !isThreadRunning() ) startThread( Priority::low );
    }
    /** @brief The index. @return nullptr until it is built */
    const additiv::PresetSearch *index() const
    {
        return m_done.load( std::memory_order_acquire ) ? m_index.get() : nullptr;
    }

private:
    /** @brief The thread: builds it, then says so. */
    void run() override
    {
        auto index = std::make_unique<additiv::PresetSearch>( [this] { return threadShouldExit(); } );
        if ( threadShouldExit() ) return;
        m_index = std::move( index );
        m_done.store( true, std::memory_order_release );
        sendChangeMessage();
    }

    std::unique_ptr<additiv::PresetSearch> m_index;           ///< the index, the thread's until m_done
    std::atomic<bool>                      m_done{ false };   ///< it may be read
};
