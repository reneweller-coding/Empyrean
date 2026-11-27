/**
 * @file CastView.h
 * @brief The Cast page (27.11.2026, Noctuary's docs/PLAN_MOTION.md): who plays what. Home and up to three guests sit
 *        in four places; this piece's two sounds (A: the first conductor's or the low notes, B: the second's or the
 *        high ones) are marked; the piece's progress with its form drawn as it unfolds; and the conductors' notes that
 *        sound, each in the row of the sound it plays, along the keyboard. The cast's knobs above it.
 * @author Rene Weller
 */
#pragma once

#include "ParamPage.h"
#include "PluginProcessor.h"

#include <array>
#include <vector>

/** @brief The cast's picture (see the file comment). */
class CastView final : public juce::Component, private juce::Timer
{
public:
    /**
     * @brief The cast of @p proc's engine.
     * @param[in,out] proc  the processor
     */
    explicit CastView( AdditivProcessor &proc );
    /**
     * @brief The places, the piece, the notes.
     * @param[in,out] g  where
     */
    void paint( juce::Graphics &g ) override;
    /** @brief The picture in words, for the help. @return the text */
    juce::String describe() const;

private:
    /** @brief Fifteen times a second while it is seen: the picture read again. */
    void timerCallback() override;
    /** @brief The engine's picture and the places' names, read now. */
    void read();

    AdditivProcessor           &m_proc;           ///< whose engine
    additiv::CastPicture        m_pic;            ///< the engine's picture, as last read
    std::array<juce::String, 4> m_names;          ///< home's preset and the guests'
    int                         m_formPiece = -1; ///< the piece m_form was drawn for
    std::vector<juce::Point<float>> m_form;       ///< the form so far: (phase, height)
};

/** @brief The Cast page: its knobs at the top, the cast's picture below. */
class CastPage final : public juce::Component
{
public:
    /**
     * @brief Builds the page.
     * @param[in,out] proc     the processor
     * @param[in]     actions  the controls' right-click menu
     * @param[in,out] live     the live rings
     */
    CastPage( AdditivProcessor &proc, const frame::ControlActions &actions, frame::LiveRings *live );
    /**
     * @brief The height the page needs at a width.
     * @param[in] w  pixels
     * @return pixels
     */
    int heightFor( int w ) const;
    /** @brief The knobs at the top, the picture below in the rest. */
    void resized() override;
    /** @brief The page in words. @return the text */
    juce::String describe() const;

private:
    ParamPage m_params;   ///< Cast, Pieces
    CastView  m_view;     ///< the picture
};
