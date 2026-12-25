/**
 * @file Pinna.h
 * @brief The folds of the ear as a filter by direction (Brown and Duda 1998), and what it does to sound from all round
 *        at once -- what a diffuse field equaliser takes out again (Moller 1992).
 *
 * Five reflections whose times follow azimuth and elevation, the same at both ears here: a comb whose notches wander
 * between 3 and 12 kHz as a sound goes from front to back and up. That is what tells front from back, where both ears
 * hear the same; so it must not be divided out with the two ears' power, as it was until 25.12.2026. Its colour over
 * all directions says nothing about where a sound is: the binaural cloud takes that mean out at every frequency, so the
 * mode keeps the loudness and the timbre it had, and one direction differs from another by the whole of the model.
 *
 * Compiled for the host and the card.
 * @author Rene Weller
 *
 * @par Compile Flags:
 *   @arg @c __CUDA_ARCH__ - set by nvcc in the card's pass: one instruction gives sine and cosine there
 */
#pragma once

#include "additiv/Constants.h"
#include "additiv/Spectrum.h"   // ADDITIV_HD

#include <cmath>

namespace additiv
{

constexpr int   PinnaBins = 160;           ///< bands of its mean over all directions, on the log axis from LandLowHz up
constexpr float PinnaOctaves = 10.0f;      ///< octaves they span
constexpr float PinnaSteep = 1.0471976f;   ///< radians: the elevations it is read at, up and down (60 degrees)

/**
 * @brief The pinna's response for one direction.
 * @param[in]  az  azimuth in radians, 0 in front, pi behind
 * @param[in]  el  elevation in radians, up positive
 * @param[in]  f   Hz
 * @param[out] re  receives the real part, 1 at the lowest frequencies
 * @param[out] im  receives the imaginary part
 */
ADDITIV_HD inline void pinna( float az, float el, float f, float *re, float *im )
{
    const float PinnaRate = 44100.0f;   // the rate Brown and Duda's delays are counted at -- the model's, not ours
    const float rho[5] = { 0.5f, -1.0f, 0.5f, -0.25f, 0.25f };
    const float A[5] = { 1.0f, 5.0f, 5.0f, 5.0f, 5.0f };
    const float B[5] = { 2.0f, 4.0f, 7.0f, 11.0f, 13.0f };
    const float D[5] = { 1.0f, 0.5f, 0.5f, 0.5f, 0.5f };
    const float half = fabsf( cosf( 0.5f * az ) );
    float       r = 1.0f, i = 0.0f;
    for ( int k = 0; k < 5; ++k )
    {
        const float t = A[k] * half * sinf( D[k] * ( 0.5f * Pi - el ) ) + B[k];
        const float turn = -TwoPi * f * t * ( 1.0f / PinnaRate );
        float       s, c;
#ifdef __CUDA_ARCH__
        sincosf( turn, &s, &c );
#else
        s = sinf( turn );
        c = cosf( turn );
#endif
        r += rho[k] * c;
        i += rho[k] * s;
    }
    *re = r;
    *im = i;
}

/**
 * @brief One over the pinna's mean over all directions, band by band: what the binaural cloud multiplies it by.
 * @param[in] lowHz  Hz of the first band
 * @return PinnaBins gains
 */
const float *pinnaEven( float lowHz );

}   // namespace additiv
