/**
 * @file NotesView.h
 * @brief The notes as they happen (04.12.2026, Noctuary's roll): a piano roll scrolling left, one column a tick, each
 *        note a bar in the colour of the sound it plays (home, guest 1 .. 3 -- the Cast page names them), its name
 *        where the bar begins and the notes sounding now named at the right edge. The Conductor page shows every note,
 *        the Autoplay page every note and the second conductor's alone.
 * @author Rene Weller
 */
#pragma once

#include "ParamPage.h"
#include "PluginProcessor.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

/** @brief The roll (see the file comment). */
class NotesView final : public juce::Component, private juce::Timer
{
public:
    /** @brief Whose notes it draws. */
    enum class WhoE
    {
        ALL,    ///< every note that sounds: played, the conductor's, the second conductor's
        SECOND  ///< the second conductor's alone
    };
    /**
     * @brief The roll of @p proc's notes.
     * @param[in,out] proc  the processor
     * @param[in]     who   whose notes
     */
    NotesView( AdditivProcessor &proc, WhoE who );
    /**
     * @brief The octave lines, the bars, their names, the colours' key.
     * @param[in,out] g  where
     */
    void paint( juce::Graphics &g ) override;
    /** @brief The picture in words, for the help. @return the text */
    juce::String describe() const;

private:
    /** @brief Fifteen times a second while it is seen: the sounding notes into the newest column. */
    void timerCallback() override;

    static constexpr int Cols = 240;   ///< 16 s at 15 Hz
    AdditivProcessor    &m_proc;       ///< whose notes
    WhoE                 m_who;        ///< whose notes it draws
    /// the ring of columns: per note at each tick 0 silent, 1 home's sound, 2 .. 4 a guest's
    std::vector<std::array<std::uint8_t, 128>> m_hist = std::vector<std::array<std::uint8_t, 128>>( Cols );
    int m_head = 0;   ///< the column written next
    int m_lo = 36;    ///< the bottom of the range in view (widened as notes arrive)
    int m_hi = 84;    ///< its top
};

/** @brief A page of knobs above and rolls below: the Conductor page (every note), the Autoplay page (every note and the
 *         second conductor's). */
class NotesPage final : public juce::Component
{
public:
    /**
     * @brief Builds the page.
     * @param[in,out] proc     the processor
     * @param[in]     actions  the controls' right-click menu
     * @param[in]     groups   the knobs' boxes
     * @param[in]     rolls    the rolls below, side by side
     * @param[in,out] live     the live rings
     */
    NotesPage( AdditivProcessor &proc, const frame::ControlActions &actions, std::vector<ParamPage::Group> groups,
               const std::vector<NotesView::WhoE> &rolls, frame::LiveRings *live );
    /**
     * @brief The height the page needs at a width.
     * @param[in] w  pixels
     * @return pixels
     */
    int heightFor( int w ) const { return m_params.heightFor( w ) + RollMin + 10; }
    /** @brief The knobs at the top, the rolls in the rest. */
    void resized() override;
    /** @brief The page in words. @return the text */
    juce::String describe() const;

private:
    static constexpr int RollMin = 150;   ///< the rolls' least height
    ParamPage            m_params;        ///< the knobs
    std::vector<std::unique_ptr<NotesView>> m_rolls;   ///< the rolls
};
