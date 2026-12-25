/**
 * @file Clocks.h
 * @brief Clocks that run right for a whole night (25.12.2026): counts summed in double on the host, handed to the card
 *        as two floats, and read there without losing their fraction.
 *
 * Two faults they exist against. A clock summed in single precision in steps of a block (2.67 ms) runs slow once it has
 * run for hours and at last stands still: its step is rounded to the spacing of the floats around it. And a slow
 * oscillator read as sin( 2 pi rate * clock ) leaps when its rate glides: after an hour a change of the rate by a
 * hundredth of a hertz is 36 turns. So a rate is summed into turns as the time passes, and what is read is the turns.
 *
 * Plain C++, and compiled by nvcc as well.
 * @author Rene Weller
 */
#pragma once

#include "additiv/Constants.h"
#include "additiv/Spectrum.h"   // ADDITIV_HD

#include <cmath>

namespace additiv
{

/** @brief A count that has run for hours, in single precision without its error: the value is the sum of the two. */
struct Running
{
    float m_most = 0.0f;   ///< the float nearest to it
    float m_rest = 0.0f;   ///< and what that leaves

    Running() = default;
    /**
     * @brief Takes a count apart.
     * @param[in] value  the count
     */
    explicit Running( double value )
        : m_most( static_cast<float>( value ) ),
          m_rest( static_cast<float>( value - static_cast<double>( static_cast<float>( value ) ) ) )
    {
    }
};

/**
 * @brief Where a slow oscillator stands that turns `factor` times for each turn of a running count.
 * @param[in]  factor  turns to one of the count's (an oscillator's own share of the common rate)
 * @param[in]  count   the running count
 * @param[in]  more    turns added: its phase, and a clock's own lead
 * @param[out] whole   receives the whole turns behind it, unless nullptr
 * @return its place in the turn, 0 .. 1, exact to single precision however long the count has run
 */
ADDITIV_HD inline float turnOf( float factor, const Running &count, float more, float *whole = nullptr )
{
    const float a = factor * count.m_most;   // rounded; what the rounding lost is exact in one fused step
    const float lost = fmaf( factor, count.m_most, -a );
    const float full = floorf( a );
    const float x = ( a - full ) + lost + fmaf( factor, count.m_rest, more );
    const float over = floorf( x );
    if ( whole ) *whole = full + over;
    return x - over;
}

/** @brief A lane's own time (EnvLane): the seconds its shapes have run, at the lane's rate as it was all the while. */
struct LaneClock
{
    float m_run = 0.0f;    ///< at the end of the block
    float m_off = -1.0f;   ///< where it stood when the note was let go, negative while it is held
};

/** @brief A voice's clocks as the card reads them, all at the end of the coming block; written by CloudEngine::launch(). */
struct VoiceClocks
{
    Running   m_age;                ///< seconds since the note began
    Running   m_drift;              ///< turns of Drift Rate
    Running   m_shimmer;            ///< turns of Shimmer Rate
    Running   m_air;                ///< turns of Flicker (the air's)
    Running   m_stream;             ///< turns of Stream Rate
    Running   m_grain;              ///< grains of the mean length gone by
    Running   m_sync;               ///< turns of the partial sync's rate
    Running   m_swarm;              ///< turns of the swarmalators' rate
    LaneClock m_amp;                ///< the amplitude lane's time
    LaneClock m_pitch;              ///< the pitch lane's
    LaneClock m_pan;                ///< the stereo lane's
    float     m_grainRate = 0.0f;   ///< grains of the mean length a second, now
    float     m_pad = 0.0f;         ///< keeps the voice a multiple of 16 bytes
};

/** @brief The rates a voice's clocks run at in one block. */
struct VoiceRates
{
    float m_drift = 0.0f;        ///< Hz
    float m_shimmer = 0.0f;      ///< Hz
    float m_air = 0.0f;          ///< Hz
    float m_stream = 0.0f;       ///< Hz
    float m_grain = 0.0f;        ///< grains of the mean length a second
    float m_sync = 0.0f;         ///< Hz
    float m_swarm = 0.0f;        ///< Hz
    float m_amp = 1.0f;          ///< the amplitude lane's speed
    float m_pitch = 1.0f;        ///< the pitch lane's
    float m_pan = 1.0f;          ///< the stereo lane's
    float m_releaseAt = -1.0f;   ///< the note's time of release in seconds, negative while it is held
};

/** @brief A voice's clocks on the host: every rate summed in double precision, so they are right after any night. */
class VoiceClock
{
public:
    /** @brief A new note: every clock at nothing. */
    void restart() { *this = VoiceClock(); }

    /** @return seconds since the note began */
    double age() const { return m_age; }

    /**
     * @brief Runs on by a block.
     * @param[in] dt  the block, seconds
     * @param[in] r   the rates it runs at
     * @return the clocks at the block's end, for the card
     */
    VoiceClocks advance( double dt, const VoiceRates &r )
    {
        if ( r.m_releaseAt < 0.0f )
            m_off[0] = m_off[1] = m_off[2] = -1.0;
        else if ( m_off[0] < 0.0 )
        {   // let go: where each lane stood then, which may be a little before now, or ahead
            const double late = m_age - static_cast<double>( r.m_releaseAt );
            const float  rate[3] = { r.m_amp, r.m_pitch, r.m_pan };
            for ( int k = 0; k < 3; ++k ) m_off[k] = std::fmax( m_lane[k] - rate[k] * late, 0.0 );
        }
        m_age += dt;
        m_drift += r.m_drift * dt;
        m_shimmer += r.m_shimmer * dt;
        m_air += r.m_air * dt;
        m_stream += r.m_stream * dt;
        m_grain += r.m_grain * dt;
        m_sync += r.m_sync * dt;
        m_swarm += r.m_swarm * dt;
        m_lane[0] += r.m_amp * dt;
        m_lane[1] += r.m_pitch * dt;
        m_lane[2] += r.m_pan * dt;
        VoiceClocks c;
        c.m_age = Running( m_age );
        c.m_drift = Running( m_drift );
        c.m_shimmer = Running( m_shimmer );
        c.m_air = Running( m_air );
        c.m_stream = Running( m_stream );
        c.m_grain = Running( m_grain );
        c.m_sync = Running( m_sync );
        c.m_swarm = Running( m_swarm );
        LaneClock *lanes[3] = { &c.m_amp, &c.m_pitch, &c.m_pan };
        for ( int k = 0; k < 3; ++k )
        {
            lanes[k]->m_run = static_cast<float>( m_lane[k] );
            lanes[k]->m_off = static_cast<float>( m_off[k] );
        }
        c.m_grainRate = r.m_grain;
        return c;
    }

private:
    double m_age = 0.0;                       ///< seconds
    double m_drift = 0.0;                     ///< turns
    double m_shimmer = 0.0;                   ///< turns
    double m_air = 0.0;                       ///< turns
    double m_stream = 0.0;                    ///< turns
    double m_grain = 0.0;                     ///< grains
    double m_sync = 0.0;                      ///< turns
    double m_swarm = 0.0;                     ///< turns
    double m_lane[3] = { 0.0, 0.0, 0.0 };     ///< each lane's time: amplitude, pitch, pan
    double m_off[3] = { -1.0, -1.0, -1.0 };   ///< where each stood at the release, negative while held
};

}   // namespace additiv
