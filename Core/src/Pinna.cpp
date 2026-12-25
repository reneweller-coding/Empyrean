/**
 * @file Pinna.cpp
 * @brief The pinna's mean over all directions (Pinna.h), worked out once a process.
 * @author Rene Weller
 */
#include "additiv/Pinna.h"

#include <array>

namespace additiv
{

const float *pinnaEven( float lowHz )
{
    static const std::array<float, PinnaBins> even = [lowHz]
    {
        // Evenly over the sphere between the two elevations; azimuth by its half circle, the other being the same.
        constexpr int                Around = 18, Up = 12;
        std::array<float, PinnaBins> g{};
        for ( int b = 0; b < PinnaBins; ++b )
        {
            const float f = lowHz * std::exp2( PinnaOctaves * static_cast<float>( b ) / ( PinnaBins - 1 ) );
            double      sum = 0.0;
            for ( int u = 0; u < Up; ++u )
            {
                const float el =
                    std::asin( ( 2.0f * ( static_cast<float>( u ) + 0.5f ) / Up - 1.0f ) * std::sin( PinnaSteep ) );
                for ( int a = 0; a < Around; ++a )
                {
                    float re, im;
                    pinna( Pi * ( static_cast<float>( a ) + 0.5f ) / Around, el, f, &re, &im );
                    sum += static_cast<double>( re ) * re + static_cast<double>( im ) * im;
                }
            }
            g[static_cast<size_t>( b )] = static_cast<float>( 1.0 / std::sqrt( sum / ( Around * Up ) ) );
        }
        return g;
    }();
    return even.data();
}

}   // namespace additiv
