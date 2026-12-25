/**
 * @file Sea.h
 * @brief The swell of the sea (25.12.2026): its wave trains' phases, summed on the host so that the swell's period may
 *        glide and the sea may run all night.
 *
 * The sea (Weather, surfKernel) is SurfWaves trains about the swell's period, running onto a shore along the field. The
 * card used to work every train out from a clock, k x - w t. While the period glided between two presets, w changed under a t
 * of minutes or hours, and for the length of the glide the waves raced (dozens to two hundred a minute instead of six);
 * and the clock was a single-precision sum, slow after an hour and at rest after a night. Now each train carries its
 * phase in the middle of the shore, moved on by w dt a block, and the along-shore part of its wave number beside it.
 *
 * That part follows the period too (deep water: k = w^2 / g), but no faster than the crests can turn without being
 * heard as faster waves at the shore's ends.
 *
 * Plain C++, no CUDA types: the self-test counts the waves of a night on the processor.
 * @author Rene Weller
 */
#pragma once

#include "additiv/Cloud.h"

#include <array>

namespace additiv
{

/** @brief The wave trains of the swell. */
class Swell
{
public:
    Swell();

    /** @brief The sea as at the start: the next step begins it anew. */
    void reset();

    /**
     * @brief Runs on by a block.
     * @param[in] period  the swell's period, seconds (at least 1)
     * @param[in] dt      the block, seconds
     * @param[in] silent  the sea was silent until now: the crests lie along the period's own angles at once
     */
    void step( double period, double dt, bool silent );

    /**
     * @brief Hands the trains to the card.
     * @param[out] w  the weather's settings
     */
    void write( Weather &w ) const;

    /**
     * @brief The water at one place, as the card works it out.
     * @param[in] x  metres along the shore from its left end
     * @return its height in standard deviations, before the wind's part
     */
    double height( double x ) const;

private:
    /** @brief One train. */
    struct Train
    {
        double m_ratio = 1.0;    ///< its frequency against the swell's
        double m_slant = 0.0;    ///< the sine of the angle it comes in at
        double m_start = 0.0;    ///< its phase at the left end of the shore when the sea begins
        double m_height = 0.0;   ///< its height, all together of standard deviation 1
        double m_phase = 0.0;    ///< its phase in the middle of the shore, 0 .. 2 pi
        double m_along = 0.0;    ///< its wave number along the shore, radians a metre
    };

    std::array<Train, SurfWaves> m_trains;            ///< the trains
    bool                         m_begun = false;     ///< it has run since reset()
};

}   // namespace additiv
