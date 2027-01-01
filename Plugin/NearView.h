/**
 * @file NearView.h
 * @brief The Near page (29.11.2026): Noctuary's near layer in Empyrean. Its near presets in a box (Noctuary's 512),
 *        what Auto drew for the preset that plays and from which artist's table, the events so far, and the
 *        events' knobs below -- their clock, Auto and Night, their place, a sequence's ring. The Near Source has a
 *        page of its own (PluginEditor.cpp), as in Noctuary.
 * @author Rene Weller
 */
#pragma once

#include "ParamPage.h"
#include "PluginProcessor.h"

/** @brief The Near page (see the file comment). */
class NearPage final : public juce::Component, private juce::Timer
{
public:
    /**
     * @brief Builds the page.
     * @param[in,out] proc     the processor
     * @param[in]     actions  the controls' right-click menu
     * @param[in,out] live     the live rings
     */
    NearPage( AdditivProcessor &proc, const frame::ControlActions &actions, frame::LiveRings *live );
    /**
     * @brief The height the page needs at a width.
     * @param[in] w  pixels
     * @return pixels
     */
    int heightFor( int w ) const;
    /** @brief The box and the line at the top, the knobs below. */
    void resized() override;
    /**
     * @brief The line beside the box: what Auto drew, the events so far.
     * @param[in,out] g  where
     */
    void paint( juce::Graphics &g ) override;
    /** @brief The page in words, for the help. @return the text */
    juce::String describe() const;

private:
    /** @brief Four times a second: the box follows what is loaded, Auto switched on draws, the line is read again. */
    void timerCallback() override;
    /** @return the line beside the box */
    juce::String statusLine() const;

    static constexpr int HeaderHeight = 44;   ///< the box's row

    AdditivProcessor &m_proc;             ///< whose near layer
    juce::ComboBox    m_box;              ///< the near bank
    static constexpr int NotShown = -2;   ///< m_shown before the box was set, and after a choice
    int               m_shown = NotShown; ///< the near preset the box was last set to; -1 for none
    ParamPage         m_params;           ///< the knobs
    bool              m_autoWas = true;   ///< Auto as last seen (switched on: a draw for the preset that plays)
    juce::String      m_line;             ///< the line as last drawn
};
