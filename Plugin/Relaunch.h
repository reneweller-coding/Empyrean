/**
 * @file Relaunch.h
 * @brief A standalone instrument that starts itself again after its graphics card has failed (25.12.2026). Shared by the
 *        family's two instruments that compute on one.
 *
 * A driver that has reset the card (an update in the night, a card too hot, a game that crashed) leaves the program's
 * whole CUDA context dead for good: nothing in the same process can bring it back, and an instrument somebody sleeps to
 * would hum or be silent until the morning. A new process can. The old one writes down what it was playing, starts the new
 * one, and leaves; the new one waits until the old one is gone, reads the note and plays on from there, faded in.
 * @author Rene Weller
 */
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace frame
{

/** @brief What was playing, handed from the process that ends to the one that begins. */
struct Relaunch
{
    juce::MemoryBlock m_state;         ///< the instrument's state, as getStateInformation() writes it
    juce::String      m_journey;       ///< the journey's text, "" for none
    int               m_step = 0;      ///< its step
    juce::String      m_desk;          ///< the sleep timer and the night (NightDesk::carry)

    static constexpr int MostPerHour = 3;   ///< a card that fails again and again is left alone
    /**
     * @brief Whether a new process may be started: a standalone, and not more than MostPerHour times in an hour.
     * @param[in] app  the instrument's name
     * @return false in a host, or when it has been tried too often (a muted start is the caller's to judge)
     */
    static bool allowed( const juce::String &app );
    /**
     * @brief Writes the note, starts the program again and ends this one: politely, and after ten seconds by force (a
     *        dead context can hang whatever tries to release it). Message thread.
     * @param[in] app   the instrument's name
     * @param[in] what  what was playing
     * @return false when the new process could not be started; then this one goes on
     */
    static bool go( const juce::String &app, const Relaunch &what );
    /**
     * @brief The note another process has left for this one, taken once. Waits for that process to be gone, 20 s at most.
     *        Call it before the card and the audio device are opened.
     * @param[in]  app   the instrument's name
     * @param[out] what  what was playing
     * @return whether there was a note no older than two minutes
     */
    static bool take( const juce::String &app, Relaunch &what );

private:
    /** @brief The note's file. @param[in] app  the instrument's name @return it, beside the instrument's settings */
    static juce::File note( const juce::String &app );
};

}   // namespace frame
