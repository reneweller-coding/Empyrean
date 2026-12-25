/**
 * @file Sea.cpp
 * @brief The swell's wave trains, stepped on the host (Sea.h).
 * @author Rene Weller
 */
#include "additiv/Sea.h"

#include <algorithm>
#include <cmath>

namespace additiv
{

namespace
{

constexpr double Gravity = 9.81;        ///< m/s^2: a deep-water wave of w radians a second has k = w^2 / g
constexpr double SlantMost = 0.6;       ///< radians either side of straight in (34 degrees)
constexpr double TurnShare = 0.15;      ///< the crests turn no faster than this share of the train's own frequency, at the ends
constexpr double ShoreMiddle = 0.5 * SurfStretch * ( SurfSegments - 1 );   ///< metres from its left end

/**
 * @brief The sea's dice, as the card threw them before (hash01 in Device.cuh), so its trains are the ones they were.
 * @param[in] k     the train
 * @param[in] salt  which of its dice
 * @return 0 .. 1
 */
double seaDice( std::uint32_t k, std::uint32_t salt )
{
    const auto hash = []( std::uint32_t x )
    {
        x ^= x >> 16;
        x *= 0x7feb352dU;
        x ^= x >> 15;
        x *= 0x846ca68bU;
        x ^= x >> 16;
        return x;
    };
    return ( hash( 0x5EA5EA5EU * 0x9E3779B9U ^ hash( k * 0x85EBCA6BU + salt * 0xC2B2AE35U ) ) >> 8 ) / 16777216.0;
}

}   // namespace

Swell::Swell()
{
    double power = 0.0;
    for ( int k = 0; k < SurfWaves; ++k )
    {
        Train              &t = m_trains[static_cast<size_t>( k )];
        const std::uint32_t uk = static_cast<std::uint32_t>( k );
        t.m_ratio = 0.75 + 0.6 * seaDice( uk, 1 );
        const double z = ( t.m_ratio - 1.0 ) / 0.12;   // a bell about the swell's own
        t.m_height = std::exp( -0.5 * z * z ) * ( 0.6 + 0.8 * seaDice( uk, 2 ) );
        t.m_slant = std::sin( SlantMost * ( 2.0 * seaDice( uk, 3 ) - 1.0 ) );
        t.m_start = TwoPiD * seaDice( uk, 4 );
        power += 0.5 * t.m_height * t.m_height;
    }
    for ( Train &t : m_trains ) t.m_height /= std::sqrt( power );
}

void Swell::reset()
{
    m_begun = false;
}

void Swell::step( double period, double dt, bool silent )
{
    const double peak = TwoPiD / std::max( period, 1.0 );
    for ( Train &t : m_trains )
    {
        const double w = peak * t.m_ratio;
        const double along = w * w / Gravity * t.m_slant;
        if ( !m_begun || silent )
            t.m_along = along;
        else
        {
            const double most = TurnShare * w / ShoreMiddle * dt;
            t.m_along += std::clamp( along - t.m_along, -most, most );
        }
        if ( !m_begun ) t.m_phase = t.m_start + t.m_along * ShoreMiddle;
        t.m_phase -= w * dt;
        t.m_phase -= TwoPiD * std::floor( t.m_phase / TwoPiD );
    }
    m_begun = true;
}

void Swell::write( Weather &w ) const
{
    for ( size_t k = 0; k < m_trains.size(); ++k )
    {
        w.m_trainPhase[k] = static_cast<float>( m_trains[k].m_phase );
        w.m_trainAlong[k] = static_cast<float>( m_trains[k].m_along );
        w.m_trainHeight[k] = static_cast<float>( m_trains[k].m_height );
    }
}

double Swell::height( double x ) const
{
    double eta = 0.0;
    for ( const Train &t : m_trains ) eta += t.m_height * std::cos( t.m_phase + t.m_along * ( x - ShoreMiddle ) );
    return eta;
}

}   // namespace additiv
