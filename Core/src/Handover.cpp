/**
 * @file Handover.cpp
 * @brief What a step brings (Handover.h).
 * @author Rene Weller
 */
#include "additiv/Handover.h"

#include "additiv/Engine.h"
#include "additiv/Journey.h"
#include "additiv/NearLayer.h"
#include "additiv/Presets.h"

#include <algorithm>
#include <cmath>

namespace additiv
{

int composeNear( int preset, const KnobReader &knob, StepPlan &plan )
{
    plan.m_near = -1;
    if ( knob( ParamIdE::FORE_AUTO ) < 0.5f ) return -1;
    float     factor = 1.0f;
    const int pick = nearAutoPick( preset, factor );
    if ( pick < 0 ) return -1;   // a group without a table: the foreground stays as it is
    std::vector<float> v( static_cast<size_t>( NumParams ) );
    for ( int k = 0; k < NumParams; ++k ) v[static_cast<size_t>( k )] = knob( static_cast<ParamIdE>( k ) );
    if ( !nearPresetValues( pick, v.data() ) ) return -1;
    float &every = v[static_cast<size_t>( ParamIdE::FORE_RATE )];
    if ( pick > 0 ) every = std::clamp( every * factor, 10.0f, 900.0f );   // its own Every, scaled by the draw
    for ( int k = 0; k < NumParams; ++k )
    {
        const auto id = static_cast<ParamIdE>( k );
        if ( isNearParam( k ) && id != ParamIdE::FORE_AUTO && id != ParamIdE::FORE_NIGHT )
            plan.m_set.emplace_back( id, v[static_cast<size_t>( k )] );
    }
    plan.m_near = pick;
    return pick;
}

StepPlan composeStep( const StepRequest &request, const KnobReader &knob )
{
    StepPlan   p;
    const bool factory = request.m_preset >= 0 && request.m_preset < numPresets();
    if ( !factory && ( request.m_preset >= 0 || request.m_values == nullptr ) ) return p;
    std::vector<float> v( static_cast<size_t>( NumParams ) );
    if ( factory )
    {
        presetValues( request.m_preset, v.data(), &p.m_mod );
        p.m_preset = request.m_preset;
    }
    else
    {
        std::copy( request.m_values, request.m_values + NumParams, v.begin() );
        p.m_mod = request.m_mod;
    }
    p.m_ok = true;
    p.m_glide = std::max( request.m_glide, 0.0 );
    if ( request.m_journey ) p.m_glide = request.m_atOnce ? 0.0 : std::max( request.m_glide, StepGlideLeast );
    p.m_fill = p.m_glide <= 0.0;   // the arriving preset's chord within seconds; a glide keeps the chord
    if ( request.m_journey )
    {
        // A journey is listened to, not played: the conductor plays on through a preset made for the hands. And a step
        // comes in the key of the one before it or a fifth from it (journeyKey) -- judged by the root's knob; the first
        // in its own.
        v[static_cast<size_t>( ParamIdE::BRAIN_ON )] = 1.0f;
        float &root = v[static_cast<size_t>( ParamIdE::ROOT_NOTE )];
        if ( request.m_keyed )
            root = static_cast<float>( journeyKey( static_cast<int>( std::lround( knob( ParamIdE::ROOT_NOTE ) ) ),
                                                   static_cast<int>( std::lround( root ) ) ) );
    }
    p.m_set.reserve( static_cast<size_t>( NumParams ) );
    for ( int k = 0; k < NumParams; ++k )
        if ( !keptByPresets( static_cast<ParamIdE>( k ) ) )
            p.m_set.emplace_back( static_cast<ParamIdE>( k ), v[static_cast<size_t>( k )] );
    if ( factory ) (void)composeNear( request.m_preset, knob, p );   // its foreground, from its group's artist table
    // The cast (plan M8): a journey's other steps, or the preset's neighbours on the map; a player's own preset has none.
    int       pool[Engine::CastGuests] = {};
    const int n =
        Engine::castPool( p.m_preset, request.m_steps, std::max( request.m_step, 0 ), request.m_cyclic, pool );
    p.m_cast.assign( pool, pool + n );
    return p;
}

}   // namespace additiv
