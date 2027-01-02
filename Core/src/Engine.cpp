/**
 * @file Engine.cpp
 * @brief The instrument (Engine.h): voices, conductors, tuning, the GPU cloud, far reverb, master,
 *        and the worker that renders ahead of the audio callback.
 * @author Rene Weller
 */
#include "additiv/Engine.h"

#include "additiv/Landscape.h"
#include "additiv/Motion.h"
#include "additiv/PresetMap.h"
#include "additiv/Presets.h"
#include "additiv/Shapes.h"
#include "additiv/Spectrum.h"
#include "additiv/Sun.h"
#include "Wreck.inc"   // the wreck's modes (Phase 34, Tools/presets/make_wreck.py)

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <avrt.h>
#include <xmmintrin.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>

namespace additiv
{
namespace
{

constexpr std::uint32_t QueueSize = 4096;   ///< note events in flight from the audio thread (a power of two)
constexpr float         VoiceLevel =
    0.1f;   ///< RMS of one voice at full gain, all of its partials together (set so the autoplay sits near -24 dBFS, Noctuary's range)
constexpr double GlideSeconds = 0.3;   ///< how fast a sounding voice follows a change of tuning
constexpr float  PurityNarrowing =
    0.6f;   ///< at Purity 1 the clouds are this much narrower, so pure intervals can lock (PLAN.md)
constexpr float MetresPerUnit = 20.0f;   ///< one unit of distance, for the doppler (Noctuary: about twenty metres)

/**
 * @brief Denormals off while it lives (flush to zero, denormals are zero), the old mode back after.
 *
 * The effects' tails -- reverbs, echoes, the far hall -- decay into numbers the CPU takes a
 * hundred times longer over. JUCE's ScopedNoDenormals covers only the audio callback, and the
 * blocks are rendered on the worker (or, offline, wherever process() is called). Measured before:
 * the slowest block of a second at 2.5 ms of a block's 2.7 (and an underrun at a standalone's start).
 */
struct NoDenormals
{
    unsigned int m_csr = _mm_getcsr();                        ///< the mode it found
    NoDenormals() { _mm_setcsr( m_csr | 0x8040u ); }          ///< FTZ (bit 15) and DAZ (bit 6) on
    ~NoDenormals() { _mm_setcsr( m_csr ); }                   ///< the mode back
    NoDenormals( const NoDenormals & ) = delete;              ///< one per scope
    NoDenormals &operator=( const NoDenormals & ) = delete;   ///< one per scope
};

/**
 * @brief Raises this process's GPU scheduling class to REALTIME (PLAN.md, Phase 0: the only class
 *        that kept other processes' GPU work from delaying our blocks).
 * @return the NTSTATUS, 0 when it took
 */
long raiseGpuClass()
{
    using SetClassT = long( APIENTRY * )( HANDLE, int );
    HMODULE gdi = GetModuleHandleW( L"gdi32.dll" );
    if ( !gdi ) gdi = LoadLibraryW( L"gdi32.dll" );
    const auto fn = gdi ? reinterpret_cast<SetClassT>( reinterpret_cast<void *>(
                              GetProcAddress( gdi, "D3DKMTSetProcessSchedulingPriorityClass" ) ) )
                        : nullptr;
    return fn ? fn( GetCurrentProcess(), 5 ) : -1;
}

/** @brief Registers the calling thread with MMCSS as "Pro Audio" while it lives. */
struct ProAudioThread
{
    HANDLE m_task = nullptr;   ///< the registration, null when it failed

    /** @brief Registers the thread at high priority within Pro Audio. */
    ProAudioThread()
    {
        DWORD index = 0;
        m_task = AvSetMmThreadCharacteristicsW( L"Pro Audio", &index );
        if ( m_task ) AvSetMmThreadPriority( m_task, AVRT_PRIORITY_HIGH );
    }
    ~ProAudioThread()
    {
        if ( m_task ) AvRevertMmThreadCharacteristics( m_task );
    }
    ProAudioThread( const ProAudioThread & ) = delete;              ///< one registration per thread
    ProAudioThread &operator=( const ProAudioThread & ) = delete;   ///< one registration per thread
};

/**
 * @brief The smallest power of two at least x.
 * @param[in] x  a positive number
 * @return the power
 */
std::int64_t nextPow2( std::int64_t x )
{
    std::int64_t p = 1;
    while ( p < x ) p <<= 1;
    return p;
}

/** @brief The generated landscapes and their RMS, made once (generating one takes up to a tenth of a second). */
struct FactoryLandscapes
{
    std::vector<Landscape> m_land;   ///< NumFactoryLandscapes of them
    std::vector<float>     m_rms;    ///< and their RMS

    FactoryLandscapes()
    {
        for ( int i = 0; i < NumFactoryLandscapes; ++i )
        {
            m_land.push_back( factoryLandscape( i ) );
            m_rms.push_back( landscapeRms( m_land.back() ) );
        }
    }
};

/** @brief The one set, built on first use. @return the landscapes */
const FactoryLandscapes &factoryLandscapes()
{
    static const FactoryLandscapes f;
    return f;
}

/**
 * @brief The Revival's clock (Phase 27): the carpet passed through quarter by quarter, slow at the quarter points
 *        and fast between. Its landmarks -- whole, half and half, mirrored -- are exact only for about a
 *        3300th of the period (the 23rd mode turns 529 times as fast as the first), a flash of milliseconds on a
 *        plain clock; here each is heard for a while, and the timbre leaves it from the finest detail down.
 * @param[in] age     the note's age in seconds
 * @param[in] period  Talbot Time in seconds
 * @return the time the wave function has lived, in seconds; equal to age at every quarter of the period
 */
double talbotClock( double age, double period )
{
    constexpr double Lambda = 17.0;   // e-foldings per quarter: the first modes leave after about 15 % of it
    const double     q = period / 4.0, x = age / q, k = std::floor( x ), u = x - k;
    const double     e = std::expm1( 0.5 * Lambda );
    const double g = u <= 0.5 ? 0.5 * std::expm1( Lambda * u ) / e : 1.0 - 0.5 * std::expm1( Lambda * ( 1.0 - u ) ) / e;
    return q * ( k + g );
}

/**
 * @brief An ice sheet that has cracked for a long time (Phase 30): Olami, Feder and Christensen's slider blocks
 *        (IceN x IceN, IceShare to each neighbour, the rim's lost) driven as the GPU drives them -- every cell raised
 *        until the most stressed one slips, the avalanche run out -- 30000 times from random stress. After about 20000
 *        the cracks' sizes stop growing (measured on 32 x 32: median 1, one in a hundred past 90, the largest a few
 *        hundred), so the sheet sings cracks of every size from its first. Once a process (about 10 ms).
 * @return IceN x IceN stresses, row by row
 */
const std::vector<float> &warmIce()
{
    static const std::vector<float> sheet = []
    {
        constexpr int      N = IceN * IceN;
        std::vector<float> F( N );
        Rng                r( 0x1CE5EE7ull );
        for ( float &f : F ) f = r.uniform();
        std::vector<int> stack;
        stack.reserve( 4 * N );
        for ( int crack = 0; crack < 30000; ++crack )
        {
            const int   at = static_cast<int>( std::max_element( F.begin(), F.end() ) - F.begin() );
            const float add = 1.0f - F[static_cast<size_t>( at )];
            for ( float &f : F ) f += add;
            F[static_cast<size_t>( at )] = 1.0f;
            stack.push_back( at );
            while ( !stack.empty() )
            {
                const int c = stack.back();
                stack.pop_back();
                if ( F[static_cast<size_t>( c )] < 1.0f ) continue;
                const float give = IceShare * F[static_cast<size_t>( c )];
                F[static_cast<size_t>( c )] = 0.0f;
                const int x = c % IceN, y = c / IceN;
                auto      to = [&]( int nx, int ny )
                {
                    if ( nx < 0 || ny < 0 || nx >= IceN || ny >= IceN ) return;
                    float &g = F[static_cast<size_t>( ny * IceN + nx )];
                    g += give;
                    if ( g >= 1.0f ) stack.push_back( ny * IceN + nx );
                };
                to( x + 1, y );
                to( x - 1, y );
                to( x, y + 1 );
                to( x, y - 1 );
            }
        }
        for ( float &f : F ) f = std::min( f, 0.999f );
        return F;
    }();
    return sheet;
}

/**
 * @brief Whether a parameter can change which notes the conductors or the foundation play, or when a
 *        voice is free: what auditConductor() must read again when the matrix moves it.
 * @param[in] id       the parameter
 * @param[in] colours  whether the conductors listen to the timbre or the light (Brain Timbre or Follow Light on, or the
 *                     Timbre scale): then the spectrum's and the landscape's knobs count too
 * @return true for the conductors' knobs, the tuning, the envelope, the premonition, the floor and
 *         the dispersion's tail; with `colours`, also what Timbre (the spectrum) and Follow Light (the landscape, the
 *         living field) read
 */
bool movesTheNotes( int id, bool colours )
{
    static const ParamIdE Colours[] = { ParamIdE::TILT,           ParamIdE::ODD_EVEN,  ParamIdE::BRIGHTNESS,
                                        ParamIdE::INHARMONIC,     ParamIdE::STRETCH,   ParamIdE::HORIZON,
                                        ParamIdE::HORIZON_HEIGHT, ParamIdE::LANDSCAPE, ParamIdE::MOTION,
                                        ParamIdE::MOTION_DEPTH,   ParamIdE::MOTION_RATE, ParamIdE::LIFE_MODE,
                                        ParamIdE::LIFE_DEPTH,     ParamIdE::LIFE_ZOOM };
    for ( const ParamIdE p : Colours )
        if ( static_cast<int>( p ) == id ) return colours;
    static const ParamIdE Ids[] = {
        ParamIdE::BRAIN_ON,         ParamIdE::AUTO_MODE,        ParamIdE::AUTO_RATE,       ParamIdE::AUTO_STEP,
        ParamIdE::AUTO_LEAD,        ParamIdE::AUTO_TENSION,     ParamIdE::AUTO_ROOT_MOVE,  ParamIdE::BRAIN_DENSITY,
        ParamIdE::BRAIN_RATE,       ParamIdE::BRAIN_HOLD_MIN,   ParamIdE::BRAIN_HOLD_MAX,  ParamIdE::BRAIN_CASCADE,
        ParamIdE::BRAIN_LOW,        ParamIdE::BRAIN_HIGH,       ParamIdE::BRAIN_CONSONANCE, ParamIdE::BRAIN_WANDER,
        ParamIdE::BRAIN_TIMBRE,     ParamIdE::BRAIN_LIGHT,      ParamIdE::BRAIN_FOUNDATION, ParamIdE::BRAIN2_ON,
        ParamIdE::BRAIN2_INTERVAL,  ParamIdE::BRAIN2_DENSITY,   ParamIdE::BRAIN2_RATE,     ParamIdE::SCALE,
        ParamIdE::ROOT_NOTE,        ParamIdE::KEY_MAP,          ParamIdE::PURITY,          ParamIdE::REF_PITCH,
        ParamIdE::ATTACK,           ParamIdE::DECAY,            ParamIdE::SUSTAIN,         ParamIdE::RELEASE,
        ParamIdE::PREMONITION,      ParamIdE::PREMONITION_TIME, ParamIdE::PEDAL,           ParamIdE::FLOOR_SUB,
        ParamIdE::FLOOR_FIFTH,      ParamIdE::DISPERSION,       ParamIdE::FLOOR_SPREAD };
    for ( const ParamIdE p : Ids )
        if ( static_cast<int>( p ) == id ) return true;
    return false;
}

/**
 * @brief Whether a modulation source stands still in auditConductor(): a macro, the wheel, the pressure, nothing --
 *        and what the instrument hears of itself (its loudness, centroid and flux, the reservoir), which the audit
 *        has no card to hear and reads as silence.
 * @param[in] s  the source
 * @return true when it does
 */
bool standsStill( ModSourceE s )
{
    switch ( s )
    {
    case ModSourceE::OFF:
    case ModSourceE::MACRO1:
    case ModSourceE::MACRO2:
    case ModSourceE::MACRO3:
    case ModSourceE::MACRO4:
    case ModSourceE::MOD_WHEEL:
    case ModSourceE::PRESSURE:
    case ModSourceE::LOUDNESS:
    case ModSourceE::CENTROID:
    case ModSourceE::FLUX:
    case ModSourceE::RESERVOIR1:
    case ModSourceE::RESERVOIR2:
    case ModSourceE::RESERVOIR3:
    case ModSourceE::RESERVOIR4: return true;
    default: return false;
    }
}

}   // namespace

Engine::Engine()
{
    resetParams();
    for ( auto &r : m_modRows ) r.store( packModRow( ModRow{} ), std::memory_order_relaxed );
    for ( auto &p : m_played ) p.store( std::numeric_limits<float>::quiet_NaN(), std::memory_order_relaxed );
    for ( auto &s : m_chanSlide ) s.store( 0.5f, std::memory_order_relaxed );   // MPE: a slide at rest
    double lat = 45.0, lon = 0.0;   // the night arc's place until one is set: the time zone's city
    defaultLocation( lat, lon );
    setLocation( lat, lon );
}

void Engine::setModRow( int i, const ModRow &row )
{
    if ( i < 0 || i >= ModRows ) return;
    ModRow r = row;
    if ( r.m_target >= 0 && !isModTarget( static_cast<ParamIdE>( r.m_target ) ) ) r.m_target = -1;
    r.m_depth = std::clamp( r.m_depth, -1.0f, 1.0f );
    m_modRows[static_cast<size_t>( i )].store( packModRow( r ), std::memory_order_relaxed );
}

ModRow Engine::modRow( int i ) const
{
    if ( i < 0 || i >= ModRows ) return {};
    return unpackModRow( m_modRows[static_cast<size_t>( i )].load( std::memory_order_relaxed ) );
}

std::string Engine::modText() const
{
    ModRow rows[ModRows];
    for ( int i = 0; i < ModRows; ++i ) rows[i] = modRow( i );
    return modRowsToText( rows, ModRows );
}

void Engine::setModText( const std::string &text )
{
    ModRow rows[ModRows];
    modRowsFromText( text, rows, ModRows );
    for ( int i = 0; i < ModRows; ++i ) setModRow( i, rows[i] );
}

Engine::~Engine()
{
    release();
}

void Engine::resetParams()
{
    for ( const ParamDesc &d : paramTable() )
        m_params[static_cast<size_t>( d.m_id )].store( d.m_def, std::memory_order_relaxed );
}

void Engine::setParam( ParamIdE id, float value )
{
    const ParamDesc &d = paramDesc( id );
    m_params[static_cast<size_t>( id )].store( std::clamp( value, d.m_min, d.m_max ), std::memory_order_relaxed );
}

std::string Engine::deviceName() const
{
    return m_prepared ? m_cloud.deviceName() : std::string();
}

bool Engine::prepare( const EngineConfig &config, std::string *error )
{
    release();
    m_cfg = config;
    const int G = m_cfg.m_gpuBlock;
    if ( G < 32 || G > 4096 || ( G & ( G - 1 ) ) != 0 )
    {
        if ( error ) *error = "gpuBlock must be a power of two, 32 .. 4096";
        return false;
    }
    m_cfg.m_maxHostBlock = std::max( m_cfg.m_maxHostBlock, 1 );

    CloudConfig cc;
    cc.m_sampleRate = m_cfg.m_sampleRate;
    cc.m_blockSize = G;
    cc.m_voices = m_cfg.m_voices + std::max( 0, m_cfg.m_ghosts ) + 3;   // and the phantom layer, the dream, the halo
    cc.m_partialsPerVoice = m_cfg.m_partialsPerVoice;
    cc.m_spinWait = true;
    if ( const char *gone = CloudEngine::lost() )
    {   // the card failed in this process: only a new one can use it
        noteCardError( gone );
        if ( error ) *error = m_cardText;
        return false;
    }
    if ( !m_cloud.open( cc, error ) ) return false;
    m_cardOver = false;
    m_cardFailed.store( false, std::memory_order_release );
    m_cardFailAsked.store( -1, std::memory_order_relaxed );
    m_cloud.setLayers( cc.m_voices - 3, cc.m_voices - 2 );
    m_cloud.halo().m_voice = cc.m_voices - 1;
    {   // the hall remembers across a new start (a new sample rate, a new block): its memory goes up again
        const std::lock_guard<std::mutex> lock( m_snapLock );
        if ( !m_hallPendingSet && m_snapHallValid )
        {
            m_hallPending = m_snapHall;
            m_hallPendingAge = m_snapHallAge;
            m_hallPendingSet = true;
        }
    }
    const std::vector<EnvShape> bank = factoryShapes();
    m_cloud.setShapes( bank.data(), static_cast<int>( bank.size() ) );
    factoryLandscapes();   // made now, not in the middle of a block
    if ( m_cfg.m_realtimeGpuClass ) raiseGpuClass();

    beginPiece( m_cfg.m_sampleRate / G );   // stepped once per GPU block
    m_far.prepare( m_cfg.m_sampleRate );
    m_diffuser.prepare( m_cfg.m_sampleRate );
    m_unmask.prepare( m_cfg.m_sampleRate );
    m_delay.prepare( m_cfg.m_sampleRate );
    m_delay2.prepare( m_cfg.m_sampleRate );
    m_loop.prepare( m_cfg.m_sampleRate );
    m_early.prepare( m_cfg.m_sampleRate );
    m_nearRev.prepare( m_cfg.m_sampleRate );
    m_midSide.prepare( m_cfg.m_sampleRate );
    // The image's ranges (20.10.2026): the width per band of Ultimae's and Robert Rich's masters, first and third quartile -- side over mid in
    // dB, 536 recordings (Family/tools/mix_audit.py --image-ranges ultimae+robertrich).
    static const float ImageLo[ImageMatch::Bands] = { -12.7f, -5.7f, -4.3f, -5.0f, -6.4f };
    static const float ImageHi[ImageMatch::Bands] = { -2.8f, -1.3f, -0.9f, -1.2f, -0.8f };
    m_image.prepare( m_cfg.m_sampleRate );
    m_image.setRanges( ImageLo, ImageHi );
    // The tonal balance's range (21.10.2026): each band's share of the whole in dB, the first and third quartile of
    // 308 Ultimae and 228 Robert Rich recordings (Family/tools/mix_audit.py --balance-ranges ultimae+robertrich).
    // Corrected 11.11.2026: the first table (-33.6 .. -18.8, -8.4 .. -2.1, -7.9 .. -4.4, -10.9 .. -4.1,
    // -17.8 .. -11.5, -31.2 .. -19.9) was worked out with the recordings' third-octave curve read as if it began at
    // 40 Hz; it begins at 24.8 Hz, so every band stood two thirds of an octave too low -- a sub aimed 15 to 20 dB
    // under the recordings', presence and air 2 to 5 dB over them.
    // 27.11.2026, the user's choice "Boden 3 dB leiser": the sub and the bass band 3 dB lower -- the bass now where
    // Robert Rich's recordings keep it (-10.6 .. -5.7), so the body over it is not held down by the floor.
    // 02.01.2027, both up again: the sub -17 .. -8.3 -> -11 .. -7, the bass -10.6 .. -6.2 -> -7.6 .. -4.5. 3,072 recordings
    // of dark and space ambient keep -8.2 and -10.6 dB of the whole under 56 Hz and -6.4 and -7.5 dB from there to 141 Hz
    // (medians); presets the owner played stood at the lower edges, "das Bassfundament ist praktisch verschwunden".
    // (the numbers: BalanceLo and BalanceHi in the header, for leanBalance())
    m_balance.prepare( m_cfg.m_sampleRate );
    m_midDipDb = 1.0f;   // the mid dip set again for this rate (render)
    m_midDipState.reset();
    m_pieceTone.reset();
    m_tame.prepare( m_cfg.m_sampleRate );
    m_balance.setRanges( BalanceLo, BalanceHi );
    // The sub as the references measure it, from 22.1 Hz (29.11.2026, as Noctuary and the generators): their third
    // octaves begin there, and what lies under it is no sub anyone hears.
    m_balance.setLowEdge( 22.1f );
    {   // the Subsonic at 25 Hz: two stages at Q 0.541 and 1.307 (29.11.2026)
        static constexpr float Q[2] = { 0.5411961f, 1.3065630f };
        for ( int s = 0; s < 2; ++s )
        {
            m_subHpL[s].setQ( 25.0f, Q[s], static_cast<float>( m_cfg.m_sampleRate ) );
            m_subHpR[s].copyCoefficients( m_subHpL[s] );
            m_subHpL[s].reset();
            m_subHpR[s].reset();
        }
    }
    m_limiter.prepare( m_cfg.m_sampleRate, 1.5f );   // its latency is part of latencySamples()
    m_limiter.set( -1.0f, 120.0f );
    m_limiter.reset();
    for ( std::vector<float> *b :
          { &m_nearL,  &m_nearR,  &m_farL,  &m_farR,  &m_dryL,    &m_dryR,   &m_wetL,     &m_wetR,
            &m_modalL, &m_modalR, &m_specL, &m_specR, &m_meltL,   &m_meltR,  &m_phantomL, &m_phantomR,
            &m_bloomL, &m_bloomR, &m_roomL, &m_roomR, &m_farLowL, &m_farLowR, &m_nearDryL, &m_nearDryR,
            &m_nearSendL, &m_nearSendR, &m_nearHallL, &m_nearHallR, &m_mixL,   &m_mixR,   &m_mixFarL,  &m_mixFarR } )
        b->assign( static_cast<size_t>( G ), 0.0f );
    for ( std::vector<float> &b : m_scoreWas ) b.assign( static_cast<size_t>( G ), 0.0f );
    m_nearLayer.prepare( m_cfg.m_sampleRate, static_cast<std::uint64_t>( m_cfg.m_seed ) );   // Noctuary's near voices
    m_farLp[0].reset();
    m_farLp[1].reset();
    m_farLowOn = false;
    m_ghosts.assign( static_cast<size_t>( std::max( 0, m_cfg.m_ghosts ) ), Ghost{} );
    m_ghostRng = Rng( m_cfg.m_seed ^ 0x47686F7374ull );
    m_windRng = Rng( m_cfg.m_seed ^ 0x57696E64ull );
    m_phantomRng = Rng( m_cfg.m_seed ^ 0x5068616Eull );
    m_melodyAt = -1;
    m_melodyNext = 0.0f;
    m_melodyHz[0] = m_melodyHz[1] = 0.0f;
    m_melodyWeight[0] = m_melodyWeight[1] = 0.0f;
    m_echoCount = 0;
    m_gust = 0.0f;
    m_natureTicks = FieldTicker{};
    m_chimesOn = false;
    m_rainLevel = m_leavesLevel = m_surfLevel = m_bloomLevel = m_swarmDepth = 0.0f;
    m_rainWas = m_windWas = m_surfWas = m_swarmWas = m_physWas = false;
    m_swell.reset();
    for ( float &s : m_shower ) s = 0.0f;
    m_showerRng = Rng( m_cfg.m_seed ^ 0x5261696Eull );
    m_harpLevel = m_thunderLevel = m_iceLevel = 0.0f;
    m_harpWas = m_iceWas = false;
    m_harpHz.fill( 0.0f );
    m_strikeIn = 0.0f;
    m_strikes = 0;
    m_crackIn = 0.0f;
    warmIce();   // once a process, here rather than when the ice first sings
    m_sunTime = m_cfg.m_sunClock > 0.0
                    ? m_cfg.m_sunClock
                    : std::chrono::duration<double>( std::chrono::system_clock::now().time_since_epoch() ).count();
    m_night = 0.0f;
    m_rissetPhase = 0.0;
    m_rissetU = 0.0f;
    m_rissetGain = 1.0f;
    m_rissetPulse = m_lightning = 0.0f;
    m_starLevel = m_holeLevel = 0.0f;   // space (Phase 33)
    m_starWas = false;
    std::fill( std::begin( m_starKey ), std::end( m_starKey ), -1.0f );
    m_holePhase = m_redPhase = 0.0;
    m_mergerWait = -1.0f;
    m_mergerOn = false;
    m_scintOffset = 0.0;   // light and depth (Phase 34)
    m_wreck.assign( WreckModes, WreckMode{} );
    std::fill( std::begin( m_wreckKey ), std::end( m_wreckKey ), -1.0f );
    m_wreckWait = 1.0f;
    m_snapWait = 5.0f;
    m_creaks = m_slips = 0;
    m_sofarRing.assign( static_cast<size_t>( 1 ) << 21, 0.0f );   // 43 s at 48 kHz: the longest spread
    m_sofarPos = 0;
    m_sofarTaps.clear();
    m_sofarKey[0] = m_sofarKey[1] = -1.0f;
    for ( auto &z : m_sofarZ ) z[0] = z[1] = 0.0f;
    for ( Whistler &w : m_whistlers ) w = Whistler{};   // plasma and voice (Phase 35)
    for ( ChorusTone &c : m_tones ) c = ChorusTone{};
    m_whistlerWait = 5.0f;
    m_burstWait = 2.0f;
    m_burstLeft = 0;
    for ( auto &z : m_hissZ ) z[0] = z[1] = 0.0f;
    m_strikesSeen = 0;
    m_lightningCount = 0;
    for ( Throat &th : m_throats ) th = Throat{};
    m_throatKey[0] = m_throatKey[1] = -1.0f;
    m_throatClock = 0.0;
    for ( PulsarSweep &p : m_pulses ) p = PulsarSweep{};   // the four sounds of space (Phase 38)
    m_pulsarPhase = 0.0;
    m_pulsarScint = 0.0f;
    for ( MeteorEcho &m : m_meteors ) m = MeteorEcho{};
    m_meteorWait = 3.0f;
    m_meteorShower = 0.0f;
    for ( PrimordialBand &b : m_primBands ) b = PrimordialBand{};
    for ( auto &z : m_primLow ) z[0] = z[1] = 0.0f;
    m_primClock = 0.0;
    m_primLevel = 0.0f;
    m_clumpsSet = false;
    for ( RingHit &h : m_hits ) h = RingHit{};
    m_ringWait = 0.0;
    m_mergerEnv = 0.0f;
    m_journalClock = 30.0f;
    m_pose = HeadsetPose{};
    m_chorusLevel = 0.0f;
    m_chorusWas = false;
    m_chorusCalls = 0;
    m_mirrorPos = m_mirrorBuf = 0;
    m_mirrorDry = m_mirrorDrySmooth = m_mirrorWet = 0.0;   // the mirror's governor and the room's high pass afresh
    m_mirrorGovern = 1.0f;
    std::fill( std::begin( m_roomDc ), std::end( m_roomDc ), 0.0f );
    m_stormRng = Rng( m_cfg.m_seed ^ 0x53746F726Dull );
    m_haloGain = m_roomLevel = 0.0f;
    m_haloNote.fill( -1 );
    m_haloAge.fill( 0.0f );
    m_haloHeld.fill( false );
    m_roomDims[0] = m_roomDims[1] = m_roomDims[2] = 0;
    m_qwPsi.fill( 0.0 );
    m_qwNext = 0.0f;
    m_qwWas = false;
    m_qwMoves = 0;
    m_qwLastStep = 0;
    m_qwRootPc = -1;
    m_qwRng = Rng( m_cfg.m_seed ^ 0x5157616Cull );
    {   // the halo's rim: its sites in the card's order (row by row), those on the outer ring, with their angles
        int s = 0;
        m_haloRimCount = 0;
        for ( int y = -HaloRadius; y <= HaloRadius; ++y )
            for ( int x = -HaloRadius; x <= HaloRadius; ++x )
            {
                if ( x * x + y * y > HaloRadius * HaloRadius ) continue;
                if ( x * x + y * y > ( HaloRadius - 1 ) * ( HaloRadius - 1 ) && m_haloRimCount < HaloSites )
                {
                    m_haloRim[static_cast<size_t>( m_haloRimCount )] = static_cast<short>( s );
                    m_haloRimAngle[static_cast<size_t>( m_haloRimCount )] =
                        std::atan2( static_cast<float>( y ), static_cast<float>( x ) );
                    ++m_haloRimCount;
                }
                ++s;
            }
    }
    m_chimeLevel = m_phantomGain = m_dreamGain = 0.0f;
    m_dreamBlocks = 0;
    m_chimeStrikes.store( 0, std::memory_order_relaxed );
    m_roughness = 0.0f;
    m_roughTick = 0;
    m_prevSpecMix = m_prevSpecToFar = 0.0f;
    m_specWasOn = false;
    m_prevMeltMix = m_prevMeltToFar = 0.0f;
    m_meltWasOn = false;
    m_binAngle = 0.0f;
    m_paintTime = 0.0f;
    m_prevDelayMix = m_prevDelayToFar = m_prevDelay2Mix = m_prevDelay2ToFar = m_prevModalLevel = 0.0f;
    m_modalTime = 0.0f;
    m_srcDistance = 0.3f;
    {   // The attractors' Lorenz systems: each started near the butterfly from the seed, apart from the others.
        Rng r( m_cfg.m_seed ^ 0x4C6F72656Eull );
        for ( auto &s : m_lorenz )
        {
            s[0] = 8.0 * r.bipolar();
            s[1] = 8.0 * r.bipolar();
            s[2] = 20.0 + 8.0 * r.bipolar();
        }
    }

    m_queue.assign( QueueSize, Event{} );
    m_qHead.store( 0 );
    m_qTail.store( 0 );
    m_pending.clear();
    m_pending.reserve( QueueSize );
    // A panic that holds stays through a new prepare (everything is empty then anyway).
    m_halt = m_haltView.load( std::memory_order_relaxed ) ? 2 : 0;
    m_haltGain = m_halt == 0 ? 1.0f : 0.0f;
    m_resumeLater = false;
    m_panicAsked.store( false, std::memory_order_relaxed );

    // The timeline runs two host blocks plus the lookahead ahead of what the callback has taken,
    // rounded up to whole GPU blocks; the ring holds that and room to spare. Two, because a driver
    // may deliver two callbacks back to back (WASAPI did, in the standalone: the ring stood at 448
    // samples for a callback of 480 while the slowest block took 2 ms), and the worker cannot
    // render between them.
    const int ahead =
        2 * m_cfg.m_maxHostBlock + static_cast<int>( std::ceil( m_cfg.m_lookaheadMs * 0.001 * m_cfg.m_sampleRate ) );
    m_latency = ( ahead + G - 1 ) / G * G;
    // The start reserve: as much again rendered before the first callback and not replaced while it
    // is used up, so the first callbacks may come in a burst (a device starting fills its buffer at
    // once: the standalone's ring fell to 224 of 1536 in its first second, with an underrun) while
    // the first GPU blocks are still slow. The latency the host is told stays; an event in the
    // reserve's first stretch comes up to the reserve later (stampFor), never late.
    m_startReserve = m_realtime ? m_latency : 0;   // offline, process() renders what it takes: nothing runs ahead
    m_bridgeLen = std::max( static_cast<int>( std::lround( BridgeSec * m_cfg.m_sampleRate ) ), 1 );
    m_gapOpen = false;
    const std::int64_t frames =   // and what bridge() reads back
        nextPow2( static_cast<std::int64_t>( m_latency ) + m_startReserve + m_cfg.m_maxHostBlock + 2 * G +
                  2 * m_bridgeLen );
    m_ring.assign( static_cast<size_t>( frames ) * 2, 0.0f );
    m_ringMask = frames - 1;
    m_renderPos.store( 0 );
    m_outPos.store( 0 );
    m_underruns.store( 0 );
    m_late.store( 0 );
    m_sounding.store( 0 );
    m_prepared = true;
    if ( m_realtime )
    {
        startWorker();
        // The first callback must find the ring full: the first blocks are the slowest (the GPU's
        // module loads on its first launch), and the host may call at once.
        for ( int waited = 0;
              waited < 500 && m_renderPos.load( std::memory_order_acquire ) + G <= m_latency + m_startReserve;
              ++waited )
            Sleep( 1 );
    }
    return true;
}

void Engine::beginPiece( double controlRate )
{
    m_landChoice = -1;
    m_voices.assign( static_cast<size_t>( m_cfg.m_voices ), Voice{} );
    m_foundationNote = -1;
    for ( Voice &v : m_voices ) v.m_env.setSampleRate( controlRate );
    m_rng.seed( m_cfg.m_seed );
    m_eventRng.seed( m_cfg.m_seed ^ 0x5EAC0DEu );
    m_skyRng.seed( m_cfg.m_seed ^ 0x5C1E5u );   // the four sounds of space (Phase 38): their own dice
    m_pulsarPan = 0.5f * m_skyRng.bipolar();
    m_side.seed( m_cfg.m_seed ^ 0xA5A5A5A55A5A5A5Aull );
    m_tide.init( m_side );
    std::fill( std::begin( m_specKey ), std::end( m_specKey ), -1.0f );
    m_scaleChoice = -1;
    m_mods.reset( m_cfg.m_seed ^ 0x6D6F647363ull );
    for ( OwnUnit &o : m_own ) o.m_live = false;
    m_soundValid = false;
    m_morphT = 1.0f;
    m_morphSeen = m_morphAsked.load( std::memory_order_acquire );
    m_abWas = false;
    m_mapWas = false;
    m_phraseStart = false;
    m_prevSounding = 0;
    m_noteRng = Rng( m_cfg.m_seed ^ 0x4E6F7465ull );
    m_randomNote = 0.0f;
    readParams();
    refreshSpectrum();
    refreshScale();
    refreshLandscape();
    m_brain.reset( m_rng.fork(), 48 + m_rootPc );
    m_brain2.reset( m_side.fork(), 36 + m_rootPc );   // its own stream: switching it on never moves the first
    m_nearLayer.reset( static_cast<std::uint64_t>( m_cfg.m_seed ) );   // the near events: their own dice, the seed's
    m_nearEventsView.store( 0, std::memory_order_relaxed );
    m_tickCount.store( 0, std::memory_order_relaxed );
    m_stepWas = param( ParamIdE::AUTO_STEP ) >= 0.5f;
    // The cast (plan M1 .. M3): its own dice; the guests set stay.
    m_castRng.seed( static_cast<std::uint64_t>( m_cfg.m_seed ) * 0xD1B54A32D192ED03ull + 0xCA57ull );
    m_castA = 0;
    m_castB = 1;
    m_castPiece = -1;
    m_castAWaits = false;
    m_castNow = 0;
}

void Engine::auditConductor( double seconds, const EngineConfig &config, double dt, int paramEvery,
                             const std::function<void( const AuditNote & )> &sink,
                             const std::function<void( double, int )>       &rootSink,
                             const std::function<void( double )>            &tick,
                             const std::function<void( double )>            &listen )
{
    // Everything prepare() does that the conductors and the foundation depend on (beginPiece), and nothing
    // of the card: the cloud is never opened, and the few places those steps reach into it look at m_audit.
    release();
    m_cfg = config;
    m_audit = true;
    m_auditSink = sink;
    m_auditTime = 0.0;
    m_halt = 0;
    m_pending.clear();
    const bool always = paramEvery <= 0;   // the reference: every step, as a render
    paramEvery = std::max( paramEvery, 1 );
    m_paramDt = dt * paramEvery;
    factoryLandscapes();
    beginPiece( 1.0 / dt );
    m_ghosts.clear();   // the memory's ghosts are the card's: none here (stopNote captures none)
    // Reading the parameters is most of a step's time (the modulators, the matrix). Read again only when the matrix
    // moves one that the notes hear: otherwise every reading gives what the first gave.
    const bool colours = base( ParamIdE::BRAIN_TIMBRE ) > 0.0f || base( ParamIdE::BRAIN_LIGHT ) > 0.0f ||
                         static_cast<int>( std::lround( base( ParamIdE::SCALE ) ) ) == TimbreScaleIndex;
    bool       moving = always || tick;   // a tick may load another preset: its glide is read as a render reads it
    for ( int r = 0; r < m_sound.m_rowCount; ++r )
    {
        const ModRow &row = m_sound.m_rows[r];
        moving = moving || ( row.m_depth != 0.0f && movesTheNotes( row.m_target, colours ) &&
                             !( standsStill( row.m_source ) && standsStill( row.m_via ) ) );
    }
    int lastRoot = m_brain.root();
    if ( rootSink ) rootSink( 0.0, lastRoot );
    const long long steps = static_cast<long long>( seconds / dt );
    for ( long long s = 0; s < steps; ++s )
    {
        // renderBlock's order: the parameters, the spectrum, the scale, the landscape, then the conductors (section 2),
        // then the voices' lives (what section 3 decides about a voice being free, fading or stolen).
        if ( tick ) tick( m_auditTime );
        if ( moving && s % paramEvery == 0 )
            readParams();
        else
            readBrainParams();   // what follows the conductor's root (the floor's register) is read every step
        refreshSpectrum();
        refreshScale();
        refreshLandscape();
        if ( listen ) listen( m_auditTime );   // the offline jam (plan E3)
        stepConductors( dt );
        auditVoices( dt );
        if ( rootSink && m_brain.root() != lastRoot )
        {
            lastRoot = m_brain.root();
            rootSink( m_auditTime, lastRoot );
        }
        m_auditTime += dt;
    }
    m_audit = false;
    m_auditSink = nullptr;
    m_paramDt = 0.0;
}

void Engine::auditVoices( double dt )
{
    // Section 3 of renderBlock, as far as it decides a voice's life: a stolen voice's fade and the note waiting on it,
    // the premonition's countdown, the envelope and the dispersion's tail after it. What
    // the voice sounds like is not computed.
    const float dtf = static_cast<float>( dt );
    for ( int i = 0; i < static_cast<int>( m_voices.size() ); ++i )
    {
        Voice &v = m_voices[static_cast<size_t>( i )];
        if ( v.m_stealing )
        {
            if ( v.m_stealBlocks > 0 )
            {
                --v.m_stealBlocks;
                v.m_env.kill();
                continue;
            }
            v.m_stealing = false;
            m_castNow = v.m_nextCast;
            m_floorRoleNow = v.m_nextFloorRole;
            if ( v.m_next.m_type == 0 )
                beginOn( i, v.m_next.m_note, v.m_next.m_velocity, v.m_nextDistance, v.m_nextSource, 0,
                         v.m_next.m_channel );
            else
            {
                v.m_note = -1;
                m_floorRoleNow = 0;   // a cancelled steal: its role goes with it, not to the next note that starts
            }
        }
        if ( v.m_note < 0 ) continue;
        if ( v.m_restart )
        {   // where it stands and what it sounds, for the matrix's Note, Distance and Beat (no breath, tide, self-tuning)
            v.m_hz = frequencyOf( v.m_note );
            v.m_distance = v.m_place;
        }
        v.m_env.setTimes( m_blk.m_attack, m_blk.m_decay, m_blk.m_sustain, m_blk.m_release );
        if ( v.m_pre > 0.0f )
        {
            v.m_pre -= dtf;
            if ( v.m_pre <= 0.0f )
            {
                v.m_pre = 0.0f;
                v.m_suck = 1.0f;
                if ( !v.m_released ) v.m_env.noteOn();
            }
        }
        float gain;
        if ( v.m_pre > 0.0f )
            gain = 0.5f * m_blk.m_premonition * std::exp( -4.0f * v.m_pre / std::max( v.m_preTotal, 0.5f ) );
        else
        {
            gain = v.m_env.process();
            if ( v.m_suck > 0.0f )
            {
                gain = std::max( gain, 0.5f * m_blk.m_premonition * v.m_suck );
                v.m_suck = std::max( 0.0f, v.m_suck - dtf / 0.15f );
            }
        }
        v.m_lastGain = gain;
        if ( !v.m_env.isActive() && v.m_pre <= 0.0f && v.m_suck <= 0.0f )
        {
            if ( !v.m_tailArmed )
            {
                v.m_tailArmed = true;
                v.m_tailBlocks += static_cast<int>( std::ceil( std::fabs( cur( ParamIdE::DISPERSION ) ) / dt ) );
            }
            if ( v.m_tailBlocks > 0 )
            {
                --v.m_tailBlocks;
                continue;
            }
            v.m_note = -1;
            continue;
        }
        v.m_restart = false;
        v.m_age += dt;
    }
}

void Engine::release()
{
    stopWorker();
    if ( m_prepared ) m_cloud.close();
    m_prepared = false;
}

void Engine::setRealtime( bool realtime )
{
    if ( realtime == m_realtime ) return;
    if ( !realtime )
    {
        stopWorker();
        m_nearLayer.awaitClips();   // a rendering is the same every time (loadNearClips)
    }
    m_realtime = realtime;
    if ( m_realtime && m_prepared ) startWorker();
}

void Engine::startWorker()
{
    if ( m_worker.joinable() ) return;
    m_running.store( true );
    m_worker = std::thread( [this] { workerLoop(); } );
}

void Engine::stopWorker()
{
    if ( !m_worker.joinable() ) return;
    m_running.store( false );
    m_worker.join();
}

void Engine::workerLoop()
{
    ProAudioThread pro;
    // A high-resolution timer for the naps: a plain Sleep(1) can last a whole 15.6 ms timer tick,
    // more than the lookahead.
    HANDLE timer = CreateWaitableTimerExW( nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS );
    const int G = m_cfg.m_gpuBlock;
    while ( m_running.load( std::memory_order_relaxed ) )
    {
        const std::int64_t out = m_outPos.load( std::memory_order_acquire );
        std::int64_t       r = m_renderPos.load( std::memory_order_relaxed );
        if ( r < out )
        {
            r = out;
            m_renderPos.store( r, std::memory_order_release );
        }   // after an underrun: catch up
        // Ahead by the latency, and at the start by the reserve not used up yet (out + its rest
        // stays at its end until the callbacks have taken it).
        const std::int64_t reserve = std::max<std::int64_t>( 0, m_startReserve - out );
        if ( r + G <= out + m_latency + reserve )
        {
            renderBlock();
            continue;
        }
        if ( timer )
        {
            LARGE_INTEGER due;
            due.QuadPart = -5000;   // 0.5 ms
            if ( SetWaitableTimerEx( timer, &due, 0, nullptr, nullptr, nullptr, 0 ) )
            {
                WaitForSingleObject( timer, 5 );
                continue;
            }
        }
        Sleep( 1 );
    }
    if ( timer ) CloseHandle( timer );
}

void Engine::noteOn( int note, float velocity, int offset, int channel )
{
    const std::uint32_t head = m_qHead.load( std::memory_order_relaxed );
    if ( !m_prepared || head - m_qTail.load( std::memory_order_acquire ) >= QueueSize ) return;
    if ( m_haltView.load( std::memory_order_relaxed ) ) m_resumeAsked.store( true, std::memory_order_release );
    m_queue[head & ( QueueSize - 1 )] = { 0, note, std::clamp( velocity, 0.0f, 1.0f ), stampFor( offset ),
                                          std::clamp( channel, -1, 15 ) };
    m_qHead.store( head + 1, std::memory_order_release );
}

void Engine::noteOff( int note, int offset, int channel )
{
    const std::uint32_t head = m_qHead.load( std::memory_order_relaxed );
    if ( !m_prepared || head - m_qTail.load( std::memory_order_acquire ) >= QueueSize ) return;
    m_queue[head & ( QueueSize - 1 )] = { 1, note, 0.0f, stampFor( offset ), std::clamp( channel, -1, 15 ) };
    m_qHead.store( head + 1, std::memory_order_release );
}

void Engine::allNotesOff()
{
    const std::uint32_t head = m_qHead.load( std::memory_order_relaxed );
    if ( !m_prepared || head - m_qTail.load( std::memory_order_acquire ) >= QueueSize ) return;
    m_queue[head & ( QueueSize - 1 )] = { 2, 0, 0.0f, stampFor( 0 ) };
    m_qHead.store( head + 1, std::memory_order_release );
}

void Engine::allSoundOff( int offset )
{
    const std::uint32_t head = m_qHead.load( std::memory_order_relaxed );
    if ( !m_prepared || head - m_qTail.load( std::memory_order_acquire ) >= QueueSize ) return;
    m_queue[head & ( QueueSize - 1 )] = { 3, 0, 0.0f, stampFor( offset ) };
    m_qHead.store( head + 1, std::memory_order_release );
}

void Engine::process( float *L, float *R, int n )
{
    if ( !m_prepared )
    {
        std::fill( L, L + n, 0.0f );
        std::fill( R, R + n, 0.0f );
        return;
    }
    for ( int done = 0; done < n; )
    {
        const int          len = std::min( n - done, m_cfg.m_maxHostBlock );
        const std::int64_t out = m_outPos.load( std::memory_order_relaxed );
        if ( !m_realtime )
            while ( m_renderPos.load( std::memory_order_relaxed ) < out + len ) renderBlock();
        const std::int64_t have = m_renderPos.load( std::memory_order_acquire ) - out;
        const int          take = static_cast<int>( std::clamp<std::int64_t>( have, 0, len ) );
        const int          fill = static_cast<int>( std::clamp<std::int64_t>( have, 0, 1 << 30 ) );
        int                seen = m_minFill.load( std::memory_order_relaxed );
        while ( ( seen < 0 || fill < seen ) &&
                !m_minFill.compare_exchange_weak( seen, fill, std::memory_order_relaxed ) )
        {
        }
        int big = m_maxCallback.load( std::memory_order_relaxed );
        while ( n > big && !m_maxCallback.compare_exchange_weak( big, n, std::memory_order_relaxed ) )
        {
        }
        if ( take < len ) m_underruns.fetch_add( 1, std::memory_order_relaxed );
        if ( take < len || m_gapOpen )
            bridge( L + done, R + done, take, len, out );
        else
            for ( int i = 0; i < take; ++i )
            {
                const size_t at = static_cast<size_t>( ( out + i ) & m_ringMask ) * 2;
                L[done + i] = m_ring[at];
                R[done + i] = m_ring[at + 1];
            }
        m_outPos.store( out + len, std::memory_order_release );
        done += len;
    }
}

float Engine::ringTail( std::int64_t from, int at, int channel ) const
{
    const std::int64_t back = from - 1 - at;
    if ( at >= m_bridgeLen || back < 0 ) return 0.0f;
    const float g = 0.5f + 0.5f * std::cos( Pi * static_cast<float>( at + 1 ) / static_cast<float>( m_bridgeLen ) );
    return g * m_ring[static_cast<size_t>( back & m_ringMask ) * 2 + static_cast<size_t>( channel )];
}

void Engine::bridge( float *L, float *R, int have, int n, std::int64_t out )
{
    auto rise = [this]( int k )
    { return 0.5f - 0.5f * std::cos( Pi * static_cast<float>( k ) / static_cast<float>( m_bridgeLen ) ); };
    for ( int i = 0; i < n; ++i )
    {
        const bool there = i < have;
        if ( !there && ( !m_gapOpen || m_gapBack > 0 ) )
        {   // a gap begins (perhaps while the sound was still coming back from the last one)
            m_gapGain = m_gapOpen ? rise( m_gapBack ) : 1.0f;
            m_gapOpen = true;
            m_gapFrom = out + i;
            m_gapAt = m_gapBack = 0;
        }
        L[i] = R[i] = 0.0f;
        if ( m_gapOpen && m_gapAt < m_bridgeLen )
        {
            L[i] = m_gapGain * ringTail( m_gapFrom, m_gapAt, 0 );
            R[i] = m_gapGain * ringTail( m_gapFrom, m_gapAt, 1 );
            ++m_gapAt;
        }
        if ( !there ) continue;
        const float  g = m_gapOpen ? rise( ++m_gapBack ) : 1.0f;
        const size_t at = static_cast<size_t>( ( out + i ) & m_ringMask ) * 2;
        L[i] += g * m_ring[at];
        R[i] += g * m_ring[at + 1];
        if ( m_gapBack >= m_bridgeLen ) m_gapOpen = false;
    }
}

std::string Engine::cardError() const
{
    return m_cardFailed.load( std::memory_order_acquire ) ? std::string( m_cardText ) : std::string();
}

void Engine::noteCardError( const char *why )
{
    if ( m_cardFailed.load( std::memory_order_acquire ) ) return;   // told already; the text is being read
    std::snprintf( m_cardText, sizeof( m_cardText ),
                   "The graphics card stopped working (%s). The sound has ended: close the program and start it again.",
                   why );
    m_cardFailed.store( true, std::memory_order_release );
}

void Engine::renderWithoutCard()
{
    const int          G = m_cfg.m_gpuBlock;
    const std::int64_t pos = m_renderPos.load( std::memory_order_relaxed );
    if ( !m_cardOver )
    {
        m_cardOver = true;
        m_cardFrom = pos;
        // A card that hangs before it gives up leaves the callback without samples: then bridge() has ended the sound.
        m_cardAt = m_realtime && m_outPos.load( std::memory_order_acquire ) > pos ? m_bridgeLen : 0;
        m_sounding.store( 0, std::memory_order_relaxed );
        noteCardError( m_cloud.fault() );
    }
    for ( int s = 0; s < G; ++s )
    {
        const size_t at = static_cast<size_t>( ( pos + s ) & m_ringMask ) * 2;
        const float  l = ringTail( m_cardFrom, m_cardAt, 0 ), r = ringTail( m_cardFrom, m_cardAt, 1 );
        m_ring[at] = l;
        m_ring[at + 1] = r;
        if ( m_cardAt < m_bridgeLen ) ++m_cardAt;
    }
    drainEvents();   // what is still played is taken and forgotten
    m_pending.clear();
    m_renderPos.store( pos + G, std::memory_order_release );
}

void Engine::drainEvents()
{
    std::uint32_t       tail = m_qTail.load( std::memory_order_relaxed );
    const std::uint32_t head = m_qHead.load( std::memory_order_acquire );
    while ( tail != head && m_pending.size() < QueueSize ) m_pending.push_back( m_queue[tail++ & ( QueueSize - 1 )] );
    m_qTail.store( tail, std::memory_order_release );
}

void Engine::beginMorph( double seconds )
{
    m_morphSeconds.store( static_cast<float>( std::max( seconds, 0.05 ) ), std::memory_order_relaxed );
    m_morphAsked.fetch_add( 1, std::memory_order_release );
}

void Engine::setMorphSlot( int slot, const float *values, const std::string &modText )
{
    ModRow    rows[ModRows];
    const int n = modRowsFromText( modText, rows, ModRows );
    {
        const std::lock_guard<std::mutex> lock( m_slotLock );
        m_pendingSlots[slot & 1].set( values, rows, n );
    }
    m_slotSet[static_cast<size_t>( slot & 1 )].store( true, std::memory_order_relaxed );
    m_abVersion.fetch_add( 1, std::memory_order_release );
    m_slotVersion.fetch_add( 1, std::memory_order_release );
}

void Engine::setMapTarget( const MorphState &s )
{
    {
        const std::lock_guard<std::mutex> lock( m_slotLock );
        m_pendingSlots[2] = s;
    }
    m_slotSet[2].store( true, std::memory_order_relaxed );
    m_slotVersion.fetch_add( 1, std::memory_order_release );
}

void Engine::loadPreset( int index, double glideSeconds )
{
    if ( index < 0 || index >= numPresets() ) return;
    float       values[NumParams];
    std::string mod;
    presetValues( index, values, &mod );
    if ( glideSeconds > 0.0 ) beginMorph( glideSeconds );
    for ( int i = 0; i < NumParams; ++i )
        if ( !keptByPresets( static_cast<ParamIdE>( i ) ) ) setParam( static_cast<ParamIdE>( i ), values[i] );
    setModText( mod );
}

void Engine::applyStep( const StepPlan &plan )
{
    if ( !plan.m_ok ) return;
    if ( plan.m_glide > 0.0 ) beginMorph( plan.m_glide );   // first: from what sounds now (beginMorph)
    for ( const auto &[id, v] : plan.m_set ) setParam( id, v );
    finishStep( plan );
}

void Engine::finishStep( const StepPlan &plan )
{
    if ( !plan.m_ok ) return;
    setModText( plan.m_mod );
    if ( plan.m_near >= 0 )
    {
        setNearGuard( nearGuardOf( plan.m_near ) );
        loadNearClips( plan.m_near );   // its recordings, or none
    }
    setCastPresets( plan.m_cast );
    if ( plan.m_fill ) requestFill();
}

bool Engine::applyNearPreset( int index )
{
    float values[NumParams];
    for ( int i = 0; i < NumParams; ++i ) values[i] = param( static_cast<ParamIdE>( i ) );
    if ( !nearPresetValues( index, values ) ) return false;
    for ( int i = 0; i < NumParams; ++i )
        if ( isNearParam( i ) ) setParam( static_cast<ParamIdE>( i ), values[i] );
    setNearGuard( nearGuardOf( index ) );
    loadNearClips( index );   // its recordings, or none (29.11.2026, part two)
    return true;
}

int Engine::applyNearAuto( int presetIndex )
{
    StepPlan  plan;
    const int pick = composeNear( presetIndex, knobs(), plan );
    if ( pick < 0 ) return -1;
    for ( const auto &[id, v] : plan.m_set ) setParam( id, v );
    setNearGuard( nearGuardOf( pick ) );
    loadNearClips( pick );
    return pick;
}

void Engine::stepNear( double dt )
{
    NearLayerInputs in;
    in.m_root = m_brain.root();
    {   // both conductors' notes are the chord (Noctuary's stepNear, 19.11.2026): the second's where the first lacks them
        int       chord[ClusterBrain::Slots], more[ClusterBrain::Slots];
        float     vels[ClusterBrain::Slots];
        int       n = m_brain.soundingNotes( chord, vels );
        const int n2 = m_blk.m_brain2 ? m_brain2.soundingNotes( more, vels ) : 0;
        for ( int k = 0; k < n2 && n < ClusterBrain::Slots; ++k )
            if ( std::find( chord, chord + n, more[k] ) == chord + n ) chord[n++] = more[k];
        in.m_count = std::min( n, 12 );
        for ( int k = 0; k < in.m_count; ++k ) in.m_cluster[k] = chord[k];
    }
    in.m_excitation = m_brain.excitation();
    in.m_silence = m_brain.inSilence();
    in.m_rootAge = m_brain.rootAgeSeconds();
    in.m_sinceOnset = m_brain.sinceOnset();
    in.m_frameCentre = m_brain.frameCentre();
    in.m_frameChord = m_brain.frameChord();
    in.m_welcome = m_brain.pieceNear();   // the foreground comes in episodes (31.12.2026)
    for ( const Voice &v : m_voices )
        if ( v.m_note >= 0 && v.m_released && ( v.m_source == 1 || v.m_source == 2 ) )
        {
            in.m_releasing = true;
            break;
        }
    m_nearLayer.step( dt, in, *this );
    m_nearEventsView.store( m_nearLayer.events(), std::memory_order_relaxed );
    // What the foreground asks of the background (Noctuary's stepNear): no new onset while a Note or a Phrase speaks,
    // the root held under a sequence (and, in stepConductors, the first conductor at half its pace).
    const bool onsets = m_nearLayer.holding(), seq = m_nearLayer.sequenceRunning();
    m_brain.holdOnsets( onsets );
    m_brain2.holdOnsets( onsets );
    m_brain.holdRoot( seq );
    m_brain2.holdRoot( seq );
}

void Engine::updateSound()
{
    const double dt = paramStep();
    // The slots, when the editor chose one (taken only if the lock is free: the next block tries again).
    bool      slotsChanged = false;
    const int version = m_slotVersion.load( std::memory_order_acquire );
    if ( version != m_slotSeen && m_slotLock.try_lock() )
    {
        const int abVersion = m_abVersion.load( std::memory_order_acquire );
        if ( abVersion != m_abSeen )
        {
            m_slots[0] = m_pendingSlots[0];
            m_slots[1] = m_pendingSlots[1];
            m_abSeen = abVersion;
            slotsChanged = true;
        }
        m_slots[2] = m_pendingSlots[2];
        m_slotLock.unlock();
        m_slotSeen = version;
    }
    // Where the sound goes: the map's blend round its cursor, the A/B blend, or the knobs and the matrix.
    const bool map = param( ParamIdE::MAP_ACTIVE ) >= 0.5f && mapTargetSet();
    const bool ab = !map && param( ParamIdE::MORPH_ACTIVE ) >= 0.5f && morphSlotSet( 0 ) && morphSlotSet( 1 );
    if ( map )
    {
        m_target = m_slots[2];
    }
    else if ( ab )
    {
        blendMorph( m_slots[0], m_slots[1], std::clamp( param( ParamIdE::MORPH_POS ), 0.0f, 1.0f ), m_target );
    }
    else
    {
        float live[NumParams];
        for ( int i = 0; i < NumParams; ++i ) live[i] = param( static_cast<ParamIdE>( i ) );
        ModRow rows[ModRows];
        for ( int r = 0; r < ModRows; ++r )
            rows[r] = unpackModRow( m_modRows[static_cast<size_t>( r )].load( std::memory_order_relaxed ) );
        m_target.set( live, rows, ModRows );
    }
    for ( int i = 0; i < NumParams; ++i )   // the listener's and the player's own stay as they are set
        if ( keptByPresets( static_cast<ParamIdE>( i ) ) || static_cast<ParamIdE>( i ) == ParamIdE::AUTO_STEP )
            m_target.m_values[i] = param( static_cast<ParamIdE>( i ) );
    // On the map the conductor plays or rests as the player set it: a preset made for the hands among
    // the neighbours would otherwise stop it where its weight passes the middle.
    if ( map ) m_target.m_values[static_cast<size_t>( ParamIdE::BRAIN_ON )] = param( ParamIdE::BRAIN_ON );
    // A glide asked for, or the A/B morph switched or re-chosen: from what played the last block.
    float     len = -1.0f;
    const int asked = m_morphAsked.load( std::memory_order_acquire );
    if ( asked != m_morphSeen )
    {
        m_morphSeen = asked;
        len = m_morphSeconds.load( std::memory_order_relaxed );
    }
    if ( ab != m_abWas || ( ab && slotsChanged ) )
    {
        if ( len < 0.0f ) len = std::max( param( ParamIdE::PRESET_GLIDE ), 1.0f );
        m_abWas = ab;
    }
    if ( map != m_mapWas )
    {   // the map taking over or letting go glides too
        if ( len < 0.0f ) len = std::max( param( ParamIdE::MAP_GLIDE ), 1.0f );
        m_mapWas = map;
    }
    if ( len > 0.0f && m_soundValid )
    {
        m_from = m_sound;
        m_morphT = 0.0f;
        m_morphLen = len;
    }
    if ( m_morphT < 1.0f )
    {
        m_morphT = std::min( 1.0f, m_morphT + static_cast<float>( dt ) / m_morphLen );
        if ( m_morphT < 1.0f )
            blendMorph( m_from, m_target, morphCurve( m_morphT ), m_sound );
        else
            m_sound = m_target;
        // The near layer does not glide (25.12.2026): the event that sounds plays on as it began, the next is the new
        // preset's (NearLayer::read). A blend of a flute and a bowl is neither, and at half the way it jumped.
        for ( int i = 0; i < NumParams; ++i )
            if ( isNearParam( i ) )
                m_sound.m_values[static_cast<size_t>( i )] = m_target.m_values[static_cast<size_t>( i )];
    }
    else if ( map )
    {
        // The map's cursor moves (a hand, a route, automation): the sound follows it, about 95 %
        // of the way in Map Glide.
        const float coef =
            1.0f - std::exp( -static_cast<float>( dt ) / std::max( param( ParamIdE::MAP_GLIDE ) / 3.0f, 0.01f ) );
        approachMorph( m_sound, m_target, coef, m_from );   // m_from is free outside a glide
        m_sound = m_from;
    }
    else
    {
        m_sound = m_target;
    }
    m_soundValid = true;
    m_morphProgress.store( m_morphT, std::memory_order_relaxed );
    for ( int i = 0; i < NumParams; ++i )
        m_soundLive[static_cast<size_t>( i )].store( m_sound.m_values[i], std::memory_order_relaxed );
    m_soundMix.store( m_sound.m_filterMix, std::memory_order_relaxed );
}

void Engine::runOwnModulators( float dt )
{
    bool  read[MorphSetups] = {};
    float weight[MorphSetups] = {};
    for ( int r = 0; r < m_sound.m_rowCount; ++r )
    {
        const ModRow &row = m_sound.m_rows[r];
        if ( ( isOwnSource( row.m_source ) || isOwnSource( row.m_via ) ) && row.m_setup >= 0 &&
             row.m_setup < m_sound.m_setupCount )
        {
            read[row.m_setup] = true;
            weight[row.m_setup] += std::fabs( row.m_depth );
        }
    }
    bool  wanted[OwnUnits] = {};
    int   unmatched[MorphSetups];
    int   pending = 0, strongest = -1;
    float strongestWeight = -1.0f;
    for ( int k = 0; k < m_sound.m_setupCount; ++k )
    {
        m_ownOf[k] = -1;
        if ( !read[k] ) continue;
        for ( int u = 0; u < OwnUnits; ++u )
            if ( m_own[static_cast<size_t>( u )].m_live && !wanted[u] &&
                 m_own[static_cast<size_t>( u )].m_setup == m_sound.m_setups[k] )
            {
                m_ownOf[k] = u;
                wanted[u] = true;
                break;
            }
        if ( m_ownOf[k] < 0 )
            unmatched[pending++] = k;
        else if ( weight[k] > strongestWeight )
        {
            strongestWeight = weight[k];
            strongest = m_ownOf[k];
        }
    }
    for ( int j = 0; j < pending; ++j )
    {
        const int k = unmatched[j];
        int       u = -1;
        for ( int v = 0; v < OwnUnits && u < 0; ++v )   // one no row reads any more runs on with the new settings
            if ( m_own[static_cast<size_t>( v )].m_live && !wanted[v] ) u = v;
        if ( u < 0 )
        {
            for ( int v = 0; v < OwnUnits && u < 0; ++v )
                if ( !m_own[static_cast<size_t>( v )].m_live ) u = v;
            if ( u < 0 ) continue;   // all running: its rows read the panel's (rare: a blend of blends of many sounds)
            m_own[static_cast<size_t>( u )].m_mods =
                strongest >= 0 ? m_own[static_cast<size_t>( strongest )].m_mods : m_mods.own();
            m_own[static_cast<size_t>( u )].m_live = true;
        }
        m_own[static_cast<size_t>( u )].m_setup = m_sound.m_setups[k];
        m_ownOf[k] = u;
        wanted[u] = true;
    }
    for ( int u = 0; u < OwnUnits; ++u )
    {
        OwnUnit &o = m_own[static_cast<size_t>( u )];
        if ( !wanted[u] )
        {
            o.m_live = false;
            continue;
        }
        o.m_mods.advance( dt, m_mods.envTime(), o.m_setup );
    }
}

template <class GetT> void Engine::fillBlock( Block &b, GetT g )
{
    b.m_master = dbToGain( g( ParamIdE::MASTER_GAIN ) );
    b.m_partials = static_cast<int>( std::lround( g( ParamIdE::PARTIALS ) ) );
    b.m_tilt = g( ParamIdE::TILT );
    b.m_brightness = g( ParamIdE::BRIGHTNESS );
    b.m_oddEven = g( ParamIdE::ODD_EVEN );
    b.m_inharmonicB = inharmonicB( g( ParamIdE::INHARMONIC ) );
    b.m_stretch = g( ParamIdE::STRETCH ) / 1200.0f;
    b.m_shift = g( ParamIdE::SHIFT );
    b.m_purity = g( ParamIdE::PURITY );
    b.m_width = g( ParamIdE::CLOUD_WIDTH ) * ( 1.0f - PurityNarrowing * b.m_purity );
    b.m_widthSlope = g( ParamIdE::WIDTH_SLOPE );
    b.m_drift = g( ParamIdE::DRIFT );
    b.m_driftRate = g( ParamIdE::DRIFT_RATE );
    b.m_shimmer = g( ParamIdE::SHIMMER );
    b.m_shimmerRate = g( ParamIdE::SHIMMER_RATE );
    b.m_streams = std::clamp( static_cast<int>( std::lround( g( ParamIdE::STREAMS ) ) ), 0, NumStreams - 1 );
    b.m_streamDepth = g( ParamIdE::STREAM_DEPTH );
    b.m_streamRate = g( ParamIdE::STREAM_RATE );
    b.m_fusion = g( ParamIdE::FUSION );
    b.m_pressure = g( ParamIdE::PRESSURE );
    b.m_pressureRate = g( ParamIdE::PRESSURE_RATE );
    b.m_stereo = g( ParamIdE::STEREO );
    b.m_air = g( ParamIdE::AIR );
    b.m_airCenter = g( ParamIdE::AIR_CENTER );
    b.m_airWidth = g( ParamIdE::AIR_WIDTH );
    b.m_airJitter = g( ParamIdE::AIR_JITTER );
    b.m_filterModel = static_cast<int>( std::lround( g( ParamIdE::FILTER_MODEL ) ) );
    b.m_cutoff = g( ParamIdE::CUTOFF );
    b.m_resonance = g( ParamIdE::RESONANCE );
    b.m_filterEnv = g( ParamIdE::FILTER_ENV );
    b.m_keyTrack = g( ParamIdE::KEY_TRACK );
    b.m_filterDrift = g( ParamIdE::FILTER_DRIFT );
    b.m_motion = static_cast<int>( std::lround( g( ParamIdE::MOTION ) ) );
    b.m_motionRate = g( ParamIdE::MOTION_RATE );
    b.m_motionDepth = g( ParamIdE::MOTION_DEPTH );
    b.m_attack = g( ParamIdE::ATTACK );
    b.m_decay = g( ParamIdE::DECAY );
    b.m_sustain = g( ParamIdE::SUSTAIN );
    b.m_release = g( ParamIdE::RELEASE );
    b.m_refPitch = g( ParamIdE::REF_PITCH );
    b.m_tide = g( ParamIdE::TIDE );
    b.m_tidePeriod = g( ParamIdE::TIDE_PERIOD );
    b.m_depth = g( ParamIdE::DEPTH );
    b.m_keysDepth = g( ParamIdE::KEYS_DEPTH );
    b.m_farLevel = g( ParamIdE::FAR_LEVEL );
    b.m_presence = g( ParamIdE::PRESENCE );
    b.m_padLowCut = g( ParamIdE::PAD_LOW_CUT );
    b.m_breath = g( ParamIdE::BREATH );
    b.m_breathRate = g( ParamIdE::BREATH_RATE );
    b.m_doppler = g( ParamIdE::DOPPLER );
    b.m_brain2 = g( ParamIdE::BRAIN2_ON ) >= 0.5f;
    b.m_brain2Interval = static_cast<int>( std::lround( g( ParamIdE::BRAIN2_INTERVAL ) ) );
    b.m_brain2Depth = g( ParamIdE::BRAIN2_DEPTH );
    b.m_overblow = g( ParamIdE::OVERBLOW );
    b.m_overblowTime = g( ParamIdE::OVERBLOW_TIME );
    b.m_seasons = g( ParamIdE::SEASONS );
    b.m_seasonTime = g( ParamIdE::SEASON_TIME );
    b.m_avalanche = g( ParamIdE::AVALANCHE );
    b.m_avalancheRate = g( ParamIdE::AVALANCHE_RATE );
    b.m_avalancheGlow = g( ParamIdE::AVALANCHE_GLOW );
    b.m_subharmonics = g( ParamIdE::SUBHARMONICS );
    b.m_subTime = g( ParamIdE::SUB_TIME );
    b.m_horizon = g( ParamIdE::HORIZON );
    b.m_horizonRatio = std::exp2( g( ParamIdE::HORIZON_HEIGHT ) );
    b.m_grain = g( ParamIdE::GRAIN );
    b.m_grainLength = g( ParamIdE::GRAIN_LENGTH );
    b.m_grainDuty = g( ParamIdE::GRAIN_DENSITY );
    b.m_talbot = g( ParamIdE::TALBOT );
    b.m_talbotMode = std::round( g( ParamIdE::TALBOT_MODE ) );
    b.m_talbotTime = g( ParamIdE::TALBOT_TIME );
    b.m_premonition = g( ParamIdE::PREMONITION );
    b.m_premonitionTime = g( ParamIdE::PREMONITION_TIME );
    b.m_lines = g( ParamIdE::LINES );
    b.m_zeeman = g( ParamIdE::ZEEMAN );
    b.m_lineHeat = g( ParamIdE::LINE_HEAT );
}

void Engine::readParams()
{
    // What plays before the matrix: the knobs, the A/B morph, or a glide between (Morph.h).
    updateSound();
    // The modulation: the sources advance by a block, then every row adds its depth times its
    // source to its target in the target's normalised domain (Modulation.h).
    {
        ModInputs in;
        for ( int i = 0; i < 4; ++i )
        {
            in.m_lfoShape[i] = static_cast<int>(
                std::lround( base( static_cast<ParamIdE>( static_cast<int>( ParamIdE::LFO1_SHAPE ) + 2 * i ) ) ) );
            in.m_lfoRate[i] = base( static_cast<ParamIdE>( static_cast<int>( ParamIdE::LFO1_RATE ) + 2 * i ) );
        }
        for ( int e = 0; e < 2; ++e )
        {
            in.m_envShape[e] = static_cast<int>(
                std::lround( base( static_cast<ParamIdE>( static_cast<int>( ParamIdE::ENV1_SHAPE ) + 2 * e ) ) ) );
            in.m_envRate[e] = base( static_cast<ParamIdE>( static_cast<int>( ParamIdE::ENV1_RATE ) + 2 * e ) );
        }
        for ( int m = 0; m < 4; ++m )
            in.m_macro[m] = base( static_cast<ParamIdE>( static_cast<int>( ParamIdE::MACRO1 ) + m ) );
        in.m_wheel = m_wheel.load( std::memory_order_relaxed );
        in.m_pressure = m_pressure.load( std::memory_order_relaxed );
        in.m_velocity = m_lastVelocity;
        in.m_phraseStart = m_phraseStart;
        in.m_coherence = base( ParamIdE::COHERENCE );
        in.m_coherenceRate = base( ParamIdE::COHERENCE_RATE );
        in.m_leniaRate = base( ParamIdE::LENIA_RATE );
        in.m_leniaGrowth = base( ParamIdE::LENIA_GROWTH );
        in.m_chaosPeriod = base( ParamIdE::CHAOS_PERIOD );
        in.m_excitation = static_cast<float>( m_brain.excitation() );
        in.m_rootAge = static_cast<float>( m_brain.rootAgeSeconds() );
        in.m_randomNote = m_randomNote;
        {
            // The Beat (Noctuary's): the two lowest distinct pitches, the simplest ratio near their
            // interval, and the difference of the harmonics that would meet if it were just.
            double f1 = 0.0, f2 = 0.0;
            for ( const Voice &v : m_voices )
                if ( v.m_note >= 0 && v.m_lastGain > 0.0f && ( f1 <= 0.0 || v.m_hz < f1 ) ) f1 = v.m_hz;
            if ( f1 > 0.0 )
                for ( const Voice &v : m_voices )
                    if ( v.m_note >= 0 && v.m_lastGain > 0.0f && v.m_hz / f1 > 1.003 && ( f2 <= 0.0 || v.m_hz < f2 ) )
                        f2 = v.m_hz;
            float want = 0.0f;
            if ( f1 > 0.0 && f2 > 0.0 )
            {
                static const int Ratios[][2] = { { 1, 1 }, { 6, 5 }, { 5, 4 }, { 4, 3 }, { 3, 2 }, { 8, 5 },
                                                 { 5, 3 }, { 7, 4 }, { 2, 1 }, { 5, 2 }, { 3, 1 }, { 4, 1 } };
                const double     r = f2 / f1;
                double           bestErr = 1e30;
                int              bp = 1, bq = 1;
                for ( const auto &pq : Ratios )
                {
                    const double err = std::fabs( std::log( r / ( static_cast<double>( pq[0] ) / pq[1] ) ) );
                    if ( err < bestErr )
                    {
                        bestErr = err;
                        bp = pq[0];
                        bq = pq[1];
                    }
                }
                want =
                    static_cast<float>( std::fabs( static_cast<double>( bq ) * f2 - static_cast<double>( bp ) * f1 ) );
                if ( !( want == want ) || want > 30.0f ) want = 30.0f;
            }
            in.m_beatHz = want;
            // Note and Distance: the loudest voice's, as Noctuary reads its per-voice sources for the matrix.
            const Voice *loud = nullptr;
            for ( const Voice &v : m_voices )
                if ( v.m_note >= 0 && ( loud == nullptr || v.m_lastGain > loud->m_lastGain ) ) loud = &v;
            in.m_note = loud ? ( static_cast<float>( loud->m_note ) - 24.0f ) / 84.0f : 0.5f;
            in.m_distance = loud ? loud->m_distance : 0.5f;
            // What was heard in the last block (the GPU's), and the chord's roughness: Sethares'
            // dissonance curve (after Plomp and Levelt) over the first eight harmonics of every pair of
            // sounding voices, weighted by their loudness and 1/h, over its own weight -- every eighth
            // block (up to 15,000 exponentials; the source is smoothed over a second anyway).
            if ( m_prepared ) m_cloud.heard( in.m_heardDb, in.m_heardCentroid, in.m_heardFlux );
            double     rough = 0.0, weight = 0.0;
            const bool roughNow = --m_roughTick <= 0;
            if ( roughNow ) m_roughTick = 8;
            for ( size_t a = 0; roughNow && a < m_voices.size(); ++a )
            {
                const Voice &va = m_voices[a];
                if ( va.m_note < 0 || va.m_lastGain <= 0.0f ) continue;
                for ( size_t b = a + 1; b < m_voices.size(); ++b )
                {
                    const Voice &vb = m_voices[b];
                    if ( vb.m_note < 0 || vb.m_lastGain <= 0.0f ) continue;
                    for ( int ha = 1; ha <= 8; ++ha )
                        for ( int hb = 1; hb <= 8; ++hb )
                        {
                            const double fa = va.m_hz * partialRatio( ha, m_blk.m_inharmonicB, m_blk.m_stretch,
                                                                      m_blk.m_horizon, m_blk.m_horizonRatio ) +
                                              m_blk.m_shift;
                            const double fb = vb.m_hz * partialRatio( hb, m_blk.m_inharmonicB, m_blk.m_stretch,
                                                                      m_blk.m_horizon, m_blk.m_horizonRatio ) +
                                              m_blk.m_shift;
                            const double s = 0.24 / ( 0.021 * std::min( fa, fb ) + 19.0 ), d = std::fabs( fb - fa ) * s;
                            const double w = static_cast<double>( va.m_lastGain ) * vb.m_lastGain / ( ha * hb );
                            rough += w * ( std::exp( -3.5 * d ) - std::exp( -5.75 * d ) );
                            weight += w;
                        }
                }
            }
            // Scaled so that a minor second, the roughest common interval, reads about 0.55 and a pure
            // fifth under 0.1 (most of the 64 pairs lie far apart and add nothing to the mean).
            if ( roughNow ) m_roughness = weight > 1.0e-12 ? static_cast<float>( 16.0 * rough / weight ) : 0.0f;
            in.m_roughness = m_roughness;
            if ( m_prepared ) m_cloud.reservoirOut( in.m_reservoir );
            in.m_night = m_night;   // Phase 30: the night, Risset's pulse, the lightning
            in.m_risset = m_rissetPulse;
            in.m_lightning = m_lightning;
            in.m_merger = m_mergerEnv;   // Phase 33
        }
        m_phraseStart = false;
        m_mods.advance( static_cast<float>( paramStep() ), in );
        runOwnModulators( static_cast<float>( paramStep() ) );
        for ( int s = 1; s < NumModSources; ++s )
            m_sourceLive[static_cast<size_t>( s )].store( m_mods.value( static_cast<ModSourceE>( s ) ),
                                                          std::memory_order_relaxed );
        // A source as a row reads it: an LFO or envelope from the modulators of the sound the row came with.
        auto source = [this]( ModSourceE s, int setup )
        {
            if ( isOwnSource( s ) && setup >= 0 && setup < m_sound.m_setupCount && m_ownOf[setup] >= 0 )
                return m_own[static_cast<size_t>( m_ownOf[setup] )].m_mods.value( s );
            return m_mods.value( s );
        };
        float offset[NumParams] = {};
        bool  modded[NumParams] = {};
        for ( int r = 0; r < m_sound.m_rowCount; ++r )
        {   // the matrix where the sound stands (a glide weighs two)
            const ModRow &row = m_sound.m_rows[r];
            if ( row.m_source == ModSourceE::OFF || row.m_target < 0 || row.m_target >= NumParams ||
                 row.m_depth == 0.0f )
                continue;
            const float amount =
                row.m_via == ModSourceE::OFF ? 1.0f : viaAmount( row.m_via, source( row.m_via, row.m_setup ) );
            offset[row.m_target] += row.m_depth * amount * source( row.m_source, row.m_setup );
            modded[row.m_target] = true;
        }
        // The macros taught by example (Focus.h), each at its macro's value -- like rows, before the gates.
        {
            std::unique_lock<std::mutex> lock( m_lessonLock, std::try_to_lock );
            if ( lock.owns_lock() )
                for ( size_t m = 0; m < 4; ++m )
                    if ( m_lessonPendingSet[m] )
                    {
                        m_lessons[m] = m_lessonsPending[m];
                        m_lessonPendingSet[m] = false;
                    }
        }
        for ( size_t m = 0; m < 4; ++m )
            if ( m_lessons[m].m_count >= 2 ) m_lessons[m].apply( in.m_macro[m], offset, modded );
        // The night arc (Phase 30): the real night where the instrument is darkens, slows, thins and widens the sound
        // -- a push on five knobs as the matrix's would be, by Night Arc and how deep the night is.
        if ( const float arc = std::clamp( base( ParamIdE::NIGHT_ARC ), 0.0f, 1.0f ) * m_night; arc > 0.0f )
        {
            const std::pair<ParamIdE, float> push[] = { { ParamIdE::BRIGHTNESS, -0.35f },
                                                        { ParamIdE::TILT, 0.15f },
                                                        { ParamIdE::BRAIN_PACE, -0.3f },   // slower; Event Rate is in
                                                        // seconds, and less of it was faster until 25.12.2026
                                                        { ParamIdE::BRAIN_DENSITY, -0.2f },
                                                        { ParamIdE::FAR_LEVEL, 0.15f } };
            for ( const auto &[id, by] : push )
            {
                offset[static_cast<int>( id )] += by * arc;
                modded[static_cast<int>( id )] = true;
            }
        }
        // A gated amount is heard by its gate, the matrix's push too: nothing where its kind changes.
        for ( int g = 0; g < MorphGates; ++g ) offset[static_cast<int>( GatedAmounts[g] )] *= m_sound.m_gate[g];
        m_cutoffPush = offset[static_cast<int>( ParamIdE::CUTOFF )];
        m_resonancePush = offset[static_cast<int>( ParamIdE::RESONANCE )];
        for ( int i = 0; i < NumParams; ++i )
        {
            const ParamDesc &d = paramTable()[static_cast<size_t>( i )];
            const float      base = this->base( d.m_id );
            if ( !modded[i] )
            {
                // Whole numbers glide unrounded while the map's cursor is followed: rounded here.
                m_cur[static_cast<size_t>( i )] = d.m_kind == ParamKindE::INT ? std::round( base ) : base;
                m_played[static_cast<size_t>( i )].store( std::numeric_limits<float>::quiet_NaN(),
                                                          std::memory_order_relaxed );
                continue;
            }
            const float n = std::clamp( toNorm( d, base ) + offset[i], 0.0f, 1.0f );
            float       v = fromNorm( d, n );
            if ( d.m_kind == ParamKindE::INT ) v = std::round( v );
            m_cur[static_cast<size_t>( i )] = v;
            m_played[static_cast<size_t>( i )].store( n, std::memory_order_relaxed );
        }
    }
    // The family jam's energy: a follower opens and closes with the leader's section, by up to an
    // octave of cutoff and 40 % of brightness (at 0.5, nothing).
    {
        const float e = std::clamp( m_jamEnergy.load( std::memory_order_relaxed ), 0.0f, 1.0f );
        m_jamCutoff = e != 0.5f ? std::exp2( 2.0f * ( e - 0.5f ) ) : 1.0f;
        if ( e != 0.5f )
        {
            m_cur[static_cast<size_t>( ParamIdE::BRIGHTNESS )] =
                std::clamp( m_cur[static_cast<size_t>( ParamIdE::BRIGHTNESS )] * ( 0.6f + 0.8f * e ), 0.0f, 1.0f );
            m_cur[static_cast<size_t>( ParamIdE::CUTOFF )] = std::clamp(
                m_cur[static_cast<size_t>( ParamIdE::CUTOFF )] * std::exp2( 2.0f * ( e - 0.5f ) ), 40.0f, 18000.0f );
        }
    }
    fillBlock( m_blk, [this]( ParamIdE id ) { return cur( id ); } );

    readBrainParams();
    m_nearLayer.read( m_cur.data(), frequencyOf( m_brain.root() ),   // the near layer's (29.11.2026)
                      { m_morphT < 1.0f || m_mapWas || m_abWas, m_morphT < 1.0f ? morphCurve( m_morphT ) : 1.0f,
                        static_cast<float>( paramStep() ), m_headYaw } );
}

void Engine::readBrainParams()
{
    auto g = [this]( ParamIdE id ) { return cur( id ); };
    m_bp.m_on = g( ParamIdE::BRAIN_ON ) >= 0.5f;
    m_bp.m_mode = static_cast<BrainModeE>(
        std::clamp( static_cast<int>( std::lround( g( ParamIdE::AUTO_MODE ) ) ), 0, NumBrainModes - 1 ) );
    m_bp.m_density = static_cast<int>( std::lround( g( ParamIdE::BRAIN_DENSITY ) ) );
    m_bp.m_rateSeconds = m_bp.m_mode == BrainModeE::CHORDS ? g( ParamIdE::AUTO_RATE ) : g( ParamIdE::BRAIN_RATE );
    m_bp.m_holdMin = g( ParamIdE::BRAIN_HOLD_MIN );
    m_bp.m_cascade = g( ParamIdE::BRAIN_CASCADE );
    m_bp.m_holdMax = g( ParamIdE::BRAIN_HOLD_MAX );
    m_bp.m_low = static_cast<int>( std::lround( g( ParamIdE::BRAIN_LOW ) ) );
    m_bp.m_high = static_cast<int>( std::lround( g( ParamIdE::BRAIN_HIGH ) ) );
    m_bp.m_consonance = g( ParamIdE::BRAIN_CONSONANCE );
    m_bp.m_wander = g( ParamIdE::BRAIN_WANDER );
    m_bp.m_voiceLead = g( ParamIdE::AUTO_LEAD );
    m_bp.m_chordTension = g( ParamIdE::AUTO_TENSION );
    m_bp.m_rootMove = g( ParamIdE::AUTO_ROOT_MOVE );
    m_bp.m_timbre = g( ParamIdE::BRAIN_TIMBRE );
    // The harmonic frame (25.11.2026); the second conductor copies it below. And the voices' attack, so that the frame
    // lets no voice go before it has arrived (26.11.2026: 90 notes of the music audit's 200 hours went before their
    // attack, 22 without the frame). The arrival repairs, off since 20.11.2026 when a Chords exchange came every minute,
    // are on since 29.11.2026, as Noctuary has them: at Rich's pace (an exchange every two seconds) 45 % of the music
    // audit's notes went before their attack was over -- a voice now leaves once it has arrived (attack and 4 s).
    m_bp.m_arrive = BrainParams::ArriveAll;
    m_bp.m_frame = g( ParamIdE::BRAIN_FRAME );
    // Vary (plan M6) lengthens a note's attack by up to 1.5 times at 1: the frame waits for the longest.
    m_bp.m_attack = g( ParamIdE::ATTACK ) * std::pow( 1.5f, std::clamp( g( ParamIdE::NOTE_VARY ), 0.0f, 1.0f ) );
    m_bp.m_form = std::clamp( g( ParamIdE::PIECE_FORM ), 0.0f, 1.0f );   // plan M4: the density behind it is the lead's
    // A piece's plan (31.12.2026, Noctuary's docs/ARRANGEMENT.md): its shape, who rests in it, its chords
    m_bp.m_shape = static_cast<int>( std::lround( g( ParamIdE::PIECE_SHAPE ) ) );
    m_bp.m_rests = g( ParamIdE::PIECE_RESTS );
    m_bp.m_pieceKind = m_pieceKindForced >= 0 ? m_pieceKindForced : static_cast<int>( std::lround( g( ParamIdE::PIECE_HARMONY ) ) );
    m_bp.m_scaleSerial = m_scaleSerial;
    m_bp.m_pace = std::clamp( g( ParamIdE::BRAIN_PACE ), 0.5f, 4.0f );   // both conductors (copied below)
    m_bp.m_spectrum = &m_brainSpec;
    // The rest a pitch keeps after it is let go before the conductor may take it again (20.11.2026). Noctuary's presets
    // set it (thirty seconds is its rule; its library 33 to 111, about nine tenths of the rate); Empyrean had no knob for
    // it and kept none, so a note let go could be struck again at the next decision -- H-Beta Bell let its G go and
    // struck it again fifteen seconds later, under a bell's attack. Nine tenths of the rate and thirty seconds at the
    // least, two minutes at the most -- but for a conductor that hurries no more than four of its decisions: at a
    // rate of two seconds thirty would empty a narrow register (selftest 62, Follow Light's band of an octave, had
    // only 53 % of its notes in the light, where it asks for 60). The second conductor by its own rate, below.
    // Thirty seconds again at any pace (29.11.2026, evening): at Rich's pace -- a decision every two seconds -- the rest
    // had shrunk to eight, and Empyrean's conductors struck 54 .. 86 % of their notes on a pitch let go less than thirty
    // seconds before, the fault Rene heard on H-Beta Bell. The frame now lets the mode's tones in over 200 Hz, so a
    // register has the pitches to rest.
    auto pitchRest = []( float rate ) { return std::min( std::max( 0.9f * rate, 30.0f ), 120.0f ); };
    m_bp.m_retrigger = pitchRest( m_bp.m_rateSeconds );

    // The second conductor: the first one's knobs, its own pace, density and register (its root
    // follows the first one's plus the interval), always in Free -- a slow background.
    // the notes let go count while they sound out (ClusterBrain::tailWeight, 22.12.2026)
    m_bp.m_tailSeconds = g( ParamIdE::RELEASE );
    m_bp2 = m_bp;
    m_bp2.m_on = m_blk.m_brain2;
    m_bp2.m_mode = BrainModeE::FREE;
    m_bp2.m_density = static_cast<int>( std::lround( g( ParamIdE::BRAIN2_DENSITY ) ) );
    m_bp2.m_rateSeconds = g( ParamIdE::BRAIN2_RATE );
    m_bp2.m_retrigger = pitchRest( m_bp2.m_rateSeconds );
    m_bp2.m_answer = std::clamp( g( ParamIdE::BRAIN2_ANSWER ), 0.0f, 1.0f );   // plan M7
    m_bp2.m_holdMin = 2.0f * m_bp.m_holdMin;
    m_bp2.m_holdMax = 2.0f * m_bp.m_holdMax;
    m_bp2.m_low = std::clamp( m_bp.m_low + m_blk.m_brain2Interval, 12, 115 );
    m_bp2.m_high = std::clamp( m_bp.m_high + m_blk.m_brain2Interval, m_bp2.m_low, 120 );
    // Neither conductor plays under FoundationMinHz (30.11.2026): a second conductor two octaves under the first
    // (Brain 2 Interval -24) put its notes at 18 Hz, where no speaker plays and no ear hears a pitch -- 70 of 497
    // presets of the bank had their lowest note under 30 Hz a fifth of the time or more (Sombre Cavern, Verdant Fern).
    auto audibleRegister = [this]( BrainParams &b )
    {
        int      &lo = b.m_low <= b.m_high ? b.m_low : b.m_high;
        const int hi = std::max( b.m_low, b.m_high );
        while ( lo < hi && frequencyOf( lo ) < FoundationMinHz ) ++lo;
    };
    audibleRegister( m_bp );
    audibleRegister( m_bp2 );

    // The foundation: a voice on the root in the octave from C2 up (from Lowest when the register
    // begins lower); the chord is drawn from a fifth above it (an octave of room at the least), so
    // nothing crowds or doubles it there.
    m_foundation = std::clamp( g( ParamIdE::BRAIN_FOUNDATION ), 0.0f, 1.0f );
    // never under A0 (29.11.2026): a conductor's register reaching lower put the Foundation where no speaker plays
    m_foundationLow = std::max( 21, std::min( { m_bp.m_low, m_bp.m_high, 36 } ) );
    // The floor (Phase 32): what stands beside the foundation, and how it holds.
    m_floorShare = FloorShareFull * std::clamp( g( ParamIdE::FLOOR ), 0.0f, 1.0f );
    m_pedal = std::clamp( g( ParamIdE::PEDAL ), 0.0f, 1.0f );
    m_bp.m_bassFixed = m_pedal > 0.0f;   // it holds the foundation back: no piece whose bass walks
    m_floorSub = std::clamp( g( ParamIdE::FLOOR_SUB ), 0.0f, 1.0f );
    m_floorFifth = std::clamp( g( ParamIdE::FLOOR_FIFTH ), 0.0f, 1.0f );
    m_floorBreath = std::clamp( g( ParamIdE::FLOOR_BREATH ), 0.0f, 1.0f );
    m_floorSpread = std::clamp( g( ParamIdE::FLOOR_SPREAD ), 0.0f, 1.0f );   // 27.11.2026, plan M15
    if ( m_foundation > 0.0f && m_bp.m_on )
    {   // the chord from a fifth above it -- from an octave above when the fifth sounds beside it
        const int hi = std::max( m_bp.m_low, m_bp.m_high );
        const int f = audibleFoundation( foundationNote( floorRoot(), m_foundationLow ) );
        // (Spread's fifth and octave share the floor's power and stand under 215 Hz -- the chord is not moved up for
        // them: from an octave over the foundation, as it did on 27.11.2026 for the rest of that day, every chord
        // left the band 125 .. 400 Hz 10 to 15 dB under Robert Rich's, "der Basskoerper fehlt")
        m_bp.m_low = std::max( std::min( m_bp.m_low, hi ), std::min( f + ( m_floorFifth > 0.0f ? 12 : 7 ), hi - 12 ) );
        m_bp.m_high = hi;
    }
}

int Engine::audibleFoundation( int f ) const
{
    const int step = m_snapKeys ? 12 : std::max( m_scale.m_count, 1 );
    while ( f + step < 128 && frequencyOf( f ) < FoundationMinHz ) f += step;
    while ( f - step >= 0 && frequencyOf( f ) > FoundationMaxHz && frequencyOf( f - step ) >= FoundationMinHz )
        f -= step;
    return f;
}

int Engine::wantedFoundation() const
{
    return m_bp.m_on && m_foundation > 0.0f ? audibleFoundation( foundationNote( floorRoot(), m_foundationLow ) ) : -1;
}

void Engine::updateFoundation()
{
    int want = wantedFoundation();
    // A root that moves waits for the music over it (24.12.2026): while a note of the chord before would rub with the
    // new foundation and does not with the old one, the old one stays, at most FloorWaitSec. The conductors know both
    // (hearFloor() in stepConductors()), so nothing new comes that would keep it waiting.
    if ( want >= 0 && m_foundationNote >= 0 && std::abs( want - m_foundationNote ) % 12 != 0 &&
         !floorRubs( m_foundationNote ) &&
         ( floorRubs( want ) || ( m_spreadOctaveHold && floorRubs( spreadNote( want, 12 ) ) ) ) )
    {
        if ( m_floorWaitFrom < 0.0 ) m_floorWaitFrom = m_breathClock;
        if ( m_breathClock - m_floorWaitFrom < FloorWaitSec ) want = m_foundationNote;
    }
    else
        m_floorWaitFrom = -1.0;
    // Beside it (Phase 32): the sub octave and the fifth. The sub a period of the scale under the foundation, and only
    // where it can be heard (30.11.2026: never under FoundationMinHz -- Tritave Series' sub, a tritave under its
    // foundation, had sounded at 16 Hz).
    const int subStep = m_snapKeys ? 12 : std::max( m_scale.m_count, 1 );
    holdFloorVoice( m_floorSubNote,
                    want >= subStep && m_floorSub > 0.0f && frequencyOf( want - subStep ) >= FoundationMinHz
                        ? want - subStep
                        : -1,
                    2 );
    // Spread (27.11.2026, plan M15): the fifth and the octave between 95 and 215 Hz, each held only while its share is
    // wanted (stepSpread's hysteresis: a silent floor voice would take a voice from the conductors). While Spread is up
    // the fifth stands where Spread puts it, whatever the Fifth knob does (a modulated knob changes its level, not its
    // octave); without Spread the Fifth knob's voice stays where it was, a fifth above the foundation.
    int fifth = -1;
    if ( want >= 0 && m_floorSpread > 0.0f )
    {
        const int at = spreadNote( want, 7 );
        fifth = at >= 0 && ( m_spreadFifthHold || m_floorFifth > 0.0f ) ? at : m_floorFifth > 0.0f ? want + 7 : -1;
    }
    else if ( want >= 0 )
        fifth = m_floorFifth > 0.0f ? want + 7 : m_spreadFifthHold ? spreadNote( want, 7 ) : -1;
    // It gives way to the music (23.12.2026): on a root change the fifth moved with the root whatever still sounded over
    // it -- the E over a foundation gone to A, under the F of the chord before -- and that was nine tenths of the
    // semitones and minor ninths heard in the instrument. While a note rubs with it the foundation stands alone (Spread
    // gives it the power back), and for a second after.
    if ( fifth >= 0 && floorRubs( fifth ) ) m_fifthClear = m_breathClock + 1.0;
    if ( m_breathClock < m_fifthClear ) fifth = -1;
    holdFloorVoice( m_floorFifthNote, fifth, 3 );
    holdFloorVoice( m_floorOctaveNote, want >= 0 && m_spreadOctaveHold ? spreadNote( want, 12 ) : -1, 4 );
    if ( m_foundationNote >= 0 && want == m_foundationNote )
    {
        // Still sounding? Its voice may have been taken when every voice was busy.
        bool held = false;
        for ( const Voice &v : m_voices )
            if ( v.m_source == FoundationSource && v.m_note == m_foundationNote && !v.m_released ) held = true;
        if ( held ) return;
        for ( const Voice &v : m_voices )
            if ( v.m_stealing && v.m_next.m_type == 0 && v.m_nextSource == FoundationSource &&
                 v.m_next.m_note == m_foundationNote )
                held = true;
        if ( held ) return;
        m_foundationNote = -1;
    }
    if ( want == m_foundationNote ) return;
    if ( m_foundationNote >= 0 )
    {
        m_stopRole = 1;   // the foundation's own voice, not a floor voice that happens to hold its note
        stopNote( m_foundationNote, FoundationSource );
        m_stopRole = -1;
    }
    if ( want >= 0 )
    {
        m_floorRoleNow = 1;
        startNote( want, m_foundation, m_blk.m_depth * 0.15f, FoundationSource,
                   0 );   // close, as the conductor's near notes: the floor is under you
    }
    m_foundationNote = want;
}

void Engine::holdFloorVoice( int &note, int want, int role )
{
    // A floor voice is known by its role (27.11.2026): on a root change one slot may want the note another still holds
    // (the new fifth on the old octave's note), and by its note alone the one would stop or keep the other's voice.
    if ( note >= 0 && want == note )
    {   // still sounding, or about to? (its voice may have been taken; a cancelled steal is not about to)
        for ( const Voice &v : m_voices )
            if ( ( v.m_source == FoundationSource && v.m_floorRole == role && v.m_note == note && !v.m_released ) ||
                 ( v.m_stealing && v.m_next.m_type == 0 && v.m_nextSource == FoundationSource &&
                   v.m_nextFloorRole == role && v.m_next.m_note == note ) )
                return;
        note = -1;
    }
    if ( want == note ) return;
    if ( note >= 0 )
    {
        m_stopRole = role;
        stopNote( note, FoundationSource );
        m_stopRole = -1;
    }
    if ( want >= 0 )
    {
        m_floorRoleNow = role;
        startNote( want, m_foundation, m_blk.m_depth * 0.15f, FoundationSource, 0 );
    }
    note = want;
}

bool Engine::floorRubs( int note ) const
{
    if ( note < 0 ) return false;
    const double at = frequencyOf( note );
    if ( !( at > 0.0 ) ) return false;
    auto rubs = [at]( double hz )
    {
        if ( !( hz > 0.0 ) ) return false;
        const double cents = std::fabs( 1200.0 * std::log2( hz / at ) );
        return ( cents >= 15.0 && cents <= 150.0 ) || ( cents >= 1225.0 && cents <= 1350.0 );
    };
    for ( const Voice &v : m_voices )
    {
        if ( v.m_stealing )
        {   // the note waiting for this voice; the one it takes the voice from is gone in a moment
            if ( v.m_next.m_type == 0 && v.m_nextSource != FoundationSource && rubs( frequencyOf( v.m_next.m_note ) ) )
                return true;
            continue;
        }
        if ( v.m_note < 0 || v.m_source == FoundationSource ) continue;
        if ( v.m_released && v.m_lastGain < 0.08f ) continue;   // sounded out, 22 dB down
        if ( rubs( v.m_restart ? frequencyOf( v.m_note ) : v.m_hz ) ) return true;
    }
    return false;
}

int Engine::spreadNote( int want, int semis ) const
{
    const double base = frequencyOf( want );
    if ( !( base > 0.0 ) ) return -1;
    int note = want + semis;
    while ( note + 12 <= 127 && frequencyOf( note ) < 95.0 ) note += 12;
    const double hz = note <= 127 ? frequencyOf( note ) : 0.0;
    if ( !( hz >= 95.0 ) || hz >= 215.0 ) return -1;
    // the tuning has to have the tone: a fifth within 20 cents of 3:2, an octave within 10 of 2:1 (octaves folded out)
    double cents = 1200.0 * std::log2( hz / base );
    cents -= 1200.0 * std::floor( cents / 1200.0 );
    if ( semis == 7 ) return std::fabs( cents - 701.955 ) <= 20.0 ? note : -1;
    return std::min( cents, 1200.0 - cents ) <= 10.0 ? note : -1;
}

void Engine::stepSpread( float dt )
{
    if ( m_floorSpread <= 0.0f && m_spreadFifth <= 1.0e-5f && m_spreadOctave <= 1.0e-5f && !m_spreadFifthHold &&
         !m_spreadOctaveHold )
    {
        m_spreadFifth = m_spreadOctave = 0.0f;   // nothing of it left: the foundation at one, to the bit
        m_fifthOver = m_octaveOver = 0.0f;
        return;
    }
    const double t = m_breathClock, turn = TwoPiD;
    const float  w5 = 0.5f + 0.25f * static_cast<float>( std::sin( turn * t / 97.0 ) + std::sin( turn * t / 61.0 + 1.0 ) );
    const float  w8 =
        0.5f + 0.25f * static_cast<float>( std::sin( turn * t / 131.0 + 2.0 ) + std::sin( turn * t / 79.0 + 3.0 ) );
    // the frame's tones, read from the foundation's own pitch class (Pedal may hold it off the conductor's root)
    const uint32_t tones = m_brain.frameTones();
    const int      centre = m_brain.frameCentre();
    const int      base = centre >= 0 ? ( ( ( floorRoot() - centre ) % 12 ) + 12 ) % 12 : 0;
    auto           holds = [&]( int k ) { return ( ( tones >> ( ( base + k ) % 12 ) ) & 1u ) != 0u; };
    // whether the tones may sound (not whether their voices do: those are held by the hysteresis below)
    const int      f = m_foundationNote;
    const bool     fifthMay = f >= 0 && spreadNote( f, 7 ) >= 0 &&
                          ( tones == 0u || holds( 7 ) || ( !holds( 6 ) && !holds( 8 ) ) );
    const bool     octaveMay = f >= 0 && spreadNote( f, 12 ) >= 0 && ( tones == 0u || ( !holds( 1 ) && !holds( 11 ) ) );
    const float    toFifth = fifthMay ? m_floorSpread * 0.45f * w5 : 0.0f;
    const float    toOctave = octaveMay ? m_floorSpread * 0.30f * ( 0.3f + 0.7f * m_brain.pieceArc() ) * w8 : 0.0f;
    const float    glide = 1.0f - std::exp( -dt / 3.0f );   // a chord that takes the fifth away takes it away gently
    // A voice only while it is wanted (16 voices in all; a silent floor voice takes one from the conductors): held once
    // its target has stood over 0.02 for half a second, let go when the target is under it and the share has gone.
    m_fifthOver = toFifth > 0.02f ? m_fifthOver + dt : 0.0f;
    m_octaveOver = toOctave > 0.02f ? m_octaveOver + dt : 0.0f;
    if ( !m_spreadFifthHold && m_fifthOver >= 0.5f ) m_spreadFifthHold = true;
    if ( m_spreadFifthHold && toFifth <= 0.02f && m_spreadFifth < 0.005f ) m_spreadFifthHold = false;
    if ( !m_spreadOctaveHold && m_octaveOver >= 0.5f ) m_spreadOctaveHold = true;
    if ( m_spreadOctaveHold && toOctave <= 0.02f && m_spreadOctave < 0.005f ) m_spreadOctaveHold = false;
    m_spreadFifth += ( ( m_spreadFifthHold && m_floorFifthNote >= 0 ? toFifth : 0.0f ) - m_spreadFifth ) * glide;
    m_spreadOctave += ( ( m_spreadOctaveHold && m_floorOctaveNote >= 0 ? toOctave : 0.0f ) - m_spreadOctave ) * glide;
    if ( !m_spreadFifthHold ) m_spreadFifth = 0.0f;
    if ( !m_spreadOctaveHold ) m_spreadOctave = 0.0f;
    // What the fifth and the octave can take over now: their envelopes against the foundation's (an attack still
    // building takes over only as much as it sounds).
    float envF = 0.0f, env5 = 0.0f, env8 = 0.0f;
    for ( const Voice &v : m_voices )
        if ( v.m_note >= 0 && v.m_source == FoundationSource && !v.m_released )
        {
            if ( v.m_floorRole == 1 ) envF = std::max( envF, v.m_env.level() );
            if ( v.m_floorRole == 3 ) env5 = std::max( env5, v.m_env.level() );
            if ( v.m_floorRole == 4 ) env8 = std::max( env8, v.m_env.level() );
        }
    // as power: the envelopes are amplitudes, the shares are powers
    const float r5 = envF > 1.0e-6f ? std::clamp( env5 / envF, 0.0f, 1.0f ) : 0.0f;
    const float r8 = envF > 1.0e-6f ? std::clamp( env8 / envF, 0.0f, 1.0f ) : 0.0f;
    m_spreadDeliver5 = r5 * r5;
    m_spreadDeliver8 = r8 * r8;
}

void Engine::stepPedal( float dt )
{
    m_breathClock += dt;   // Breath's clock: the sub octave in 26 s, the fifth in 42 s
    stepSpread( dt );      // and Spread's
    if ( m_pedal <= 0.0f || !m_bp.m_on )
    {
        m_pedalPc = -1;
        m_pedalWait = 0.0f;
        return;
    }
    const int rootPc = ( ( m_brain.root() % 12 ) + 12 ) % 12;
    if ( m_pedal >= 0.999f )
    {   // an organ point: the key's tonic, whatever the conductor does over it
        m_pedalPc = std::clamp( static_cast<int>( std::lround( cur( ParamIdE::ROOT_NOTE ) ) ), 0, 11 );
        m_pedalWait = 0.0f;
        return;
    }
    if ( m_pedalPc < 0 || rootPc == m_pedalPc )
    {
        m_pedalPc = rootPc;
        m_pedalWait = 0.0f;
        return;
    }
    m_pedalWait += dt;   // the root moved: the foundation stays a while (Pedal^2 x 3 min), then follows
    if ( m_pedalWait >= 180.0f * m_pedal * m_pedal )
    {
        m_pedalPc = rootPc;
        m_pedalWait = 0.0f;
    }
}

void Engine::followFloor( const float *L, const float *R, int n )
{
    // The power under 150 Hz: a second-order low pass on each side (RBJ, Q 0.707), as additiv_presets --register
    // measures the floor.
    const double fs = static_cast<double>( m_cfg.m_sampleRate );
    const double w0 = TwoPiD * 150.0 / fs, alpha = std::sin( w0 ) / ( 2.0 * SqrtHalfD ),
                 cw = std::cos( w0 );
    const double a0 = 1.0 + alpha, b0 = ( 1.0 - cw ) / 2.0 / a0, b1 = ( 1.0 - cw ) / a0, b2 = b0, a1 = -2.0 * cw / a0,
                 a2 = ( 1.0 - alpha ) / a0;
    double       low = 0.0, all = 0.0;
    for ( int s = 0; s < n; ++s )
    {
        const double x[2] = { L[s], R[s] };
        for ( int c = 0; c < 2; ++c )
        {
            const double y = b0 * x[c] + m_floorZ[c][0];
            m_floorZ[c][0] = b1 * x[c] - a1 * y + m_floorZ[c][1];
            m_floorZ[c][1] = b2 * x[c] - a2 * y;
            low += y * y;
            all += x[c] * x[c];
        }
    }
    const double dt = n / fs, follow = 1.0 - std::exp( -dt / 2.0 );
    // the layers' mixer changes the mix (18.12.2026): the floor's share is not the music's; nor is it while the bass rests
    if ( mixing() || m_brain.bassPresence() < 1.0f ) return;
    if ( const double swell = m_brain.bassSwellDb(); swell != 0.0 )
    {   // as the preset has it: the swell is the piece's, not a floor to be brought back
        const double back = low * ( std::pow( 10.0, -0.1 * swell ) - 1.0 );
        low += back;
        all += back;
    }
    m_floorLow += ( low / n - m_floorLow ) * follow;
    m_floorAll += ( all / n - m_floorAll ) * follow;
    if ( m_floorShare > 0.0f && m_foundationNote >= 0 && m_floorAll > 1.0e-12 )
    {   // up while the floor is under its share, down while over it: a slow integrator, at most 18 dB
        const double share = m_floorLow / m_floorAll;
        const double step = std::clamp( 0.3 * dt * std::log( m_floorShare / std::max( share, 1.0e-5 ) ), -0.02, 0.02 );
        m_floorBoost = std::clamp( static_cast<float>( m_floorBoost * std::exp( step ) ), 1.0f, 8.0f );
    }
    else
    {
        m_floorBoost += ( 1.0f - m_floorBoost ) * static_cast<float>( follow );
    }
}

void Engine::refreshSpectrum()
{
    const float key[7] = { m_blk.m_tilt,    m_blk.m_oddEven, m_blk.m_brightness,  m_blk.m_inharmonicB,
                           m_blk.m_stretch, m_blk.m_horizon, m_blk.m_horizonRatio };
    if ( std::equal( std::begin( key ), std::end( key ), std::begin( m_specKey ) ) ) return;
    std::copy( std::begin( key ), std::end( key ), std::begin( m_specKey ) );
    // The conductors judge timbre against the voice's own harmonic spectrum, both stretches included
    // (so the Timbre scale of a stretched spectrum is the stretched scale that makes it consonant).
    m_brainSpec.m_count = BrainSpectrum::Max;
    for ( int h = 1; h <= BrainSpectrum::Max; ++h )
    {
        m_brainSpec.m_ratio[h - 1] = static_cast<double>(
            partialRatio( h, m_blk.m_inharmonicB, m_blk.m_stretch, m_blk.m_horizon, m_blk.m_horizonRatio ) );
        m_brainSpec.m_amp[h - 1] = harmonicShape( h, m_blk.m_tilt, m_blk.m_oddEven, m_blk.m_brightness );
    }
    if ( m_scaleChoice == TimbreScaleIndex ) m_scaleChoice = -1;   // the Timbre scale follows the spectrum
}

void Engine::refreshScale()
{
    const int choice = static_cast<int>( std::lround( base( ParamIdE::SCALE ) ) );
    // setHoldPitch (plan D2b): where a glide changes the tuning, what sounds keeps the pitch it has, worked out here
    // before the scale, its root or the key mapping change under it. Off: nothing is looked at.
    if ( m_holdPitch > 0 && m_morphT < 1.0f &&
         ( choice != m_scaleChoice ||
           std::clamp( static_cast<int>( std::lround( base( ParamIdE::ROOT_NOTE ) ) ), 0, 11 ) != m_rootPc ||
           ( std::lround( base( ParamIdE::KEY_MAP ) ) == 0 ) != m_snapKeys ) )
        pinSounding();
    if ( choice != m_scaleChoice )
    {
        FixedScale s;
        // The Timbre scale (Sethares) is the one a timbre asks for: here the cloud's own spectrum.
        const bool built =
            choice == TimbreScaleIndex ? makeTimbreScale( m_brainSpec, s ) : makeBuiltinScale( choice, s );
        if ( built )
            m_scale = s;
        else if ( m_scaleChoice < 0 )
            makeBuiltinScale( 0, m_scale );   // the Scala slot comes with the editor: 12-TET until then
        m_scaleChoice = choice;
        ++m_scaleSerial;
    }
    const int root = std::clamp( static_cast<int>( std::lround( base( ParamIdE::ROOT_NOTE ) ) ), 0, 11 );
    if ( root != m_rootPc )
    {   // a journey's step brings its key: the conductor plays on and comes home to the new one (25.12.2026)
        m_rootPc = root;
        m_brain.setHome( root );
        ++m_scaleSerial;   // the scale's tones stand on another key
    }
    m_snapKeys = std::lround( base( ParamIdE::KEY_MAP ) ) == 0;
}

void Engine::setUserLandscape( const Landscape &l )
{
    if ( l.m_columns < 2 || l.m_columns > LandMaxColumns || l.m_rows < 1 ||
         l.m_amps.size() < static_cast<size_t>( l.m_columns ) * l.m_rows )
        return;
    Landscape fit = l;
    if ( fit.m_rows > LandMaxRows )
    {   // a long recording: rows averaged in groups, the loop kept
        const int          k = ( fit.m_rows + LandMaxRows - 1 ) / LandMaxRows, rows = fit.m_rows / k;
        std::vector<float> a( static_cast<size_t>( rows ) * fit.m_columns, 0.0f );
        for ( int r = 0; r < rows; ++r )
            for ( int j = 0; j < k; ++j )
                for ( int c = 0; c < fit.m_columns; ++c )
                    a[static_cast<size_t>( r ) * fit.m_columns + c] +=
                        fit.m_amps[static_cast<size_t>( r * k + j ) * fit.m_columns + c] / k;
        fit.m_amps.swap( a );
        fit.m_rowSeconds *= static_cast<float>( k );
        fit.m_rows = rows;
    }
    const float rms = landscapeRms( fit );
    {
        const std::lock_guard<std::mutex> lock( m_userLandLock );
        m_userLand = std::move( fit );
        m_userLandRms = rms;
    }
    m_userLandVersion.fetch_add( 1, std::memory_order_release );
}

void Engine::refreshLandscape()
{
    int choice =
        std::clamp( static_cast<int>( std::lround( base( ParamIdE::LANDSCAPE ) ) ), 0, NumLandscapeChoices - 1 );
    const int version = m_userLandVersion.load( std::memory_order_acquire );
    if ( choice == UserLandscape && version == 0 ) choice = 0;   // none of the player's yet: Aurora
    if ( choice == UserLandscape )
    {
        if ( m_landChoice == choice && version == m_userLandSeen ) return;
        if ( !m_userLandLock.try_lock() ) return;   // the editor is handing one over: the next block
        if ( !m_audit )
            m_cloud.setLandscape( m_userLand.m_amps.data(), m_userLand.m_columns, m_userLand.m_rows,
                                  m_userLand.m_rowSeconds );
        m_landRms = m_userLandRms;
        m_landLoop = static_cast<float>( m_userLand.m_rows ) * m_userLand.m_rowSeconds;
        m_userLandLock.unlock();
        m_landChoice = choice;
        m_userLandSeen = version;
        return;
    }
    if ( choice == m_landChoice ) return;
    const FactoryLandscapes &f = factoryLandscapes();
    const Landscape         &l = f.m_land[static_cast<size_t>( choice )];
    if ( !m_audit ) m_cloud.setLandscape( l.m_amps.data(), l.m_columns, l.m_rows, l.m_rowSeconds );
    m_landRms = f.m_rms[static_cast<size_t>( choice )];
    m_landLoop = static_cast<float>( l.m_rows ) * l.m_rowSeconds;
    m_landChoice = choice;
}

void Engine::updateLight()
{
    const float amount = cur( ParamIdE::BRAIN_LIGHT );
    if ( amount <= 0.0f )
    {
        m_lightOn = false;
        return;
    }
    if ( m_lightOn && --m_lightCountdown > 0 ) return;
    m_lightCountdown = 8;
    // The light over the spectrum's axis (20 Hz .. 20 kHz, log, as the partials read it), 128 points.
    constexpr int Points = 128;
    float         profile[Points];
    bool          have = false;
    const int     lifeMode =
        std::clamp( static_cast<int>( std::lround( cur( ParamIdE::LIFE_MODE ) ) ), 0, NumLifeModes - 1 );
    const float lifeDepth = cur( ParamIdE::LIFE_DEPTH );
    if ( lifeMode != 0 && lifeDepth > 0.0f )
    {
        if ( const float *cells = m_audit ? nullptr : m_cloud.lifePicture() )   // (the audit has no living field)
        {   // the living field: its columns, averaged along
            float column[LifeW];
            for ( int x = 0; x < LifeW; ++x )
            {
                float s = 0.0f;
                for ( int y = 0; y < LifeH; ++y ) s += cells[static_cast<size_t>( y ) * LifeW + x];
                column[x] = s / static_cast<float>( LifeH );
            }
            const float zoom = cur( ParamIdE::LIFE_ZOOM );
            for ( int i = 0; i < Points; ++i )
            {
                float x = ( static_cast<float>( i ) + 0.5f ) / Points * zoom * static_cast<float>( LifeW );
                x -= std::floor( x / static_cast<float>( LifeW ) ) * static_cast<float>( LifeW );
                profile[i] = 1.0f - lifeDepth + lifeDepth * column[std::min( static_cast<int>( x ), LifeW - 1 )];
            }
            have = true;
        }
    }
    const float motionDepth = cur( ParamIdE::MOTION_DEPTH );
    if ( !have && motionUsesLandscape( static_cast<MotionKindE>( std::lround( cur( ParamIdE::MOTION ) ) ) ) &&
         motionDepth > 0.0f && m_landChoice >= 0 )
    {
        // The landscape as a new note reads it: its first eight seconds at the motion's rate.
        auto readLand = [&]( const Landscape &l )
        {
            if ( l.m_columns < 2 || l.m_rows < 1 ) return;
            const int rows = std::clamp( static_cast<int>( std::lround( 8.0f * cur( ParamIdE::MOTION_RATE ) /
                                                                        std::max( l.m_rowSeconds, 0.001f ) ) ),
                                         1, l.m_rows );
            for ( int i = 0; i < Points; ++i )
            {
                const int c = std::min(
                    static_cast<int>( ( static_cast<float>( i ) + 0.5f ) / Points * static_cast<float>( l.m_columns ) ),
                    l.m_columns - 1 );
                float s = 0.0f;
                for ( int r = 0; r < rows; ++r ) s += l.m_amps[static_cast<size_t>( r ) * l.m_columns + c];
                profile[i] = 1.0f - motionDepth + motionDepth * s / static_cast<float>( rows );
            }
            have = true;
        };
        if ( m_landChoice == UserLandscape )
        {
            if ( m_userLandLock.try_lock() )
            {   // the editor handing one over: the light as it was
                readLand( m_userLand );
                m_userLandLock.unlock();
            }
            else if ( m_lightOn )
            {
                return;
            }
        }
        else
        {
            readLand( factoryLandscapes().m_land[static_cast<size_t>( m_landChoice )] );
        }
    }
    if ( !have )
    {
        m_lightOn = false;
        return;
    }
    // Per note: its harmonics' weight in the light (the voice's own spectrum), against the register's mean.
    float  score[128];
    double mean = 0.0;
    int    counted = 0;
    for ( int n = 0; n < 128; ++n )
    {
        const double f0 = frequencyOf( n );
        double       s = 0.0, w = 0.0;
        for ( int h = 0; h < std::max( m_brainSpec.m_count, 1 ) && h < BrainSpectrum::Max; ++h )
        {
            const double fh = f0 * ( m_brainSpec.m_count > 0 ? m_brainSpec.m_ratio[h] : static_cast<double>( h + 1 ) );
            if ( fh < LandLowHz || fh > 20000.0 ) continue;
            const double a = m_brainSpec.m_count > 0 ? m_brainSpec.m_amp[h] : 1.0 / ( h + 1 );
            const int    i =
                std::clamp( static_cast<int>( std::log2( fh / LandLowHz ) / 9.96578428 * Points ), 0, Points - 1 );
            s += a * profile[i];
            w += a;
        }
        score[n] = w > 0.0 ? static_cast<float>( s / w ) : 0.0f;
        if ( n >= m_bp.m_low && n <= m_bp.m_high )
        {
            mean += score[n];
            ++counted;
        }
    }
    mean = counted > 0 ? mean / counted : 0.5;
    // The factor: the light's share against the register's, cubed at full Follow Light -- twice the
    // light, eight times as likely.
    for ( int n = 0; n < 128; ++n )
        m_light[n] = std::clamp(
            static_cast<float>( std::pow( std::max( score[n], 0.01f ) / std::max( mean, 0.01 ), 3.0 * amount ) ), 0.02f,
            50.0f );
    m_lightOn = true;
}

double Engine::frequencyOf( int note ) const
{
    // Purity blends 12-TET (0) with the scale (1) in the log domain, as in Noctuary.
    const double ref = m_blk.m_refPitch;
    const double pure = scaleFrequency( m_scale, note, 60 + m_rootPc, ref, m_snapKeys );
    // Towards the semitone the degree stands at, not the key pressed (22.12.2026, as in Noctuary): a key that is no
    // degree of the scale snaps to one, and drawn back towards itself it stood (1 - Purity) semitones beside it.
    const double key = pure > 0.0 ? std::round( 12.0 * std::log2( pure / ref ) ) : note - 69.0;
    const double et = ref * std::pow( 2.0, key / 12.0 );
    const double p = std::clamp( static_cast<double>( m_blk.m_purity ), 0.0, 1.0 );
    return std::exp( std::log( et ) + ( std::log( pure ) - std::log( et ) ) * p );
}

double Engine::heldHz( int note, int source, bool released ) const
{
    if ( m_pinsLive )
        for ( const Voice &v : m_voices )
            if ( v.m_note == note && v.m_pinHz > 0.0 && ( source < 0 || v.m_source == source ) &&
                 ( released || !v.m_released ) )
                return v.m_pinHz;
    return frequencyOf( note );
}

void Engine::pinSounding()
{
    const double t = m_audit ? m_auditTime
                             : static_cast<double>( m_renderPos.load( std::memory_order_relaxed ) ) / m_cfg.m_sampleRate;
    for ( Voice &v : m_voices )
        if ( v.m_note >= 0 && v.m_source != 0 && !( v.m_pinHz > 0.0 ) )
        {
            v.m_pinHz = frequencyOf( v.m_note );
            m_pinsLive = true;
            if ( M_PinTrace ) M_PinTrace( t, v.m_note, v.m_source, v.m_pinHz );
        }
}

float Engine::brainDistance()
{
    // Noctuary's spatial model: the conductor's notes are bimodal, 40 % close, 60 % deep.
    const float u = m_rng.uniform();
    return m_rng.uniform() < 0.4f ? m_blk.m_depth * 0.15f * u : m_blk.m_depth * ( 0.55f + 0.45f * u );
}

void Engine::beginOn( int i, int note, float velocity, float distance, int source, int onset, int channel )
{
    Voice &v = m_voices[static_cast<size_t>( i )];
    m_lastVelocity = velocity;
    v.m_note = note;
    v.m_source = source;
    v.m_cast = m_castNow;   // the cast (plan M1): the sound startNote() chose
    m_castNow = 0;
    v.m_floorRole = m_floorRoleNow;   // a floor voice's role (27.11.2026), 0 for any other note
    m_floorRoleNow = 0;
    v.m_floorKeep = -1.0f;
    v.m_pinHz = 0.0;   // a new note is tuned as the tuning stands (setHoldPitch)
    v.m_channel = source == 0 ? channel : -1;
    v.m_bend =
        v.m_channel >= 0 ? m_chanBend[static_cast<size_t>( v.m_channel )].load( std::memory_order_relaxed ) : 0.0f;
    v.m_press =
        v.m_channel >= 0 ? m_chanPress[static_cast<size_t>( v.m_channel )].load( std::memory_order_relaxed ) : 0.0f;
    v.m_slide =
        v.m_channel >= 0 ? m_chanSlide[static_cast<size_t>( v.m_channel )].load( std::memory_order_relaxed ) : 0.5f;
    v.m_velocity = velocity;
    v.m_place = std::clamp( distance, 0.0f, 1.0f );
    v.m_distance = v.m_place;
    v.m_prevDistance = v.m_place;
    v.m_breath.init( m_side );
    v.m_cutoffDrift.init( m_side );
    v.m_env.kill();
    // Premonition (Phase 27): a conductor's note is heard coming -- its swell first, its envelope after.
    v.m_pre = source != 0 && m_blk.m_premonition > 0.0f ? std::max( m_blk.m_premonitionTime, 0.5f ) : 0.0f;
    v.m_preTotal = v.m_pre;
    v.m_suck = 0.0f;
    if ( v.m_pre <= 0.0f ) v.m_env.noteOn();
    v.m_seed = static_cast<std::uint32_t>( m_rng.next() ) | 1u;
    v.m_restart = true;
    v.m_onset = onset;
    v.m_released = false;
    v.m_tailBlocks = 1;
    v.m_tailArmed = false;
    v.m_tuneCents = 0.0f;
    v.m_lastGain = 0.0f;
    m_randomNote = m_noteRng.bipolar();
    v.m_age = 0.0;
    v.m_stealing = false;
    v.m_stealBlocks = 0;
    // Phase 26: the harmonics' lives begin at rest; the subharmonics' clouds are kept for the note if it
    // starts while they are wanted (the partials are shared out once, so they never jump).
    v.m_share = { 1.0f, 0.0f, 0.0f, 0.0f };
    v.m_blowWander.init( m_blowRng );
    v.m_pileLive = false;
    v.m_pileDepth = 0.0f;
    v.m_glow.fill( 0.0f );
    v.m_glowTarget.fill( 0.0f );
    v.m_subOn = ( v.m_cast > 0 ? m_guests[static_cast<size_t>( v.m_cast - 1 )].m_blk : m_blk ).m_subharmonics > 0.0f;
    // Plan M4 and M6: a conductor's note takes the piece's form and its own small differences when it begins, and keeps
    // them. Form: where the piece stands low softer, farther (by up to Form x 0.2) and, by a light of its own, darker; at
    // its height a little louder, on the average at the preset's level (ClusterBrain::formBright(), formFar(), formGainDb()). Vary: brightness +-15 %, width +-25 %, attack x0.75 .. x1.5, the plane +-0.08, all times Vary,
    // and a slow swell of up to 2 dB x Vary (where the preset breathes, its breath's depth and rate varied instead).
    v.m_formBright = v.m_formGain = v.m_varyBright = v.m_varyWidth = v.m_varyAttack = v.m_breathDepth = v.m_breathRate = 1.0f;
    v.m_swellDb = 0.0f;
    if ( source == 1 || source == 2 )
    {
        const float form = std::clamp( cur( ParamIdE::PIECE_FORM ), 0.0f, 1.0f );
        v.m_formBright = m_brain.formBright( form );
        v.m_formGain = dbToGain( m_brain.formGainDb( form ) );
        v.m_place = std::clamp( v.m_place + m_brain.formFar( form ), 0.0f, 1.0f );
        const float vary = std::clamp( cur( ParamIdE::NOTE_VARY ), 0.0f, 1.0f );
        if ( vary > 0.0f )
        {
            auto bi = [this]() { return 2.0f * m_castRng.uniform() - 1.0f; };
            v.m_varyBright = 1.0f + 0.15f * vary * bi();
            v.m_varyWidth = 1.0f + 0.25f * vary * bi();
            v.m_varyAttack = std::exp2( vary * ( -0.4150375f + m_castRng.uniform() ) );   // log2 0.75 .. log2 1.5
            v.m_place = std::clamp( v.m_place + 0.08f * vary * bi(), 0.0f, 1.0f );
            const float depth = bi(), rate = bi(), period = 20.0f + 40.0f * m_castRng.uniform();
            if ( m_blk.m_breath > 0.0f )
            {
                v.m_breathDepth = 1.0f + 0.5f * vary * depth;
                v.m_breathRate = 1.0f + 0.5f * vary * rate;
            }
            else
            {
                v.m_swellDb = 2.0f * vary * ( 0.5f + 0.5f * std::fabs( depth ) );
                v.m_swellHz = 1.0f / period;
                v.m_swellPhase = Pi * ( rate + 1.0f );
            }
        }
        v.m_distance = v.m_place;
        v.m_prevDistance = v.m_place;
    }
    v.m_sub.fill( 0.0f );
    if ( !m_audit ) m_cloud.voice( i ).m_releaseAt = -1.0f;
}

// ---- the cast (plan M1 .. M3, 27.11.2026)

void Engine::setCastGuests( const float *const *values, int count, const int *presets )
{
    {
        const std::lock_guard<std::mutex> lock( m_castLock );
        int                               n = 0;
        for ( int k = 0; k < std::clamp( count, 0, CastGuests ); ++k )
            if ( values != nullptr && values[k] != nullptr )
            {
                m_castPendingPreset[n] = presets != nullptr ? presets[k] : -1;   // the Cast page's names
                std::copy( values[k], values[k] + NumParams, m_castPending[n++] );
            }
        m_castPendingCount = n;
    }
    m_castVersion.fetch_add( 1, std::memory_order_release );
}

void Engine::setCastPresets( const std::vector<int> &presets )
{
    const int          n = std::min( static_cast<int>( presets.size() ), CastGuests );
    std::vector<float> values( static_cast<size_t>( CastGuests * NumParams ) );
    const float       *ptr[CastGuests] = {};
    for ( int k = 0; k < n; ++k )
    {
        float *v = values.data() + static_cast<size_t>( k ) * NumParams;
        presetValues( presets[static_cast<size_t>( k )], v, nullptr );
        ptr[k] = v;
    }
    setCastGuests( ptr, n, presets.data() );   // taken by the renderer at its next block (stepCast)
}

bool Engine::castFits( const float *home, const float *guest )
{
    // What the engine holds once for every voice: the seasons' rotation, Talbot's system, the landscape Aurora reads
    // (home's choice of it).
    const auto at = [guest]( ParamIdE id ) { return guest[static_cast<size_t>( id )]; };
    if ( at( ParamIdE::SEASONS ) > 0.0f || at( ParamIdE::TALBOT ) > 0.0f ) return false;
    if ( !motionUsesLandscape( static_cast<MotionKindE>( std::lround( at( ParamIdE::MOTION ) ) ) ) ) return true;
    return home != nullptr && std::lround( home[static_cast<size_t>( ParamIdE::LANDSCAPE )] ) ==
                                  std::lround( at( ParamIdE::LANDSCAPE ) );
}

int Engine::castPool( int home, const std::vector<int> &steps, int step, bool cyclic, int *out )
{
    if ( home < 0 || home >= numPresets() ) return 0;
    int   n = 0;
    float values[NumParams], homeValues[NumParams];
    presetValues( home, homeValues, nullptr );
    auto  take = [&]( int p )
    {
        if ( p < 0 || p >= numPresets() || p == home || n >= CastGuests ) return false;
        for ( int k = 0; k < n; ++k )
            if ( out[k] == p ) return false;
        presetValues( p, values, nullptr );
        if ( !castFits( homeValues, values ) ) return false;
        out[n++] = p;
        return true;
    };
    if ( !steps.empty() )
    {   // a journey: its other steps, the nearest first
        const int count = static_cast<int>( steps.size() );
        for ( const int d : { 1, -1, 2, -2, 3 } )
        {
            int at = step + d;
            if ( cyclic ) at = ( ( at % count ) + count ) % count;
            if ( at >= 0 && at < count ) take( steps[static_cast<size_t>( at )] );
        }
        return n;
    }
    // The map: the presets by their distance from home's place; the 3rd, 8th and 16th that may be guests.
    float hx = 0.0f, hy = 0.0f;
    presetMapPosition( home, hx, hy );
    std::vector<std::pair<float, int>> byDistance;
    byDistance.reserve( static_cast<size_t>( numPresets() ) );
    for ( int p = 0; p < numPresets(); ++p )
        if ( p != home )
        {
            float x = 0.0f, y = 0.0f;
            presetMapPosition( p, x, y );
            byDistance.emplace_back( ( x - hx ) * ( x - hx ) + ( y - hy ) * ( y - hy ), p );
        }
    std::sort( byDistance.begin(), byDistance.end() );
    int rank = 0;
    for ( const auto &entry : byDistance )
    {
        const int p = entry.second;
        presetValues( p, values, nullptr );
        if ( !castFits( homeValues, values ) ) continue;
        ++rank;
        if ( rank == 3 || rank == 8 || rank == 16 ) out[n++] = p;
        if ( n >= CastGuests ) break;
    }
    return n;
}

void Engine::castTimbre( Block &b, const Block &g )
{
    b.m_partials = g.m_partials;
    b.m_tilt = g.m_tilt;
    b.m_width = g.m_width;
    b.m_widthSlope = g.m_widthSlope;
    b.m_drift = g.m_drift;
    b.m_driftRate = g.m_driftRate;
    b.m_shimmer = g.m_shimmer;
    b.m_shimmerRate = g.m_shimmerRate;
    b.m_streams = g.m_streams;
    b.m_streamDepth = g.m_streamDepth;
    b.m_streamRate = g.m_streamRate;
    b.m_fusion = g.m_fusion;
    b.m_stereo = g.m_stereo;
    b.m_motion = g.m_motion;
    b.m_motionRate = g.m_motionRate;
    b.m_motionDepth = g.m_motionDepth;
    b.m_brightness = g.m_brightness;
    b.m_oddEven = g.m_oddEven;
    b.m_inharmonicB = g.m_inharmonicB;
    b.m_stretch = g.m_stretch;
    b.m_shift = g.m_shift;
    b.m_air = g.m_air;
    b.m_airCenter = g.m_airCenter;
    b.m_airWidth = g.m_airWidth;
    b.m_airJitter = g.m_airJitter;
    b.m_filterModel = g.m_filterModel;
    b.m_cutoff = g.m_cutoff;
    b.m_resonance = g.m_resonance;
    b.m_filterEnv = g.m_filterEnv;
    b.m_keyTrack = g.m_keyTrack;
    b.m_filterDrift = g.m_filterDrift;
    b.m_presence = g.m_presence;
    b.m_overblow = g.m_overblow;
    b.m_overblowTime = g.m_overblowTime;
    b.m_avalanche = g.m_avalanche;
    b.m_avalancheRate = g.m_avalancheRate;
    b.m_avalancheGlow = g.m_avalancheGlow;
    b.m_subharmonics = g.m_subharmonics;
    b.m_subTime = g.m_subTime;
    b.m_horizon = g.m_horizon;
    b.m_horizonRatio = g.m_horizonRatio;
    b.m_grain = g.m_grain;
    b.m_grainLength = g.m_grainLength;
    b.m_grainDuty = g.m_grainDuty;
    b.m_lines = g.m_lines;
    b.m_zeeman = g.m_zeeman;
    b.m_lineHeat = g.m_lineHeat;
}

void Engine::stepCast()
{
    const int version = m_castVersion.load( std::memory_order_acquire );
    if ( version != m_castSeen && m_castLock.try_lock() )
    {   // A new set. A place keeps the guest it holds (or waits for) when the set brings it again, wherever in the
        // set (its order is not the places' order): a preset chosen again, a neighbour on the map, a journey's next
        // step and a state loaded hand over pools that share guests, and a waiting place sends every new note home
        // until the old guest's long releases have rung out. Every other place waits for its old guest's voices to
        // go (an empty place takes its guest at once).
        bool       kept[CastGuests] = {}, taken[CastGuests] = {};
        const auto holds = [this]( int k ) -> const float *
        {   // the guest place k holds, or the one it waits for (nullptr: none)
            const CastGuest &g = m_guests[static_cast<size_t>( k )];
            return ( g.m_waiting ? g.m_waitSet : g.m_set ) ? g.m_raw : nullptr;
        };
        for ( int pass = 0; pass < 2; ++pass )   // the same place first, then any other
            for ( int k = 0; k < CastGuests; ++k )
            {
                const float *have = holds( k );
                for ( int j = 0; j < m_castPendingCount && have != nullptr && !kept[k]; ++j )
                    if ( !taken[j] && ( pass > 0 || j == k ) &&
                         std::equal( have, have + NumParams, m_castPending[j] ) )
                        kept[k] = taken[j] = true;
            }
        int next = 0;   // the set's other guests into the places left, in the set's order
        for ( int k = 0; k < CastGuests; ++k )
        {
            if ( kept[k] ) continue;
            while ( next < m_castPendingCount && taken[next] ) ++next;
            CastGuest &g = m_guests[static_cast<size_t>( k )];
            g.m_waitSet = next < m_castPendingCount;
            g.m_waitPreset = g.m_waitSet ? m_castPendingPreset[next] : -1;
            if ( g.m_waitSet ) std::copy( m_castPending[next], m_castPending[next] + NumParams, g.m_raw );
            g.m_waiting = g.m_set || g.m_waitSet;
            ++next;
        }
        m_castLock.unlock();
        m_castSeen = version;
    }
    m_castGain = dbToGain( std::clamp( cur( ParamIdE::CAST_LEVEL ), -12.0f, 6.0f ) );
    for ( int k = 0; k < CastGuests; ++k )
    {
        CastGuest &g = m_guests[static_cast<size_t>( k )];
        if ( !g.m_waiting ) continue;
        bool busy = false;
        for ( const Voice &v : m_voices )
            busy = busy || ( v.m_note >= 0 && v.m_cast == k + 1 ) || ( v.m_stealing && v.m_nextCast == k + 1 );
        if ( busy ) continue;   // a guest's place is never given away under a sounding voice
        g.m_waiting = false;
        g.m_set = g.m_waitSet;
        g.m_preset = g.m_set ? g.m_waitPreset : -1;
        if ( g.m_set )
        {
            // Its level (plan M1): a voice is normalised to its RMS, but the ear hears a darker or thinner timbre as
            // quieter, and the bank's gains know it -- each preset was levelled as it is played. A quarter of the two
            // gains' difference (the rest of it is the effects, the density and the space, which stay home's), at most
            // 6 dB either way: guest alone inside home within 2 LU of home alone in the four presets of hoerprobe2711
            // (Heavy Drone -5.2 -> -0.2, Lunar Hall -3.6 -> -1.3, Vowel Choir -1.3 -> -1.9, Dark Nebula -0.9 -> +0.3
            // as worked out from the uncorrected renders).
            // (the level itself is set below, every block: a guest that is kept through a change of home has to
            // follow the new home's gain)
            const float *raw = g.m_raw;
            fillBlock( g.m_blk,
                       [raw]( ParamIdE id )
                       {
                           const ParamDesc &d = paramTable()[static_cast<size_t>( id )];
                           const float      x = raw[static_cast<size_t>( id )];
                           return d.m_kind == ParamKindE::INT ? std::round( x ) : x;
                       } );
        }
    }
    // Every seated guest's level against home as home stands now (gliding with it through a preset's change): a
    // guest kept from the set before had kept the gain it was seated with, against a home that is gone.
    for ( CastGuest &g : m_guests )
        if ( g.m_set )
            g.m_level = dbToGain( std::clamp(
                0.25f * ( g.m_raw[static_cast<size_t>( ParamIdE::MASTER_GAIN )] - cur( ParamIdE::MASTER_GAIN ) ), -6.0f,
                6.0f ) );
}

bool Engine::castReady( int k ) const
{
    if ( k <= 0 ) return true;
    if ( k > CastGuests ) return false;
    const CastGuest &g = m_guests[static_cast<size_t>( k - 1 )];
    return g.m_set && !g.m_waiting;
}

void Engine::publishCastPicture()
{
    // The Cast page's picture (27.11.2026): relaxed atomics, a picture may tear between two notes and never matters.
    const int grade = m_brain.pieceGrade();
    m_picHead.store( ( m_castA & 15 ) | ( ( m_castB & 15 ) << 4 ) | ( ( std::clamp( grade, -1, 14 ) + 1 ) << 8 ) |
                         ( cur( ParamIdE::CAST_ON ) >= 0.5f ? 1 << 12 : 0 ),
                     std::memory_order_relaxed );
    m_picPiece.store( m_brain.pieceCount(), std::memory_order_relaxed );
    m_picPhase.store( static_cast<float>( m_brain.piecePhase() ), std::memory_order_relaxed );
    m_picArc.store( m_brain.pieceArc(), std::memory_order_relaxed );
    int n = 0;
    for ( const Voice &v : m_voices )
    {
        if ( n >= CastPicture::MaxNotes ) break;
        if ( v.m_note < 0 || v.m_stealing || ( v.m_source != 1 && v.m_source != 2 ) || v.m_lastGain < 0.01f ) continue;
        const auto gain = static_cast<std::uint32_t>( std::clamp( v.m_lastGain, 0.0f, 1.0f ) * 255.0f );
        m_picNotes[static_cast<size_t>( n++ )].store(
            static_cast<std::uint32_t>( v.m_note & 127 ) | ( static_cast<std::uint32_t>( v.m_cast & 3 ) << 7 ) |
                ( static_cast<std::uint32_t>( v.m_source & 3 ) << 9 ) | ( gain << 11 ),
            std::memory_order_relaxed );
    }
    m_picCount.store( n, std::memory_order_relaxed );
    for ( int k = 0; k < CastGuests; ++k )
    {
        const CastGuest &g = m_guests[static_cast<size_t>( k )];
        m_picSeat[static_cast<size_t>( k )].store( ( g.m_set ? std::max( g.m_preset, -1 ) + 1 : 0 ) |
                                                       ( g.m_waiting ? 1 << 20 : 0 ),
                                                   std::memory_order_relaxed );
    }
}

CastPicture Engine::castPicture() const
{
    CastPicture p;
    const int   head = m_picHead.load( std::memory_order_relaxed );
    p.m_a = head & 15;
    p.m_b = ( head >> 4 ) & 15;
    p.m_grade = ( ( head >> 8 ) & 15 ) - 1;
    p.m_on = ( head >> 12 ) & 1;
    p.m_piece = m_picPiece.load( std::memory_order_relaxed );
    p.m_phase = m_picPhase.load( std::memory_order_relaxed );
    p.m_arc = m_picArc.load( std::memory_order_relaxed );
    for ( int k = 0; k < CastGuests; ++k )
    {
        const int seat = m_picSeat[static_cast<size_t>( k )].load( std::memory_order_relaxed );
        p.m_preset[k + 1] = ( seat & 0xFFFFF ) - 1;
        p.m_waiting[k + 1] = ( seat >> 20 ) & 1;
    }
    p.m_count = std::clamp( m_picCount.load( std::memory_order_relaxed ), 0, CastPicture::MaxNotes );
    for ( int i = 0; i < p.m_count; ++i )
    {
        const std::uint32_t v = m_picNotes[static_cast<size_t>( i )].load( std::memory_order_relaxed );
        p.m_note[i] = static_cast<int>( v & 127u );
        p.m_sound[i] = static_cast<int>( ( v >> 7 ) & 3u );
        p.m_source[i] = static_cast<int>( ( v >> 9 ) & 3u );
        p.m_gain[i] = static_cast<float>( ( v >> 11 ) & 255u ) / 255.0f;
    }
    return p;
}

int Engine::castFor( int note, int source )
{
    if ( source != 1 && source != 2 ) return 0;   // the player's notes and the foundation stay home's
    if ( m_castForce >= 0 ) return castReady( m_castForce ) ? m_castForce : 0;
    if ( cur( ParamIdE::CAST_ON ) < 0.5f ) return 0;
    int ready[CastGuests], n = 0;
    for ( int k = 1; k <= CastGuests; ++k )
        if ( castReady( k ) ) ready[n++] = k;
    if ( n == 0 ) return 0;   // no guests: no draw, the instrument as before
    // Plan M2: per piece two sounds. The opening (or Cast Pieces off): home and the first guest; every new piece B
    // becomes a guest other than the old B and A, and A stays one time in two or changes sides -- in the piece's
    // middle (27.11.2026), so the two never change together.
    const int  piece = m_brain.pieceCount();
    const int  section = m_brain.sectionCount();   // M34
    const bool pieces = cur( ParamIdE::CAST_PIECES ) >= 0.5f;
    if ( !pieces || m_castPiece < 0 )
    {
        m_castA = 0;
        m_castB = ready[0];
        m_castPiece = piece;
        m_castSection = section;
        m_castAWaits = false;
    }
    else if ( piece == m_castPiece && m_castAWaits && m_brain.piecePhase() >= static_cast<double>( m_castAAt ) )
    {   // A changes sides in the piece's middle, not where it begins (27.11.2026): the two sounds never end together.
        // Home -> a guest other than B, a guest -> home.
        m_castAWaits = false;
        if ( m_castA == 0 )
        {
            int pick[CastGuests], m = 0;
            for ( int k = 0; k < n; ++k )
                if ( ready[k] != m_castB ) pick[m++] = ready[k];
            if ( m > 0 ) m_castA = pick[std::min( m - 1, static_cast<int>( m_castRng.uniform() * m ) )];
        }
        else
            m_castA = 0;
    }
    else if ( piece == m_castPiece && section != m_castSection )
    {   // a new section of the piece (M34, 30.11.2026): B another guest, A as it is -- the piece's sound turns within
        // it, as an album's pieces bring in another instrument
        m_castSection = section;
        int pick[CastGuests], m = 0;
        for ( int k = 0; k < n; ++k )
            if ( ready[k] != m_castB && ready[k] != m_castA ) pick[m++] = ready[k];
        if ( m > 0 ) m_castB = pick[std::min( m - 1, static_cast<int>( m_castRng.uniform() * m ) )];
    }
    else if ( piece != m_castPiece )
    {
        m_castPiece = piece;
        m_castSection = section;
        const int oldB = m_castB;
        int       pick[CastGuests], m = 0;
        // A: one time in two it changes sides, somewhere between 30 and 70 % of the piece (above)
        m_castAWaits = m_castRng.uniform() >= 0.5f;
        m_castAAt = 0.3f + 0.4f * m_castRng.uniform();
        for ( int k = 0; k < n; ++k )
            if ( ready[k] != oldB && ready[k] != m_castA ) pick[m++] = ready[k];
        if ( m == 0 )   // the pool is too small: any guest but A, else home
            for ( int k = 0; k < n; ++k )
                if ( ready[k] != m_castA ) pick[m++] = ready[k];
        m_castB = m > 0 ? pick[std::min( m - 1, static_cast<int>( m_castRng.uniform() * m ) )] : 0;
    }
    // Plan M3: one time in Registers by register (A under the middle of the conductors' range, B over it, a coin
    // within two semitones of it), else by conductor (a coin per note when the second one rests).
    int sound;
    if ( m_castRng.uniform() < std::clamp( cur( ParamIdE::CAST_SPLIT ), 0.0f, 1.0f ) )
    {
        int lo = std::min( m_bp.m_low, m_bp.m_high ), hi = std::max( m_bp.m_low, m_bp.m_high );
        if ( m_blk.m_brain2 )
        {
            lo = std::min( lo, m_bp2.m_low );
            hi = std::max( hi, m_bp2.m_high );
        }
        const double split = 0.5 * ( lo + hi );
        if ( std::fabs( note - split ) <= 2.0 )
            sound = m_castRng.uniform() < 0.5f ? m_castA : m_castB;
        else
            sound = note < split ? m_castA : m_castB;
    }
    else if ( m_blk.m_brain2 )
        sound = source == 1 ? m_castA : m_castB;
    else
        sound = m_castRng.uniform() < 0.5f ? m_castA : m_castB;
    return castReady( sound ) ? sound : 0;
}

void Engine::startNote( int note, float velocity, float distance, int source, int onset, int channel )
{
    if ( M_NoteTrace )
        M_NoteTrace( static_cast<double>( m_renderPos.load( std::memory_order_relaxed ) + onset ) / m_cfg.m_sampleRate, note,
                     source, true, frequencyOf( note ) );
    if ( m_audit )
        m_auditSink( AuditNote{ m_auditTime, source, true, note, velocity, frequencyOf( note ) } );
    tickNote( source, true, note, onset );
    const int cast = castFor( note, source );   // the cast (plan M2, M3): which sound the note takes
    if ( M_CastTrace && ( source == 1 || source == 2 ) )
        M_CastTrace( static_cast<double>( m_renderPos.load( std::memory_order_relaxed ) + onset ) / m_cfg.m_sampleRate,
                     note, source, cast );
    m_castNow = cast;
    const int count = static_cast<int>( m_voices.size() );
    for ( int i = 0; i < count; ++i )
        if ( m_voices[static_cast<size_t>( i )].m_note < 0 && !m_voices[static_cast<size_t>( i )].m_stealing )
        {
            beginOn( i, note, velocity, distance, source, onset, channel );
            return;
        }
    // Every voice sounds: take the quietest released one, else the oldest. It fades to silence
    // over one block (a restart from full level would click) and the new note begins after it.
    int   best = -1;
    float bestLevel = 2.0f;
    for ( int i = 0; i < count; ++i )
    {
        const Voice &v = m_voices[static_cast<size_t>( i )];
        if ( !v.m_stealing && v.m_released && v.m_env.level() < bestLevel )
        {
            bestLevel = v.m_env.level();
            best = i;
        }
    }
    if ( best < 0 )
    {   // the oldest -- not the foundation, which is the oldest by design
        double oldest = -1.0;
        for ( int i = 0; i < count; ++i )
        {
            const Voice &v = m_voices[static_cast<size_t>( i )];
            if ( !v.m_stealing && v.m_source != FoundationSource && v.m_age > oldest )
            {
                oldest = v.m_age;
                best = i;
            }
        }
    }
    if ( best < 0 )
    {
        double oldest = -1.0;
        for ( int i = 0; i < count; ++i )
        {
            const Voice &v = m_voices[static_cast<size_t>( i )];
            if ( !v.m_stealing && v.m_age > oldest )
            {
                oldest = v.m_age;
                best = i;
            }
        }
    }
    if ( best < 0 )
    {
        m_floorRoleNow = 0;
        return;
    }
    Voice &v = m_voices[static_cast<size_t>( best )];
    v.m_stealing = true;
    v.m_stealBlocks = 1;
    v.m_next = { 0, note, velocity, 0, channel };
    v.m_nextSource = source;
    v.m_nextDistance = distance;
    v.m_nextCast = cast;
    m_castNow = 0;
    v.m_nextFloorRole = m_floorRoleNow;
    m_floorRoleNow = 0;
}

void Engine::purge()
{
    // The voices: gone, whoever played them, and what waited for a stolen one; the card's voices follow in the voice
    // loop (a free voice is inactive). The foundation's notes are forgotten, so that it begins again when it wakes.
    for ( Voice &v : m_voices )
    {
        v.m_env.kill();
        v.m_note = -1;
        v.m_released = false;
        v.m_stealing = false;
        v.m_stealBlocks = 0;
        v.m_tailBlocks = 0;
        v.m_next.m_type = -1;
        v.m_pre = 0.0f;
        v.m_lastGain = 0.0f;
    }
    for ( Ghost &g : m_ghosts )
    {
        g.m_on = false;
        g.m_hasNext = false;
        g.m_fade = 1.0f;
    }
    m_nearLayer.reset( static_cast<std::uint64_t>( m_cfg.m_seed ) );   // the near voices, and its next event far off
    m_foundationNote = m_floorSubNote = m_floorFifthNote = m_floorOctaveNote = -1;
    m_spreadFifth = m_spreadOctave = 0.0f;
    m_spreadFifthHold = m_spreadOctaveHold = false;
    m_fifthOver = m_octaveOver = 0.0f;
    m_fifthClear = 0.0;
    m_floorWaitFrom = -1.0;
    // Notes not yet due belong to what was silenced -- unless one was played after the panic and wakes the instrument.
    if ( !m_resumeLater ) m_pending.clear();
    // The conductors: no note of theirs sounds any more; their roots and their dice stay (reset() would begin the
    // piece again), so switched off (while the panic holds) they only forget what they held.
    {
        auto        none = []( const BrainEvent & ) {};
        auto        freqOf = [this]( int note ) { return frequencyOf( note ); };
        BrainParams off = m_bp, off2 = m_bp2;
        off.m_on = off2.m_on = false;
        m_brain.update( 0.0, off, -1, freqOf, none );
        m_brain2.update( 0.0, off2, -1, freqOf, none );
    }
    // What works on the sum: the echoes, the loop, the rooms, the far hall and what steps aside for it.
    m_delay.clear();
    m_delay2.clear();
    m_loop.clear();
    m_early.clear();
    m_nearRev.clear();
    m_far.clear();
    m_diffuser.reset();
    m_unmask.reset();
    m_farLp[0].reset();
    m_farLp[1].reset();
    std::fill( m_sofarRing.begin(), m_sofarRing.end(), 0.0f );
    // The card: what rings on by itself, and the subsystems that are asked through their own flags.
    m_cloud.hush();
    m_cloud.spectralEcho().m_clear = 1;
    m_cloud.melt().m_clear = 1;
    m_cloud.room().m_clear = 1;
    m_cloud.harp().m_clear = 1;
    m_cloud.halo().m_clear = ( 1 << HaloCarriers ) - 1;
}

// ---- how the conductors' notes stand to each other

double Engine::centsApart( int a, int b ) const
{
    const double c = std::fmod( std::fabs( 1200.0 * std::log2( frequencyOf( a ) / frequencyOf( b ) ) ), 1200.0 );
    return std::min( c, 1200.0 - c );
}

bool Engine::rubs( int a, int b ) const
{
    const double c = centsApart( a, b );
    return ( c > 25.0 && c < 150.0 ) || c > 550.0;
}

int Engine::conductorRubbingItself() const
{
    int       one[ClusterBrain::Slots];
    float     vels[ClusterBrain::Slots];
    const int n = m_brain.soundingNotes( one, vels );
    int       count = 0;
    for ( int i = 0; i < n; ++i )
        for ( int k = i + 1; k < n; ++k )
        {
            const double d = std::fabs( 1200.0 * std::log2( frequencyOf( one[i] ) / frequencyOf( one[k] ) ) );
            if ( ( d > 25.0 && d < 150.0 ) || ( d > 1225.0 && d < 1350.0 ) ) ++count;
        }
    return count;
}

int Engine::conductorsRubbing() const
{
    if ( !m_blk.m_brain2 ) return 0;
    int       one[ClusterBrain::Slots], two[ClusterBrain::Slots];
    float     vels[ClusterBrain::Slots];
    const int n1 = m_brain.soundingNotes( one, vels ), n2 = m_brain2.soundingNotes( two, vels );
    int       count = 0;
    for ( int i = 0; i < n1; ++i )
        for ( int k = 0; k < n2; ++k )
            if ( rubs( one[i], two[k] ) &&
                 std::fabs( 1200.0 * std::log2( frequencyOf( one[i] ) / frequencyOf( two[k] ) ) ) < 2400.0 )
                ++count;
    return count;
}

void Engine::tickNote( int source, bool on, int note, int onset )
{
    if ( source != 1 && source != 2 ) return;
    // Packed: the key (7 bits), on (1), the source (3), the time in ms (32 bits, 49 days).
    const double       seconds = static_cast<double>( m_renderPos.load( std::memory_order_relaxed ) + onset ) /
                           m_cfg.m_sampleRate;
    const std::uint64_t ms = static_cast<std::uint64_t>( std::max( 0.0, seconds * 1000.0 + 0.5 ) ) & 0xFFFFFFFFull;
    const std::uint64_t v = static_cast<std::uint64_t>( note & 127 ) | ( on ? 128ull : 0ull ) |
                            ( static_cast<std::uint64_t>( source & 7 ) << 8 ) | ( ms << 32 );
    const int n = m_tickCount.load( std::memory_order_relaxed );
    m_tick[static_cast<size_t>( n & ( TickerSize - 1 ) )].store( v, std::memory_order_relaxed );
    m_tickCount.store( n + 1, std::memory_order_release );
}

int Engine::recentNotes( TickerNote *out, int most ) const
{
    const int n = m_tickCount.load( std::memory_order_acquire );
    int       k = 0;
    for ( ; k < most && k < n && k < TickerSize; ++k )
    {
        const std::uint64_t v =
            m_tick[static_cast<size_t>( ( n - 1 - k ) & ( TickerSize - 1 ) )].load( std::memory_order_relaxed );
        TickerNote         &t = out[k];
        t.m_note = static_cast<int>( v & 127 );
        t.m_on = ( v & 128 ) != 0;
        t.m_source = static_cast<int>( ( v >> 8 ) & 7 );
        t.m_seconds = static_cast<double>( v >> 32 ) * 0.001;
    }
    return k;
}

void Engine::stopNote( int note, int source, int channel )
{
    for ( size_t i = 0; i < m_voices.size(); ++i )
    {
        Voice     &v = m_voices[i];
        const bool ours = channel < 0 || v.m_channel < 0 || v.m_channel == channel;
        if ( v.m_stealing && v.m_next.m_type == 0 && v.m_next.m_note == note && v.m_nextSource == source &&
             ( channel < 0 || v.m_next.m_channel == channel ) && ( m_stopRole < 0 || v.m_nextFloorRole == m_stopRole ) )
        {
            v.m_next.m_type = -1;
            return;
        }
        if ( v.m_note == note && v.m_source == source && ours && !v.m_released && !v.m_stealing &&
             ( m_stopRole < 0 || v.m_floorRole == m_stopRole ) )
        {
            v.m_released = true;
            if ( M_NoteTrace )
                M_NoteTrace( static_cast<double>( m_renderPos.load( std::memory_order_relaxed ) ) / m_cfg.m_sampleRate, note,
                             source, false, v.m_pinHz > 0.0 ? v.m_pinHz : frequencyOf( note ) );
            if ( m_audit )
                m_auditSink( AuditNote{ m_auditTime, source, false, note, 0.0f,
                                        v.m_pinHz > 0.0 ? v.m_pinHz : frequencyOf( note ) } );
            tickNote( source, false, note, 0 );
            if ( v.m_pre > 0.0f )
            {   // let go before it sounded: its swell is drawn away
                v.m_pre = 0.0f;
                v.m_suck = 1.0f;
            }
            v.m_env.noteOff();
            if ( m_audit ) return;   // (the audit has no card: no motion's tail, no ghost)
            CloudVoice &cv = m_cloud.voice( static_cast<int>( i ) );
            cv.m_releaseAt = cv.m_time;   // the motion's release tails start here
            if ( cur( ParamIdE::MEMORY_LEVEL ) > 0.0f && !m_ghosts.empty() ) captureGhost( static_cast<int>( i ) );
            return;
        }
    }
}

void Engine::lifeSnapshot( std::vector<float> &cells )
{
    const std::lock_guard<std::mutex> lock( m_snapLock );
    cells = m_snapLife;
}

void Engine::setMacroLesson( int macro, const MacroLesson &lesson )
{
    if ( macro < 0 || macro >= 4 ) return;
    const std::lock_guard<std::mutex> lock( m_lessonLock );
    m_lessonsPending[static_cast<size_t>( macro )] = lesson;
    m_lessonPendingSet[static_cast<size_t>( macro )] = true;
}

void Engine::rippleSnapshot( std::vector<float> &cells )
{
    const std::lock_guard<std::mutex> lock( m_snapLock );
    cells = m_snapRipple;
}

bool Engine::partialSnapshot( std::vector<float> &dots, int &perVoice )
{
    const std::lock_guard<std::mutex> lock( m_snapLock );
    if ( m_snapSeq == m_snapSeen || m_snap.empty() ) return false;
    m_snapSeen = m_snapSeq;
    dots = m_snap;
    perVoice = m_snapPer;
    return true;
}

bool Engine::hallMemory( std::vector<float> &out, double &age )
{
    const std::lock_guard<std::mutex> lock( m_snapLock );
    out.resize( static_cast<size_t>( HallBins ) );
    if ( m_hallPendingSet )
    {
        std::copy( m_hallPending.begin(), m_hallPending.end(), out.begin() );
        age = m_hallPendingAge;
    }
    else if ( m_snapHallValid )
    {
        std::copy( m_snapHall.begin(), m_snapHall.end(), out.begin() );
        age = m_snapHallAge;
    }
    else
    {
        std::fill( out.begin(), out.end(), 1.0f );
        age = 0.0;
    }
    return age > 0.0;
}

void Engine::setHallMemory( const std::vector<float> &in, double age )
{
    const std::lock_guard<std::mutex> lock( m_snapLock );
    const bool                        whole = in.size() == static_cast<size_t>( HallBins );
    for ( int b = 0; b < HallBins; ++b )
    {
        const float m = whole ? in[static_cast<size_t>( b )] : 1.0f;
        m_hallPending[static_cast<size_t>( b )] = std::isfinite( m ) ? std::clamp( m, 0.0f, 1024.0f ) : 1.0f;
    }
    m_hallPendingAge = whole ? std::max( 0.0, age ) : 0.0;
    m_hallPendingSet = true;
}

void Engine::stepRipple( float dt )
{
    Ripple &R = m_cloud.ripple();
    R.m_depth = cur( ParamIdE::RIPPLE_DEPTH );
    // Breathers (Phase 26): the string as a sine-Gordon chain, u_tt = (c^2 u_x)_x - g u_t - m^2 sin u, its
    // mass up to 1 Hz. A strike shaped like a breather (a bell about as wide as c / m) stays where it fell
    // and pulses there below the mass's frequency -- it cannot run away as a wave, there is no wave that
    // slow -- instead of parting into two halves; the string is read as the angle it is (2 sin(u/2)), so
    // a kink that turned it a whole round leaves nothing behind.
    const float breathers = std::clamp( cur( ParamIdE::RIPPLE_BREATHERS ), 0.0f, 1.0f );
    const float bell = std::min( 1.0f, 2.0f * breathers );
    R.m_periodic = bell;
    const int strikes = m_rippleStrikeCount;
    m_rippleStrikeCount = 0;
    const int sounding = m_rippleVoices;
    m_rippleVoices = 0;
    if ( R.m_depth <= 0.0f )
    {   // at rest: the string is let go, so it starts quiet when it is turned up
        std::fill( std::begin( m_rippleNow ), std::end( m_rippleNow ), 0.0f );
        std::fill( std::begin( m_ripplePrev ), std::end( m_ripplePrev ), 0.0f );
        std::fill( std::begin( R.m_u ), std::end( R.m_u ), 0.0f );
        R.m_makeup = 1.0f;
        return;
    }
    constexpr float CellsPerOctave = static_cast<float>( RippleCells - 1 ) / 9.96578428f;
    // Strikes: every note that started this block, at its first eight harmonics, the stronger the
    // lower the harmonic -- a pebble into the spectrum where the note lands. The shape is a Ricker
    // wavelet (a "Mexican hat", zero in sum) about a quarter octave wide, so a passing wave makes a
    // partial louder and then softer rather than louder on the whole; and it goes into both the now
    // and the step before, a displacement at rest, which parts into two halves running up and down
    // (a struck velocity would leave a standing plateau behind in one dimension: measured, 3 dB
    // louder where the notes are and no motion).
    // The damped wave, u_tt = (c^2 u_x)_x - g u_t, by leapfrog; the ends reflect.
    const float c = std::max( cur( ParamIdE::RIPPLE_SPEED ), 0.01f ) * CellsPerOctave;   // cells a second
    const float g = 2.0f / std::max( cur( ParamIdE::RIPPLE_DECAY ), 0.1f );
    const int   steps = std::max( 1, static_cast<int>( std::ceil( c * dt / 0.9f ) ) );
    const float h = dt / static_cast<float>( steps ), r2 = ( c * h ) * ( c * h ), damp = g * h * 0.5f;
    const float mass2 = breathers * 39.478418f;   // (2 pi 1 Hz)^2 at full
    for ( int s = 0; s < strikes; ++s )
    {
        for ( int k = 1; k <= 8; ++k )
        {
            const float pos = std::log2( std::max( m_rippleStrikes[s] * k, 20.0f ) / 20.0f ) * CellsPerOctave;
            // With breathers the first four harmonics are struck as bells, each drifting a little up or
            // down (a moving breather: the step before is the bell a step behind).
            const float drift = bell > 0.0f && k <= 4 ? c * ( 0.05f + 0.1f * m_breatherRng.uniform() ) *
                                                            ( m_breatherRng.uniform() < 0.5f ? -1.0f : 1.0f )
                                                      : 0.0f;
            for ( int cc = std::max( 0, static_cast<int>( pos ) - 24 );
                  cc <= std::min( RippleCells - 1, static_cast<int>( pos ) + 24 ); ++cc )
            {
                const float d = ( static_cast<float>( cc ) - pos ) / 5.0f;
                // 6/h: a passing half-wave of the fundamental's strike takes the loudness from near silence
                // to twice (tanh saturates); at 2/h it moved a harmonic by a dB or two, too tame to hear.
                const float hat = ( 6.0f / static_cast<float>( k ) ) * ( 1.0f - d * d ) * std::exp( -0.5f * d * d );
                const float db = ( static_cast<float>( cc ) - pos + drift * h ) / 5.0f;
                const float bellNow = k <= 4 ? 4.0f * std::exp( -0.5f * d * d ) : 0.0f;
                const float bellPrev = k <= 4 ? 4.0f * std::exp( -0.5f * db * db ) : 0.0f;
                m_rippleNow[cc] += ( 1.0f - bell ) * hat + bell * bellNow;
                m_ripplePrev[cc] += ( 1.0f - bell ) * hat + bell * bellPrev;
            }
        }
    }
    // Bend: the wave slower where the spectrum is loud -- the sounding voices' first sixteen harmonics,
    // their amplitudes against the spectrum's mean, each over a sixth of an octave (as wide as a strike:
    // a narrower slow zone lets the wave leak out at once) -- up to a ninth of its speed, so a wave
    // lingers at the notes, gathers there and is partly thrown back, as light in a lens -- a fifth of its
    // speed where a lone note's fundamental is, up to a seventeenth. (A slower cell is as stable.)
    float r2c[RippleCells];
    std::fill( std::begin( r2c ), std::end( r2c ), r2 );
    const float bend = cur( ParamIdE::RIPPLE_BEND );
    if ( bend > 0.0f && sounding > 0 )
    {
        float power[RippleCells] = {};
        float shape[16];
        for ( int k = 1; k <= 16; ++k )
            shape[k - 1] = harmonicShape( k, m_blk.m_tilt, m_blk.m_oddEven, m_blk.m_brightness );
        double total = 0.0;
        for ( int v = 0; v < sounding; ++v )
            for ( int k = 1; k <= 16; ++k )
            {
                const float fk = m_rippleHz[v] * partialRatio( k, m_blk.m_inharmonicB, m_blk.m_stretch, m_blk.m_horizon,
                                                               m_blk.m_horizonRatio ) +
                                 m_blk.m_shift;
                if ( fk < 20.0f || fk > 20000.0f ) continue;
                const float w = m_rippleAmp[v] * shape[k - 1];
                const float pos = std::log2( fk / 20.0f ) * CellsPerOctave;
                for ( int cc = std::max( 0, static_cast<int>( pos ) - 12 );
                      cc <= std::min( RippleCells - 1, static_cast<int>( pos ) + 13 ); ++cc )
                {
                    const float d = ( static_cast<float>( cc ) - pos ) / 4.0f;
                    power[cc] += w * std::exp( -0.5f * d * d );
                }
                total += w;
            }
        if ( total > 1.0e-20 )
        {
            const float mean = static_cast<float>( total * 10.0265 / RippleCells );   // a bump's sum, 4 sqrt(2 pi)
            for ( int i = 0; i < RippleCells; ++i )
            {
                const float dense = std::clamp( std::log2( 1.0f + power[i] / mean ) - 1.0f, 0.0f, 4.0f );
                const float ci = 1.0f / ( 1.0f + 4.0f * bend * dense );
                r2c[i] = r2 * ci * ci;
            }
        }
    }
    // In the conservative form, u_tt = (c^2 u_x)_x: a wave entering a slow zone piles up there, as a
    // wave on a shelving beach, and leaves it no louder than it came (in c^2 u_xx it would leave louder).
    float next[RippleCells];
    for ( int s = 0; s < steps; ++s )
    {
        for ( int i = 0; i < RippleCells; ++i )
        {
            const int   il = i > 0 ? i - 1 : 1, ir = i < RippleCells - 1 ? i + 1 : RippleCells - 2;
            const float kl = 0.5f * ( r2c[i] + r2c[il] ), kr = 0.5f * ( r2c[i] + r2c[ir] );
            const float flow = kr * ( m_rippleNow[ir] - m_rippleNow[i] ) - kl * ( m_rippleNow[i] - m_rippleNow[il] );
            const float pull = mass2 > 0.0f ? h * h * mass2 * std::sin( m_rippleNow[i] ) : 0.0f;
            next[i] = ( 2.0f * m_rippleNow[i] - ( 1.0f - damp ) * m_ripplePrev[i] + flow - pull ) / ( 1.0f + damp );
        }
        std::copy( std::begin( m_rippleNow ), std::end( m_rippleNow ), std::begin( m_ripplePrev ) );
        std::copy( std::begin( next ), std::end( next ), std::begin( m_rippleNow ) );
    }
    double mean2 = 0.0;
    for ( int i = 0; i < RippleCells; ++i )
    {
        if ( !std::isfinite( m_rippleNow[i] ) ) m_rippleNow[i] = 0.0f;
        R.m_u[i] = m_rippleNow[i];
        const float  u = m_rippleNow[i] + R.m_periodic * ( 2.0f * std::sin( 0.5f * m_rippleNow[i] ) - m_rippleNow[i] );
        const double t = std::tanh( static_cast<double>( u ) );
        mean2 += t * t;
    }
    R.m_makeup = static_cast<float>(
        1.0 / std::sqrt( 1.0 + static_cast<double>( R.m_depth ) * R.m_depth * mean2 / RippleCells ) );
}

void Engine::stepSeasons( float dt )
{
    const float want = std::clamp( m_blk.m_seasons, 0.0f, 1.0f );
    m_seasonDepth += ( want - m_seasonDepth ) * ( 1.0f - std::exp( -dt / 0.5f ) );
    if ( want <= 0.0f && m_seasonDepth < 1.0e-4f )
    {   // at rest: the families keep their shares, the cycle goes on from there when it is turned up
        m_seasonDepth = 0.0f;
        return;
    }
    // A family wins 1 against each of the next two and loses 2 against each of the two before; the
    // mutation, a hundredth, keeps every family alive (none falls below a few thousandths), so a round
    // takes 12.9 of the dynamics' time units (measured, Python): it is scaled to Year.
    constexpr float Win = 1.0f, Loss = 2.0f, Mutation = 0.01f, Round = 12.9f;
    const float     rate = Round / std::max( m_blk.m_seasonTime, 1.0f );
    float          *x = m_seasonShare.data();
    float           f[SeasonFamilies];
    float           mean = 0.0f;
    for ( int i = 0; i < SeasonFamilies; ++i )
    {
        f[i] =
            Win * ( x[( i + 1 ) % SeasonFamilies] + x[( i + 2 ) % SeasonFamilies] ) -
            Loss * ( x[( i + SeasonFamilies - 1 ) % SeasonFamilies] + x[( i + SeasonFamilies - 2 ) % SeasonFamilies] );
        mean += x[i] * f[i];
    }
    float sum = 0.0f;
    for ( int i = 0; i < SeasonFamilies; ++i )
    {
        x[i] = std::max( 0.0f, x[i] + dt * rate * ( x[i] * ( f[i] - mean ) + Mutation * ( 0.2f - x[i] ) ) );
        sum += x[i];
    }
    for ( int i = 0; i < SeasonFamilies; ++i ) x[i] = sum > 0.0f ? x[i] / sum : 0.2f;
}

void Engine::stepHarmonics( Voice &v, CloudVoice &cv, float dt, float gain, float breath )
{
    int life = 0;

    // Overblow: the registers (the note's 1st, 2nd, 3rd, 4th harmonic as its fundamental) as shares, in
    // replicator dynamics -- each prefers a breath (0, 0.45, 0.72, 0.95), the one sounding holds by its
    // share (so a register jumps up later than it falls back: hysteresis), a little mutation lets a
    // register return. The breath: the knob, by the note's velocity and MPE's Breath, with a slow
    // unrest of its own, so a note near a threshold flickers between two registers.
    if ( m_blk.m_overblow > 0.0f || v.m_share[0] < 0.999f )
    {
        constexpr float Best[4] = { 0.0f, 0.45f, 0.72f, 0.95f };
        constexpr float Width = 0.5f, Hold = 0.12f;
        const bool      on = m_blk.m_overblow > 0.0f;
        const float     P = on ? m_blk.m_overblow * ( 0.55f + 0.45f * v.m_velocity + 0.5f * breath ) +
                                     0.04f * m_blk.m_overblow * v.m_blowWander.update( dt, 0.15f, m_blowRng )
                               : 0.0f;
        const float     eps = on ? 0.0005f : 0.0f;
        const float     tau = std::max( 0.1f * m_blk.m_overblowTime, 0.01f );
        const int       sub = std::max( 1, static_cast<int>( std::ceil( dt / ( 0.2f * tau ) ) ) );
        const float     h = dt / static_cast<float>( sub );
        float          *s = v.m_share.data();
        for ( int step = 0; step < sub; ++step )
        {
            float F[4], mean = 0.0f;
            for ( int k = 0; k < 4; ++k )
            {
                F[k] = -std::fabs( P - Best[k] ) / Width + Hold * s[k];
                mean += s[k] * F[k];
            }
            float sum = 0.0f;
            for ( int k = 0; k < 4; ++k )
            {
                s[k] = std::max( 0.0f, s[k] + h * ( s[k] * ( F[k] - mean ) + eps * ( 0.25f - s[k] ) ) / tau );
                sum += s[k];
            }
            for ( int k = 0; k < 4; ++k ) s[k] = sum > 0.0f ? s[k] / sum : ( k == 0 ? 1.0f : 0.0f );
        }
        if ( !on && s[0] >= 0.999f ) v.m_share = { 1.0f, 0.0f, 0.0f, 0.0f };
        for ( int k = 0; k < 4; ++k ) cv.m_register[k] = s[k];
        life |= 1;
    }

    // Seasons: the family whose turn it is louder, the others softer (stepSeasons).
    if ( m_seasonDepth > 0.0f )
    {
        for ( int i = 0; i < SeasonFamilies; ++i )
            cv.m_season[i] = 1.0f - m_seasonDepth +
                             m_seasonDepth * std::sqrt( static_cast<float>( SeasonFamilies ) * m_seasonShare[i] );
        life |= 2;
    }

    // Avalanche: the Oslo rice pile (Christensen et al. 1996) on harmonics 2 .. 49 -- the slope at each
    // harmonic, a threshold of 1 or 2 drawn anew after every toppling, a grain falling on harmonic 2 now
    // and then. A site over its threshold topples: it gives a grain to either neighbour (the first only
    // upwards, the last lets one go). One generation of topplings every 35 ms, so an avalanche runs up
    // and down the harmonics where it can be heard; every toppling lights its harmonic. Even in one
    // dimension this pile is critical: avalanches of every size, mostly small, rarely through the whole.
    constexpr float PileStep = 0.035f;
    const bool      piling = m_blk.m_avalanche > 0.0f;
    if ( piling && !v.m_pileLive )
    {   // laid out near its critical slope at once (a pile that had to grow first would take minutes)
        v.m_pileDice.seed( 0xA5A5A5A5ull ^ v.m_seed );
        for ( int i = 0; i < AvalancheSites; ++i )
        {
            const std::uint8_t th = v.m_pileDice.uniform() < 0.5f ? 1 : 2;
            v.m_threshold[static_cast<size_t>( i )] = th;
            v.m_slope[static_cast<size_t>( i )] =
                static_cast<std::uint8_t>( v.m_pileDice.uniform() < 0.73f ? th : th - 1 );
        }
        v.m_grainDue =
            -std::log( std::max( 1.0f - v.m_pileDice.uniform(), 1.0e-6f ) ) / std::max( m_blk.m_avalancheRate, 0.01f );
        v.m_pileClock = 0.0f;
        v.m_pileLive = true;
    }
    if ( v.m_pileLive )
    {
        v.m_pileDepth += ( m_blk.m_avalanche - v.m_pileDepth ) * ( 1.0f - std::exp( -dt / 0.1f ) );
        if ( piling )
        {
            // Grains fall while the note sounds, as much as it sounds.
            v.m_grainDue -= dt * std::min( 1.0f, 2.0f * gain );
            while ( v.m_grainDue <= 0.0f )
            {
                ++v.m_slope[0];
                v.m_grainDue += -std::log( std::max( 1.0f - v.m_pileDice.uniform(), 1.0e-6f ) ) /
                                std::max( m_blk.m_avalancheRate, 0.01f );
            }
            v.m_pileClock += dt;
            while ( v.m_pileClock >= PileStep )
            {
                v.m_pileClock -= PileStep;
                std::array<std::uint8_t, AvalancheSites> over{};
                int                                      count = 0;
                for ( int i = 0; i < AvalancheSites; ++i )
                    if ( v.m_slope[static_cast<size_t>( i )] > v.m_threshold[static_cast<size_t>( i )] )
                    {
                        over[static_cast<size_t>( i )] = 1;
                        ++count;
                    }
                if ( count == 0 ) break;
                for ( int i = 0; i < AvalancheSites; ++i )
                {
                    if ( !over[static_cast<size_t>( i )] ) continue;
                    const size_t at = static_cast<size_t>( i );
                    if ( i == AvalancheSites - 1 )
                    {   // the top lets the grain go
                        v.m_slope[at] = static_cast<std::uint8_t>( v.m_slope[at] - 1 );
                        ++v.m_slope[at - 1];
                    }
                    else
                    {
                        v.m_slope[at] = static_cast<std::uint8_t>( v.m_slope[at] - 2 );
                        ++v.m_slope[at + 1];
                        if ( i > 0 ) ++v.m_slope[at - 1];
                    }
                    v.m_threshold[at] = v.m_pileDice.uniform() < 0.5f ? 1 : 2;
                    v.m_glowTarget[at] = 1.0f;
                }
            }
        }
        // The glow: lit at once, fading over Glow; heard softened over 40 ms (no click).
        const float fade = std::exp( -dt / std::max( m_blk.m_avalancheGlow, 0.05f ) );
        const float soft = 1.0f - std::exp( -dt / 0.04f );
        float       most = 0.0f;
        for ( int i = 0; i < AvalancheSites; ++i )
        {
            const size_t at = static_cast<size_t>( i );
            v.m_glowTarget[at] *= fade;
            v.m_glow[at] += ( v.m_glowTarget[at] - v.m_glow[at] ) * soft;
            most = std::max( most, v.m_glow[at] );
            // up to three times the harmonic's amplitude (+9.5 dB) at full Avalanche
            cv.m_glow[i] = 2.0f * v.m_pileDepth * v.m_glow[at];
        }
        if ( !piling && ( most < 1.0e-4f || v.m_pileDepth < 1.0e-4f ) )
            v.m_pileLive = false;
        else
            life |= 4;
    }

    // Talbot (Phase 27): the first TalbotHarmonics amplitudes as a wave function, evolved in the eigen system
    // (talbotSystem) from the note's start, mixed with the timbre at rest by power (Depth).
    if ( m_blk.m_talbot > 0.0f )
    {
        talbotSystem();
        constexpr int M = TalbotHarmonics;
        float         s[M], c[M];
        for ( int h = 0; h < M; ++h ) s[h] = harmonicShape( h + 1, cv.m_tilt, cv.m_oddEven, cv.m_brightness );
        for ( int n = 0; n < M; ++n )
        {
            float acc = 0.0f;
            for ( int h = 0; h < M; ++h ) acc += m_talbotVec[static_cast<size_t>( n * M + h )] * s[h];
            c[n] = acc;
        }
        float        re[M] = {}, im[M] = {};
        const double age = m_blk.m_talbotMode < 0.5f ? talbotClock( v.m_age, std::max( m_blk.m_talbotTime, 1.0f ) )
                                                     : static_cast<double>( v.m_age );
        for ( int n = 0; n < M; ++n )
        {
            const double ph = std::fmod( m_talbotVal[static_cast<size_t>( n )] * age, TwoPiD );
            const float  cs = static_cast<float>( std::cos( ph ) ) * c[n],
                         sn = static_cast<float>( std::sin( ph ) ) * c[n];
            for ( int h = 0; h < M; ++h )
            {
                re[h] += cs * m_talbotVec[static_cast<size_t>( n * M + h )];
                im[h] -= sn * m_talbotVec[static_cast<size_t>( n * M + h )];
            }
        }
        const float d = std::clamp( m_blk.m_talbot, 0.0f, 1.0f );
        for ( int h = 0; h < M; ++h )
        {
            const float amp = std::sqrt( ( 1.0f - d ) * s[h] * s[h] + d * ( re[h] * re[h] + im[h] * im[h] ) );
            cv.m_talbot[h] = s[h] > 1.0e-12f ? std::min( amp / s[h], 1.0e4f ) : 1.0f;
        }
        life |= 8;
    }

    // The make-up: the voice's power over its first harmonics kept as it was without these lives (the
    // harmonics above are too soft to matter), so the registers, the seasons and the glints move the
    // power between harmonics and do not make the voice louder or softer.
    const float hz = std::max( cv.m_hz, 1.0f );
    const int   Hm = std::clamp( static_cast<int>( 0.9f * 20000.0f / hz ), 1, 256 );
    float       shape[8] = {};   // harmonics 1 .. 7 at rest, for the pumps below
    float       makeup = 1.0f;
    if ( life != 0 || v.m_subOn )
    {
        double before = 0.0, after = 0.0;
        for ( int k = 1; k <= Hm; ++k )
        {
            const float a = harmonicShape( k, cv.m_tilt, cv.m_oddEven, cv.m_brightness );
            float       f = 1.0f;
            if ( life & 1 ) f *= registerGain( k, cv.m_register );
            if ( ( life & 2 ) && k > 1 ) f *= cv.m_season[seasonFamily( k )];
            if ( ( life & 4 ) && k >= 2 && k < 2 + AvalancheSites ) f *= 1.0f + cv.m_glow[k - 2];
            if ( ( life & 8 ) && k <= TalbotHarmonics ) f *= cv.m_talbot[k - 1];
            before += static_cast<double>( a ) * a;
            after += static_cast<double>( a * f ) * ( a * f );
            if ( k <= 7 ) shape[k] = a * f;
        }
        makeup = after > 1.0e-30 ? static_cast<float>( std::sqrt( before / after ) ) : 1.0f;
        for ( int k = 1; k <= 7; ++k ) shape[k] *= makeup;
    }
    cv.m_harmonicLife = life;
    cv.m_lifeMakeup = makeup;

    // Subharmonics: parametric down-conversion, as in a Faraday experiment or a parametric amplifier.
    // Sub cloud m/2 (m = 1, 3, 5, 7) is pumped by harmonic m, sub m/4 by sub m/2: above a threshold the
    // pump makes it grow from a seed, the more the further above (slowly near it: it seems to come from
    // nothing), saturating; the power it gets the pump gives up. The pump's strength: the knob, the
    // note's strength and envelope, MPE's Breath. Below 20 .. 40 Hz a sub cloud is not pumped at all
    // (nothing would be heard of the power taken from the pump).
    cv.m_subClouds = v.m_subOn ? 1 : 0;
    if ( v.m_subOn )
    {
        constexpr float Threshold = 0.25f, Saturation = 1.5f, Seed = 1.0e-3f;
        const float     strength = 0.4f + 0.6f * v.m_velocity;
        const float     D = m_blk.m_subharmonics * 1.3f * strength * strength * gain * ( 1.0f + breath );
        const float     tau = std::max( m_blk.m_subTime, 0.05f );
        auto            grow = [&]( float a, float pump, float subHz )
        {
            const float heard = std::clamp( ( subHz - 20.0f ) / 20.0f, 0.0f, 1.0f );
            if ( pump <= 1.0e-9f ) return 0.0f;
            const float x = a / pump;
            const float r = ( D * heard * pump - Threshold ) - Saturation * x * x;
            return std::clamp( a + dt * a * r / tau, Seed * pump, 0.999f * pump );
        };
        float sub[SubClouds];
        for ( int j = 0; j < 4; ++j )
        {
            const int   m = 2 * j + 1;
            const float pump =
                shape[m] / std::max( harmonicShape( 1, cv.m_tilt, cv.m_oddEven, cv.m_brightness ), 1.0e-9f );
            v.m_sub[static_cast<size_t>( j )] = grow( v.m_sub[static_cast<size_t>( j )], pump, hz * subRatio( j ) );
            v.m_sub[static_cast<size_t>( j + 4 )] = grow( v.m_sub[static_cast<size_t>( j + 4 )],
                                                          v.m_sub[static_cast<size_t>( j )], hz * subRatio( j + 4 ) );
            const float a1 = v.m_sub[static_cast<size_t>( j )], a2 = v.m_sub[static_cast<size_t>( j + 4 )];
            sub[j] = std::sqrt( std::max( a1 * a1 - a2 * a2, 0.0f ) );   // what it kept of what it got
            sub[j + 4] = a2;
            cv.m_pumpKeep[j] =
                pump > 1.0e-9f ? std::sqrt( std::max( 1.0f - ( a1 * a1 ) / ( pump * pump ), 0.0f ) ) : 1.0f;
        }
        for ( int j = 0; j < SubClouds; ++j ) cv.m_sub[j] = sub[j];
    }
}

void Engine::talbotSystem()
{
    const float mode = m_blk.m_talbotMode, period = std::max( m_blk.m_talbotTime, 1.0f );
    if ( mode == m_talbotKey[0] && period == m_talbotKey[1] ) return;
    m_talbotKey[0] = mode;
    m_talbotKey[1] = period;
    constexpr int M = TalbotHarmonics;
    const double  w = TwoPiD / period;
    if ( mode < 0.5f )
    {   // Revival: the cosine basis, mode n at n^2 w -- every phase whole again after the period
        for ( int n = 0; n < M; ++n )
        {
            const double norm = std::sqrt( ( n == 0 ? 1.0 : 2.0 ) / M );
            for ( int h = 0; h < M; ++h )
                m_talbotVec[static_cast<size_t>( n * M + h )] =
                    static_cast<float>( norm * std::cos( PiD * n * ( h + 0.5 ) / M ) );
            m_talbotVal[static_cast<size_t>( n )] = w * n * n;
        }
        return;
    }
    // Bloch: hopping J between neighbouring harmonics, a tilt w from one to the next; J = w M / 8, so the swing
    // spans about half the chain -- upwards from the fundamental, the timbre at rest being the packet at rest. Its eigen system by Jacobi's rotations (cyclic, to round-off).
    double       a[M][M] = {}, v[M][M] = {};
    const double J = w * M / 8.0;
    for ( int h = 0; h < M; ++h )
    {
        a[h][h] = w * h;
        v[h][h] = 1.0;
        if ( h + 1 < M ) a[h][h + 1] = a[h + 1][h] = J;   // + J: a packet at rest climbs (its band's top)
    }
    for ( int sweep = 0; sweep < 50; ++sweep )
    {
        double off = 0.0;
        for ( int p = 0; p < M; ++p )
            for ( int q = p + 1; q < M; ++q ) off += a[p][q] * a[p][q];
        if ( off < 1.0e-24 ) break;
        for ( int p = 0; p < M; ++p )
            for ( int q = p + 1; q < M; ++q )
            {
                if ( std::fabs( a[p][q] ) < 1.0e-30 ) continue;
                const double theta = 0.5 * ( a[q][q] - a[p][p] ) / a[p][q];
                const double t =
                    ( theta >= 0.0 ? 1.0 : -1.0 ) / ( std::fabs( theta ) + std::sqrt( theta * theta + 1.0 ) );
                const double c = 1.0 / std::sqrt( t * t + 1.0 ), s = t * c;
                for ( int k = 0; k < M; ++k )
                {   // the columns p and q
                    const double akp = a[k][p], akq = a[k][q];
                    a[k][p] = c * akp - s * akq;
                    a[k][q] = s * akp + c * akq;
                }
                for ( int k = 0; k < M; ++k )
                {   // and the rows
                    const double apk = a[p][k], aqk = a[q][k];
                    a[p][k] = c * apk - s * aqk;
                    a[q][k] = s * apk + c * aqk;
                }
                for ( int k = 0; k < M; ++k )
                {
                    const double vkp = v[k][p], vkq = v[k][q];
                    v[k][p] = c * vkp - s * vkq;
                    v[k][q] = s * vkp + c * vkq;
                }
            }
    }
    // The ladder made exact: the eigenvalues in order, set w apart -- in the middle of the chain they are already, at
    // its ends nearly -- so the swing comes back whole after the period.
    int order[M];
    for ( int n = 0; n < M; ++n ) order[n] = n;
    std::sort( order, order + M, [&a]( int x, int y ) { return a[x][x] < a[y][y]; } );
    for ( int r = 0; r < M; ++r )
    {
        const int n = order[r];
        for ( int h = 0; h < M; ++h ) m_talbotVec[static_cast<size_t>( r * M + h )] = static_cast<float>( v[h][n] );
        m_talbotVal[static_cast<size_t>( r )] = w * r;
    }
}

void Engine::stepLayers( float dt )
{
    const int first = static_cast<int>( m_voices.size() + m_ghosts.size() );

    // The phantom layer: the pitches it carries -- a melody of its own, the notes gone lately, or the chord -- folded
    // into 220 .. 880 Hz, where a turn of phase between the ears is heard best.
    {
        CloudVoice &cv = m_cloud.voice( first );
        const float want = cur( ParamIdE::PHANTOM );
        m_phantomGain += ( want - m_phantomGain ) * ( 1.0f - std::exp( -dt / 0.3f ) );
        if ( want <= 0.0f && m_phantomGain < 1.0e-4f )
        {
            m_phantomGain = 0.0f;
            cv.m_active = 0;
        }
        else
        {
            struct Pitch
            {
                double hz;
                float  weight;
            };
            std::array<Pitch, 64> sounding{};   // fixed: nothing is allocated a block
            int                   soundingCount = 0;
            auto                  sound = [&]( double hz, float weight )
            {
                if ( soundingCount < static_cast<int>( sounding.size() ) )
                    sounding[static_cast<size_t>( soundingCount++ )] = { hz, weight };
            };
            const int line = std::clamp( static_cast<int>( std::lround( cur( ParamIdE::PHANTOM_LINE ) ) ), 0, 2 );
            for ( int k = 0; k < m_echoCount; ++k ) m_echoAge[static_cast<size_t>( k )] += dt;
            while ( m_echoCount > 0 && m_echoAge[static_cast<size_t>( m_echoCount - 1 )] > 30.0f ) --m_echoCount;
            if ( line == 0 )
            {   // Melody: a line of its own among the scale's pitches in 220 .. 880 Hz, a step of one or two every
                // four to eight seconds, each note fading in over a second and a half as the last fades out
                std::array<double, 128> scale{};
                int                     n = 0;
                for ( int k = 0; k < 128; ++k )
                {
                    const double f = frequencyOf( k );
                    if ( f >= 220.0 && f < 880.0 && ( n == 0 || f > scale[static_cast<size_t>( n - 1 )] * 1.01 ) )
                        scale[static_cast<size_t>( n++ )] = f;
                }
                m_melodyNext -= dt;
                if ( n > 0 && ( m_melodyNext <= 0.0f || m_melodyAt < 0 ) )
                {
                    int       at = m_melodyAt < 0 ? n / 2 : m_melodyAt;
                    const int step = 1 + static_cast<int>( m_phantomRng.uniform() * 2.0f );
                    at += m_phantomRng.uniform() < 0.5f ? -step : step;
                    if ( at < 0 || at >= n )
                        at = std::clamp( 2 * ( m_melodyAt < 0 ? n / 2 : m_melodyAt ) - at, 0, n - 1 );
                    m_melodyHz[1] = m_melodyHz[0];
                    m_melodyWeight[1] = m_melodyWeight[0];
                    m_melodyHz[0] = static_cast<float>( scale[static_cast<size_t>( at )] );
                    m_melodyWeight[0] = 0.0f;
                    m_melodyAt = at;
                    m_melodyNext = 4.0f + 4.0f * m_phantomRng.uniform();
                }
                const float fade = dt / 1.5f;
                m_melodyWeight[0] = std::min( 1.0f, m_melodyWeight[0] + fade );
                m_melodyWeight[1] = std::max( 0.0f, m_melodyWeight[1] - fade );
                for ( int k = 0; k < 2; ++k )
                    if ( m_melodyHz[k] > 0.0f && m_melodyWeight[k] > 0.0f ) sound( m_melodyHz[k], m_melodyWeight[k] );
            }
            else if ( line == 1 )
            {   // Echo: the notes that ended lately, fading over half a minute
                for ( int k = 0; k < m_echoCount; ++k )
                    sound( m_echoHz[static_cast<size_t>( k )], 1.0f - m_echoAge[static_cast<size_t>( k )] / 30.0f );
            }
            else
            {   // Chord: the notes sounding now
                for ( const Voice &v : m_voices )
                    if ( v.m_note >= 0 && !v.m_stealing && v.m_lastGain > 0.02f && v.m_pre <= 0.0f )
                        sound( v.m_hz, std::min( 1.0f, 1.5f * v.m_lastGain ) );
            }
            cv.m_phantomCount = 0;
            for ( int s = 0; s < soundingCount; ++s )
            {
                const Pitch &p = sounding[static_cast<size_t>( s )];
                if ( cv.m_phantomCount >= PhantomTargets ) break;
                double f = std::max( p.hz, 1.0 );
                while ( f < 220.0 ) f *= 2.0;
                while ( f >= 880.0 ) f *= 0.5;
                cv.m_phantomHz[cv.m_phantomCount] = static_cast<float>( f );
                cv.m_phantomWeight[cv.m_phantomCount] = p.weight;
                ++cv.m_phantomCount;
            }
            cv.m_phantomWidth = cur( ParamIdE::PHANTOM_WIDTH );
            cv.m_restart = cv.m_active ? 0 : 1;
            cv.m_active = 1;
            cv.m_kind = VoiceKindE::PHANTOM;
            cv.m_partials = 8192;
            cv.m_level = VoiceLevel * 0.6f;
            cv.m_gain = m_phantomGain;
            cv.m_distance = 0.0f;
            cv.m_stereo = 0.0f;
            cv.m_airAbsorb = 1.0f;
            cv.m_seed = 0x50484E54u;
            cv.m_onset = 0;
            cv.m_harmonicLife = 0;
            cv.m_subClouds = 0;
            cv.m_grain = 0.0f;
        }
    }

    // The dream: it keeps what was heard every three seconds if it is new, and wanders among its memories; its voice
    // fades in once there are two of them to wander between.
    {
        Dream      &D = m_cloud.dream();
        CloudVoice &cv = m_cloud.voice( first + 1 );
        const float want = cur( ParamIdE::DREAM );
        const int   memories = m_cloud.dreamMemories();
        const float target = memories >= 2 ? want : 0.0f;
        m_dreamGain += ( target - m_dreamGain ) * ( 1.0f - std::exp( -dt / 2.0f ) );
        D.m_on = want > 0.0f || m_dreamGain > 1.0e-4f ? 1 : 0;
        if ( D.m_on )
        {
            const float focus = cur( ParamIdE::DREAM_FOCUS ), drift = cur( ParamIdE::DREAM_DRIFT );
            D.m_focus = 4.0f + 96.0f * focus * focus;
            D.m_noise = 0.05f + 0.6f * drift;
            D.m_ease = ( 0.05f + 0.6f * drift * drift ) * dt;   // a step of 1/20 .. 2/3 a second towards the recall
            D.m_novelty = 0.985f;
            if ( ++m_dreamBlocks >= static_cast<int>( 3.0f / dt ) )
            {
                D.m_store = want > 0.0f ? 1 : 0;   // nothing new is kept while it fades out
                m_dreamBlocks = 0;
            }
        }
        if ( !D.m_on )
        {
            cv.m_active = 0;
        }
        else
        {
            cv.m_restart = cv.m_active ? 0 : 1;
            cv.m_active = 1;
            cv.m_kind = VoiceKindE::DREAM;
            cv.m_partials = 16384;
            cv.m_level = VoiceLevel * 0.8f;
            cv.m_gain = m_dreamGain;
            cv.m_distance = cur( ParamIdE::DREAM_DEPTH );
            cv.m_stereo = 1.0f;
            cv.m_drift = 8.0f;
            cv.m_driftRate = 0.05f;
            cv.m_shimmer = 0.3f;
            cv.m_shimmerRate = 0.1f;
            cv.m_airAbsorb = 1.0f;
            cv.m_seed = 0x44524D53u;
            cv.m_onset = 0;
            cv.m_harmonicLife = 0;
            cv.m_subClouds = 0;
            cv.m_grain = 0.0f;
        }
    }

    // The chime field: its level gliding, the wind's push by the knob (measured: a strike or none a second at 0.3,
    // a few at half, dozens at 0.7, more than a hundred at the top) and
    // its gust (a slow random of three seconds' memory), the chimes tuned to the scale's pitches in their kind's
    // register, moved by Chime Pitch.
    {
        ChimeField &C = m_cloud.chimes();
        const float want = cur( ParamIdE::CHIMES );
        m_chimeLevel += ( want - m_chimeLevel ) * ( 1.0f - std::exp( -dt / 0.3f ) );
        const bool on = want > 0.0f || m_chimeLevel > 1.0e-4f;
        C.m_on = on ? 1 : 0;
        if ( on && !m_chimesOn ) C.m_reset = 1;   // a field begins from calm air and still clappers
        m_chimesOn = on;
        if ( on )
        {
            C.m_kick = 16.0f;
            C.m_level = 0.25f * m_chimeLevel * VoiceLevel;
            C.m_decay = cur( ParamIdE::CHIME_DECAY );
            C.m_kind =
                std::clamp( static_cast<int>( std::lround( cur( ParamIdE::CHIME_KIND ) ) ), 0, NumChimeKinds - 1 );
            static constexpr float Low[NumChimeKinds] = { 400.0f, 600.0f, 220.0f, 300.0f };
            const float            lo = Low[C.m_kind] * std::exp2( cur( ParamIdE::CHIME_PITCH ) ), hi = 4.0f * lo;
            int                    count = 0;
            for ( int k = 0; k < 128 && count < ChimePitches; ++k )
            {
                const double f = frequencyOf( k );
                if ( f >= lo && f < hi ) C.m_pitch[count++] = static_cast<float>( f );
            }
            C.m_pitchCount = count;
        }
    }
}

const char *const MixLayerNames[NumMixLayers] = { "Cloud", "Floor", "Near", "World", "Space" };

void Engine::setLayerMix( unsigned muteMask, unsigned soloMask )
{
    constexpr unsigned all = ( 1u << NumMixLayers ) - 1u;
    m_mixMute.store( muteMask & all, std::memory_order_relaxed );
    m_mixSolo.store( soloMask & all, std::memory_order_relaxed );
}

void Engine::stepNature( float dt )
{
    auto glide = [dt]( float &v, float want, float tau )
    {
        v += ( want - v ) * ( 1.0f - std::exp( -dt / tau ) );
        if ( want <= 0.0f && v < 1.0e-4f ) v = 0.0f;
    };
    Weather    &W = m_cloud.weather();
    ChimeField &C = m_cloud.chimes();
    const float rain = cur( ParamIdE::RAIN ), leaves = cur( ParamIdE::LEAVES ), surf = cur( ParamIdE::SURF );
    glide( m_rainLevel, rain, 0.3f );
    glide( m_leavesLevel, leaves, 0.3f );
    glide( m_surfLevel, surf, 0.5f );
    W.m_rainOn = ( rain > 0.0f || m_rainLevel > 0.0f ) ? 1 : 0;
    W.m_leavesOn = ( leaves > 0.0f || m_leavesLevel > 0.0f ) ? 1 : 0;
    W.m_surfOn = ( surf > 0.0f || m_surfLevel > 0.0f ) ? 1 : 0;
    if ( W.m_rainOn && !m_rainWas ) W.m_rainFresh = 1;   // the showers begin even
    m_rainWas = W.m_rainOn != 0;
    const bool weather = W.m_rainOn || W.m_leavesOn || W.m_surfOn;
    W.m_wind = weather ? 1 : 0;   // the chimes' own need is added at launch

    // The wind, for the chimes or the weather: its gust a slow random of three seconds' memory, its push by the knob
    // (measured with the chimes: a strike or none a second at 0.3, a few at half, dozens at 0.7, more than a hundred
    // at the top). It begins from calm air when it begins to blow.
    const bool windOn =
        weather || C.m_on || cur( ParamIdE::HARP ) > 0.0f || m_harpLevel > 0.0f;   // and the harp (Phase 30)
    if ( windOn && !m_windWas ) W.m_windFresh = 1;
    m_windWas = windOn;
    const float wind = cur( ParamIdE::WIND );
    // The slow randoms are drawn tick by tick (25.12.2026): drawn once a block, the same night had other gusts and other
    // showers in the renderer than in the instrument.
    constexpr float tick = 1.0f / static_cast<float>( FieldTicksPerSecond );
    const int       ticks = m_natureTicks.advance( m_cfg.m_gpuBlock, m_cfg.m_sampleRate );
    if ( windOn )
    {
        for ( int t = 0; t < ticks; ++t )
            m_gust += -m_gust * tick / 3.0f + std::sqrt( 2.0f * tick / 3.0f ) * m_windRng.bipolar() * 1.7320508f;
        const float gust = std::max( 0.0f, 1.0f + cur( ParamIdE::GUSTS ) * m_gust );
        C.m_force = 2.0e-5f * std::pow( 2.0f * wind, 1.2f ) * gust;
    }

    // The rain: its showers' windward feed (four slow randoms of ten seconds' memory, near to far: a shower about half as
    // wide as the field; with six seconds the left and the right differed by a decibel), what it falls on,
    // the pitches tuned drops sing (bubbles 1 .. 8 kHz, a roof's ring 300 Hz .. 2.4 kHz).
    if ( W.m_rainOn )
    {
        for ( int t = 0; t < ticks; ++t )
            for ( float &s : m_shower )
                s += -s * tick / 10.0f + std::sqrt( 2.0f * tick / 10.0f ) * m_showerRng.bipolar() * 1.7320508f;
        for ( int k = 0; k < 4; ++k ) W.m_shower[k] = std::clamp( 0.8f * m_shower[k], -1.0f, 1.0f );
        W.m_rainLevel = 4.0f * m_rainLevel * VoiceLevel;
        W.m_rainRate = rain > 0.0f ? cur( ParamIdE::RAIN_RATE ) : 0.0f;   // fading out: no new drops
        W.m_surface =
            std::clamp( static_cast<int>( std::lround( cur( ParamIdE::RAIN_SURFACE ) ) ), 0, NumRainSurfaces - 1 );
        W.m_showers = cur( ParamIdE::RAIN_SHOWERS );
        W.m_tune = cur( ParamIdE::RAIN_TUNE );
        W.m_advect = 0.15f;
        const float lo = W.m_surface == 3 ? 300.0f : 1000.0f, hi = W.m_surface == 3 ? 2400.0f : 8000.0f;
        int         count = 0;
        for ( int k = 0; k < 128 && count < RainPitches; ++k )
        {
            const double f = frequencyOf( k );
            if ( f >= lo && f < hi ) W.m_pitch[count++] = static_cast<float>( f );
        }
        W.m_pitchCount = count;
    }
    // The leaves: they rustle fully at about the wind's mean speed at the top of the knob (measured: 0.026, 0.050,
    // 0.069 lattice units at 0.2, 0.5, 0.8), their gusting part counted twice.
    if ( W.m_leavesOn )
    {
        W.m_leavesLevel = 2.5f * m_leavesLevel * VoiceLevel;
        W.m_foliage = std::clamp( static_cast<int>( std::lround( cur( ParamIdE::FOLIAGE ) ) ), 0, NumFoliages - 1 );
        W.m_windRef = 0.08f;
    }
    // The sea: its height by the wind (a calm swell at none), its trains a block on.
    if ( W.m_surfOn )
    {
        W.m_surfLevel = 3.0f * m_surfLevel * VoiceLevel;
        W.m_surfHeight = 0.7f + 1.3f * wind * wind;
        W.m_surfPeriod = cur( ParamIdE::SURF_SWELL );
        W.m_shore = std::clamp( static_cast<int>( std::lround( cur( ParamIdE::SHORE ) ) ), 0, NumShores - 1 );
        W.m_surfDistance = cur( ParamIdE::SURF_DISTANCE );
        m_swell.step( W.m_surfPeriod, m_cfg.m_gpuBlock / m_cfg.m_sampleRate, !m_surfWas );
        m_swell.write( W );
    }
    m_surfWas = W.m_surfOn != 0;

    // The bloom: a plate of the knob's side (bronze, 1.5 mm: a mode every 3.24 / area Hz, the plate 1.37 times as
    // long as wide), its ring at 200 Hz, its drive and glide.
    {
        Bloom      &B = m_cloud.bloom();
        const float want = cur( ParamIdE::BLOOM );
        glide( m_bloomLevel, want, 0.3f );
        B.m_on = ( want > 0.0f || m_bloomLevel > 0.0f ) ? 1 : 0;
        const float side = cur( ParamIdE::BLOOM_SIZE );
        B.m_level = m_bloomLevel;
        B.m_spacing = 3.24f / ( 1.37f * side * side );
        B.m_decay = cur( ParamIdE::BLOOM_DECAY );
        B.m_drive = cur( ParamIdE::BLOOM_DRIVE );
        B.m_glide = cur( ParamIdE::BLOOM_GLIDE );
        B.m_width = 1.0f;
    }

    // The swarmalators: scattered afresh when they begin.
    {
        SwarmSpace &S = m_cloud.swarm();
        const float want = cur( ParamIdE::SWARMAL );
        glide( m_swarmDepth, want, 0.5f );
        S.m_on = ( want > 0.0f || m_swarmDepth > 0.0f ) ? 1 : 0;
        if ( S.m_on && !m_swarmWas ) S.m_reset = 1;
        m_swarmWas = S.m_on != 0;
        S.m_depth = m_swarmDepth;
        S.m_j = cur( ParamIdE::SWARMAL_GATHER );
        S.m_k = cur( ParamIdE::SWARMAL_SYNC );
        S.m_rate = cur( ParamIdE::SWARMAL_RATE );
        S.m_speed = cur( ParamIdE::SWARMAL_SPEED );
        S.m_spread = cur( ParamIdE::SWARMAL_SPREAD );
    }
}

void Engine::setLocation( double latitude, double longitude )
{
    m_latitude.store( std::clamp( latitude, -90.0, 90.0 ), std::memory_order_relaxed );
    m_longitude.store( std::clamp( longitude, -180.0, 180.0 ), std::memory_order_relaxed );
}

void Engine::location( double &latitude, double &longitude ) const
{
    latitude = m_latitude.load( std::memory_order_relaxed );
    longitude = m_longitude.load( std::memory_order_relaxed );
}

void Engine::setHeadsetPose( const HeadsetPose &p )
{
    const std::lock_guard<std::mutex> lock( m_poseLock );
    m_posePending = p;
}

bool Engine::dreamJournal( std::vector<std::uint8_t> &out )
{
    const std::lock_guard<std::mutex> lock( m_snapLock );
    out = m_journalPendingSet ? m_journalPending : m_journal;
    return out.size() > 12;
}

void Engine::setDreamJournal( const std::vector<std::uint8_t> &in )
{
    if ( in.size() < 12 || std::memcmp( in.data(), "DRJ1", 4 ) != 0 ) return;
    const std::lock_guard<std::mutex> lock( m_snapLock );
    m_journalPending = in;
    m_journalPendingSet = true;
}

void Engine::stepJournal( float dt )
{
    // A journal set (a state restored): onto the card before this block, its memories the dream's.
    {
        std::unique_lock<std::mutex> lock( m_snapLock, std::try_to_lock );
        if ( lock.owns_lock() && m_journalPendingSet )
        {
            const std::vector<std::uint8_t> &j = m_journalPending;
            std::uint32_t                    count = 0, bands = 0;
            std::memcpy( &count, j.data() + 4, 4 );
            std::memcpy( &bands, j.data() + 8, 4 );
            const size_t per = 4 + static_cast<size_t>( bands );
            if ( bands == static_cast<std::uint32_t>( DreamBands ) && count <= DreamJournalMost &&
                 j.size() >= 12 + per * count )
            {
                m_journalScratch.assign( static_cast<size_t>( count ) * DreamBands, 0.0f );
                for ( std::uint32_t m = 0; m < count; ++m )
                {
                    const std::uint8_t *at = j.data() + 12 + per * m;
                    float               scale = 0.0f;
                    std::memcpy( &scale, at, 4 );
                    if ( !std::isfinite( scale ) ) scale = 0.0f;
                    for ( int b = 0; b < DreamBands; ++b )
                        m_journalScratch[static_cast<size_t>( m ) * DreamBands + b] =
                            scale * static_cast<float>( at[4 + b] ) * ( 1.0f / 255.0f );
                }
                m_cloud.dreamWrite( m_journalScratch.data(), static_cast<int>( count ) );
                m_journal = j;
            }
            m_journalPendingSet = false;
            m_journalPending.clear();
        }
    }
    // While the dream dreams, every half minute: its newest memories brought down, a byte a band (each memory's own
    // scale), for the state to keep.
    m_journalClock -= dt;
    if ( m_journalClock > 0.0f ) return;
    m_journalClock = 30.0f;
    if ( m_dreamGain <= 0.0f || cur( ParamIdE::DREAM_JOURNAL ) < 0.5f ) return;
    const int count = m_cloud.dreamRead( m_journalScratch, DreamJournalMost );
    if ( count <= 0 ) return;
    std::vector<std::uint8_t> j( 12 + static_cast<size_t>( count ) * ( 4 + DreamBands ) );
    const std::uint32_t head[2] = { static_cast<std::uint32_t>( count ), static_cast<std::uint32_t>( DreamBands ) };
    std::memcpy( j.data(), "DRJ1", 4 );
    std::memcpy( j.data() + 4, head, 8 );
    for ( int m = 0; m < count; ++m )
    {
        const float *v = m_journalScratch.data() + static_cast<size_t>( m ) * DreamBands;
        float        scale = 0.0f;
        for ( int b = 0; b < DreamBands; ++b ) scale = std::max( scale, v[b] );
        std::uint8_t *at = j.data() + 12 + static_cast<size_t>( m ) * ( 4 + DreamBands );
        std::memcpy( at, &scale, 4 );
        for ( int b = 0; b < DreamBands; ++b )
            at[4 + b] = static_cast<std::uint8_t>(
                scale > 0.0f ? std::lround( std::clamp( v[b] / scale, 0.0f, 1.0f ) * 255.0f ) : 0 );
    }
    const std::lock_guard<std::mutex> lock( m_snapLock );
    m_journal.swap( j );
}

void Engine::stepHeadset( float dt )
{
    (void)dt;
    {
        std::unique_lock<std::mutex> lock( m_poseLock, std::try_to_lock );
        if ( lock.owns_lock() ) m_pose = m_posePending;
    }
    const HeadsetPose &P = m_pose;
    const float        hands = P.m_valid ? std::clamp( cur( ParamIdE::VR_HANDS ), 0.0f, 1.0f ) : 0.0f;
    // The head's turn: the binaural cloud and the thunder held where they are in the room as the head turns.
    m_headYaw = P.m_valid && cur( ParamIdE::HEAD_TRACKING ) >= 0.5f ? P.m_yaw : 0.0f;
    m_cloud.thunder().m_yaw = m_headYaw;
    // The hands, each where it is (an arm's reach of 0.8 m across the field, ahead of the listener):
    //   - in the wind a post that moves, its wake shedding vortices into the chimes and the leaves;
    //   - in the halo a wall of potential (on the rim the sound goes round it: the rim cannot be stopped);
    //   - in the wave room an absorber where the hand is open, the voices' source where it pinches;
    //   - in the physarum's trail a line of food at the hand's height as a pitch (low at the hip, high above the head).
    Weather  &W = m_cloud.weather();
    Halo     &H = m_cloud.halo();
    WaveRoom &R = m_cloud.room();
    for ( int h = 0; h < 2; ++h )
    {
        const bool   on = hands > 0.0f && P.m_tracked[h];
        const float *x = P.m_hand[h];
        const float  across = std::clamp( x[0] / 0.8f, -1.0f, 1.0f ), ahead = std::clamp( x[2] / 0.8f, 0.0f, 1.0f );
        W.m_handR[h] = on ? 2 + static_cast<int>( std::lround( 4.0f * hands ) ) : 0;
        W.m_handX[h] =
            std::clamp( static_cast<int>( std::lround( ( 0.5f + 0.5f * across ) * ( WindW - 1 ) ) ), 0, WindW - 1 );
        W.m_handY[h] = std::clamp( static_cast<int>( std::lround( ahead * ( WindH - 1 ) ) ), 0, WindH - 1 );
        H.m_defectX[h] = on ? static_cast<int>( std::lround( across * HaloRadius ) ) : 99;
        H.m_defectY[h] = on ? static_cast<int>( std::lround( ahead * HaloRadius ) ) : 99;
        R.m_absorb[h] = -1;
        if ( on && R.m_on && R.m_nx > 2 && R.m_ny > 2 && R.m_nz > 2 )
        {
            constexpr float Cell = 0.1143f;
            const int       ex = ( R.m_ear[0] % RoomNX + R.m_ear[1] % RoomNX ) / 2;
            const int       ey = ( R.m_ear[0] / RoomNX ) % RoomNY, ez = R.m_ear[0] / ( RoomNX * RoomNY );
            const int       cx = std::clamp( ex + static_cast<int>( std::lround( x[0] / Cell ) ), 1, R.m_nx - 2 );
            const int       cy = std::clamp( ey - static_cast<int>( std::lround( x[2] / Cell ) ), 1, R.m_ny - 2 );
            const int       cz = std::clamp( ez + static_cast<int>( std::lround( x[1] / Cell ) ), 1, R.m_nz - 2 );
            const int       cell = cx + RoomNX * ( cy + RoomNY * cz );
            if ( P.m_pinch[h] > 0.5f )
            {   // the voices sound from the hand
                R.m_srcZ = cz;
                for ( int s = 0; s < R.m_count; ++s ) R.m_source[s] = cell;
            }
            else
            {
                R.m_absorb[h] = cell;
            }
        }
        m_handFood[h] = -1.0f;
        if ( on )
        {   // food at the hand's height: 60 Hz at the hip (0.6 m below the head) .. 4 kHz above the head (0.4 m)
            const float  u = std::clamp( ( x[1] + 0.6f ) / 1.0f, 0.0f, 1.0f );
            const double f = 60.0 * std::pow( 4000.0 / 60.0, static_cast<double>( u ) );
            m_handFood[h] = static_cast<float>( std::log2( f / 20.0 ) * PhysW / 9.96578428 );
        }
    }
    m_handFoodWeight = 1.0f + 3.0f * hands;
    H.m_defectV = 4.0f * hands;
    H.m_defectR2 = 4.0f;
    R.m_absorbR2 = 4.0f;
    R.m_absorbK = 0.08f * hands;
}

namespace
{

/**
 * @brief A star's modes (Phase 33), transposed into the audible: four values a mode -- frequency, line width (Hz),
 *        amplitude, place across.
 *
 * A sun (Kepler's solar-like stars): p modes nu = dnu (n + l/2 + eps) - l (l + 1) D0, degrees 0 .. 3 with their
 * visibilities (1, 1.5, 0.5, 0.04), orders round n_max = 21 under a Gaussian of 2.4 orders, the small separation
 * dnu02 = 6 D0 narrowing with age (0.09 .. 0.03 dnu: the core's hydrogen burnt), line widths rising as nu^4 to
 * 0.008 dnu at n_max. A red giant: n_max 10, dnu02 0.12 dnu, every dipole mode mixed with the core's gravity modes --
 * nine lines a cluster, the closer to the p mode the stronger and broader (the g-like ones narrow: they ring long),
 * crowding as it ages. A white dwarf: g modes, evenly spaced in period (P = Pi_l (k + 1/2), Pi_l = Pi_0 /
 * sqrt(l (l + 1))) -- an undertone series --, only some of them driven, their periods growing as it cools. Each mode
 * split by the spin into its azimuthal orders, seen at an inclination of 60 degrees (Gizon and Solanki 2003), placed
 * across by m / l. The amplitudes come out with their squares summing to one.
 * @param[in]  kind  StarKind: 0 sun, 1 red giant, 2 white dwarf
 * @param[in]  age   0 .. 1
 * @param[in]  spin  0 .. 1
 * @param[in]  dnu   Hz: the large separation (a dwarf: its period spacing's inverse over 24)
 * @param[out] out   4 x StarModes values
 * @return the modes written
 */
int starModes( int kind, float age, float spin, float dnu, float *out )
{
    int  count = 0;
    auto add = [&]( double hz, double width, double amp, double place )
    {
        if ( count >= StarModes || hz < 20.0 || hz > 15000.0 || amp <= 1.0e-4 ) return;
        float *o = out + 4 * count++;
        o[0] = static_cast<float>( hz );
        o[1] = static_cast<float>( std::max( width, 0.005 ) );
        o[2] = static_cast<float>( amp );
        o[3] = static_cast<float>( std::clamp( place, -1.0, 1.0 ) );
    };
    const double c = 0.5, s = 0.8660254037844386;   // cos and sin of the inclination
    auto         vis = [&]( int l, int m ) -> double
    {   // E_lm(i): the share of mode (l, m) seen
        const int    a = std::abs( m );
        const double c2 = c * c, s2 = s * s;
        switch ( l )
        {
        case 0: return 1.0;
        case 1: return a == 0 ? c2 : 0.5 * s2;
        case 2: return a == 0 ? 0.25 * ( 3.0 * c2 - 1.0 ) * ( 3.0 * c2 - 1.0 ) : a == 1 ? 1.5 * s2 * c2 : 0.375 * s2 * s2;
        default:
            return a == 0   ? 0.25 * c2 * ( 5.0 * c2 - 3.0 ) * ( 5.0 * c2 - 3.0 )
                   : a == 1 ? 0.1875 * s2 * ( 5.0 * c2 - 1.0 ) * ( 5.0 * c2 - 1.0 )
                   : a == 2 ? 1.875 * c2 * s2 * s2
                            : 0.3125 * s2 * s2 * s2;
        }
    };
    const double V2[4] = { 1.0, 1.5, 0.5, 0.04 };
    if ( kind == 2 )
    {   // a white dwarf: g modes in period, an undertone series a degree
        const double F = 24.0 * dnu, split = 0.012 * dnu * spin;
        const double peak = 6.0 + 20.0 * age;
        for ( int l = 1; l <= 2; ++l )
            for ( int k = 1; k <= 60; ++k )
            {
                // only some are driven: a die of its own (as a dwarf shows a few of its many periods)
                const double die =
                    static_cast<double>( ( static_cast<unsigned>( l * 7919 + k * 104729 ) * 2654435761U ) >> 8 ) /
                    16777216.0;
                if ( die < 0.45 ) continue;
                const double hz = F * std::sqrt( 0.5 * l * ( l + 1 ) ) / ( k + 0.5 );
                const double env = std::exp( -0.5 * std::pow( ( k - peak ) / 7.0, 2.0 ) ) * ( 0.4 + 0.6 * die );
                for ( int m = -l; m <= l; ++m )
                    add( hz + m * split * ( 1.0 - 1.0 / ( l * ( l + 1 ) ) ), 0.02,
                         env * std::sqrt( vis( l, m ) / ( l == 1 ? 1.0 : 1.6 ) ), 0.8 * m / l );
            }
    }
    else
    {
        const bool   giant = kind == 1;
        const int    nmax = giant ? 10 : 21;
        const double sigma = giant ? 1.8 : 2.4, eps = giant ? 1.0 : 1.4;
        const double d02 = ( giant ? 0.12 : 0.09 - 0.06 * age ) * dnu, D0 = d02 / 6.0;
        const double split = ( giant ? 0.01 : 0.03 ) * dnu * spin;
        const double numax = dnu * ( nmax + eps );
        for ( int n = nmax - 9; n <= nmax + 9; ++n )
        {
            if ( n < 1 ) continue;
            const double env = std::exp( -0.5 * std::pow( ( n - nmax ) / sigma, 2.0 ) );
            for ( int l = 0; l <= 3; ++l )
            {
                const double nu = dnu * ( n + 0.5 * l + eps ) - l * ( l + 1 ) * D0;
                const double width = dnu * std::clamp( 0.008 * std::pow( nu / numax, 4.0 ), 0.002, 0.05 );
                const double amp = env * std::sqrt( V2[l] );
                if ( giant && l == 1 )
                {   // mixed modes: nine lines round the p mode, crowding with age
                    const double gap = 0.09 * dnu * ( 1.0 - 0.5 * age );
                    for ( int j = -4; j <= 4; ++j )
                    {
                        const double off = j * gap + 0.3 * gap * std::sin( 1.7 * j + n );
                        const double w = 1.0 / ( 1.0 + std::pow( off / ( 0.06 * dnu ), 2.0 ) );
                        for ( int m = -1; m <= 1; ++m )
                            add( nu + off + m * split * ( 1.0 + 4.0 * ( 1.0 - w ) ), width * w + 0.002 * dnu,
                                 amp * std::sqrt( w * vis( 1, m ) / 2.2 ), 0.8 * m );
                    }
                    continue;
                }
                for ( int m = -l; m <= l; ++m )
                    add( nu + m * split, width, amp * std::sqrt( vis( l, m ) ), l > 0 ? 0.8 * m / l : 0.0 );
            }
        }
    }
    double sum = 0.0;
    for ( int k = 0; k < count; ++k ) sum += static_cast<double>( out[4 * k + 2] ) * out[4 * k + 2];
    const double norm = sum > 0.0 ? 1.0 / std::sqrt( sum ) : 0.0;
    for ( int k = 0; k < count; ++k ) out[4 * k + 2] = static_cast<float>( out[4 * k + 2] * norm );
    return count;
}

/**
 * @brief The ringdown's l = m = 2 mode of a hole of spin a (Berti, Cardoso and Will 2006): omega M and the quality.
 * @param[in]  a   the spin, 0 .. 0.99
 * @param[out] F   receives omega M
 * @param[out] Q   receives the quality
 */
void ringdown22( double a, double &F, double &Q )
{
    F = 1.5251 - 1.1568 * std::pow( 1.0 - a, 0.1292 );
    Q = 0.7 + 1.4187 * std::pow( 1.0 - a, -0.4990 );
}

}   // namespace

void Engine::stepSpace( float dt )
{
    auto glide = [dt]( float &v, float want, float tau )
    {
        v += ( want - v ) * ( 1.0f - std::exp( -dt / tau ) );
        if ( want <= 0.0f && v < 1.0e-4f ) v = 0.0f;
    };
    // The star: its large separation the root's (in the octave from C2) moved by Star Pitch; its table built again when
    // anything it is made of moved (a new key, a new star), its level gliding.
    {
        StarField  &S = m_cloud.star();
        const float want = cur( ParamIdE::STAR );
        glide( m_starLevel, want, 0.7f );
        S.m_on = ( want > 0.0f || m_starLevel > 0.0f ) ? 1 : 0;
        if ( S.m_on && !m_starWas ) S.m_reset = 1;
        m_starWas = S.m_on != 0;
        if ( S.m_on )
        {
            const float kind = std::round( cur( ParamIdE::STAR_KIND ) ), age = cur( ParamIdE::STAR_AGE ),
                        spin = cur( ParamIdE::STAR_SPIN ), pitch = cur( ParamIdE::STAR_PITCH );
            const float root = static_cast<float>( frequencyOf( 36 + ( ( m_rootPc % 12 ) + 12 ) % 12 ) );
            const float key[5] = { kind, age, spin, pitch, root };
            bool        moved = false;
            for ( int k = 0; k < 5; ++k ) moved = moved || std::abs( key[k] - m_starKey[k] ) > 1.0e-3f;
            if ( moved )
            {
                std::vector<float> table( 4 * StarModes );
                const int          count =
                    starModes( static_cast<int>( kind ), age, spin, root * std::exp2( pitch ), table.data() );
                m_cloud.setStarModes( table.data(), count );
                S.m_count = count;
                std::copy( std::begin( key ), std::end( key ), std::begin( m_starKey ) );
            }
            S.m_level = 1.6f * m_starLevel * VoiceLevel;
            S.m_far = 0.7f;
        }
        else
        {
            std::fill( std::begin( m_starKey ), std::end( m_starKey ), -1.0f );   // built anew when it wakes
        }
    }
    // The black hole: a share of the partials falling (six tenths at 1), the Einstein ring a quarter of the field.
    {
        BlackHole  &B = m_cloud.hole();
        const float want = cur( ParamIdE::BLACK_HOLE );
        glide( m_holeLevel, want, 1.0f );
        B.m_on = m_holeLevel > 0.0f ? 1 : 0;
        m_holePhase += dt / std::max( cur( ParamIdE::HOLE_FALL ), 1.0f );
        m_holePhase -= std::floor( m_holePhase );
        B.m_fallPhase = static_cast<float>( m_holePhase );
        B.m_share = 0.6f * m_holeLevel;
        B.m_ring = 0.25f * m_holeLevel;
        B.m_place = cur( ParamIdE::HOLE_PLACE );
        B.m_start = 30.0f;
    }
    // A merger: a Poisson stream (Merger 1: one every three minutes on average); its masses' ratio gives the spin of
    // what remains (Rezzolla et al.: a_f = 2 sqrt 3 eta - 3.871 eta^2 + 4.028 eta^3), the spin the ringdown's modes;
    // Ringdown sets the l = m = 2 mode's pitch and with it the last stable orbit's (f_isco = f_ring / (6^1.5 F / 2)).
    {
        const float rate = cur( ParamIdE::MERGER );
        if ( !m_mergerOn )
        {
            m_mergerEnv = 0.0f;
            if ( m_mergerWait < 0.0f && rate > 0.0f )
            {   // the next one's time: exponential, its mean three minutes over Merger squared
                const double mean = 180.0 / std::max( 0.01, static_cast<double>( rate ) * rate );
                m_mergerWait = static_cast<float>(
                    -mean * std::log( std::max( 1.0e-6, static_cast<double>( m_eventRng.uniform() ) ) ) );
            }
            if ( m_mergerAsk.exchange( false, std::memory_order_relaxed ) ) m_mergerWait = 0.0f;
            if ( rate > 0.0f && ( m_mergerWait -= dt ) <= 0.0f )
            {
                const double q = std::max( 1.0f, cur( ParamIdE::MERGER_RATIO ) ),
                             eta = q / ( ( 1.0 + q ) * ( 1.0 + q ) );
                const double a =
                    std::clamp( 2.0 * std::sqrt( 3.0 ) * eta - 3.871 * eta * eta + 4.028 * eta * eta * eta, 0.0, 0.99 );
                double F = 0.0, Q = 0.0;
                ringdown22( a, F, Q );
                m_mergerRing = cur( ParamIdE::MERGER_MASS );
                m_mergerQ = static_cast<float>( Q );
                m_mergerIsco = static_cast<float>( m_mergerRing / ( std::pow( 6.0, 1.5 ) * F ) * 2.0 );
                // the l = m = 3 mode (Berti et al.), louder the more unequal the masses
                const double F3 = 1.8956 - 1.3043 * std::pow( 1.0 - a, 0.1818 ),
                             Q3 = 0.9 + 2.3431 * std::pow( 1.0 - a, -0.4810 );
                m_mergerRing3 = static_cast<float>( m_mergerRing * F3 / F );
                m_mergerQ3 = static_cast<float>( Q3 );
                m_mergerA3 = static_cast<float>( 0.45 * ( q - 1.0 ) / ( q + 1.0 ) );
                // the inspiral from half a hertz: f = f_isco (tau_isco / tau)^(3/8), tau the time to coalescence
                m_mergerTc = std::max( cur( ParamIdE::MERGER_TIME ), 5.0f );
                m_mergerTauIsco = m_mergerTc * std::pow( 0.5 / std::max( m_mergerIsco, 1.0f ), 8.0 / 3.0 );
                m_mergerT = 0.0;
                m_mergerPhase = m_mergerPhase3 = 0.0;
                m_mergerOn = true;
            }
        }
    }
}

void Engine::renderMerger( float *L, float *R, int n, float gFrom, float gTo )
{
    if ( !m_mergerOn ) return;
    const double dt = 1.0 / static_cast<double>( m_cfg.m_sampleRate );
    const double level = 1.8 * VoiceLevel;                        // the ringdown's peak about -12 dBFS (selftest 102)
    const double plunge = 1.5 / std::max( m_mergerIsco, 1.0f );   // s from the last orbit to the peak
    float        env = 0.0f;
    for ( int s = 0; s < n; ++s )
    {
        const double tau = m_mergerTc - m_mergerT;   // to the coalescence
        double       f = 0.0, a = 0.0, a3 = 0.0;
        if ( tau > m_mergerTauIsco )
        {   // the inspiral: the wave rising (f^(2/3)), its frequency as the orbit shrinks
            f = m_mergerIsco * std::pow( m_mergerTauIsco / tau, 3.0 / 8.0 );
            a = 0.35 * std::pow( f / m_mergerIsco, 2.0 / 3.0 );
        }
        else if ( tau > m_mergerTauIsco - plunge )
        {   // the plunge: from the last orbit to the ringdown's pitch, the wave at its height
            const double u = ( m_mergerTauIsco - tau ) / plunge;
            f = m_mergerIsco * std::pow( m_mergerRing / m_mergerIsco, u );
            a = 0.35 + 0.65 * u;
        }
        else
        {   // the ringdown: the hole's quasi-normal modes dying, each by its quality
            const double t = m_mergerTauIsco - plunge - tau;
            f = m_mergerRing;
            a = std::exp( -PiD * m_mergerRing * t / m_mergerQ );
            a3 = m_mergerA3 * std::exp( -PiD * m_mergerRing3 * t / m_mergerQ3 );
            if ( a < 1.0e-4 && a3 < 1.0e-4 )
            {
                m_mergerOn = false;
                m_mergerWait = -1.0f;   // the next one's time is drawn
                break;
            }
        }
        m_mergerPhase += TwoPiD * f * dt;
        if ( m_mergerPhase > TwoPiD ) m_mergerPhase -= TwoPiD;
        m_mergerPhase3 += TwoPiD * m_mergerRing3 * dt;
        if ( m_mergerPhase3 > TwoPiD ) m_mergerPhase3 -= TwoPiD;
        // heard: the tone once it is above 18 Hz (faded in over half an octave); felt: below it, the field's width
        // stretched and squeezed by the wave's plus polarization
        const double heard = std::clamp( std::log2( f / 18.0 ) * 2.0 + 1.0, 0.0, 1.0 );
        const double hp = a * std::cos( m_mergerPhase ), hx = a * std::sin( m_mergerPhase );
        const double tone = level * heard, ring3 = level * a3 * std::sin( m_mergerPhase3 );
        const double mid = 0.5 * ( L[s] + R[s] ), side = 0.5 * ( L[s] - R[s] );
        // the width's swing compressed (a fourth root of the wave): the early inspiral, physically a hundredth of the
        // merger, is felt as the field breathing, faster and faster
        const double stretch =
            1.0 + 0.6 * ( 1.0 - heard ) * std::pow( std::min( a / 0.35, 1.0 ), 0.25 ) * std::cos( m_mergerPhase );
        double       outMid, outSide;
        if ( gFrom == 1.0f && gTo == 1.0f )
        {
            outMid = mid + tone * hp + ring3;
            outSide = side * stretch + 0.4 * tone * hx;
        }
        else
        {   // the layers' mixer (18.12.2026): the tone and the swing of the width faded together
            const double g = gFrom + ( gTo - gFrom ) * static_cast<double>( s + 1 ) / static_cast<double>( n );
            outMid = mid + g * ( tone * hp + ring3 );
            outSide = side * ( 1.0 + g * ( stretch - 1.0 ) ) + g * 0.4 * tone * hx;
        }
        L[s] = static_cast<float>( outMid + outSide );
        R[s] = static_cast<float>( outMid - outSide );
        env = static_cast<float>( std::max( static_cast<double>( env ), std::min( 1.0, a ) ) );
        m_mergerT += dt;
    }
    m_mergerEnv = env;
}

void Engine::stepLight( float dt )
{
    // Scintillation: the screen drifts at Drift patches a second (a patch a Fresnel radius at 1 kHz), as strong as
    // Scattering (0.5 .. 30 rad at 1 kHz: weak to strong).
    {
        Scintillation &S = m_cloud.scintillation();
        const float    depth = std::clamp( cur( ParamIdE::SCINTILLATION ), 0.0f, 1.0f );
        S.m_on = depth > 0.0f ? 1 : 0;
        S.m_depth = depth;
        S.m_fresnel = 24.0f;
        S.m_strength = 0.5f * std::pow( 60.0f, std::clamp( cur( ParamIdE::SCINT_STRENGTH ), 0.0f, 1.0f ) );
        m_scintOffset += static_cast<double>( dt ) * cur( ParamIdE::SCINT_SPEED ) * S.m_fresnel;
        m_scintOffset -= std::floor( m_scintOffset / ScintScreen ) * ScintScreen;
        S.m_offset = static_cast<float>( m_scintOffset );
    }
    // Absorption: hydrogen's lines on the key's tonic (Pfund alpha on it, in the octave from C1) -- a gas does not
    // follow the harmony --, as broad as Heat,
    // as deep as an optical depth of 4.
    {
        Absorption &A = m_cloud.absorption();
        const float depth = std::clamp( cur( ParamIdE::ABSORPTION ), 0.0f, 1.0f );
        A.m_on = depth > 0.0f ? 1 : 0;
        A.m_depth = depth;
        A.m_lineHz = static_cast<float>(
            frequencyOf( 24 + std::clamp( static_cast<int>( std::lround( cur( ParamIdE::ROOT_NOTE ) ) ), 0, 11 ) ) );
        A.m_width = 0.001f + 0.012f * std::clamp( cur( ParamIdE::LINE_HEAT ), 0.0f, 1.0f );
        A.m_tau = 4.0f;
    }
}

void Engine::renderWreck( float *L, float *R, int n )
{
    const float level = std::clamp( cur( ParamIdE::WRECK ), 0.0f, 1.0f );
    if ( level <= 0.0f && m_wreckKey[4] <= 0.0f ) return;
    const double fs = static_cast<double>( m_cfg.m_sampleRate ), dt = n / fs;
    const int shape = std::clamp( static_cast<int>( std::lround( cur( ParamIdE::WRECK_SHAPE ) ) ), 0, WreckShapes - 1 );
    // Tuned anew when its shape, size, ring, the root or its level moved: the lowest mode the root (the octave from C2)
    // moved by Size, each above by its ratio; every mode ringing Ring seconds at the lowest, shorter as it rises.
    const float root = static_cast<float>( frequencyOf( 36 + ( ( m_rootPc % 12 ) + 12 ) % 12 ) );
    const float key[5] = { static_cast<float>( shape ), cur( ParamIdE::WRECK_SIZE ), cur( ParamIdE::WRECK_DECAY ), root,
                           level };
    bool        moved = false;
    for ( int k = 0; k < 5; ++k ) moved = moved || std::abs( key[k] - m_wreckKey[k] ) > 1.0e-4f;
    if ( moved )
    {
        const double f1 = root * std::exp2( static_cast<double>( key[1] ) );
        for ( int k = 0; k < WreckModes; ++k )
        {
            WreckMode   &m = m_wreck[static_cast<size_t>( k )];
            const double f = f1 * WreckRatio[shape][k];
            const double T60 = std::max( 0.2, key[2] * std::pow( WreckRatio[shape][k], -0.4 ) );
            const double r = f < 0.45 * fs ? std::exp( -Ln1000D / ( T60 * fs ) ) : 0.0;
            m.m_cr = r * std::cos( TwoPiD * f / fs );
            m.m_ci = r * std::sin( TwoPiD * f / fs );
            m.m_gl = WreckPick[shape][k][0];
            m.m_gr = WreckPick[shape][k][1];
        }
        std::copy( std::begin( key ), std::end( key ), std::begin( m_wreckKey ) );
    }
    auto strike = [&]( int at, double energy )
    {   // an impulse at a struck place: each mode as much as it moves there, its sign a die of its own
        for ( int k = 0; k < WreckModes; ++k )
        {
            const std::uint32_t h = static_cast<std::uint32_t>( k * 73856093 ) ^ static_cast<std::uint32_t>( at * 19349663 );
            const double        sign = ( h >> 7 ) & 1U ? 1.0 : -1.0;
            m_wreck[static_cast<size_t>( k )].m_re += sign * energy * WreckHit[shape][k][at];
        }
    };
    if ( level > 0.0f )
    {
        // micrometeorites: a Poisson stream at Hits a minute, each at a place, its energy log-normal
        const float hits = cur( ParamIdE::WRECK_HITS );
        if ( hits > 0.0f && ( m_wreckWait -= static_cast<float>( dt ) ) <= 0.0f )
        {
            strike( static_cast<int>( m_eventRng.uniform() * WreckHits ) % WreckHits,
                    1.0 * level * VoiceLevel *
                        std::exp( 0.8 * ( m_eventRng.uniform() + m_eventRng.uniform() - 1.0 ) ) );
            m_wreckWait = static_cast<float>(
                -60.0 / hits * std::log( std::max( 1.0e-6, static_cast<double>( m_eventRng.uniform() ) ) ) );
        }
        // thermal snaps: runs of creaks, every forty seconds at Snaps 1 -- six times as often at dusk and dawn (the
        // night arc's middle), when the structure cools or warms
        const float snap = cur( ParamIdE::WRECK_SNAP );
        if ( snap > 0.0f && m_creaks == 0 && ( m_snapWait -= static_cast<float>( dt ) ) <= 0.0f )
        {
            m_creaks = 3 + static_cast<int>( m_eventRng.uniform() * 9.0f );
            m_creakWait = 0.0f;
            const float dusk =
                std::clamp( cur( ParamIdE::NIGHT_ARC ), 0.0f, 1.0f ) * ( 1.0f - std::abs( 2.0f * m_night - 1.0f ) );
            const float mean = 40.0f / ( snap * ( 1.0f + 6.0f * dusk ) );
            m_snapWait = -mean * std::log( std::max( 1.0e-6f, m_eventRng.uniform() ) );
        }
        if ( m_creaks > 0 && m_slips == 0 && ( m_creakWait -= static_cast<float>( dt ) ) <= 0.0f )
        {   // a creak: a train of tiny slips at one place
            --m_creaks;
            m_slips = 6 + static_cast<int>( m_eventRng.uniform() * 24.0f );
            m_slipGap = 0;
            m_slipAt = static_cast<int>( m_eventRng.uniform() * WreckHits ) % WreckHits;
            m_slipEnergy = 0.12f * snap * level * VoiceLevel * ( 0.5f + m_eventRng.uniform() );
            m_creakWait = 0.1f + 0.5f * m_eventRng.uniform();
        }
    }
    for ( int s = 0; s < n; ++s )
    {
        if ( m_slips > 0 && --m_slipGap <= 0 )
        {
            strike( m_slipAt, m_slipEnergy * ( 0.4 + 0.6 * m_eventRng.uniform() ) );
            --m_slips;
            m_slipGap = static_cast<int>( ( 0.003 + 0.009 * m_eventRng.uniform() ) * fs );
        }
        double l = 0.0, r = 0.0;
        for ( WreckMode &m : m_wreck )
        {
            const double re = m.m_cr * m.m_re - m.m_ci * m.m_im;
            m.m_im = m.m_ci * m.m_re + m.m_cr * m.m_im;
            m.m_re = re;
            l += m.m_gl * m.m_im;
            r += m.m_gr * m.m_im;
        }
        L[s] += static_cast<float>( l );
        R[s] += static_cast<float>( r );
    }
    double most = 0.0;   // rung out: flushed, and nothing more to do until it is struck again
    for ( WreckMode &m : m_wreck )
    {
        most = std::max( most, std::abs( m.m_re ) + std::abs( m.m_im ) );
        if ( std::abs( m.m_re ) + std::abs( m.m_im ) < 1.0e-9 ) m.m_re = m.m_im = 0.0;
    }
    if ( level <= 0.0f && most < 1.0e-9 ) m_wreckKey[4] = 0.0f;
}

void Engine::traceSofar( float rangeKm, float offAxis )
{
    auto c = []( double z )
    {
        const double eta = 2.0 * ( z - 1300.0 ) / 1300.0;
        return 1500.0 * ( 1.0 + 0.00737 * ( eta + std::exp( -eta ) - 1.0 ) );
    };
    const double zs = 1300.0 + 1500.0 * offAxis, zr = 1300.0, R = 1000.0 * rangeKm, dr = 4000.0;
    const int    rays = 400;   // 400 rays, 4 km steps: a few milliseconds even at 3000 km (it runs in the worker)
    struct End
    {
        double z, t, gain;
    };
    std::vector<End> ends( rays );
    for ( int i = 0; i < rays; ++i )
    {
        const double th0 = ( -14.0 + 28.0 * i / ( rays - 1 ) ) * PiD / 180.0;
        double       z = zs, t = 0.0, gain = 1.0, sign = th0 >= 0.0 ? 1.0 : -1.0;
        const double xi = std::cos( th0 ) / c( zs );   // Snell's invariant: cos(theta) / c
        for ( double r = 0.0; r < R; r += dr )
        {
            double ct = xi * c( z );
            if ( ct >= 1.0 )
            {   // a turning point: the ray bends back
                sign = -sign;
                ct = 0.999999;
            }
            const double th = std::acos( ct );
            z += sign * dr * std::tan( th );
            t += dr / ( c( z ) * ct );
            if ( z < 0.0 )
            {
                z = -z;
                sign = -sign;
                gain *= -0.9;   // the surface: the pressure inverted
            }
            else if ( z > 5000.0 )
            {
                z = 10000.0 - z;
                sign = -sign;
                gain *= 0.3;   // the bottom: much lost
            }
        }
        ends[static_cast<size_t>( i )] = { z, t, gain };
    }
    // eigenrays: neighbours on either side of the receiver; a ray tube's narrowness its loudness
    struct Arrival
    {
        double t, a;
    };
    std::vector<Arrival> arr;
    for ( int i = 0; i + 1 < rays; ++i )
    {
        const End &a = ends[static_cast<size_t>( i )], &b = ends[static_cast<size_t>( i + 1 )];
        if ( ( a.z - zr ) * ( b.z - zr ) > 0.0 ) continue;
        const double u = std::abs( b.z - a.z ) > 1e-9 ? ( zr - a.z ) / ( b.z - a.z ) : 0.5;
        const double dz = std::max( std::abs( b.z - a.z ), 1.0 );
        arr.push_back( { a.t + u * ( b.t - a.t ), ( a.gain + u * ( b.gain - a.gain ) ) / std::sqrt( dz ) } );
    }
    m_sofarTaps.clear();
    if ( arr.empty() ) return;
    double first = arr[0].t, sq = 0.0;
    for ( const Arrival &x : arr ) first = std::min( first, x.t );
    const double fs = static_cast<double>( m_cfg.m_sampleRate );
    const int    most = static_cast<int>( m_sofarRing.size() ) - 4096;
    for ( size_t k = 0; k < arr.size(); ++k )
    {
        const int d = static_cast<int>( ( arr[k].t - first ) * fs );
        if ( d >= most ) continue;
        const float side = 0.15f * static_cast<float>( ( k * 2654435761U >> 9 ) % 200 ) / 100.0f - 0.15f;
        m_sofarTaps.push_back(
            { d, static_cast<float>( arr[k].a ) * ( 1.0f - side ), static_cast<float>( arr[k].a ) * ( 1.0f + side ) } );
        sq += arr[k].a * arr[k].a;
    }
    const float norm = sq > 0.0 ? static_cast<float>( 1.0 / std::sqrt( sq ) ) : 0.0f;
    for ( SofarTap &x : m_sofarTaps )
    {
        x.m_gl *= norm;
        x.m_gr *= norm;
    }
    // the water's darkening: absorption grows as f^2 -- at 100 km 8 kHz pass, at 3000 km a few hundred hertz
    m_sofarCut = static_cast<float>( std::clamp( 8000.0 * std::pow( 100.0 / rangeKm, 0.9 ), 150.0, 8000.0 ) );
}

void Engine::renderSofar( float *L, float *R, int n )
{
    const float wet = std::clamp( cur( ParamIdE::SOFAR ), 0.0f, 1.0f );
    if ( wet <= 0.0f && m_sofarTaps.empty() ) return;
    const float range = cur( ParamIdE::SOFAR_RANGE ), off = cur( ParamIdE::SOFAR_DEPTH );
    if ( std::abs( range - m_sofarKey[0] ) > 1.0f || std::abs( off - m_sofarKey[1] ) > 0.01f )
    {
        traceSofar( range, off );
        m_sofarKey[0] = range;
        m_sofarKey[1] = off;
    }
    const int    mask = static_cast<int>( m_sofarRing.size() ) - 1;
    const double w = TwoPiD * m_sofarCut / m_cfg.m_sampleRate;
    const float  a = static_cast<float>( w / ( 1.0 + w ) );   // a one-pole, twice
    const float  g = 1.4f * wet;
    for ( int s = 0; s < n; ++s )
    {
        m_sofarRing[static_cast<size_t>( m_sofarPos )] = 0.5f * ( L[s] + R[s] );
        float l = 0.0f, r = 0.0f;
        for ( const SofarTap &x : m_sofarTaps )
        {
            const float v = m_sofarRing[static_cast<size_t>( ( m_sofarPos - x.m_delay ) & mask )];
            l += x.m_gl * v;
            r += x.m_gr * v;
        }
        m_sofarPos = ( m_sofarPos + 1 ) & mask;
        float *zl = m_sofarZ[0], *zr = m_sofarZ[1];
        zl[0] += a * ( l - zl[0] );
        zl[1] += a * ( zl[0] - zl[1] );
        zr[0] += a * ( r - zr[0] );
        zr[1] += a * ( zr[0] - zr[1] );
        L[s] += g * zl[1];
        R[s] += g * zr[1];
    }
    if ( wet <= 0.0f )
    {   // let go: the taps forgotten (traced again when it opens), the ring left to be overwritten
        m_sofarTaps.clear();
        m_sofarKey[0] = m_sofarKey[1] = -1.0f;
    }
}

namespace
{

/**
 * @brief A vowel's area along the vocal tract, from the glottis to the lips: eight points (cm^2) for u o a e i
 *        (after Fant's and Story's shapes, simplified), read at x (0 .. 1) and blended between neighbouring vowels.
 * @param[in] vowel  0 .. 1 over u o a e i
 * @param[in] x      0 .. 1 from the glottis to the lips
 * @return cm^2
 */
float vowelArea( float vowel, float x )
{
    static const float A[5][8] = { { 2.5f, 3.0f, 2.0f, 1.0f, 1.5f, 2.5f, 0.5f, 0.3f },     // u
                                   { 2.0f, 1.5f, 1.0f, 1.2f, 2.0f, 3.0f, 1.5f, 0.8f },     // o
                                   { 1.0f, 0.8f, 0.6f, 0.5f, 2.5f, 4.0f, 5.0f, 4.0f },     // a
                                   { 2.5f, 3.0f, 2.5f, 1.5f, 1.0f, 0.8f, 1.2f, 2.0f },     // e
                                   { 3.0f, 4.0f, 3.5f, 2.0f, 0.5f, 0.3f, 0.6f, 1.5f } };   // i
    const float        v = std::clamp( vowel, 0.0f, 1.0f ) * 4.0f;
    const int          a = std::min( static_cast<int>( v ), 3 );
    const float        u = v - static_cast<float>( a );
    const float        p = std::clamp( x, 0.0f, 1.0f ) * 7.0f;
    const int          i = std::min( static_cast<int>( p ), 6 );
    const float        w = p - static_cast<float>( i );
    const float lo = A[a][i] + ( A[a][i + 1] - A[a][i] ) * w, hi = A[a + 1][i] + ( A[a + 1][i + 1] - A[a + 1][i] ) * w;
    return std::max( 0.2f, lo + ( hi - lo ) * u );
}

}   // namespace

void Engine::renderMagneto( float *L, float *R, int n )
{
    const float level = std::clamp( cur( ParamIdE::MAGNETO ), 0.0f, 1.0f );
    bool        any = false;
    for ( const Whistler &w : m_whistlers ) any = any || w.m_on;
    for ( const ChorusTone &c : m_tones ) any = any || c.m_on;
    if ( level <= 0.0f && !any ) return;
    const double fs = static_cast<double>( m_cfg.m_sampleRate ), dt = n / fs;
    auto launch = [&]( double D, float amp, float pan )
    {   // a whistler and its echoes, bouncing between the hemispheres: 3 D, 5 D, each fainter
        float a = amp;
        for ( int hop = 1; hop <= 5; hop += 2, a *= 0.35f )
            for ( Whistler &w : m_whistlers )
                if ( !w.m_on )
                {
                    w = Whistler{ true, 0.0, D * hop, 0.0, a, pan };
                    break;
                }
    };
    if ( level > 0.0f )
    {
        // whistlers: a Poisson stream, and every lightning strike of Thunder sends one along the field lines
        const float rate = cur( ParamIdE::WHISTLERS );
        const float D = cur( ParamIdE::WHISTLER_DISPERSION );
        if ( rate > 0.0f && ( m_whistlerWait -= static_cast<float>( dt ) ) <= 0.0f )
        {
            launch( D * ( 0.8 + 0.4 * m_eventRng.uniform() ), level * ( 0.5f + 0.5f * m_eventRng.uniform() ),
                    2.0f * m_eventRng.uniform() - 1.0f );
            m_whistlerWait = -60.0f / rate * std::log( std::max( 1.0e-6f, m_eventRng.uniform() ) );
        }
        const int strikes = static_cast<int>( m_lightningCount );
        if ( strikes > m_strikesSeen )
        {
            launch( D, level, 2.0f * m_eventRng.uniform() - 1.0f );
            m_strikesSeen = strikes;
        }
        // the dawn chorus: bursts every few seconds, three to ten elements a burst, a tenth to a third of a second
        // apart; each rises from a tenth to a third of the gyrofrequency, faster the louder (Omura)
        const float dawn = cur( ParamIdE::DAWN_CHORUS ), gyro = cur( ParamIdE::GYRO );
        if ( dawn > 0.0f && m_burstLeft == 0 && ( m_burstWait -= static_cast<float>( dt ) ) <= 0.0f )
        {
            m_burstLeft = 3 + static_cast<int>( m_eventRng.uniform() * 8.0f );
            m_toneWait = 0.0f;
            m_burstWait = -6.0f / dawn * std::log( std::max( 1.0e-6f, m_eventRng.uniform() ) );
        }
        if ( m_burstLeft > 0 && ( m_toneWait -= static_cast<float>( dt ) ) <= 0.0f )
        {
            --m_burstLeft;
            m_toneWait = 0.08f + 0.22f * m_eventRng.uniform();
            for ( ChorusTone &c : m_tones )
                if ( !c.m_on )
                {
                    const float  amp = level * dawn * ( 0.3f + 0.7f * m_eventRng.uniform() );
                    const double f0 = gyro * ( 0.1 + 0.2 * m_eventRng.uniform() );
                    c = ChorusTone{ true,
                                    f0,
                                    gyro * ( 0.4 + 1.2 * amp ),
                                    0.0,
                                    0.15 + 0.35 * m_eventRng.uniform(),
                                    0.0,
                                    amp,
                                    0.6f * ( 2.0f * m_eventRng.uniform() - 1.0f ) };
                    break;
                }
        }
    }
    const float  k = 0.5f * VoiceLevel;
    const float  hiss = level * std::clamp( cur( ParamIdE::HISS ), 0.0f, 1.0f ) * 0.6f * VoiceLevel;
    const double wh = TwoPiD * 700.0 / fs, alpha = std::sin( wh ) / ( 2.0 * 0.6 );
    const float  b0 = static_cast<float>( alpha / ( 1.0 + alpha ) ),
                 a1 = static_cast<float>( -2.0 * std::cos( wh ) / ( 1.0 + alpha ) ),
                 a2 = static_cast<float>( ( 1.0 - alpha ) / ( 1.0 + alpha ) );
    for ( int s = 0; s < n; ++s )
    {
        float l = 0.0f, r = 0.0f;
        for ( Whistler &w : m_whistlers )
        {
            if ( !w.m_on ) continue;
            // f = (D / (t + t0))^2, t0 where it is at 10 kHz; it ends below 200 Hz
            const double t0 = w.m_D / 100.0, f = ( w.m_D / ( w.m_t + t0 ) ) * ( w.m_D / ( w.m_t + t0 ) );
            if ( f < 200.0 )
            {
                w.m_on = false;
                continue;
            }
            w.m_phase += TwoPiD * f / fs;
            if ( w.m_phase > TwoPiD ) w.m_phase -= TwoPiD;
            const float env = static_cast<float>(
                std::min( 1.0, w.m_t * 50.0 ) * std::min( 1.0, ( f - 200.0 ) / 300.0 ) * std::pow( f / 1000.0, -0.3 ) );
            const float v = k * w.m_amp * env * static_cast<float>( std::sin( w.m_phase ) );
            l += v * ( 1.0f - w.m_pan ) * 0.5f;
            r += v * ( 1.0f + w.m_pan ) * 0.5f;
            w.m_t += 1.0 / fs;
        }
        for ( ChorusTone &c : m_tones )
        {
            if ( !c.m_on ) continue;
            if ( c.m_t >= c.m_len )
            {
                c.m_on = false;
                continue;
            }
            c.m_phase += TwoPiD * c.m_f / fs;
            if ( c.m_phase > TwoPiD ) c.m_phase -= TwoPiD;
            c.m_f += c.m_rate / fs;
            const double u = c.m_t / c.m_len, e = std::sin( PiD * u );
            const float  v = k * c.m_amp * static_cast<float>( e * e * std::sin( c.m_phase ) );
            l += v * ( 1.0f - c.m_pan ) * 0.5f;
            r += v * ( 1.0f + c.m_pan ) * 0.5f;
            c.m_t += 1.0 / fs;
        }
        if ( hiss > 0.0f )
        {   // two noises through a band pass round 700 Hz: the hiss, apart in the two ears
            for ( int c = 0; c < 2; ++c )
            {
                const float x = 2.0f * m_eventRng.uniform() - 1.0f;
                float      *z = m_hissZ[c];
                const float y = b0 * x + z[0];
                z[0] = -a1 * y + z[1];
                z[1] = -b0 * x - a2 * y;
                ( c == 0 ? l : r ) += hiss * y;
            }
        }
        L[s] += l;
        R[s] += r;
    }
}

void Engine::renderThroat( float *L, float *R, int n )
{
    const float level = std::clamp( cur( ParamIdE::THROAT ), 0.0f, 1.0f );
    if ( level <= 0.0f && m_throatKey[0] < 0.0f ) return;
    const double fs = static_cast<double>( m_cfg.m_sampleRate ), half = 0.5 * fs;
    const float  length = cur( ParamIdE::THROAT_SIZE ), vowel = cur( ParamIdE::THROAT_VOWEL );
    const float  sub = std::clamp( cur( ParamIdE::THROAT_SUB ), 0.0f, 1.0f );
    const int    voices = std::clamp( static_cast<int>( std::lround( cur( ParamIdE::THROAT_VOICES ) ) ), 1, 4 );
    // the tract's sections at half the rate: each 343 m/s / (2 x 24 kHz) = 7.1 mm, so many along its length
    const int sections =
        std::clamp( static_cast<int>( std::lround( length * 0.01 / ( SpeedOfSound / ( 2.0 * half ) ) ) ), 12, 80 );
    m_throatClock += n / fs;
    const float drift = 0.08f * static_cast<float>( std::sin( TwoPiD * m_throatClock / 23.0 ) );
    if ( std::abs( length - m_throatKey[0] ) > 0.2f || std::abs( vowel + drift - m_throatKey[1] ) > 0.01f )
    {   // shaped again (its waves kept where the length stays)
        for ( int v = 0; v < 4; ++v )
        {
            Throat &th = m_throats[static_cast<size_t>( v )];
            if ( static_cast<int>( th.m_fwd.size() ) != sections )
            {
                th.m_fwd.assign( static_cast<size_t>( sections ), 0.0f );
                th.m_bwd.assign( static_cast<size_t>( sections ), 0.0f );
            }
            th.m_k.assign( static_cast<size_t>( sections ), 0.0f );
            const float vv = std::clamp( vowel + drift + 0.05f * static_cast<float>( v ), 0.0f, 1.0f );
            for ( int i = 0; i + 1 < sections; ++i )
            {
                const float a = vowelArea( vv, static_cast<float>( i ) / ( sections - 1 ) ),
                            b = vowelArea( vv, static_cast<float>( i + 1 ) / ( sections - 1 ) );
                th.m_k[static_cast<size_t>( i )] = ( a - b ) / ( a + b );
            }
            th.m_pan = v == 0 ? 0.0f : ( v % 2 ? -0.5f : 0.5f ) * ( 0.5f + 0.25f * v );
        }
        m_throatKey[0] = length;
        m_throatKey[1] = vowel + drift;
    }
    // their pitches: the root in the octave from C2, its fifth, its octave, the fifth above; a slow vibrato each
    const int    root = 36 + ( ( m_rootPc % 12 ) + 12 ) % 12;
    const int    steps[4] = { 0, 7, 12, 19 };
    const double g = level * 40.0 * VoiceLevel;   // the lips' derivative is small in the bass: made up
    for ( int s = 0; s < n; ++s )
    {
        m_throatOdd = !m_throatOdd;
        float l = 0.0f, r = 0.0f;
        for ( int v = 0; v < voices; ++v )
        {
            Throat &th = m_throats[static_cast<size_t>( v )];
            if ( th.m_fwd.empty() ) continue;
            if ( m_throatOdd )
            {   // a half-rate step of the tract
                const double want =
                    frequencyOf( root + steps[v] ) *
                    ( 1.0 + 0.003 * std::sin( TwoPiD * ( 4.3 + 0.4 * v ) * m_throatClock ) );
                th.m_hz = th.m_hz <= 0.0 ? want : th.m_hz + ( want - th.m_hz ) * 0.0005;
                th.m_phase += th.m_hz / half;
                if ( th.m_phase >= 2.0 ) th.m_phase -= 2.0;
                // Rosenberg's pulse, open for 60 % of the cycle; the ventricular folds weaken every other one
                const double u = th.m_phase - std::floor( th.m_phase );
                double       pulse = 0.0;
                if ( u < 0.4 )
                    pulse = 0.5 * ( 1.0 - std::cos( PiD * u / 0.4 ) );
                else if ( u < 0.6 )
                    pulse = std::cos( PiD * ( u - 0.4 ) / 0.4 );
                if ( th.m_phase >= 1.0 ) pulse *= 1.0 - 0.75 * sub;
                const int    N = static_cast<int>( th.m_fwd.size() );
                const float *k = th.m_k.data();
                float       *F = th.m_fwd.data(), *B = th.m_bwd.data();
                // Kelly and Lochbaum: the waves meet at every junction, a part of each turned back
                float carry = static_cast<float>( pulse ) + 0.75f * B[0];
                for ( int i = 0; i + 1 < N; ++i )
                {
                    const float f = F[i], b = B[i + 1];
                    const float fNext = ( 1.0f + k[i] ) * f - k[i] * b;
                    B[i] = 0.999f * ( k[i] * f + ( 1.0f - k[i] ) * b );
                    F[i] = carry;
                    carry = 0.999f * fNext;
                }
                const float lips = F[N - 1];
                F[N - 1] = carry;
                B[N - 1] = -0.85f * lips;
                const float out = 0.15f * lips;   // what passes the lips
                th.m_prev = th.m_now;
                th.m_now = out - th.m_last;   // the radiation: its derivative
                th.m_last = out;
            }
            const float y = static_cast<float>( g ) * ( m_throatOdd ? th.m_prev : 0.5f * ( th.m_prev + th.m_now ) );
            l += y * ( 1.0f - th.m_pan ) * 0.5f;
            r += y * ( 1.0f + th.m_pan ) * 0.5f;
        }
        L[s] += l;
        R[s] += r;
    }
    if ( level <= 0.0f )
    {   // let go: rung out at once, shaped anew when it is opened again
        for ( Throat &th : m_throats ) th = Throat{};
        m_throatKey[0] = m_throatKey[1] = -1.0f;
    }
}

// ---- Phase 38 (02.12.2026): four sounds of space the instrument had no means for -- the pulsar, the meteors' radio
// echoes, the primordial sound, the ring particles. Each on the CPU, into the planes before the effects, on its own dice.
//
// Levelled in their presets, not by the selftest alone (02.12.2026, as Zodiacal's sky): twelve presets of their groups
// rendered 45 s with the sound and without (its dice its own, so the rest stays sample for sample; the master's gain
// fitted per half second), the sound against the whole -- at the first levels the meteors 28 .. 33 dB under it (in
// their own octave 13 .. 34), the rings 21 .. 36, the pulsar 16 .. 25, the primordial sound 7 .. 12 (it leads its
// octave). Meteors +12 dB, rings +8, the pulsar +4; the primordial sound as it was.

namespace
{

constexpr double PulsarTop = 4000.0;         ///< Hz: where a pulse's dispersed sweep begins ...
constexpr double PulsarBottom = 120.0;       ///< ... and where it ends
constexpr double PulsarSweepLeast = 0.003;   ///< s: a sweep at Dispersion 0 (a click) ...
constexpr double PulsarSweepMost = 1.2;      ///< ... and how much longer at 1 (with Dispersion squared)
constexpr float  PulsarLevel = 1.4f;         ///< the pulses against a voice (VoiceLevel)
constexpr float  MeteorLevel = 1.4f;         ///< a meteor's echo against a voice
constexpr double MeteorCentre = 84.0;        ///< MIDI: the echoes' register at Register 0 (C6)
constexpr float  PrimordialLevel = 0.45f;    ///< the primordial sound against a voice
/// The acoustic peaks of the microwave background's power spectrum (multipoles about 220, 537, 813, 1120, 1450, 1790)
/// as ratios to the first, and their heights (the square roots of D_l: 5700, 2600, 2500, 1200, 800, 380 uK^2)
constexpr double PrimRatio[6] = { 1.0, 2.44, 3.70, 5.09, 6.59, 8.14 };
constexpr double PrimHeight[6] = { 1.0, 0.68, 0.66, 0.46, 0.37, 0.26 };   ///< (see PrimRatio)
constexpr double PrimPlateau = 0.4;        ///< the Sachs-Wolfe plateau under the first peak, against it
constexpr float  RingLevel = 1.25f;        ///< a collision against a voice
/// The first modes of a small ice grain, inharmonic, as ratios to its lowest, their shares of a collision, and how
/// much shorter each rings than the lowest
constexpr float RingRatio[4] = { 1.0f, 1.55f, 2.08f, 2.6f };
constexpr float RingShare[4] = { 1.0f, 0.55f, 0.35f, 0.25f };   ///< (see RingRatio)

/**
 * @brief An RBJ band pass (its peak at 0 dB) and the gain that brings white noise through it to `height` of its own
 *        level: the band's share of the noise's power is about pi f / (Q fs).
 * @param[in]  f       its centre, Hz
 * @param[in]  q       its Q
 * @param[in]  fs      the sample rate
 * @param[in]  height  the level wanted, against the noise's
 * @param[out] b0      the band pass's b0 (b2 is -b0, b1 is 0)
 * @param[out] a1      its a1
 * @param[out] a2      its a2
 * @return the gain
 */
float bandFor( double f, double q, double fs, double height, float &b0, float &a1, float &a2 )
{
    if ( f >= 0.45 * fs || f <= 10.0 )
    {
        b0 = a1 = a2 = 0.0f;
        return 0.0f;
    }
    const double w = TwoPiD * f / fs, alpha = std::sin( w ) / ( 2.0 * q );
    b0 = static_cast<float>( alpha / ( 1.0 + alpha ) );
    a1 = static_cast<float>( -2.0 * std::cos( w ) / ( 1.0 + alpha ) );
    a2 = static_cast<float>( ( 1.0 - alpha ) / ( 1.0 + alpha ) );
    return static_cast<float>( height / std::sqrt( PiD * f / ( q * fs ) ) );
}

}   // namespace

int Engine::chordNoteNear( double around )
{
    int       chord[ClusterBrain::Slots], more[ClusterBrain::Slots];
    float     vels[ClusterBrain::Slots];
    int       n = m_brain.soundingNotes( chord, vels );
    const int n2 = m_blk.m_brain2 ? m_brain2.soundingNotes( more, vels ) : 0;
    for ( int k = 0; k < n2 && n < ClusterBrain::Slots; ++k ) chord[n++] = more[k];
    const int pc = n > 0 ? ( ( chord[m_skyRng.below( n )] % 12 ) + 12 ) % 12 : ( ( m_rootPc % 12 ) + 12 ) % 12;
    const int base = static_cast<int>( std::floor( around ) );
    int       note = base - ( ( base - pc ) % 12 + 12 ) % 12;   // the pitch class at or under the register ...
    if ( around - note > 6.0 ) note += 12;                       // ... or over it, whichever is nearer
    return std::clamp( note, 0, 127 );
}

void Engine::renderPulsar( float *L, float *R, int n )
{
    const float level = std::clamp( cur( ParamIdE::PULSAR ), 0.0f, 1.0f );
    bool        any = false;
    for ( const PulsarSweep &p : m_pulses ) any = any || p.m_on;
    if ( level <= 0.0f && !any ) return;
    const double fs = static_cast<double>( m_cfg.m_sampleRate ), dt = n / fs;
    double       period = std::clamp( static_cast<double>( cur( ParamIdE::PULSAR_PERIOD ) ), 0.02, 4.0 );
    if ( cur( ParamIdE::PULSAR_TUNE ) >= 0.5f )
    {   // the octave of the root (the one from C2) nearest the beam's rate: a fast pulsar hums on the chord
        const double root = frequencyOf( 36 + ( ( m_rootPc % 12 ) + 12 ) % 12 );
        period = 1.0 / ( root * std::exp2( std::round( std::log2( 1.0 / ( period * root ) ) ) ) );
    }
    const double dm = std::clamp( static_cast<double>( cur( ParamIdE::PULSAR_DM ) ), 0.0, 1.0 );
    const double len = PulsarSweepLeast + PulsarSweepMost * dm * dm;
    const float  nulling = std::clamp( cur( ParamIdE::PULSAR_NULLING ), 0.0f, 1.0f );
    // the interstellar scintillation: the pulses' level wanders over some seconds
    m_pulsarScint += static_cast<float>( -m_pulsarScint * dt / 6.0 +
                                         std::sqrt( 2.0 * dt / 6.0 ) * 1.7320508 * m_skyRng.bipolar() );
    const float scint = std::exp( 0.5f * std::clamp( m_pulsarScint, -2.0f, 2.0f ) );
    // sweeps that overlap add their powers: each the softer
    const float  k = static_cast<float>( PulsarLevel * VoiceLevel / std::sqrt( std::max( 1.0, len / period ) ) );
    const double top2 = 1.0 / ( PulsarTop * PulsarTop ), span2 = 1.0 / ( PulsarBottom * PulsarBottom ) - top2;
    for ( int s = 0; s < n; ++s )
    {
        if ( level > 0.0f && ( m_pulsarPhase += 1.0 / ( period * fs ) ) >= 1.0 )
        {
            m_pulsarPhase -= 1.0;
            if ( m_skyRng.uniform() >= 0.5f * nulling )   // a pulse the beam leaves out now and then
            {
                PulsarSweep *slot = &m_pulses[0];
                for ( PulsarSweep &p : m_pulses )
                {
                    if ( !p.m_on )
                    {
                        slot = &p;
                        break;
                    }
                    if ( p.m_t > slot->m_t ) slot = &p;   // all sounding: the oldest gives way
                }
                const float jitter = std::exp( 0.6f * nulling * ( m_skyRng.bipolar() + m_skyRng.bipolar() ) );
                *slot = PulsarSweep{ true, 0.0, len, 0.0, level * jitter * scint };
            }
        }
        float v = 0.0f;
        for ( PulsarSweep &p : m_pulses )
        {
            if ( !p.m_on ) continue;
            if ( p.m_t >= p.m_len )
            {
                p.m_on = false;
                continue;
            }
            // t(f) = len (f^-2 - top^-2) / (bottom^-2 - top^-2): the highs first, the lows drawn out
            const double u = p.m_t / p.m_len, q = top2 + u * span2, f = 1.0 / std::sqrt( q );
            p.m_phase += TwoPiD * f / fs;
            if ( p.m_phase > TwoPiD ) p.m_phase -= TwoPiD;
            // a millisecond in, its last tenth out; f^0.3 so the lows, where it lingers, do not drown the rest
            const double env = std::min( 1.0, p.m_t * 1000.0 ) * std::min( 1.0, ( 1.0 - u ) * 10.0 ) *
                               std::pow( q * 1.0e6, -0.15 );
            v += p.m_amp * static_cast<float>( env * std::sin( p.m_phase ) );
            p.m_t += 1.0 / fs;
        }
        v *= k;
        L[s] += v * ( 1.0f - m_pulsarPan ) * 0.5f;
        R[s] += v * ( 1.0f + m_pulsarPan ) * 0.5f;
    }
}

void Engine::renderMeteors( float *L, float *R, int n )
{
    const float level = std::clamp( cur( ParamIdE::METEORS ), 0.0f, 1.0f );
    bool        any = false;
    for ( const MeteorEcho &m : m_meteors ) any = any || m.m_on;
    if ( level <= 0.0f && !any ) return;
    const double fs = static_cast<double>( m_cfg.m_sampleRate ), dt = n / fs;
    if ( level > 0.0f )
    {
        // a shower comes in swells: a slow walk of unit spread, Shower deep, its mean rate kept (e^(a x - a^2 / 2))
        const float shower = 1.2f * std::clamp( cur( ParamIdE::METEOR_SHOWER ), 0.0f, 1.0f );
        m_meteorShower += static_cast<float>( -m_meteorShower * dt / 40.0 +
                                              std::sqrt( 2.0 * dt / 40.0 ) * 1.7320508 * m_skyRng.bipolar() );
        const float rate = std::max( 0.1f, cur( ParamIdE::METEOR_RATE ) ) *
                           std::exp( shower * std::clamp( m_meteorShower, -2.5f, 2.5f ) - 0.5f * shower * shower );
        if ( ( m_meteorWait -= static_cast<float>( dt ) ) <= 0.0f )
        {
            m_meteorWait = -60.0f / rate * std::log( std::max( 1.0e-6f, m_skyRng.uniform() ) );
            MeteorEcho *slot = &m_meteors[0];
            for ( MeteorEcho &m : m_meteors )
            {
                if ( !m.m_on )
                {
                    slot = &m;
                    break;
                }
                if ( m.m_t > slot->m_t ) slot = &m;
            }
            // its carrier a note of the chord, within an octave of the register; the head's Doppler falling onto it;
            // a share of them overdense -- a trail that holds, ripples as it forms, drifts with the wind
            const float  trail = std::clamp( cur( ParamIdE::METEOR_TRAIL ), 0.0f, 1.0f );
            const double around =
                MeteorCentre + 12.0 * cur( ParamIdE::METEOR_PITCH ) + 12.0 * ( m_skyRng.uniform() - 0.5 );
            const bool over = m_skyRng.uniform() < trail;
            MeteorEcho m;
            m.m_on = true;
            m.m_f = frequencyOf( chordNoteNear( around ) );
            m.m_head = 0.04 + 0.25 * m_skyRng.uniform();
            m.m_doppler = 0.02 + 0.08 * m_skyRng.uniform();
            m.m_hold = over ? 0.5 + ( 1.5 + 6.0 * trail ) * m_skyRng.uniform() : 0.0;
            m.m_tau = over ? 0.4 + 0.8 * m_skyRng.uniform() : 0.06 + 0.3 * m_skyRng.uniform();
            m.m_drift = over ? 0.003 * m_skyRng.bipolar() : 0.0;   // five cents at most
            m.m_amp = level * ( 0.35f + 0.65f * m_skyRng.uniform() );
            m.m_pan = 0.7f * m_skyRng.bipolar();
            *slot = m;
        }
    }
    const float k = MeteorLevel * VoiceLevel;
    for ( int s = 0; s < n; ++s )
    {
        float l = 0.0f, r = 0.0f;
        for ( MeteorEcho &m : m_meteors )
        {
            if ( !m.m_on ) continue;
            double f = m.m_f, a;
            if ( m.m_t < m.m_head )
            {   // the head echo: its Doppler falling onto the carrier, growing as it nears
                const double u = m.m_t / m.m_head;
                f *= 1.0 + m.m_doppler * ( 1.0 - u ) * ( 1.0 - u );
                a = std::min( 1.0, m.m_t * 200.0 ) * ( 0.3 + 0.7 * u );
            }
            else
            {
                const double t = m.m_t - m.m_head;
                if ( t < m.m_hold )
                {   // an overdense trail: Fresnel's ripple as it forms, a slow fading, the wind's drift
                    a = 1.0 + 0.4 * std::exp( -t / 0.25 ) * std::cos( TwoPiD * 6.0 * std::sqrt( t ) ) +
                        0.15 * std::sin( TwoPiD * 0.7 * t );
                    f *= 1.0 + m.m_drift * t / m.m_hold;
                }
                else
                {
                    const double after = t - m.m_hold;
                    if ( after > 6.0 * m.m_tau )
                    {
                        m.m_on = false;
                        continue;
                    }
                    a = std::exp( -after / m.m_tau );
                    if ( m.m_hold > 0.0 ) f *= 1.0 + m.m_drift;
                }
            }
            m.m_phase += TwoPiD * f / fs;
            if ( m.m_phase > TwoPiD ) m.m_phase -= TwoPiD;
            const float v = m.m_amp * static_cast<float>( a * std::sin( m.m_phase ) );
            l += v * ( 1.0f - m.m_pan ) * 0.5f;
            r += v * ( 1.0f + m.m_pan ) * 0.5f;
            m.m_t += 1.0 / fs;
        }
        L[s] += k * l;
        R[s] += k * r;
    }
}

void Engine::renderPrimordial( float *L, float *R, int n )
{
    const float  level = std::clamp( cur( ParamIdE::PRIMORDIAL ), 0.0f, 1.0f );
    const double fs = static_cast<double>( m_cfg.m_sampleRate ), dt = n / fs;
    // the level glides (half a second): switched off, it does not break off
    m_primLevel += ( level - m_primLevel ) * static_cast<float>( 1.0 - std::exp( -dt / 0.5 ) );
    if ( level <= 0.0f && m_primLevel < 1.0e-4f )
    {
        m_primLevel = 0.0f;
        return;
    }
    // Two layers half an epoch apart, each falling from Expansion's two octaves over the root (the octave from C3)
    // onto it and fading in and out as it falls (sin^2): the roar sinks for ever and never jumps.
    const double epoch = std::clamp( static_cast<double>( cur( ParamIdE::PRIMORDIAL_TIME ) ), 20.0, 600.0 );
    const double fall = std::clamp( static_cast<double>( cur( ParamIdE::PRIMORDIAL_FALL ) ), 0.0, 1.0 );
    const double peaks = std::clamp( static_cast<double>( cur( ParamIdE::PRIMORDIAL_PEAKS ) ), 0.0, 1.0 );
    const double q = 1.0 + 9.0 * peaks * peaks;
    const double root = frequencyOf( 48 + ( ( m_rootPc % 12 ) + 12 ) % 12 );
    m_primClock = std::fmod( m_primClock + dt / epoch, 1.0 );
    float w[2], low[2], lowGain[2];
    for ( int layer = 0; layer < 2; ++layer )
    {
        const double u = std::fmod( m_primClock + 0.5 * layer, 1.0 );
        const double s = std::sin( PiD * u );
        w[layer] = static_cast<float>( s * s );
        const double f1 = root * std::exp2( 2.0 * fall * ( 1.0 - u ) );
        for ( int b = 0; b < 6; ++b )
        {
            PrimordialBand &band = m_primBands[static_cast<size_t>( 6 * layer + b )];
            band.m_gain = bandFor( f1 * PrimRatio[b], q, fs, PrimHeight[b], band.m_b0, band.m_a1, band.m_a2 );
        }
        // the plateau: a one-pole low pass at half the first peak, its noise brought to PrimPlateau
        const double a = std::exp( -TwoPiD * 0.5 * f1 / fs );
        low[layer] = static_cast<float>( a );
        lowGain[layer] = static_cast<float>( PrimPlateau / std::sqrt( ( 1.0 - a ) / ( 1.0 + a ) ) * ( 1.0 - a ) );
    }
    double norm = 0.0;
    for ( double h : PrimHeight ) norm += h * h;
    norm = std::sqrt( norm + PrimPlateau * PrimPlateau );
    const float k = static_cast<float>( PrimordialLevel * VoiceLevel / norm * 1.7320508 );   // the noise's 1 / RMS
    for ( int s = 0; s < n; ++s )
    {
        float out[2] = {};
        for ( int c = 0; c < 2; ++c )
        {
            const float x = m_skyRng.bipolar();   // each ear its own noise: the roar is wide
            for ( int layer = 0; layer < 2; ++layer )
            {
                float y = 0.0f;
                for ( int b = 0; b < 6; ++b )
                {
                    PrimordialBand &band = m_primBands[static_cast<size_t>( 6 * layer + b )];
                    if ( band.m_gain <= 0.0f ) continue;
                    float      *z = band.m_z[c];
                    const float o = band.m_b0 * x + z[0];
                    z[0] = -band.m_a1 * o + z[1];
                    z[1] = -band.m_b0 * x - band.m_a2 * o;
                    y += band.m_gain * o;
                }
                m_primLow[layer][c] = low[layer] * m_primLow[layer][c] + lowGain[layer] * x;
                out[c] += w[layer] * ( y + m_primLow[layer][c] );
            }
        }
        L[s] += k * m_primLevel * out[0];
        R[s] += k * m_primLevel * out[1];
    }
}

void Engine::renderRings( float *L, float *R, float *farL, float *farR, int n )
{
    const float level = std::clamp( cur( ParamIdE::RINGS ), 0.0f, 1.0f );
    bool        any = false;
    for ( const RingHit &h : m_hits ) any = any || h.m_on;
    if ( level <= 0.0f && !any ) return;
    const double fs = static_cast<double>( m_cfg.m_sampleRate ), dt = n / fs;
    if ( !m_clumpsSet )
    {   // the ring's clumps: each at its radius, somewhere round
        for ( RingClump &c : m_clumps )
            c = RingClump{ TwoPiD * m_skyRng.uniform(), m_skyRng.uniform(), 0.3f + 0.7f * m_skyRng.uniform() };
        m_clumpsSet = true;
    }
    // Kepler's shear: the outer edge once round in 150 s at Shear 0 and 15 s at 1; the inner edge eight times faster
    const double shear = std::clamp( static_cast<double>( cur( ParamIdE::RING_SHEAR ) ), 0.0, 1.0 );
    const double outer = TwoPiD / ( 150.0 - 135.0 * shear );
    for ( RingClump &c : m_clumps )
        c.m_angle = std::fmod( c.m_angle + outer * std::pow( 0.25 + 0.75 * c.m_radius, -1.5 ) * dt, TwoPiD );
    if ( level > 0.0f )
    {
        const double density = std::max( 0.5, static_cast<double>( cur( ParamIdE::RING_DENSITY ) ) );
        const float  clumps = std::clamp( cur( ParamIdE::RING_CLUMPS ), 0.0f, 1.0f );
        const float  size = std::clamp( cur( ParamIdE::RING_SIZE ), 0.0f, 1.0f );
        float        total = 0.0f;
        for ( const RingClump &c : m_clumps ) total += c.m_weight;
        m_ringWait -= dt;
        for ( int guard = 0; m_ringWait <= 0.0 && guard < 64; ++guard )
        {
            m_ringWait += -std::log( std::max( 1.0e-6, static_cast<double>( m_skyRng.uniform() ) ) ) / density;
            // in a clump (Clumps of them) or anywhere round; its place heard: the side by the sine, behind farther
            double angle = TwoPiD * m_skyRng.uniform();
            if ( m_skyRng.uniform() < clumps )
            {
                float pick = m_skyRng.uniform() * total;
                for ( const RingClump &c : m_clumps )
                    if ( ( pick -= c.m_weight ) <= 0.0f )
                    {
                        angle = c.m_angle + 0.15 * m_skyRng.bipolar();
                        break;
                    }
            }
            RingHit *slot = &m_hits[0];
            for ( RingHit &h : m_hits )
            {
                if ( !h.m_on )
                {
                    slot = &h;
                    break;
                }
                if ( h.m_left < slot->m_left ) slot = &h;   // all ringing: the nearest to its end gives way
            }
            // its grain's lowest mode a note of the chord: high for small grains (C7 at Size 0, C5 at 1)
            const double f0 = frequencyOf( chordNoteNear( 96.0 - 24.0 * size + 6.0 * m_skyRng.bipolar() ) );
            const float  amp = level * std::exp( 0.5f * ( m_skyRng.bipolar() + m_skyRng.bipolar() ) );
            const double ring = 0.12 * ( 0.6 + 0.8 * m_skyRng.uniform() );   // s: T60 of the lowest mode
            RingHit      h;
            h.m_on = true;
            for ( int m = 0; m < 4; ++m )
            {
                const double f = f0 * RingRatio[m];
                const double r =
                    f < 0.45 * fs ? std::exp( -Ln1000D / ( ring * std::pow( RingRatio[m], -0.7 ) * fs ) ) : 0.0;
                h.m_cr[m] = static_cast<float>( r * std::cos( TwoPiD * f / fs ) );
                h.m_ci[m] = static_cast<float>( r * std::sin( TwoPiD * f / fs ) );
                h.m_re[m] = amp * RingShare[m] * ( m_skyRng.uniform() < 0.5f ? -1.0f : 1.0f );
                h.m_im[m] = 0.0f;
            }
            const double behind = 0.5 - 0.5 * std::cos( angle );
            h.m_pan = static_cast<float>( 0.9 * std::sin( angle ) );
            h.m_near = static_cast<float>( 1.0 - 0.7 * behind );
            h.m_far = static_cast<float>( 0.7 * behind );
            h.m_left = static_cast<int>( ring * fs );
            *slot = h;
        }
    }
    const float k = RingLevel * VoiceLevel;
    for ( int s = 0; s < n; ++s )
    {
        float nl = 0.0f, nr = 0.0f, fl = 0.0f, fr = 0.0f;
        for ( RingHit &h : m_hits )
        {
            if ( !h.m_on ) continue;
            if ( --h.m_left < 0 )
            {
                h.m_on = false;
                continue;
            }
            float y = 0.0f;
            for ( int m = 0; m < 4; ++m )
            {   // each mode a complex one-pole turning and dying; heard its imaginary part (from zero: no click)
                const float re = h.m_re[m] * h.m_cr[m] - h.m_im[m] * h.m_ci[m];
                h.m_im[m] = h.m_re[m] * h.m_ci[m] + h.m_im[m] * h.m_cr[m];
                h.m_re[m] = re;
                y += h.m_im[m];
            }
            const float l = y * ( 1.0f - h.m_pan ) * 0.5f, r = y * ( 1.0f + h.m_pan ) * 0.5f;
            nl += h.m_near * l;
            nr += h.m_near * r;
            fl += h.m_far * l;
            fr += h.m_far * r;
        }
        L[s] += k * nl;
        R[s] += k * nr;
        farL[s] += k * fl;
        farR[s] += k * fr;
    }
}

void Engine::stepNight( float dt )
{
    auto glide = [dt]( float &v, float want, float tau )
    {
        v += ( want - v ) * ( 1.0f - std::exp( -dt / tau ) );
        if ( want <= 0.0f && v < 1.0e-4f ) v = 0.0f;
    };

    // The night arc's sun (Phase 30): where it stands for the place and the clock, the clock running on with the time
    // rendered.
    {
        m_sunTime += dt;
        const double e = sunElevation( m_sunTime, m_latitude.load( std::memory_order_relaxed ),
                                       m_longitude.load( std::memory_order_relaxed ) );
        m_night = nightOf( e );
        m_nightLive.store( m_night, std::memory_order_relaxed );
        m_sunLive.store( static_cast<float>( e ), std::memory_order_relaxed );
    }

    // Risset's rhythm (Phase 30): five layers of a pulse an octave of tempo apart, all slowing (or quickening) an octave
    // in Time, each weighted by a bell over its place in the octaves -- the slowest fading out below as a new fastest
    // fades in above, the beats of every layer on the slowest's -- so the pulse slows for ever and never arrives (Risset's
    // eternal ritardando). The voices' gain follows it; the pulse is a source of the matrix too.
    {
        constexpr int K = 5;
        const float   depth = std::clamp( cur( ParamIdE::RISSET ), 0.0f, 1.0f );
        const float   T = std::max( cur( ParamIdE::RISSET_TIME ), 1.0f );
        const bool    quicker = cur( ParamIdE::RISSET_WAY ) >= 0.5f;
        m_rissetU += ( quicker ? -dt : dt ) / T;
        if ( m_rissetU >= 1.0f )
        {   // an octave slower: every layer is now the one below it was
            m_rissetU -= 1.0f;
            m_rissetPhase = std::fmod( 2.0 * m_rissetPhase, static_cast<double>( 1 << K ) );
        }
        else if ( m_rissetU < 0.0f )
        {   // an octave quicker: every layer is now the one above it was
            m_rissetU += 1.0f;
            m_rissetPhase *= 0.5;
        }
        const double slowest =
            cur( ParamIdE::RISSET_RATE ) * std::exp2( 1.0 - 0.5 * K );   // the middle's pulse is Rate
        m_rissetPhase += dt * slowest * std::exp2( -static_cast<double>( m_rissetU ) );
        if ( m_rissetPhase >= static_cast<double>( 1 << K ) ) m_rissetPhase -= static_cast<double>( 1 << K );
        float sum = 0.0f, weight = 0.0f;
        for ( int k = 0; k < K; ++k )
        {
            const float  pos = static_cast<float>( k ) + 1.0f - m_rissetU;
            const float  s = std::sin( Pi * pos / static_cast<float>( K ) );
            const float  w = s * s;
            const double ph = std::fmod( std::ldexp( m_rissetPhase, k ), 1.0 );
            const float  bump = 0.5f - 0.5f * static_cast<float>( std::cos( TwoPiD * ph ) );
            const float  b2 = bump * bump;
            sum += w * b2 * b2;   // sin^8: a pulse about a quarter of its period wide
            weight += w;
        }
        m_rissetPulse = weight > 0.0f ? sum / weight : 0.0f;
        m_rissetGain = depth > 0.0f ? std::clamp( 1.0f - depth + depth * 2.2f * m_rissetPulse, 0.0f, 2.0f ) : 1.0f;
    }
    m_lightning *= std::exp( -dt / 0.6f );   // the last strike's flash fading

    // The night chorus (Phase 31): scattered anew as it begins; its warmth the knob's, a few degrees cooler as the night
    // arc's night deepens (and the insects slower); its carriers pulled to the scale's pitches 200 Hz .. 12 kHz.
    {
        NightChorus &C = m_cloud.chorus();
        const float  want = cur( ParamIdE::CHORUS );
        glide( m_chorusLevel, want, 0.5f );
        C.m_on = ( want > 0.0f || m_chorusLevel > 0.0f ) ? 1 : 0;
        if ( C.m_on && !m_chorusWas ) C.m_reset = 1;
        m_chorusWas = C.m_on != 0;
        if ( C.m_on )
        {
            C.m_level = 0.6f * m_chorusLevel * VoiceLevel;
            C.m_kind =
                std::clamp( static_cast<int>( std::lround( cur( ParamIdE::CHORUS_KIND ) ) ), 0, NumChorusKinds - 1 );
            C.m_warmth =
                cur( ParamIdE::CHORUS_WARMTH ) - 3.0f * m_night * std::clamp( cur( ParamIdE::NIGHT_ARC ), 0.0f, 1.0f );
            C.m_sync = cur( ParamIdE::CHORUS_SYNC );
            C.m_tune = cur( ParamIdE::CHORUS_TUNE );
            int count = 0;
            for ( int k = 0; k < 128 && count < ChorusPitches; ++k )
            {
                const double f = frequencyOf( k );
                if ( f >= 200.0 && f < 12000.0 ) C.m_pitch[count++] = static_cast<float>( f );
            }
            C.m_pitchCount = count;
        }
    }

    // The Aeolian harp: twelve strings to the chord's pitch classes (the scale's root and fifth when nothing sounds),
    // each in the octave above 55 Hz moved by Harp Pitch, the tuning gliding (3 s) as the chord moves; their gauges
    // from thick to thin about Gauge's, so each sings another harmonic; spread across the front, near.
    {
        AeolianHarp &H = m_cloud.harp();
        const float  want = cur( ParamIdE::HARP );
        glide( m_harpLevel, want, 0.5f );
        H.m_on = ( want > 0.0f || m_harpLevel > 0.0f ) ? 1 : 0;
        if ( H.m_on && !m_harpWas )
        {
            H.m_clear = 1;
            m_harpHz.fill( 0.0f );
        }
        m_harpWas = H.m_on != 0;
        if ( H.m_on )
        {
            std::array<int, 12> pcs{};
            int                 count = 0;
            bool                seen[12] = {};
            for ( const Voice &v : m_voices )
            {
                if ( v.m_note < 0 || v.m_stealing || v.m_lastGain < 0.02f ) continue;
                seen[( ( v.m_note % 12 ) + 12 ) % 12] = true;
            }
            for ( int pc = 0; pc < 12; ++pc )
                if ( seen[pc] ) pcs[static_cast<size_t>( count++ )] = pc;
            if ( count == 0 )
            {
                pcs[0] = m_rootPc;
                pcs[1] = ( m_rootPc + 7 ) % 12;
                count = 2;
            }
            const float octave = std::exp2( cur( ParamIdE::HARP_PITCH ) );
            const float gauge = 0.4e-3f + 1.4e-3f * cur( ParamIdE::HARP_GAUGE );
            const float a = 1.0f - std::exp( -dt / 3.0f );
            for ( int k = 0; k < HarpStrings; ++k )
            {
                const int   pc = pcs[static_cast<size_t>( k % count )];
                const int   note = 33 + ( ( pc - 9 ) % 12 + 12 ) % 12;   // A1 = 55 Hz .. G#2
                const float hz = std::max( 25.0f, static_cast<float>( frequencyOf( note ) ) * octave );
                float      &g = m_harpHz[static_cast<size_t>( k )];
                g = g <= 0.0f ? hz : std::exp( std::log( g ) + a * ( std::log( hz ) - std::log( g ) ) );
                H.m_hz[k] = g;
                H.m_diameter[k] = gauge * ( 0.7f + 0.6f * static_cast<float>( k ) / ( HarpStrings - 1 ) );
                H.m_place[k] = -0.55f + 1.1f * static_cast<float>( k ) / ( HarpStrings - 1 );
            }
            H.m_level = 35.0f * m_harpLevel * VoiceLevel;   // measured: the strings at Wind 0.5 about -20 dBFS
            H.m_speed = 120.0f;   // the lattice's mean speed at Wind 0.5, about 0.05, as 6 m/s
            H.m_x = WindW / 2;
            H.m_y = WindH / 3;
        }
    }

    // Thunder: strikes as a Poisson stream (from one every two minutes to eight a minute), the first within two seconds
    // of its beginning (heard as late as it is far: three seconds a kilometre); each strike's foot at the storm's distance (a lognormal spread) in any direction, the cloud's
    // base 1.5 to 4 km up, its energy lognormal, its channel as tortuous and branched as Rumble says.
    {
        Thunder    &T = m_cloud.thunder();
        const float want = cur( ParamIdE::THUNDER );
        glide( m_thunderLevel, want, 0.5f );
        const bool wasOn = T.m_on != 0;
        T.m_on = ( want > 0.0f || m_thunderLevel > 0.0f ) ? 1 : 0;
        if ( T.m_on && !wasOn ) m_strikeIn = 0.5f + 1.5f * m_stormRng.uniform();
        if ( T.m_on )
        {
            T.m_level = 30.0f * m_thunderLevel * VoiceLevel;   // measured: a strike at 3 km peaks about -12 dBFS
            T.m_yaw = 0.0f;
            m_strikeIn -= dt;
            if ( want > 0.0f && m_strikeIn <= 0.0f )
            {
                const float perMinute = 0.5f + 7.5f * want * want;
                m_strikeIn = -std::log( std::max( 1.0e-6f, 1.0f - m_stormRng.uniform() ) ) * 60.0f / perMinute;
                auto gauss = [this]
                {
                    const float u1 = std::max( 1.0e-6f, m_stormRng.uniform() ), u2 = m_stormRng.uniform();
                    return std::sqrt( -2.0f * std::log( u1 ) ) * std::cos( TwoPi * u2 );
                };
                const float rumble = cur( ParamIdE::THUNDER_RUMBLE );
                T.m_strike = 1;
                T.m_seed = static_cast<int>( m_stormRng.next() & 0x7FFFFFFF );
                T.m_distance = std::clamp( 1000.0f * cur( ParamIdE::THUNDER_DISTANCE ) * std::exp( 0.4f * gauss() ),
                                           300.0f, 20000.0f );
                T.m_azimuth = TwoPi * m_stormRng.uniform() - Pi;
                T.m_height = 1500.0f + 2500.0f * m_stormRng.uniform();
                T.m_energy = std::exp( 0.5f * gauss() );
                T.m_tortuosity = 0.12f + 0.3f * rumble;
                T.m_branches = rumble;
                T.m_near = std::clamp( 1.0f - T.m_distance / 2500.0f, 0.05f, 0.5f );
                ++m_strikes;
                m_lastStrikeM = T.m_distance;
                m_lightning = 1.0f;   // the flash, seen at once (the thunder comes three seconds a kilometre later)
                ++m_lightningCount;   // and its sferic, for the magnetosphere's whistlers (Phase 35)
            }
        }
    }

    // The singing ice: a sheet warmed into its critical state as it begins, the cold's cracks as often as Cold says,
    // its flexural constant from its thickness, a lake of 400 m.
    {
        SingingIce &I = m_cloud.ice();
        const float want = cur( ParamIdE::ICE );
        glide( m_iceLevel, want, 0.5f );
        I.m_on = ( want > 0.0f || m_iceLevel > 0.0f ) ? 1 : 0;
        if ( I.m_on && !m_iceWas )
        {   // a sheet that has cracked for a long time
            I.m_reset = 1;
            m_cloud.setIceStress( warmIce().data() );
            m_crackIn = 0.3f * m_stormRng.uniform();
        }
        m_iceWas = I.m_on != 0;
        if ( I.m_on )
        {
            I.m_level = 1.2f * m_iceLevel * VoiceLevel;
            I.m_beta = 958.0f * cur( ParamIdE::ICE_THICKNESS );
            I.m_size = 400.0f;
            m_crackIn -= dt;
            if ( want > 0.0f && m_crackIn <= 0.0f )
            {   // the cold's cracks as a Poisson stream: 0.15 .. 6 a second
                const float perSecond = 0.15f * std::pow( 40.0f, cur( ParamIdE::ICE_COLD ) );
                m_crackIn = -std::log( std::max( 1.0e-6f, 1.0f - m_stormRng.uniform() ) ) / perSecond;
                I.m_crack = 1;
            }
        }
    }
}

/** @brief The time mirror's cells' share of what they heard, sent back (Phase 31, measured: selftest 98). */
constexpr float MirrorShare = 0.08f;
/** @brief Hz: the time mirror's recording is high-passed here (Phase 36; the room's uniform pressure, sent back on
 *         every step of a window, rose without end). */
constexpr double MirrorHighPass = 30.0;
/** @brief The wave room's output high pass (Phase 36): one pole at 10 Hz at 48 kHz, its uniform pressure kept out. */
constexpr float RoomDcPole = 0.99869f;
/**
 * @brief The time mirror's governor (Phase 36), the safety behind the high pass: the most the room's energy at its ears
 *        may be against what the voices put in (the room's level divided out; the voices' held over MirrorHold, so a
 *        chord the mirror sends back after it ended counts) before the mirror's gain is taken back -- fast
 *        (MirrorAttack), and given back slowly (MirrorRelease). The room alone stands at 1e-5 .. 5e-3 there and the
 *        mirror, high-passed, adds next to nothing on average; a small room whose walls take little still let a mode
 *        near 2 kHz run away (Glassed Hermitage, 16.10.2026), which this holds.
 */
constexpr double MirrorRunaway = 0.005;
/** @brief s: how fast the governor takes the mirror back. */
constexpr double MirrorAttack = 0.05;
/** @brief s: how slowly it gives the mirror its gain back. */
constexpr double MirrorRelease = 4.0;
/** @brief s: the energies it weighs are smoothed over this long. */
constexpr double MirrorSmooth = 0.2;
/** @brief s: what the voices put in is held this long (and falls slowly after). */
constexpr double MirrorHold = 12.0;

void Engine::stepRooms( float dt )
{
    auto glide = [dt]( float &v, float want, float tau )
    {
        v += ( want - v ) * ( 1.0f - std::exp( -dt / tau ) );
        if ( want <= 0.0f && v < 1.0e-4f ) v = 0.0f;
    };
    const int first = static_cast<int>( m_voices.size() + m_ghosts.size() );

    // The halo: its carriers given to the sounding notes, each driven at the rim from its own direction (the golden
    // angle by its note, so a chord comes in from round the circle) -- strongly for its first 0.4 s, gently while it
    // sounds -- and let ring once its note is gone, until it has died away and the carrier is free again.
    {
        Halo       &H = m_cloud.halo();
        CloudVoice &cv = m_cloud.voice( first + 2 );
        const float want = cur( ParamIdE::HALO );
        glide( m_haloGain, want, 0.5f );
        H.m_on = ( want > 0.0f || m_haloGain > 0.0f ) ? 1 : 0;
        if ( !H.m_on )
        {
            cv.m_active = 0;
            m_haloNote.fill( -1 );
        }
        else
        {
            float energy[HaloCarriers], angle[HaloCarriers], rim[HaloCarriers];
            m_cloud.haloStats( energy, angle, rim );
            float peak = 1.0e-12f;
            for ( float e : energy ) peak = std::max( peak, e );
            m_haloHeld.fill( false );
            for ( const Voice &v : m_voices )
            {
                if ( v.m_note < 0 || v.m_stealing || v.m_lastGain < 0.02f || v.m_pre > 0.0f ) continue;
                int slot = -1;
                for ( int c = 0; c < HaloCarriers && slot < 0; ++c )
                    if ( m_haloNote[static_cast<size_t>( c )] == v.m_note ) slot = c;
                if ( slot < 0 )
                {   // a free carrier, or the faintest one not held
                    float least = 1.0e30f;
                    for ( int c = 0; c < HaloCarriers; ++c )
                    {
                        const float e = m_haloNote[static_cast<size_t>( c )] < 0 ? -1.0f : energy[c];
                        if ( e < least && !m_haloHeld[static_cast<size_t>( c )] )
                        {
                            least = e;
                            slot = c;
                        }
                    }
                    if ( slot < 0 ) continue;
                    m_haloNote[static_cast<size_t>( slot )] = v.m_note;
                    m_haloAge[static_cast<size_t>( slot )] = 0.0f;
                    H.m_clear |= 1 << slot;
                    cv.m_haloHz[slot] = static_cast<float>( v.m_hz );
                    // where it is struck: the rim site nearest its direction
                    const float a = std::fmod( static_cast<float>( v.m_note ) * 2.3999632f, TwoPi ) - Pi;
                    int         best = 0;
                    float       bestD = 1.0e9f;
                    for ( int k = 0; k < m_haloRimCount; ++k )
                    {
                        float d = std::fabs( m_haloRimAngle[static_cast<size_t>( k )] - a );
                        d = std::min( d, TwoPi - d );
                        if ( d < bestD )
                        {
                            bestD = d;
                            best = m_haloRim[static_cast<size_t>( k )];
                        }
                    }
                    H.m_site[slot] = best;
                }
                m_haloHeld[static_cast<size_t>( slot )] = true;
                cv.m_haloHz[slot] = static_cast<float>( v.m_hz );   // it follows its note's glides
                H.m_drive[slot] = ( m_haloAge[static_cast<size_t>( slot )] < 0.4f ? 1.0f : 0.25f ) *
                                  std::min( 1.0f, 1.5f * v.m_lastGain );
            }
            for ( int c = 0; c < HaloCarriers; ++c )
            {
                m_haloAge[static_cast<size_t>( c )] += dt;
                if ( !m_haloHeld[static_cast<size_t>( c )] )
                {
                    H.m_drive[c] = 0.0f;
                    if ( m_haloNote[static_cast<size_t>( c )] >= 0 && m_haloAge[static_cast<size_t>( c )] > 1.0f &&
                         energy[c] < 1.0e-6f * peak )
                    {   // died away: free, silent
                        m_haloNote[static_cast<size_t>( c )] = -1;
                        cv.m_haloHz[c] = 0.0f;
                    }
                }
            }
            const float round = cur( ParamIdE::HALO_SPEED );
            const float sign = std::lround( cur( ParamIdE::HALO_TURN ) ) == 1 ? -1.0f : 1.0f;
            H.m_omega = 125.0f / std::max( round, 1.0f );   // measured: omega 10 runs round a radius of 12 in 12.5 s
            H.m_mass = sign * ( 1.0f + 1.5f * cur( ParamIdE::HALO_TOPOLOGY ) );
            H.m_disorder = 2.0f * cur( ParamIdE::HALO_DISORDER );
            H.m_damp = 1.0f / ( 1.5f * std::max( round, 1.0f ) );
            cv.m_restart = cv.m_active ? 0 : 1;
            cv.m_active = 1;
            cv.m_kind = VoiceKindE::HALO;
            cv.m_partials = HaloCarriers * HaloSites;
            cv.m_level = VoiceLevel * 3.5f;
            cv.m_gain = m_haloGain;
            cv.m_distance = 0.0f;
            cv.m_stereo = 0.0f;
            cv.m_seed = 0x48414C4Fu;
            cv.m_onset = 0;
            cv.m_harmonicLife = 0;
            cv.m_subClouds = 0;
            cv.m_grain = 0.0f;
        }
    }

    // The wave room: its size (a change clears the air), its walls, where the listener stands, the voices in it --
    // each where it stands, round in front of the listener by a direction of its own and as far as its distance.
    {
        WaveRoom   &W = m_cloud.room();
        const float want = cur( ParamIdE::WAVE_ROOM );
        glide( m_roomLevel, want, 0.5f );
        constexpr float Cell = 0.1143f;   // m: the grid at 48 kHz, a Courant number of a half
        const float     lambda = SpeedOfSound * RoomDecim / ( static_cast<float>( m_cfg.m_sampleRate ) * Cell );
        W.m_on = ( ( want > 0.0f || m_roomLevel > 0.0f ) && lambda < 0.57f ) ? 1 : 0;
        if ( W.m_on )
        {
            const float s = cur( ParamIdE::ROOM_SIZE );
            const int   nx = std::clamp( static_cast<int>( std::lround( RoomNX * s ) ), 8, RoomNX );
            const int   ny = std::clamp( static_cast<int>( std::lround( RoomNY * s ) ), 8, RoomNY );
            const int   nz = std::clamp( static_cast<int>( std::lround( RoomNZ * ( 0.5f + 0.5f * s ) ) ), 8, RoomNZ );
            if ( nx != m_roomDims[0] || ny != m_roomDims[1] || nz != m_roomDims[2] ) W.m_clear = 1;
            m_roomDims[0] = W.m_nx = nx;
            m_roomDims[1] = W.m_ny = ny;
            m_roomDims[2] = W.m_nz = nz;
            W.m_lambda2 = lambda * lambda;
            W.m_beta = 0.03f + 0.7f * cur( ParamIdE::ROOM_ABSORB );
            W.m_level = m_roomLevel * 40.0f;
            auto      cell = [&]( int x, int y, int z ) { return x + RoomNX * ( y + RoomNY * z ); };
            const int xl = nx / 2;
            const int yl = std::clamp( static_cast<int>( std::lround( ( 0.25f + 0.5f * cur( ParamIdE::ROOM_WALK ) ) *
                                                                      static_cast<float>( ny - 1 ) ) ),
                                       1, ny - 2 );
            const int zl = std::min( nz - 2, static_cast<int>( std::lround( 1.6f / Cell ) ) );
            W.m_ear[0] = cell( xl - 1, yl, zl );
            W.m_ear[1] = cell( xl + 1, yl, zl );
            W.m_srcZ = std::min( nz - 2, static_cast<int>( std::lround( 1.4f / Cell ) ) );
            // The time mirror (Phase 31): RoomMirrors cells on a ring round the listener on the sources' plane, its
            // window the knob's; it listens for a window and sends it back reversed in the next, each cell by
            // MirrorShare of what it heard (sixty-four of them, the swell measured about as loud as the sound itself).
            {
                const float mirror = cur( ParamIdE::MIRROR );
                W.m_mirrorOn = mirror > 0.0f ? 1 : 0;
                W.m_mirrorGain = MirrorShare * mirror * m_mirrorGovern;
                {   // the recording's high pass (RBJ, Q 0.707) at the room's rate
                    const double w = TwoPiD * MirrorHighPass * RoomDecim / m_cfg.m_sampleRate;
                    const double c = std::cos( w ), al = std::sin( w ) / ( 2.0 * SqrtHalfD ), a0 = 1.0 + al;
                    W.m_mirrorB0 = static_cast<float>( 0.5 * ( 1.0 + c ) / a0 );
                    W.m_mirrorA1 = static_cast<float>( -2.0 * c / a0 );
                    W.m_mirrorA2 = static_cast<float>( ( 1.0 - al ) / a0 );
                }
                W.m_mirrorLen = std::clamp( static_cast<int>( cur( ParamIdE::MIRROR_TIME ) *
                                                              static_cast<float>( m_cfg.m_sampleRate ) / RoomDecim ),
                                            64, MirrorMax );
                if ( m_mirrorPos >= W.m_mirrorLen ) m_mirrorPos = 0;
                W.m_mirrorPos = m_mirrorPos;
                W.m_mirrorBuf = m_mirrorBuf;
                m_mirrorPos += m_cfg.m_gpuBlock / RoomDecim;
                if ( m_mirrorPos >= W.m_mirrorLen )
                {
                    m_mirrorPos -= W.m_mirrorLen;
                    m_mirrorBuf ^= 1;
                }
                const float radius = 0.35f * static_cast<float>( std::min( nx, ny ) );
                for ( int k = 0; k < RoomMirrors; ++k )
                {
                    const float a = TwoPi * static_cast<float>( k ) / RoomMirrors;
                    const int   x =
                        std::clamp( static_cast<int>( std::lround( xl + radius * std::cos( a ) ) ), 1, nx - 2 );
                    const int y =
                        std::clamp( static_cast<int>( std::lround( yl + radius * std::sin( a ) ) ), 1, ny - 2 );
                    W.m_mirror[k] = cell( x, y, W.m_srcZ );
                }
            }
            int count = 0;
            for ( int i = 0; i < first && count < RoomSources; ++i )
            {
                const CloudVoice &v = m_cloud.voice( i );
                if ( !v.m_active ) continue;
                const float side = 0.8f * ( 2.0f * std::fmod( 0.618034f * static_cast<float>( i + 1 ), 1.0f ) - 1.0f );
                const float theta = side * 1.0471976f, r = ( 1.5f + 4.0f * v.m_distance ) / Cell;
                const int   x = std::clamp( static_cast<int>( std::lround( xl + r * std::sin( theta ) ) ), 1, nx - 2 );
                const int   y = std::clamp( static_cast<int>( std::lround( yl - r * std::cos( theta ) ) ), 1, ny - 2 );
                W.m_source[count] = cell( x, y, W.m_srcZ );
                W.m_voiceOf[count] = i;
                W.m_gain[count] = 1.0f;
                ++count;
            }
            W.m_count = count;
        }
    }

    // The quantum walk on the Tonnetz: twelve amplitudes on the pitch classes, each joined to its fifths and its
    // thirds (major and minor, up and down); the walk turns as e^(-i A w t), w such that between two looks the
    // phase is 0.15 .. 6 radians (Spread). Its share of moves to a neighbour does not fall steadily with it -- 79 %
    // at 0.15, 47 % at 0.5, 78 % at 2, 36 % at 4 (simulated, 4000 looks): interference, which a random walk has not. Every Look Every seconds it is looked at: the root moves to a pitch class
    // drawn by |psi|^2 -- the nearest note of it to where the root is -- and the walk is partly collapsed there (70 %),
    // so it keeps a memory of where it might have gone. A family jam's leader keeps the root: then it waits.
    {
        const float amount = cur( ParamIdE::QUANTUM );
        const bool  on = amount > 0.0f && m_bp.m_on && m_jamRoot.load( std::memory_order_relaxed ) < 0;
        const int   rootPc = ( ( m_brain.root() % 12 ) + 12 ) % 12;
        if ( on && ( !m_qwWas || rootPc != m_qwRootPc ) )
        {   // begun, or the conductor moved the root itself: the walk sees it there and goes on from it
            m_qwPsi.fill( 0.0 );
            m_qwPsi[static_cast<size_t>( 2 * rootPc )] = 1.0;
            if ( !m_qwWas ) m_qwNext = cur( ParamIdE::QUANTUM_TIME );
            m_qwRootPc = rootPc;
        }
        m_qwWas = on;
        if ( on )
        {
            const double T = std::max( 1.0f, cur( ParamIdE::QUANTUM_TIME ) );
            const double w = ( 0.15 + 5.85 * cur( ParamIdE::QUANTUM_SPREAD ) ) / T;
            // A step by the circulant's own basis: psi_hat_k *= e^(-i lambda_k w dt), lambda_k = 2 sum cos(2 pi k s / 12).
            std::array<double, 24> hat{};
            for ( int k = 0; k < 12; ++k )
                for ( int j = 0; j < 12; ++j )
                {
                    const double a = -TwoPiD * k * j / 12.0;
                    hat[2 * k] += m_qwPsi[2 * j] * std::cos( a ) - m_qwPsi[2 * j + 1] * std::sin( a );
                    hat[2 * k + 1] += m_qwPsi[2 * j] * std::sin( a ) + m_qwPsi[2 * j + 1] * std::cos( a );
                }
            for ( int k = 0; k < 12; ++k )
            {
                double l = 0.0;
                for ( int s : { 3, 4, 7 } ) l += 2.0 * std::cos( TwoPiD * k * s / 12.0 );
                const double ph = -l * w * dt, c = std::cos( ph ), sn = std::sin( ph );
                const double re = hat[2 * k] * c - hat[2 * k + 1] * sn, im = hat[2 * k] * sn + hat[2 * k + 1] * c;
                hat[2 * k] = re;
                hat[2 * k + 1] = im;
            }
            for ( int j = 0; j < 12; ++j )
            {
                double re = 0.0, im = 0.0;
                for ( int k = 0; k < 12; ++k )
                {
                    const double a = TwoPiD * k * j / 12.0;
                    re += hat[2 * k] * std::cos( a ) - hat[2 * k + 1] * std::sin( a );
                    im += hat[2 * k] * std::sin( a ) + hat[2 * k + 1] * std::cos( a );
                }
                m_qwPsi[2 * j] = re / 12.0;
                m_qwPsi[2 * j + 1] = im / 12.0;
            }
            m_qwNext -= dt;
            if ( m_qwNext <= 0.0f )
            {
                m_qwNext = static_cast<float>( T );
                double norm = 0.0;
                for ( double x : m_qwPsi ) norm += x * x;
                if ( norm > 1.0e-12 && m_qwRng.uniform() < amount )
                {
                    double u = m_qwRng.uniform() * norm;
                    int    pc = 11;
                    for ( int j = 0; j < 12; ++j )
                    {
                        u -= m_qwPsi[static_cast<size_t>( 2 * j )] * m_qwPsi[static_cast<size_t>( 2 * j )] +
                             m_qwPsi[static_cast<size_t>( 2 * j + 1 )] * m_qwPsi[static_cast<size_t>( 2 * j + 1 )];
                        if ( u <= 0.0 )
                        {
                            pc = j;
                            break;
                        }
                    }
                    const double amp = std::sqrt(
                        m_qwPsi[static_cast<size_t>( 2 * pc )] * m_qwPsi[static_cast<size_t>( 2 * pc )] +
                        m_qwPsi[static_cast<size_t>( 2 * pc + 1 )] * m_qwPsi[static_cast<size_t>( 2 * pc + 1 )] );
                    for ( double &x : m_qwPsi ) x *= std::sqrt( 0.3 / norm );
                    if ( amp > 0.0 )
                    {   // partly collapsed onto what was found, its phase kept
                        m_qwPsi[static_cast<size_t>( 2 * pc )] += std::sqrt( 0.7 ) *
                                                                  m_qwPsi[static_cast<size_t>( 2 * pc )] /
                                                                  ( amp * std::sqrt( 0.3 / norm ) );
                        m_qwPsi[static_cast<size_t>( 2 * pc + 1 )] += std::sqrt( 0.7 ) *
                                                                      m_qwPsi[static_cast<size_t>( 2 * pc + 1 )] /
                                                                      ( amp * std::sqrt( 0.3 / norm ) );
                    }
                    double n2 = 0.0;
                    for ( double x : m_qwPsi ) n2 += x * x;
                    for ( double &x : m_qwPsi ) x /= std::sqrt( std::max( n2, 1.0e-30 ) );
                    if ( pc != rootPc )
                    {
                        const int r = m_brain.root();
                        int       best = r, bestDist = 99;
                        for ( int d = -6; d <= 6; ++d )
                            if ( ( ( ( r + d ) % 12 ) + 12 ) % 12 == pc && std::abs( d ) < bestDist )
                            {
                                bestDist = std::abs( d );
                                best = r + d;
                            }
                        m_brain.setRoot( std::clamp( best, 0, 127 ) );
                        m_qwLastStep = ( ( pc - rootPc ) % 12 + 12 ) % 12;
                        m_qwRootPc = pc;
                        ++m_qwMoves;
                    }
                }
            }
        }
    }
}

void Engine::captureGhost( int i )
{
    // Where it goes: a free place; else the one already making room for a ghost before (it takes this newer one
    // instead); else the faintest. A place whose ghost still sounds is not restarted at once (27.11.2026): its
    // partials would stop between two samples. With all places taken -- the near events' Sequence lets a note go every
    // half second, under a Memory Time of minutes -- every let-go cut a ghost still sounding, a tick at the block's
    // edge each time (nah_sequenz.wav). It fades out over GhostFade, and the new ghost begins after it.
    size_t slot = m_ghosts.size();
    for ( size_t g = 0; g < m_ghosts.size() && slot == m_ghosts.size(); ++g )
        if ( !m_ghosts[g].m_on ) slot = g;
    for ( size_t g = 0; g < m_ghosts.size() && slot == m_ghosts.size(); ++g )
        if ( m_ghosts[g].m_hasNext ) slot = g;
    if ( slot == m_ghosts.size() )
    {
        slot = 0;
        for ( size_t g = 1; g < m_ghosts.size(); ++g )
            if ( m_ghosts[g].m_env < m_ghosts[slot].m_env ) slot = g;
    }
    Ghost &g = m_ghosts[slot];
    CloudVoice base = m_cloud.voice( i );
    base.m_releaseAt = -1.0f;   // a ghost is held: its motion loops on
    const std::uint32_t seed = static_cast<std::uint32_t>( m_ghostRng.next() ) | 1u;
    const float         life = std::max( 1.0f, cur( ParamIdE::MEMORY_TIME ) );
    const float         bloom = std::max( 0.05f, cur( ParamIdE::MEMORY_BLOOM ) );
    if ( g.m_on && g.m_env * g.m_fade > 1.0e-4f )
    {   // it sounds: it makes room first
        g.m_hasNext = true;
        g.m_nextBase = base;
        g.m_nextSeed = seed;
        g.m_nextLife = life;
        g.m_nextBloom = bloom;
        return;
    }
    g.m_base = base;
    g.m_on = true;
    g.m_restart = true;
    g.m_seed = seed;
    g.m_age = 0.0f;
    g.m_life = life;
    g.m_bloom = bloom;
    g.m_env = 0.0f;
    g.m_fade = 1.0f;
    g.m_hasNext = false;
}

void Engine::setJamHeard( const double *hz, int n )
{
    JamSet set;
    set.m_count = hz != nullptr ? std::clamp( n, 0, ClusterBrain::HeardMax ) : 0;
    for ( int k = 0; k < set.m_count; ++k ) set.m_hz[k] = static_cast<float>( hz[k] );
    bool same = set.m_count == m_jamHeardPosted.m_count;
    for ( int k = 0; k < set.m_count && same; ++k ) same = set.m_hz[k] == m_jamHeardPosted.m_hz[k];
    if ( same && !m_jamHeardDirty ) return;
    m_jamHeardPosted = set;
    m_jamHeardDirty = !m_jamHeardRing.push( set );   // full: tried again with the next call
}

int Engine::conductorNotes( float *hz, int cap ) const
{
    double    one[2 * ClusterBrain::Slots];
    int       n = 0;
    const int got1 =
        m_brain.soundingHz( one, 2 * ClusterBrain::Slots, [this]( int note ) { return heldHz( note, 1, false ); } );
    for ( int i = 0; i < got1 && n < cap; ++i ) hz[n++] = static_cast<float>( one[i] );
    if ( m_blk.m_brain2 )
    {
        const int got2 =
            m_brain2.soundingHz( one, 2 * ClusterBrain::Slots, [this]( int note ) { return heldHz( note, 2, false ); } );
        for ( int i = 0; i < got2 && n < cap; ++i ) hz[n++] = static_cast<float>( one[i] );
    }
    return n;
}

int Engine::jamNotes( float *hz, int cap )
{
    m_jamOutRing.popNewest( m_jamOutLast );
    const int n = std::min( cap, m_jamOutLast.m_count );
    for ( int k = 0; k < n; ++k ) hz[k] = m_jamOutLast.m_hz[k];
    return n;
}

void Engine::stepConductors( double dt )
{
    stepCast();   // the cast's guests (plan M1), before any note of this step chooses its sound
    const bool step = cur( ParamIdE::AUTO_STEP ) >= 0.5f;
    if ( ( step && !m_stepWas ) | m_stepAsked.exchange( false, std::memory_order_relaxed ) ) m_brain.requestStep();
    m_stepWas = step;
    if ( m_fillAsked.exchange( false, std::memory_order_relaxed ) )
    {
        if ( m_bp.m_on ) m_brain.requestFill();
        if ( m_blk.m_brain2 ) m_brain2.requestFill();
    }
    updateLight();
    m_bp.m_light = m_lightOn ? m_light : nullptr;
    m_bp2.m_light = m_bp.m_light;
    // A key's pitch as each conductor's own notes sound (setHoldPitch: a note kept at its pitch answers with that
    // pitch; off, both are frequencyOf).
    auto freqOf = [this]( int note ) { return heldHz( note, 1, false ); };
    auto freqOf2 = [this]( int note ) { return heldHz( note, 2, false ); };
    // the two conductors hear each other (19.11.2026, as in Noctuary): each weighs its choices against the other's notes
    m_brain.listenTo( m_blk.m_brain2 ? &m_brain2 : nullptr, freqOf2 );
    {   // the family jam's leader, when a follower hears it (plan E3): its notes as further notes of another
        JamSet heard;
        if ( m_jamHeardRing.popNewest( heard ) )
        {
            m_jamHeardCount = heard.m_count;
            for ( int k = 0; k < heard.m_count; ++k ) m_jamHeard[k] = static_cast<double>( heard.m_hz[k] );
        }
    }
    m_brain.hearAlso( m_jamHeard, m_jamHeardCount );
    // Both hear the floor they stand on (24.12.2026): the foundation and its octave as they sound, and as the root wants
    // them -- a minor second or ninth over either is out. (The fifth gives way by itself, updateFoundation().)
    double floorHz[ClusterBrain::FloorMax];
    auto   hearFloor = [this, &floorHz]( ClusterBrain &brain )
    {
        const int want = wantedFoundation();
        const int notes[] = { m_foundationNote, m_floorOctaveNote, want,
                              want >= 0 && m_spreadOctaveHold ? spreadNote( want, 12 ) : -1 };
        int       n = 0;
        for ( int note : notes )
            if ( note >= 0 ) floorHz[n++] = frequencyOf( note );
        brain.hearFloor( floorHz, n );
    };
    hearFloor( m_brain );
    // Under a near sequence the first conductor takes twice as long between its events (Noctuary's bpSlow).
    const BrainParams *bpNow = &m_bp;
    BrainParams        bpSlow;
    if ( m_nearLayer.sequenceRunning() )
    {
        bpSlow = m_bp;
        bpSlow.m_rateSeconds *= 2.0f;
        bpNow = &bpSlow;
    }
    m_brain.update( dt, *bpNow, -1, freqOf,
                    [this]( const BrainEvent &e )
                    {
                        if ( e.m_type == BrainEvent::TypeE::NOTE_ON )
                            startNote( e.m_note, e.m_velocity, brainDistance(), 1, 0 );
                        else
                            stopNote( e.m_note, 1 );
                    } );
    // The family jam: a follower's conductor keeps its root on the leader's pitch class, the nearest
    // note of it (Noctuary's way: its tuning stays its own).
    if ( const int jr = m_jamRoot.load( std::memory_order_relaxed );
         jr >= 0 && ( ( m_brain.root() % 12 ) + 12 ) % 12 != jr )
    {
        const int r = m_brain.root();
        int       best = r, bestDist = 99;
        for ( int d = -6; d <= 6; ++d )
            if ( ( ( ( r + d ) % 12 ) + 12 ) % 12 == jr && std::abs( d ) < bestDist )
            {
                bestDist = std::abs( d );
                best = r + d;
            }
        m_brain.setRoot( std::clamp( best, 0, 127 ) );
    }
    stepPedal( static_cast<float>( dt ) );
    updateFoundation();
    m_brain2.setRoot( std::clamp( m_brain.root() + m_blk.m_brain2Interval, 0, 127 ) );
    m_brain2.listenTo( &m_brain, freqOf );
    m_brain2.followFrame( &m_brain );   // the second conductor keeps to the first one's chord (25.11.2026)
    m_brain2.hearAlso( m_jamHeard, m_jamHeardCount );
    hearFloor( m_brain2 );
    m_brain2.update( dt, m_bp2, -1, freqOf2,
                     [this]( const BrainEvent &e )
                     {
                         if ( e.m_type == BrainEvent::TypeE::NOTE_ON )
                             startNote( e.m_note, e.m_velocity,
                                        m_blk.m_brain2Depth * ( 0.85f + 0.15f * m_rng.uniform() ), 2, 0 );
                         else
                             stopNote( e.m_note, 2 );
                     } );
    m_brainRoot.store( m_brain.root(), std::memory_order_relaxed );
    if ( m_jamLead.load( std::memory_order_relaxed ) )
    {   // the family jam's leader (plan E3): what both conductors sound, for the plugin to send when it changed
        JamSet set;
        set.m_count = conductorNotes( set.m_hz, ClusterBrain::HeardMax );
        bool same = set.m_count == m_jamOutPosted.m_count;
        for ( int k = 0; k < set.m_count && same; ++k ) same = set.m_hz[k] == m_jamOutPosted.m_hz[k];
        if ( !same || m_jamOutDirty )
        {
            m_jamOutPosted = set;
            m_jamOutDirty = !m_jamOutRing.push( set );
        }
    }
    {   // the conductor's countdown and the foundation, for the panel
        const double next = m_brain.untilNext();
        if ( next > m_conductorWas + 0.5 )
            m_conductorSpan.store( static_cast<float>( next ), std::memory_order_relaxed );
        m_conductorWas = next;
        m_conductorNext.store( static_cast<float>( next ), std::memory_order_relaxed );
        m_foundationView.store( m_foundationNote, std::memory_order_relaxed );
    }
}

void Engine::renderBlock()
{
    if ( m_cardOver )
    {
        renderWithoutCard();
        return;
    }
    const NoDenormals noDenormals;
    LARGE_INTEGER     qpcStart;
    QueryPerformanceCounter( &qpcStart );
    const int          G = m_cfg.m_gpuBlock;
    const double       dt = G / m_cfg.m_sampleRate;
    const float        dtf = static_cast<float>( dt );
    const std::int64_t pos = m_renderPos.load( std::memory_order_relaxed );
    readParams();
    {   // The layers' mixer (18.12.2026, setLayerMix): Mute silences a layer, a Solo every layer that is not one; Mute
        // wins. Each gain walks to where it should be in a straight line over MixFadeSec; the block ramps across.
        const unsigned mute = m_mixMute.load( std::memory_order_relaxed ),
                       solo = m_mixSolo.load( std::memory_order_relaxed );
        const float    step = static_cast<float>( dt / MixFadeSec );
        for ( int k = 0; k < NumMixLayers; ++k )
        {
            const bool  muted = ( ( mute >> k ) & 1u ) != 0u, soloed = ( ( solo >> k ) & 1u ) != 0u;
            const float want = muted || ( solo != 0u && !soloed ) ? 0.0f : 1.0f;
            m_mixFrom[k] = m_mixGain[k];
            m_mixGain[k] = want > m_mixGain[k] ? std::min( want, m_mixGain[k] + step )
                                               : std::max( want, m_mixGain[k] - step );
        }
    }
    refreshSpectrum();
    refreshScale();
    refreshLandscape();
    {   // the scale for the panel: four octaves of keys folded into one over the root, the same pitch once
        const double ref = m_blk.m_refPitch;
        const int    rootNote = 60 + m_rootPc;
        const double f0 = ref * std::pow( 2.0, ( rootNote - 69 ) / 12.0 );
        float        cents[48];
        int          n = 0;
        for ( int k = 0; k < 48 && f0 > 0.0; ++k )
        {
            const double hz = scaleFrequency( m_scale, rootNote - 12 + k, rootNote, ref, m_snapKeys );
            if ( !( hz > 0.0 ) || !std::isfinite( hz ) )
                continue;   // a scale that has no pitch there: nothing to draw (and no NaN for the sort)
            double c = std::fmod( 1200.0 * std::log2( hz / f0 ), 1200.0 );
            if ( !std::isfinite( c ) ) continue;
            if ( c < 0.0 ) c += 1200.0;
            if ( c > 1199.5 ) c = 0.0;
            bool seen = false;
            for ( int j = 0; j < n && !seen; ++j ) seen = std::fabs( cents[j] - c ) < 1.0;
            if ( !seen ) cents[n++] = static_cast<float>( c );
        }
        std::sort( cents, cents + n );
        for ( int i = 0; i < n; ++i )
            m_viewScale[static_cast<size_t>( i )].store( cents[i], std::memory_order_relaxed );
        m_viewScaleCount.store( n, std::memory_order_relaxed );
        m_viewRootHz.store( static_cast<float>( f0 ), std::memory_order_relaxed );
        // Every key's pitch, anew only when what tunes it changed.
        const double key[5] = { static_cast<double>( m_scaleChoice ), static_cast<double>( m_rootPc ), ref,
                                static_cast<double>( m_blk.m_purity ), m_snapKeys ? 1.0 : 0.0 };
        if ( !std::equal( std::begin( key ), std::end( key ), std::begin( m_noteHzKey ) ) )
        {
            std::copy( std::begin( key ), std::end( key ), std::begin( m_noteHzKey ) );
            for ( int k = 0; k < 128; ++k )
                m_viewNoteHz[static_cast<size_t>( k )].store( static_cast<float>( frequencyOf( k ) ),
                                                              std::memory_order_relaxed );
        }
    }

    // 0. The panic (11.11.2026): the block it arrives in fades out; the next begins emptied and silent, and so every
    //    block after it until a resume -- which a note played into the silence asks for by itself.
    {
        const bool panic = m_panicAsked.exchange( false, std::memory_order_acquire );
        const bool resume = m_resumeAsked.exchange( false, std::memory_order_acquire );
        const int  was = m_halt;
        if ( panic )
        {   // (again while it holds: what was about to wake it is cancelled)
            if ( was == 0 ) m_halt = 1;
            m_resumeLater = false;
        }
        else if ( resume && was != 0 )
            m_resumeLater = true;
        if ( was == 1 )
        {   // the fade's block is out: now everything is emptied
            purge();
            m_halt = 2;
        }
        if ( m_halt == 2 && m_resumeLater )
        {   // awake: the chord at once, as after a preset
            m_halt = 0;
            m_resumeLater = false;
            m_haltView.store( false, std::memory_order_relaxed );
            m_fillAsked.store( true, std::memory_order_relaxed );
        }
        if ( m_halt == 2 )
        {   // held: the conductors rest (their voices are gone; switched off they start nothing), and so the foundation
            m_bp.m_on = false;
            m_bp2.m_on = false;
        }
    }

    // 1. The played notes that are due, in the order they came, each on its own sample.
    drainEvents();
    for ( size_t i = 0; i < m_pending.size(); )
    {
        const Event e = m_pending[i];
        if ( e.m_stamp >= pos + G )
        {
            ++i;
            continue;
        }
        m_pending.erase( m_pending.begin() + static_cast<std::ptrdiff_t>( i ) );
        if ( e.m_stamp < pos ) m_late.fetch_add( 1, std::memory_order_relaxed );
        const int onset = static_cast<int>( std::clamp<std::int64_t>( e.m_stamp - pos, 0, G - 1 ) );
        if ( e.m_type == 0 )
            startNote( e.m_note, e.m_velocity, m_blk.m_keysDepth, 0, onset, e.m_channel );
        else if ( e.m_type == 1 )
            stopNote( e.m_note, 0, e.m_channel );
        else if ( e.m_type == 2 )
        {
            for ( const Voice &v : m_voices )
                if ( v.m_note >= 0 && v.m_source == 0 && !v.m_released ) stopNote( v.m_note, 0 );
        }
        else if ( m_halt == 0 )
        {   // All Sound Off: this block fades, the next begins emptied and plays on. What came after it waits for
            // that block (2.7 ms late), so that a note sent with it is not emptied too.
            m_halt = 1;
            m_resumeLater = true;
            break;
        }
    }

    // 2. The conductors. Step fires on the rising edge of its switch, or from autoplayStep().
    stepConductors( dt );
    stepNear( dt );   // 2b. the near layer (29.11.2026): Noctuary's scheduler on what they play

    // 3. The voices: envelope, place, frequency, colour, filter, air, motion.
    // While the sound glides, the tuning follows slowly: a new scale is reached by the partials
    // sliding into it over seconds (a tenth of the glide, at most six).
    const double glideSeconds = m_morphT < 1.0f ? std::clamp( 0.1 * m_morphLen, GlideSeconds, 6.0 ) : GlideSeconds;
    const double follow = 1.0 - std::exp( -dt / glideSeconds );
    const double tideMul =
        std::pow( 2.0, m_blk.m_tide * m_tide.update( dtf, 1.0f / ( m_blk.m_tidePeriod * 60.0f ), m_side ) / 1200.0 );
    // Self-tuning: where a harmonic of one voice nearly meets a harmonic of another (within Reach),
    // the two pull together -- weighted by their loudness, by a bell over the distance and by how low
    // the harmonics are (the beats of low ones are what is heard). Every voice moves half the way
    // its weighted mismatch asks for, at the speed Self-Tune sets (the other moves the other half),
    // and the anchor draws it back to its pitch in the scale. A chord in equal temperament settles
    // towards just intervals and gives way again at the next change; a note starts on the scale.
    {
        const float grav = cur( ParamIdE::TUNE_GRAVITY ), reach = std::max( 1.0f, cur( ParamIdE::TUNE_REACH ) ),
                    anchor = cur( ParamIdE::TUNE_ANCHOR );
        const int   nv = static_cast<int>( m_voices.size() );
        if ( grav > 0.0f )
        {
            float kLogH[9] = { 0.0f };   // log2 of where harmonics 1 .. 8 lie (both stretches)
            for ( int h = 1; h <= 8; ++h )
                kLogH[h] = std::log2(
                    partialRatio( h, m_blk.m_inharmonicB, m_blk.m_stretch, m_blk.m_horizon, m_blk.m_horizonRatio ) );
            std::array<float, 64> lb{}, moved{};
            for ( int a = 0; a < nv && a < 64; ++a )
            {
                const Voice &v = m_voices[static_cast<size_t>( a )];
                lb[static_cast<size_t>( a )] =
                    v.m_note >= 0
                        ? static_cast<float>( std::log2( ( v.m_pinHz > 0.0 ? v.m_pinHz : frequencyOf( v.m_note ) ) *
                                                         tideMul ) ) +
                              v.m_tuneCents / 1200.0f
                        : 0.0f;
            }
            const float rate = 1.0f - std::exp( -2.0f * grav * dtf );
            for ( int a = 0; a < nv && a < 64; ++a )
            {
                const Voice &va = m_voices[static_cast<size_t>( a )];
                if ( va.m_note < 0 || va.m_stealing || va.m_lastGain <= 0.0f ) continue;
                double force = 0.0, wsum = 0.0;
                for ( int b = 0; b < nv && b < 64; ++b )
                {
                    const Voice &vb = m_voices[static_cast<size_t>( b )];
                    if ( b == a || vb.m_note < 0 || vb.m_stealing || vb.m_lastGain <= 0.0f ) continue;
                    for ( int ha = 1; ha <= 8; ++ha )
                        for ( int hb = 1; hb <= 8; ++hb )
                        {
                            const float d = 1200.0f * ( lb[static_cast<size_t>( b )] + kLogH[hb] -
                                                        lb[static_cast<size_t>( a )] - kLogH[ha] );
                            if ( std::fabs( d ) >= reach ) continue;
                            const double w = static_cast<double>( va.m_lastGain ) * vb.m_lastGain *
                                             std::exp( -( d / reach ) * ( d / reach ) ) / ( ha * hb );
                            force += w * d;
                            wsum += w;
                        }
                }
                if ( wsum > 1.0e-12 ) moved[static_cast<size_t>( a )] = static_cast<float>( 0.5 * force / wsum ) * rate;
            }
            const float back = std::exp( -2.0f * anchor * dtf );
            for ( int a = 0; a < nv && a < 64; ++a )
            {
                Voice &v = m_voices[static_cast<size_t>( a )];
                v.m_tuneCents = std::clamp( ( v.m_tuneCents + moved[static_cast<size_t>( a )] ) * back, -50.0f, 50.0f );
            }
        }
        else
        {
            for ( Voice &v : m_voices ) v.m_tuneCents *= std::exp( -2.0f * dtf );   // switched off: back to the scale
        }
    }
    const MotionKindE motion = static_cast<MotionKindE>( std::clamp( m_blk.m_motion, 0, NumMotions - 1 ) );
    // A voice that reads the landscape is as much quieter as the landscape is dark: made up here
    // (at most 18 dB), so a dim landscape changes the motion, not the level.
    float landMakeup = 1.0f;
    if ( motionUsesLandscape( motion ) )
        landMakeup = 1.0f / std::max( 0.125f, 1.0f - m_blk.m_motionDepth + m_blk.m_motionDepth * m_landRms );
    stepSeasons( dtf );
    stepLayers( dtf );
    stepNature( dtf );
    stepRooms( dtf );
    stepNight( dtf );
    stepSpace( dtf );
    stepLight( dtf );
    stepHeadset( dtf );   // after the rooms and the binaural cloud: the hands and the head on top
    stepJournal( dtf );
    int   sounding = 0;
    float chordGain = 0.0f;   // the conductor's voices' envelopes (not the foundation's), for the foundation's level
    int   chordVoices = 0;
    int   by[3] = { 0, 0, 0 };   // played, the conductor (and its foundation), Brain 2
    float srcW = 0.0f, srcD = 0.0f;   // the near room's source: the voices' distance, weighted by loudness
    for ( int i = 0; i < static_cast<int>( m_voices.size() ); ++i )
    {
        Voice      &v = m_voices[static_cast<size_t>( i )];
        CloudVoice &cv = m_cloud.voice( i );
        if ( v.m_stealing )
        {
            if ( v.m_stealBlocks > 0 )
            {
                --v.m_stealBlocks;
                cv.m_gain = 0.0f;
                v.m_env.kill();
                ++sounding;
                continue;
            }
            v.m_stealing = false;
            m_castNow = v.m_nextCast;
            m_floorRoleNow = v.m_nextFloorRole;
            if ( v.m_next.m_type == 0 )
                beginOn( i, v.m_next.m_note, v.m_next.m_velocity, v.m_nextDistance, v.m_nextSource, 0,
                         v.m_next.m_channel );
            else
            {
                v.m_note = -1;
                m_floorRoleNow = 0;   // a cancelled steal: its role goes with it, not to the next note that starts
            }
        }
        if ( v.m_note < 0 )
        {
            cv.m_active = 0;
            continue;
        }
            v.m_env.setTimes( m_blk.m_attack * v.m_varyAttack, m_blk.m_decay, m_blk.m_sustain, m_blk.m_release );
        // Premonition: before the note its swell -- rising as a reverb does backwards, a quarter of the way an e-fold
        // -- the cloud wide and far; at its start the swell is drawn into the note over 0.15 s.
        float preWide = 0.0f;
        if ( v.m_pre > 0.0f )
        {
            v.m_pre -= dtf;
            if ( v.m_pre <= 0.0f )
            {
                v.m_pre = 0.0f;
                v.m_suck = 1.0f;
                if ( !v.m_released ) v.m_env.noteOn();
            }
        }
        float gain;
        if ( v.m_pre > 0.0f )
        {
            gain = 0.5f * m_blk.m_premonition * std::exp( -4.0f * v.m_pre / std::max( v.m_preTotal, 0.5f ) );
            preWide = 1.0f;
        }
        else
        {
            gain = v.m_env.process();
            if ( v.m_suck > 0.0f )
            {
                gain = std::max( gain, 0.5f * m_blk.m_premonition * v.m_suck );
                preWide = v.m_suck;
                v.m_suck = std::max( 0.0f, v.m_suck - dtf / 0.15f );
            }
        }
        v.m_lastGain = gain;
        if ( v.m_source == 1 && !v.m_released )
        {
            chordGain += gain * gain;
            ++chordVoices;
        }   // the foundation matches these
        if ( !v.m_env.isActive() && v.m_pre <= 0.0f && v.m_suck <= 0.0f )
        {
            // With dispersion the late partials sound on after the envelope: the voice stays until
            // the latest of them has heard the end of it.
            if ( !v.m_tailArmed )
            {
                v.m_tailArmed = true;
                v.m_tailBlocks +=
                    static_cast<int>( std::ceil( std::fabs( cur( ParamIdE::DISPERSION ) ) * m_cfg.m_sampleRate / G ) );
            }
            if ( v.m_tailBlocks > 0 )
            {
                --v.m_tailBlocks;
                cv.m_gain = 0.0f;
                ++sounding;
                continue;
            }
            v.m_note = -1;
            cv.m_active = 0;
            if ( v.m_source != FoundationSource )
            {   // the phantom echo remembers it: the newest first, the oldest dropped
                const int n = std::min( m_echoCount, PhantomTargets - 1 );
                for ( int k = n; k > 0; --k )
                {
                    m_echoHz[static_cast<size_t>( k )] = m_echoHz[static_cast<size_t>( k - 1 )];
                    m_echoAge[static_cast<size_t>( k )] = m_echoAge[static_cast<size_t>( k - 1 )];
                }
                m_echoHz[0] = static_cast<float>( v.m_hz );
                m_echoAge[0] = 0.0f;
                m_echoCount = n + 1;
            }
            continue;
        }
        // Breath: the voice's plane wanders (Noctuary's "the room breathes"); Doppler: coming closer
        // raises it, receding lowers it.
        v.m_distance = std::clamp( v.m_place + 0.35f * m_blk.m_breath * v.m_breathDepth *
                                                   v.m_breath.update( dtf, m_blk.m_breathRate * v.m_breathRate, m_side ),
                                   0.0f, 1.0f );
        const float  velocity = ( v.m_distance - v.m_prevDistance ) / dtf * MetresPerUnit;
        const double doppler =
            v.m_restart ? 1.0 : 1.0 - static_cast<double>( m_blk.m_doppler * velocity / SpeedOfSound );
        v.m_prevDistance = v.m_distance;
        const double target = ( v.m_pinHz > 0.0 ? v.m_pinHz : frequencyOf( v.m_note ) ) * tideMul *
                              std::exp2( static_cast<double>( v.m_tuneCents ) / 1200.0 );
        v.m_hz = v.m_restart ? target : v.m_hz * std::pow( target / v.m_hz, follow );
        // MPE: a played note's own bend, pressure and slide while it is held (kept as they were once it
        // is let go, so a channel used again moves only its new note), and the master's bend. Each of
        // pressure and slide moves its target: pressure from nothing up, slide either way about its rest.
        float mpeBend = 0.0f;
        float mpe[NumMpeTargets] = {};
        if ( v.m_source == 0 )
        {
            if ( !v.m_released && v.m_channel >= 0 )
            {
                v.m_bend = m_chanBend[static_cast<size_t>( v.m_channel )].load( std::memory_order_relaxed );
                v.m_press = m_chanPress[static_cast<size_t>( v.m_channel )].load( std::memory_order_relaxed );
                v.m_slide = m_chanSlide[static_cast<size_t>( v.m_channel )].load( std::memory_order_relaxed );
            }
            mpeBend = m_chanBend[16].load( std::memory_order_relaxed ) + v.m_bend;
            if ( v.m_channel >= 0 )
            {
                mpe[std::clamp( static_cast<int>( std::lround( cur( ParamIdE::MPE_PRESS ) ) ), 0,
                                NumMpeTargets - 1 )] += cur( ParamIdE::MPE_PRESS_DEPTH ) * v.m_press;
                mpe[std::clamp( static_cast<int>( std::lround( cur( ParamIdE::MPE_SLIDE ) ) ), 0,
                                NumMpeTargets - 1 )] += cur( ParamIdE::MPE_SLIDE_DEPTH ) * ( 2.0f * v.m_slide - 1.0f );
            }
        }
        auto expr = [&mpe]( MpeTargetE t ) { return mpe[static_cast<int>( t )]; };
        // The cast (plan M1): a guest's note takes the guest's timbre for the rest of this voice's block, everything
        // else stays home's; home's block comes back after the motion below.
        const bool guest = v.m_cast > 0 && m_guests[static_cast<size_t>( v.m_cast - 1 )].m_set;
        Block      homeBlk;
        if ( guest )
        {
            homeBlk = m_blk;
            castTimbre( m_blk, m_guests[static_cast<size_t>( v.m_cast - 1 )].m_blk );
        }
        // The filter's cutoff: key tracking, the envelope, its own drift of up to an octave, and MPE's up to three.
        const float oct = m_blk.m_keyTrack * static_cast<float>( v.m_note - 60 ) / 12.0f + m_blk.m_filterEnv * gain +
                          m_blk.m_filterDrift * v.m_cutoffDrift.update( dtf, 0.05f, m_side ) +
                          3.0f * expr( MpeTargetE::FILTER );
        const float fc = std::clamp( m_blk.m_cutoff * std::exp2( oct ), 20.0f, 20000.0f );
        const FilterModelE model =
            static_cast<FilterModelE>( std::clamp( m_blk.m_filterModel, 0, NumFilterModels - 1 ) );
        const float q =
            filterQ( static_cast<int>( model ), m_blk.m_resonance );   // Spectrum.h: the picture's curve reads the same

        // The foundation: as loud as the chord is (m_foundationMatch) -- a held voice beside voices that
        // spend half their lives fading in, or under a chord still arriving, would stand far over it --
        // and its knob on top.
        float level =
            VoiceLevel * ( v.m_source == FoundationSource
                               ? ( 0.6f + 0.4f * m_foundation ) * m_foundationMatch * floorLevelOf( v )
                           : v.m_source != 0 ? 0.6f + 0.4f * v.m_velocity
                                             : 0.4f + 0.6f * v.m_velocity );
        cv.m_hz = static_cast<float>(
            v.m_hz * doppler *
            std::exp2( static_cast<double>( mpeBend ) / 12.0 ) );
        const float gl = guest ? m_castGain * m_guests[static_cast<size_t>( v.m_cast - 1 )].m_level : 1.0f;
        const float lm = !guest ? landMakeup
                         : motionUsesLandscape( static_cast<MotionKindE>( std::clamp( m_blk.m_motion, 0, NumMotions - 1 ) ) )
                             ? gl / std::max( 0.125f, 1.0f - m_blk.m_motionDepth + m_blk.m_motionDepth * m_landRms )
                             : gl;
        cv.m_level = level * lm * std::exp2( expr( MpeTargetE::LEVEL ) );   // up to 6 dB
        cv.m_gain = gain * m_rissetGain;   // Risset's pulse (Phase 30), 1 when it is off
        cv.m_gain *= v.m_formGain;
        // The bass that rests (31.12.2026, ClusterBrain::bassPresence()): the floor's voices under 100 Hz glide away and
        // back, while its fifth and its octave over them stay;
        // and between its rests it swells and recedes with the piece (bassSwellDb()).
        if ( v.m_source == FoundationSource && v.m_hz < 100.0 )
            cv.m_gain *= m_brain.bassPresence() * dbToGain( m_brain.bassSwellDb() );
        if ( v.m_swellDb > 0.0f )   // Vary (plan M6): the note's slow swell; the card ramps the gain across the block
            cv.m_gain *= std::exp2( 0.16609640f * v.m_swellDb *
                                    std::sin( TwoPi * v.m_swellHz * static_cast<float>( v.m_age ) + v.m_swellPhase ) );
        // The layers' mixer (18.12.2026): the floor's voices or the cloud's (a guest's too), through the gain the card
        // ramps across the block -- so the halls and echoes on the card hear them fade as well.
        cv.m_gain *=
            m_mixGain[static_cast<int>( v.m_source == FoundationSource ? MixLayerE::FLOOR : MixLayerE::CLOUD )];
        // MPE's Brightness: the tilt flattened (or steepened) by up to 0.6 and the window opened by up
        // to a half -- the window alone moves little under a falling spectrum.
        cv.m_tilt = std::max( 0.0f, m_blk.m_tilt - 0.6f * expr( MpeTargetE::BRIGHTNESS ) );
        cv.m_brightness = std::clamp( m_blk.m_brightness + 0.5f * expr( MpeTargetE::BRIGHTNESS ), 0.0f, 1.0f );
        cv.m_oddEven = m_blk.m_oddEven;
        cv.m_inharmonic = m_blk.m_inharmonicB;
        cv.m_stretch = m_blk.m_stretch;
        cv.m_shift = m_blk.m_shift;
        // Turbulence: the cascade's drive, by the cube of the note's strength (with how loud the
        // instrument is, below): a soft chord stays pure.
        const float strength = 0.4f + 0.6f * v.m_velocity;
        cv.m_turbulence = m_turbDrive * strength * strength * strength;
        // Phase 26: the horizon, the grains, the harmonics' own lives.
        cv.m_horizon = m_blk.m_horizon;
        cv.m_horizonRatio = m_blk.m_horizonRatio;
        cv.m_grain = m_blk.m_grain;
        cv.m_grainLength = m_blk.m_grainLength;
        cv.m_grainDuty = m_blk.m_grainDuty;
        // a grain partial sounds sin^4 of its window a share Density of its time: mean square 3/8 Density
        cv.m_grainNorm = 1.0f / std::sqrt( 0.375f * std::clamp( m_blk.m_grainDuty, 0.01f, 1.0f ) );
        stepHarmonics( v, cv, dtf, gain, std::clamp( expr( MpeTargetE::BREATH ), 0.0f, 1.0f ) );
        cv.m_presenceDb = m_blk.m_presence;
        cv.m_keyDark = std::clamp( cur( ParamIdE::KEY_DARK ), 0.0f, 1.0f );   // 25.11.2026
        cv.m_lowCut = m_blk.m_padLowCut;
        cv.m_filterModel = static_cast<int>( model );
        cv.m_filterMix = m_sound.m_filterMix;   // for the panel; the card reads the filter list below
        cv.m_cutoff = fc;
        cv.m_filterQ = q;
        cv.m_vowel = 4.0f * std::clamp( std::log( fc / 40.0f ) / std::log( 18000.0f / 40.0f ), 0.0f, 1.0f );
        // During a morph between different filters (Morph.h): the heaviest four of the sound's, each
        // with this voice's key tracking, envelope and drift and the matrix's push, transported into
        // each other on the card. One filter alone is the filter above.
        cv.m_filterCount = 0;
        if ( m_sound.m_filterCount > 1 && !guest )
        {
            int       order[MorphFilters];
            const int n = m_sound.m_filterCount;
            for ( int k = 0; k < n; ++k ) order[k] = k;
            std::stable_sort( order, order + n, [this]( int a, int b )
                              { return m_sound.m_filters[a].m_weight > m_sound.m_filters[b].m_weight; } );
            const int count = std::min( n, VoiceFilters );
            float     sum = 0.0f;
            for ( int k = 0; k < count; ++k ) sum += m_sound.m_filters[order[k]].m_weight;
            const ParamDesc &cd = paramDesc( ParamIdE::CUTOFF );
            const ParamDesc &rd = paramDesc( ParamIdE::RESONANCE );
            for ( int k = 0; k < count; ++k )
            {
                const MorphFilter &mf = m_sound.m_filters[order[k]];
                const FilterModelE m = static_cast<FilterModelE>( std::clamp( mf.m_model, 0, NumFilterModels - 1 ) );
                const float        base =
                    fromNorm( cd, std::clamp( toNorm( cd, mf.m_cutoff ) + m_cutoffPush, 0.0f, 1.0f ) ) * m_jamCutoff;
                const float fck = std::clamp( base * std::exp2( oct ), 20.0f, 20000.0f );
                const float res =
                    fromNorm( rd, std::clamp( toNorm( rd, mf.m_resonance ) + m_resonancePush, 0.0f, 1.0f ) );
                const float qk = filterQ( static_cast<int>( m ), res );
                cv.m_filterWeight[k] = mf.m_weight / std::max( sum, 1.0e-9f );
                cv.m_filterModels[k] = static_cast<float>( m );
                cv.m_filterCutoffs[k] = fck;
                cv.m_filterQs[k] = qk;
                cv.m_filterVowels[k] =
                    4.0f * std::clamp( std::log( fck / 40.0f ) / std::log( 18000.0f / 40.0f ), 0.0f, 1.0f );
            }
            cv.m_filterCount = count;
        }
        cv.m_air = m_blk.m_air;
        cv.m_airCenter = m_blk.m_airCenter;
        cv.m_airWidth = m_blk.m_airWidth;
        cv.m_airJitter = m_blk.m_airJitter;
        cv.m_width = m_blk.m_width * std::exp2( 1.5f * expr( MpeTargetE::WIDTH ) );
        cv.m_widthSlope = m_blk.m_widthSlope;
        cv.m_drift = m_blk.m_drift;
        cv.m_driftRate = m_blk.m_driftRate;
        cv.m_shimmer = std::clamp( m_blk.m_shimmer + 0.5f * expr( MpeTargetE::SHIMMER ), 0.0f, 1.0f );
        cv.m_shimmerRate = m_blk.m_shimmerRate;
        cv.m_streams = m_blk.m_streams;
        cv.m_streamDepth = m_blk.m_streamDepth;
        cv.m_streamRate = m_blk.m_streamRate;
        cv.m_fusion = m_blk.m_fusion;
        // The floor (Phase 32): the foundation's voices keep their depth through any filter, and Pressure splits
        // them into two a beat apart (their clouds narrowed, so the beat is heard and not lost in the spread).
        cv.m_floorHz = v.m_source == FoundationSource ? 2.2f * static_cast<float>( v.m_hz ) : 0.0f;
        cv.m_floorGain = v.m_source == FoundationSource ? m_floorBoost : 1.0f;
        // Lines (Phase 34): hydrogen's spectrum on every voice; each line a Doppler width in cents, as hot as Heat
        // (2 .. 40 cents, the same at every line: Doppler's width is a share of the frequency).
        cv.m_lines = std::clamp( m_blk.m_lines, 0.0f, 1.0f );
        cv.m_zeeman = m_blk.m_zeeman;
        if ( cv.m_lines > 0.0f )
        {
            const float heat = 2.0f + 38.0f * std::clamp( m_blk.m_lineHeat, 0.0f, 1.0f );
            cv.m_width += ( heat - cv.m_width ) * cv.m_lines;
            cv.m_widthSlope *= 1.0f - cv.m_lines;
        }
        cv.m_beatHz = v.m_source == FoundationSource && m_blk.m_pressure > 0.0f ? m_blk.m_pressureRate : 0.0f;
        cv.m_beatShare = 0.5f * m_blk.m_pressure;
        if ( cv.m_beatHz > 0.0f )
        {
            cv.m_width *= 1.0f - 0.97f * m_blk.m_pressure;   // a cent at most: one beat, not a band of them
            cv.m_drift *= 1.0f - 0.97f * m_blk.m_pressure;
            cv.m_shimmer *= 1.0f - 0.9f * m_blk.m_pressure;
        }
        cv.m_stereo = m_blk.m_stereo;
        cv.m_partials = m_blk.m_partials;
        cv.m_distance = std::clamp( v.m_distance - 0.5f * expr( MpeTargetE::NEARER ), 0.0f, 1.0f );
        if ( preWide > 0.0f )
        {   // the premonition: wide, far and a little dark, as a reverb's tail
            const float p = m_blk.m_premonition * preWide;
            cv.m_width *= 1.0f + 4.0f * p;
            cv.m_distance += ( std::max( cv.m_distance, 0.9f ) - cv.m_distance ) * p;
            cv.m_brightness *= 1.0f - 0.3f * p;
        }
        srcW += gain * level;
        srcD += gain * level * v.m_distance;
        if ( m_rippleVoices < 64 )
        {
            m_rippleHz[m_rippleVoices] = static_cast<float>( v.m_hz );
            m_rippleAmp[m_rippleVoices++] = gain * level;
        }
        cv.m_airAbsorb = 1.0f;
        cv.m_seed = v.m_seed;
        cv.m_active = 1;
        cv.m_restart = v.m_restart ? 1 : 0;
        if ( v.m_restart && m_rippleStrikeCount < 64 )
            m_rippleStrikes[m_rippleStrikeCount++] = static_cast<float>( v.m_hz );
        cv.m_onset = v.m_restart ? v.m_onset : 0;
        applyMotion( guest ? static_cast<MotionKindE>( std::clamp( m_blk.m_motion, 0, NumMotions - 1 ) ) : motion, cv,
                     m_blk.m_motionRate,
                     std::clamp( m_blk.m_motionDepth * ( 1.0f + expr( MpeTargetE::MOTION ) ), 0.0f, 1.0f ) );
        // Form and Vary (plan M4, M6): what the note began with.
        cv.m_brightness = std::clamp( cv.m_brightness * v.m_formBright * v.m_varyBright, 0.0f, 1.0f );
        cv.m_width *= v.m_varyWidth;
        if ( guest ) m_blk = homeBlk;
        v.m_restart = false;
        v.m_onset = 0;
        v.m_age += dt;
        ++sounding;
        ++by[v.m_source == FoundationSource ? 1 : std::clamp( v.m_source, 0, 2 )];   // the foundation is the conductor's
    }
    m_sounding.store( sounding, std::memory_order_relaxed );
    {   // the chord's mean envelope, followed over a few seconds (the foundation's own sustain divided out)
        // As loud as half the chord's voices together (their power), seen over the foundation's own
        // sustain: half a voice under a lone note, a little over one voice under five.
        const float target = chordVoices > 0 ? 0.5f * std::sqrt( chordGain ) / std::max( m_blk.m_sustain, 0.2f ) : 0.0f;
        m_foundationMatch += ( std::min( target, 1.5f ) - m_foundationMatch ) * ( 1.0f - std::exp( -dtf / 4.0f ) );
    }
    if ( srcW > 1.0e-6f ) m_srcDistance = srcD / srcW;
    if ( m_prevSounding == 0 && sounding > 0 )
        m_phraseStart = true;   // a note into silence: the envelopes' phrase begins
    m_prevSounding = sounding;
    for ( int s = 0; s < 3; ++s ) m_soundingBy[s].store( by[s], std::memory_order_relaxed );
    publishCastPicture();   // the Cast page's picture (27.11.2026)
    // The memory's ghosts: each a released voice sounding on from where it was let go, rising over
    // Bloom, fading by 60 dB over Memory Time, and as it fades widening, drifting, darkening and
    // receding (Blur, Sink). New phases of its own, so it never adds to the voice it came from.
    {
        const float level = cur( ParamIdE::MEMORY_LEVEL ), blur = cur( ParamIdE::MEMORY_BLUR ),
                    sink = cur( ParamIdE::MEMORY_SINK );
        const int   first = static_cast<int>( m_voices.size() );
        for ( size_t gi = 0; gi < m_ghosts.size(); ++gi )
        {
            Ghost      &g = m_ghosts[gi];
            CloudVoice &cv = m_cloud.voice( first + static_cast<int>( gi ) );
            if ( !g.m_on )
            {
                cv.m_active = 0;
                continue;
            }
            g.m_age += dtf;
            g.m_env = std::min( 1.0f, g.m_age / g.m_bloom ) *
                      std::exp( -Ln1000 * std::max( 0.0f, g.m_age - g.m_bloom ) / g.m_life );
            if ( g.m_hasNext && ( g.m_fade <= 0.0f || ( g.m_age > g.m_bloom && g.m_env < 1.0e-4f ) ) )
            {   // it has made room (its last block ended at nothing): the waiting ghost begins in its place
                g.m_base = g.m_nextBase;
                g.m_seed = g.m_nextSeed;
                g.m_life = g.m_nextLife;
                g.m_bloom = g.m_nextBloom;
                g.m_restart = true;
                g.m_age = 0.0f;
                g.m_env = 0.0f;
                g.m_fade = 1.0f;
                g.m_hasNext = false;
            }
            else if ( g.m_hasNext )
                g.m_fade = std::max( 0.0f, g.m_fade - dtf / GhostFade );   // making room, over GhostFade
            if ( g.m_age > g.m_bloom && g.m_env < 1.0e-4f )
            {
                g.m_on = false;
                cv.m_active = 0;
                continue;
            }
            const float x = std::min( 1.0f, g.m_age / g.m_life );
            const float keepTime = cv.m_time;
            cv = g.m_base;
            cv.m_time = g.m_restart ? 0.0f : keepTime;
            cv.m_restart = g.m_restart ? 1 : 0;
            cv.m_onset = 0;
            cv.m_seed = g.m_seed;
            cv.m_active = 1;
            cv.m_gain = g.m_env * level * g.m_fade;
            cv.m_width = g.m_base.m_width * ( 1.0f + 3.0f * blur * x );
            cv.m_drift = g.m_base.m_drift + 12.0f * blur * x;
            cv.m_brightness = g.m_base.m_brightness * ( 1.0f - 0.7f * blur * x );
            cv.m_distance = g.m_base.m_distance + ( 1.0f - g.m_base.m_distance ) * sink * std::min( 1.0f, 2.0f * x );
            g.m_restart = false;
        }
    }

    for ( int i = 0; i < static_cast<int>( m_voices.size() ) && i < MaxViewVoices; ++i )
    {
        const Voice      &v = m_voices[static_cast<size_t>( i )];
        const CloudVoice &cv = m_cloud.voice( i );
        const bool        on = v.m_note >= 0 && cv.m_active;
        m_viewHz[static_cast<size_t>( i )].store( on ? cv.m_hz : 0.0f, std::memory_order_relaxed );
        m_scoreGain[static_cast<size_t>( i )].store( on ? cv.m_gain * cv.m_level / VoiceLevel : 0.0f,
                                                     std::memory_order_relaxed );
        if ( cv.m_restart != 0 ) m_scoreBorn[static_cast<size_t>( i )].fetch_add( 1, std::memory_order_relaxed );
        m_scoreGround[static_cast<size_t>( i )].store( v.m_source == FoundationSource, std::memory_order_relaxed );
        m_viewGain[static_cast<size_t>( i )].store( on ? cv.m_gain : 0.0f, std::memory_order_relaxed );
        m_viewDistance[static_cast<size_t>( i )].store( v.m_distance, std::memory_order_relaxed );
        m_viewTime[static_cast<size_t>( i )].store( cv.m_time, std::memory_order_relaxed );
        m_viewSource[static_cast<size_t>( i )].store( v.m_source == FoundationSource ? 1 : v.m_source,
                                                      std::memory_order_relaxed );
        m_viewNote[static_cast<size_t>( i )].store( on ? v.m_note : -1, std::memory_order_relaxed );
        m_viewPress[static_cast<size_t>( i )].store( v.m_press, std::memory_order_relaxed );
        m_viewSlide[static_cast<size_t>( i )].store( v.m_slide, std::memory_order_relaxed );
        m_viewBend[static_cast<size_t>( i )].store( v.m_bend, std::memory_order_relaxed );
        m_viewTune[static_cast<size_t>( i )].store( v.m_tuneCents, std::memory_order_relaxed );
    }
    for ( size_t gi = 0; gi < m_ghosts.size(); ++gi )
    {   // the ghosts after the voices, as source 3
        const size_t i = m_voices.size() + gi;
        if ( i >= static_cast<size_t>( MaxViewVoices ) ) break;
        const CloudVoice &cv = m_cloud.voice( static_cast<int>( i ) );
        const bool        on = m_ghosts[gi].m_on && cv.m_active;
        m_viewHz[i].store( on ? cv.m_hz : 0.0f, std::memory_order_relaxed );
        m_viewGain[i].store( on ? cv.m_gain : 0.0f, std::memory_order_relaxed );
        m_viewDistance[i].store( cv.m_distance, std::memory_order_relaxed );
        m_viewTime[i].store( cv.m_time, std::memory_order_relaxed );
        m_viewSource[i].store( 3, std::memory_order_relaxed );
        m_viewNote[i].store( -1, std::memory_order_relaxed );
    }
    for ( size_t k = 0; k < 3; ++k )
    {   // the phantom layer, the dream and the halo, drawn as the memory is, with no key of their own
        const size_t i = m_voices.size() + m_ghosts.size() + k;
        if ( i >= static_cast<size_t>( MaxViewVoices ) ) break;
        const CloudVoice &cv = m_cloud.voice( static_cast<int>( i ) );
        m_viewHz[i].store( 0.0f, std::memory_order_relaxed );
        m_viewGain[i].store( cv.m_active ? cv.m_gain : 0.0f, std::memory_order_relaxed );
        m_viewDistance[i].store( cv.m_distance, std::memory_order_relaxed );
        m_viewTime[i].store( cv.m_time, std::memory_order_relaxed );
        m_viewSource[i].store( 3, std::memory_order_relaxed );
        m_viewNote[i].store( -1, std::memory_order_relaxed );
    }

    // 4. The modal hall's settings: it runs on the GPU in the same graph, hearing the voices' block
    //    there. The level is applied here, so the hall rests (on = 0) only once the level has been
    //    at 0 for a whole block; its pitches are the scale's, from its lowest mode to 16 kHz.
    {
        ModalHall  &mh = m_cloud.modal();
        const float level = cur( ParamIdE::MODAL_LEVEL );
        mh.m_on = ( level > 0.0f || m_prevModalLevel > 0.0f ) ? 1 : 0;
        mh.m_freeze = cur( ParamIdE::MODAL_FREEZE ) >= 0.5f ? 1 : 0;
        mh.m_decay = cur( ParamIdE::MODAL_DECAY );
        mh.m_damp = cur( ParamIdE::MODAL_DAMP );
        mh.m_tune = cur( ParamIdE::MODAL_TUNE );
        mh.m_spread = cur( ParamIdE::MODAL_SPREAD );
        mh.m_drift = cur( ParamIdE::MODAL_DRIFT );
        mh.m_width = cur( ParamIdE::MODAL_WIDTH );
        mh.m_low = cur( ParamIdE::MODAL_LOW );
        mh.m_time = m_modalTime;
        mh.m_breath = cur( ParamIdE::MODAL_BREATH );
        // The redshift hall (Phase 33): its clock an octave in Redshift Time, through three octaves.
        mh.m_redshift = std::clamp( cur( ParamIdE::REDSHIFT ), 0.0f, 1.0f );
        mh.m_redSpan = 3.0f;
        m_redPhase += dtf / ( std::max( cur( ParamIdE::REDSHIFT_TIME ), 1.0f ) * mh.m_redSpan );
        m_redPhase -= std::floor( m_redPhase );
        mh.m_redPhase = static_cast<float>( m_redPhase );
        // The painted hall reads the landscape at its own clock, wrapped at the landscape's loop.
        mh.m_paint = cur( ParamIdE::MODAL_PAINT );
        mh.m_paintNorm = 1.0f / std::max( 0.125f, m_landRms );
        m_paintTime += dtf;
        if ( m_landLoop > 0.0f && m_paintTime >= m_landLoop ) m_paintTime -= m_landLoop;
        mh.m_paintTime = m_paintTime;
        int count = 0;
        if ( mh.m_on )
            for ( int note = 0; note < 128 && count < ModalTuned; ++note )
            {
                const double f = frequencyOf( note ) * tideMul;
                if ( f >= mh.m_low && f <= 16000.0 ) mh.m_tuned[count++] = static_cast<float>( f );
            }
        mh.m_tunedCount = count;
        // Its memory (Grow): it listens while Grow or the partials' time asks for it -- the partials'
        // amplitudes gathered over the octaves on the card, the spectrum's density followed over a third of
        // a second, and the memory a step of Memory towards it while anything sounds. Grow at nothing:
        // it neither learns nor changes. It learns with the hall's level at nothing too.
        mh.m_grow = cur( ParamIdE::HALL_GROW );
        const bool bent = cur( ParamIdE::TIME_BEND ) != 0.0f;
        mh.m_listen = ( mh.m_grow != 0.0f || bent || cur( ParamIdE::DREAM ) > 0.0f ) ? 1 : 0;
        mh.m_memoryCoef =
            mh.m_grow != 0.0f ? 1.0f - std::exp( -dtf / std::max( cur( ParamIdE::HALL_MEMORY ), 1.0f ) ) : 0.0f;
        mh.m_densityCoef = mh.m_listen ? 1.0f - std::exp( -dtf / 0.3f ) : 0.0f;
        if ( mh.m_memoryCoef > 0.0f && m_rippleVoices > 0 ) m_hallAge += dt;
        m_modalTime += dtf;
        if ( m_modalTime >= 1000.0f ) m_modalTime -= 1000.0f;
    }

    // The field on the partials and the dispersion of their clocks. Scale: the scale's pitches,
    // ascending; Swarm and Scatter: eight Lorenz systems always wander (so the count can change
    // without a jump), the first `count` are the attractors -- x across seven octaves from 60 Hz,
    // z the weight, negative for Scatter.
    {
        SpectralField &F = m_cloud.field();
        const int      mode =
            std::clamp( static_cast<int>( std::lround( cur( ParamIdE::FIELD_MODE ) ) ), 0, NumFieldModes - 1 );
        F.m_mode = static_cast<FieldModeE>( mode );
        const float pull = cur( ParamIdE::FIELD_STRENGTH ), spring = cur( ParamIdE::FIELD_SPRING );
        F.m_strength = 600.0f * pull * pull;
        F.m_radius = cur( ParamIdE::FIELD_RADIUS );
        F.m_spring = 4.0f * spring * spring;
        F.m_dispersion = cur( ParamIdE::DISPERSION );
        F.m_flockFresh = ( F.m_mode == FieldModeE::FLOCK && !m_flockWas ) ? 1 : 0;
        m_flockWas = F.m_mode == FieldModeE::FLOCK;
        F.m_orbitFresh = ( F.m_mode == FieldModeE::ORBIT && !m_orbitWas ) ? 1 : 0;
        m_orbitWas = F.m_mode == FieldModeE::ORBIT;
        // The Physarum (Phase 28): Pull its agents' speed (20 .. 600 cents a second), Radius how far ahead they sense,
        // Spring how they are drawn back home, Trail how long what they leave lasts; its food the sounding notes'
        // first eight harmonics, each line as strong as its note and weaker up the series.
        {
            Physarum &P = m_cloud.physarum();
            P.m_on = F.m_mode == FieldModeE::PHYSARUM ? 1 : 0;
            P.m_fresh = ( P.m_on && !m_physWas ) ? 1 : 0;
            m_physWas = P.m_on != 0;
            if ( P.m_on )
            {
                const float cellCents = 1200.0f * 9.96578428f / static_cast<float>( PhysW );
                constexpr float tick = 1.0f / static_cast<float>( FieldTicksPerSecond );   // its step, not the block
                P.m_share = cur( ParamIdE::PHYSARUM_SHARE );
                P.m_speed = ( 20.0f + 580.0f * pull * pull ) * tick / cellCents;
                P.m_sensor = std::max( F.m_radius / cellCents, 1.0f );
                P.m_spring = F.m_spring;
                P.m_keep = std::exp( -tick / std::max( cur( ParamIdE::PHYSARUM_TRAIL ), 0.1f ) );
                P.m_spread = 0.15f;
                int count = 0;
                for ( const Voice &v : m_voices )
                {
                    if ( v.m_note < 0 || v.m_lastGain < 0.01f ) continue;
                    for ( int h = 1; h <= 8 && count < PhysFood; ++h )
                    {
                        const double f = static_cast<double>( v.m_hz ) * h;
                        if ( f < 20.0 || f > 20000.0 ) break;
                        P.m_food[count] = static_cast<float>( std::log2( f / 20.0 ) * PhysW / 9.96578428 );
                        P.m_foodWeight[count] =
                            std::min( 1.0f, 1.5f * v.m_lastGain ) / std::sqrt( static_cast<float>( h ) );
                        ++count;
                    }
                }
                for ( int h = 0; h < 2 && count < PhysFood; ++h )
                    if ( m_handFood[h] >= 0.0f )
                    {   // the headset's hands (Phase 30, stepHeadset)
                        P.m_food[count] = m_handFood[h];
                        P.m_foodWeight[count] = m_handFoodWeight;
                        ++count;
                    }
                P.m_count = count;
            }
        }
        // The Orbit: Pull the wells' depth (0.5 .. 8.5 rad/s), Wander the magnetic field (the circling,
        // 0.5 .. 30 rad/s), Spring the damping -- light, the circles keep their course; heavy, they
        // wander; Radius the cents to a full side, and the orbits' size about half of it.
        F.m_orbitWell = 0.5f + 8.0f * pull;
        F.m_orbitField = 0.5f + 30.0f * cur( ParamIdE::FIELD_RATE );
        F.m_orbitDamp = 0.05f + 1.5f * spring * spring;
        F.m_timeBend = cur( ParamIdE::TIME_BEND );
        const double span = static_cast<double>( cur( ParamIdE::FIELD_RATE ) ) * dt;
        const int    steps = std::max( 1, static_cast<int>( std::ceil( span / 0.002 ) ) );
        const double h = span / steps;
        for ( auto &s : m_lorenz )
            for ( int k = 0; k < steps; ++k )
            {   // the midpoint rule, small steps
                auto d = []( const double *p, double *o )
                {
                    o[0] = 10.0 * ( p[1] - p[0] );
                    o[1] = p[0] * ( 28.0 - p[2] ) - p[1];
                    o[2] = p[0] * p[1] - ( 8.0 / 3.0 ) * p[2];
                };
                double k1[3], mid[3], k2[3];
                d( s, k1 );
                for ( int j = 0; j < 3; ++j ) mid[j] = s[j] + 0.5 * h * k1[j];
                d( mid, k2 );
                for ( int j = 0; j < 3; ++j ) s[j] += h * k2[j];
            }
        if ( F.m_mode == FieldModeE::SCALE || F.m_mode == FieldModeE::ORBIT )
        {
            int count = 0;
            for ( int note = 0; note < 128 && count < FieldPoints; ++note )
            {
                const float lf = static_cast<float>( std::log2( frequencyOf( note ) * tideMul ) );
                if ( count == 0 || lf > F.m_pos[count - 1] + 1.0e-4f ) F.m_pos[count++] = lf;
            }
            F.m_count = count;
        }
        else if ( F.m_mode == FieldModeE::FLOCK )
        {
            // The flock's winds: each cloud blown by one of the eight Lorenz systems' x (cloud h by h mod 8).
            for ( int k = 0; k < FieldAttractors; ++k )
                F.m_pos[k] = std::clamp( static_cast<float>( m_lorenz[k][0] / 22.0 ), -1.0f, 1.0f );
            F.m_count = FieldAttractors;
        }
        else if ( F.m_mode != FieldModeE::OFF )
        {
            const int count =
                std::clamp( static_cast<int>( std::lround( cur( ParamIdE::FIELD_COUNT ) ) ), 1, FieldAttractors );
            const float lo = std::log2( 60.0f ), octaves = std::log2( 8000.0f / 60.0f );
            for ( int k = 0; k < count; ++k )
            {
                const float u = std::clamp( static_cast<float>( ( m_lorenz[k][0] + 22.0 ) / 44.0 ), 0.0f, 1.0f );
                const float w = 0.4f + 0.8f * std::clamp( static_cast<float>( m_lorenz[k][2] / 50.0 ), 0.0f, 1.0f );
                F.m_pos[k] = lo + u * octaves;
                F.m_mass[k] = F.m_mode == FieldModeE::SCATTER ? -w : w;
            }
            F.m_count = count;
        }
        else
        {
            F.m_count = 0;
        }
    }

    // The living landscape: its mode (a change seeds it), its steps (Lenia 2 to 40 a second, the Fluid 30 to 430,
    // the Turing field 20 to 750, by Life Rate), its character (Lenia's growth; the
    // Turing field along spots, mitosis, coral, worms, mazes in Pearson's map), the make-up from
    // the field's measured power, and a new seeding when it has died or filled up.
    {
        LifeField &L = m_cloud.life();
        const int  mode =
            std::clamp( static_cast<int>( std::lround( cur( ParamIdE::LIFE_MODE ) ) ), 0, NumLifeModes - 1 );
        L.m_mode = static_cast<LifeModeE>( mode );
        m_lifeQuiet += dtf;
        if ( mode != m_lifeModeWas && mode != 0 )
        {
            L.m_reseed = 1;
            ++L.m_salt;
            m_lifeAcc = 0.0f;
            m_lifeQuiet = 0.0f;
            m_lifeMakeup = 1.0f;
        }
        m_lifeModeWas = mode;
        if ( mode != 0 )
        {
            const float rate = cur( ParamIdE::LIFE_RATE );
            if ( lifeIsPicture( L.m_mode ) )
            {
                // The animated pictures: drawn every block (Feedback and Rain step with the fields' ticks,
                // Cloud.cu); the flow at Life Rate (squared: slow at the bottom), the turn at Turn, Rain's drops by
                // Life Rate too.
                L.m_steps = 1;
                m_pictureTime += ( 0.01 + 0.5 * static_cast<double>( rate ) * rate ) * dt;
                m_pictureAngle +=
                    TwoPiD * static_cast<double>( cur( ParamIdE::LIFE_TURN ) ) / 60.0 * dt;
                m_pictureSeconds += dt;
                m_pictureAngle =
                    std::remainder( m_pictureAngle, TwoPiD * 60.0 );   // whole turns away, kept small
                // The flow turns round after 4096 of its units (two hours at the top of Life Rate, five days at the
                // bottom) and runs back: past that a float would have coarsened it, and to begin again would leap.
                const double way = std::fmod( m_pictureTime, 8192.0 );
                L.m_time = static_cast<float>( way <= 4096.0 ? way : 8192.0 - way );
                L.m_angle = static_cast<float>( m_pictureAngle );
                L.m_seconds = static_cast<float>( std::fmod( m_pictureSeconds, 600000.0 ) );
                L.m_sides = std::round( cur( ParamIdE::LIFE_SIDES ) );
                L.m_character = std::clamp( cur( ParamIdE::LIFE_CHARACTER ), 0.0f, 1.0f );
                constexpr double tick = 1.0 / FieldTicksPerSecond;
                L.m_drops = static_cast<float>( ( 0.5 + 30.0 * static_cast<double>( rate ) * rate ) * tick /
                                                ( LifeW * LifeH ) );   // drops a second, over every cell
                L.m_turnStep =
                    static_cast<float>( TwoPiD * static_cast<double>( cur( ParamIdE::LIFE_TURN ) ) / 60.0 * tick );
            }
            else if ( L.m_mode == LifeModeE::ISLANDS )
            {
                // The separation: the field drawn every block, Life Rate's substeps a tick of it (squared: slow
                // at the bottom), drifting across.
                L.m_steps = 1;
                L.m_substeps = std::clamp( 1 + static_cast<int>( std::lround( 15.0f * rate * rate ) ), 1, 16 );
                m_islandDrift = std::fmod( m_islandDrift + ( 0.05 + 0.6 * static_cast<double>( rate ) ) * dt,
                                           static_cast<double>( IsleW ) );
                L.m_drift = static_cast<float>( m_islandDrift );
            }
            else
            {
                // Lenia 2 to 40 steps a second, the Fluid 30 to 430, the Turing field 20 to 750.
                const float perSecond =
                    L.m_mode == LifeModeE::LENIA
                        ? 2.0f + 38.0f * rate
                        : ( L.m_mode == LifeModeE::FLUID ? 30.0f + 400.0f * rate : 20.0f + 730.0f * rate );
                m_lifeAcc += perSecond * dtf;
                const int steps = std::min( m_cloud.lifeStepsMost(), static_cast<int>( m_lifeAcc ) );
                m_lifeAcc = std::min( m_lifeAcc - static_cast<float>( steps ), 2.0f );
                L.m_steps = steps;
                L.m_fade = std::exp( -1.0f / ( 25.0f * perSecond ) );   // the Fluid's ink lasts about 25 s
            }
            m_lifeSeconds += dt;
            const float ch = std::clamp( cur( ParamIdE::LIFE_CHARACTER ), 0.0f, 1.0f );
            L.m_lenMu = 0.12f + 0.08f * ch;
            L.m_lenSigma = 0.012f + 0.012f * ch;
            static const float F[5] = { 0.035f, 0.0367f, 0.0545f, 0.078f, 0.029f },
                               K[5] = { 0.065f, 0.0649f, 0.062f, 0.061f, 0.057f };
            const float        at = ch * 4.0f;
            const int          seg = std::min( 3, static_cast<int>( at ) );
            const float        fr = at - static_cast<float>( seg );
            L.m_feed = F[seg] + ( F[seg + 1] - F[seg] ) * fr;
            L.m_kill = K[seg] + ( K[seg + 1] - K[seg] ) * fr;
            // The Fluid: Character from syrup to turbulence. The Islands: from a fine labyrinth to a
            // few large islands of the minority (the mean moved off the middle, Oono and Puri's term
            // weakened so the domains keep growing).
            L.m_tau = 0.56f - 0.055f * ch;
            L.m_mean = -0.4f * ch;
            L.m_eps = 0.0015f * ( 1.0f - ch ) + 0.00005f;
            // The Fluid's jets: the eight loudest notes, each blowing at its frequency and at its
            // octave, leaning slowly to and fro.
            std::fill( std::begin( L.m_jetAmt ), std::end( L.m_jetAmt ), 0.0f );
            if ( L.m_mode == LifeModeE::FLUID )
            {
                std::array<int, 64> loud{};
                int                 blowing = 0;
                for ( int i = 0; i < static_cast<int>( m_voices.size() ) && blowing < static_cast<int>( loud.size() );
                      ++i )
                {
                    const Voice &v = m_voices[static_cast<size_t>( i )];
                    if ( v.m_note >= 0 && v.m_lastGain > 0.001f && v.m_hz > 0.0 )
                        loud[static_cast<size_t>( blowing++ )] = i;
                }
                std::stable_sort( loud.begin(), loud.begin() + blowing,
                                  [this]( int a, int b )
                                  {
                                      return m_voices[static_cast<size_t>( a )].m_lastGain >
                                             m_voices[static_cast<size_t>( b )].m_lastGain;
                                  } );
                const int count = std::min( blowing, LifeJets / 2 );
                for ( int j = 0; j < count; ++j )
                {
                    const Voice &v = m_voices[static_cast<size_t>( loud[j] )];
                    const float  across = L.m_zoom * static_cast<float>( LifeW ) / std::log2( 1000.0f );
                    const float  x = std::log2( std::max( static_cast<float>( v.m_hz ), 20.0f ) / 20.0f ) * across;
                    const float  amt = std::min( 1.0f, 1.5f * v.m_lastGain );
                    const float  sway = 0.35f * static_cast<float>( std::sin( 0.13 * m_lifeSeconds + 1.7 * v.m_note ) );
                    L.m_jetX[2 * j] = x;
                    L.m_jetAmt[2 * j] = amt;
                    L.m_jetSway[2 * j] = sway;
                    L.m_jetX[2 * j + 1] = x + across;   // the octave
                    L.m_jetAmt[2 * j + 1] = 0.6f * amt;
                    L.m_jetSway[2 * j + 1] = -sway;
                }
            }
            L.m_depth = cur( ParamIdE::LIFE_DEPTH );
            L.m_zoom = cur( ParamIdE::LIFE_ZOOM );
            float mean = 0.0f, meanSq = 0.0f;
            m_cloud.lifeStats( mean, meanSq );
            // The make-up m that keeps the partials' power: E[(1 - d + d v m)^2] = 1, a quadratic in m
            // (one over the RMS is right only at full depth; below it the steady share is mixed in).
            {
                const double d = std::clamp( static_cast<double>( L.m_depth ), 0.0, 1.0 ), e = mean,
                             q = std::max( static_cast<double>( meanSq ), 1.0 / 4096.0 );
                const double A = d * d * q, B = 2.0 * ( 1.0 - d ) * d * e, C = ( 1.0 - d ) * ( 1.0 - d ) - 1.0;
                const double m =
                    A > 1.0e-12 ? ( -B + std::sqrt( std::max( B * B - 4.0 * A * C, 0.0 ) ) ) / ( 2.0 * A ) : 1.0;
                m_lifeMakeup += ( 1.0f - std::exp( -dtf / 0.5f ) ) *
                                ( static_cast<float>( std::clamp( m, 0.0, 8.0 ) ) - m_lifeMakeup );
                L.m_makeup = m_lifeMakeup;
            }
            const bool dead = !lifeIsPicture( L.m_mode ) && mean < 0.002f,
                       full = L.m_mode == LifeModeE::LENIA && mean > 0.85f;
            if ( ( dead || full ) && m_lifeQuiet > 2.0f && L.m_reseed == 0 )
            {
                L.m_reseed = 1;
                ++L.m_salt;
                m_lifeQuiet = 0.0f;
            }
        }
        else
        {
            L.m_steps = 0;
        }
    }

    stepRipple( dtf );

    // Turbulence: drive 7 T^2 a second at full strength, by the cube of how loud the instrument sounds; the
    // cascade keeps running for twice its settling time after it is turned off, so the harmonics
    // come back to rest before it stops.
    {
        const float T = cur( ParamIdE::TURBULENCE );
        Turbulence &tb = m_cloud.turbulence();
        tb.m_settle = cur( ParamIdE::TURBULENCE_TIME );
        const float loud = 0.25f + 0.75f * m_mods.value( ModSourceE::LOUDNESS );
        m_turbDrive = 7.0f * T * T * loud * loud * loud;
        m_turbAfter = T > 0.0f ? 2.0f * tb.m_settle : std::max( 0.0f, m_turbAfter - dtf );
        tb.m_on = ( T > 0.0f || m_turbAfter > 0.0f ) ? 1.0f : 0.0f;
    }

    // The spectral comb: its phase runs on at the sweep (kept within a notch), and the make-up is
    // exact -- the raised cosine's mean square is (1 - d/2)^2 + d^2/8 over the notches.
    {
        SpectralComb &K = m_cloud.comb();
        K.m_depth = cur( ParamIdE::COMB_DEPTH );
        K.m_density = cur( ParamIdE::COMB_DENSITY );
        K.m_stereo = cur( ParamIdE::COMB_STEREO );
        m_combPhase += static_cast<double>( cur( ParamIdE::COMB_SWEEP ) ) * dt;
        m_combPhase -= std::floor( m_combPhase );
        K.m_phase = static_cast<float>( m_combPhase );
        m_combPhaseView.store( K.m_phase, std::memory_order_relaxed );
        const float d = K.m_depth;
        K.m_makeup =
            1.0f / std::sqrt( std::max( ( 1.0f - 0.5f * d ) * ( 1.0f - 0.5f * d ) + 0.125f * d * d, 1.0e-6f ) );
    }

    // Clarity (20.10.2026, Cloud.h): the crowded critical bands thinned by their weaker partials; the cut's steps per
    // block.
    {
        Clarity &C = m_cloud.clarity();
        C.m_amount = cur( ParamIdE::CLARITY );
        C.m_attack = 1.0f - std::exp( -dtf / 0.03f );
        C.m_release = 1.0f - std::exp( -dtf / 0.3f );
        m_cloud.focus().m_amount = cur( ParamIdE::FOCUS );   // Focus (20.10.2026)
    }

    // The reservoir: stepped only while a row reads it; fed with what the instrument hears and
    // plays (the sources as the last block left them), each standardised against its last half
    // minute -- the reservoir hears how the music departs from its recent self.
    {
        Reservoir &R = m_cloud.reservoir();
        R.m_on = 0;
        for ( int r = 0; r < ModRows; ++r )
        {
            const ModRow row = unpackModRow( m_modRows[static_cast<size_t>( r )].load( std::memory_order_relaxed ) );
            auto isRes = []( ModSourceE s ) { return s >= ModSourceE::RESERVOIR1 && s <= ModSourceE::RESERVOIR4; };
            if ( row.m_target >= 0 && row.m_depth != 0.0f && ( isRes( row.m_source ) || isRes( row.m_via ) ) )
                R.m_on = 1;
        }
        if ( m_sourcesWatched.load( std::memory_order_relaxed ) ) R.m_on = 1;
        R.m_chaos = cur( ParamIdE::RESERVOIR_CHAOS );
        R.m_leak = 1.0f - std::exp( -dtf / std::max( cur( ParamIdE::RESERVOIR_MEMORY ), 0.05f ) );
        R.m_input = cur( ParamIdE::RESERVOIR_INPUT );
        const ModSourceE feed[ReservoirInputs] = { ModSourceE::LOUDNESS,  ModSourceE::CENTROID, ModSourceE::FLUX,
                                                   ModSourceE::ROUGHNESS, ModSourceE::BEAT,     ModSourceE::NOTE,
                                                   ModSourceE::CASCADE,   ModSourceE::LENIA1 };
        const float      a = 1.0f - std::exp( -dtf / 30.0f );
        for ( int k = 0; k < ReservoirInputs; ++k )
        {
            const float v = m_mods.value( feed[k] );
            if ( !m_resStarted )
            {
                m_resMean[k] = v;
                m_resVar[k] = 0.0f;
            }
            const float d = v - m_resMean[k];
            m_resMean[k] += a * d;
            m_resVar[k] = ( 1.0f - a ) * ( m_resVar[k] + a * d * d );
            R.m_u[k] = std::clamp( 0.5f * d / ( std::sqrt( m_resVar[k] ) + 0.05f ), -2.0f, 2.0f );
        }
        m_resStarted = true;
    }

    // Partial sync: the coupling in units of the oscillators' own spread of rates -- 2.5 times it at
    // full Coupling, well past the critical strength (for a uniform spread about 1.3 times it).
    {
        PartialSync &S = m_cloud.sync();
        S.m_depth = cur( ParamIdE::SYNC_DEPTH );
        S.m_rate = cur( ParamIdE::SYNC_RATE );
        S.m_spread = cur( ParamIdE::SYNC_SPREAD );
        S.m_mode = static_cast<SyncModeE>(
            std::clamp( static_cast<int>( std::lround( cur( ParamIdE::SYNC_MODE ) ) ), 0, NumSyncModes - 1 ) );
        S.m_coupling = cur( ParamIdE::SYNC_COUPLING ) * 2.5f * TwoPi * S.m_rate * ( S.m_spread + 0.05f );
        // Chimera and Swarm live on their own time, a couple of the rate's turns: in units of it.
        if ( S.m_mode != SyncModeE::GLOBAL )
            S.m_coupling = cur( ParamIdE::SYNC_COUPLING ) * 2.0f * TwoPi * std::max( S.m_rate, 0.05f );
        S.m_swarm = cur( ParamIdE::SYNC_SWARM ) * 2.0f * TwoPi * std::max( S.m_rate, 0.05f );
        S.m_reach = cur( ParamIdE::SYNC_REACH );
        S.m_lag = 1.25f + 0.3f * std::clamp( cur( ParamIdE::SYNC_LAG ), 0.0f,
                                             1.0f );   // 1.39 (Abrams and Strogatz) at about 0.47
    }

    // The binaural cloud (its orbit turns the whole of it) and the spectral echo (its lines
    // cleared when it is switched on; its delay less the 1024 - G samples its window adds).
    {
        Binaural &b = m_cloud.binaural();
        b.m_on = cur( ParamIdE::BINAURAL ) >= 0.5f ? 1 : 0;
        b.m_span = cur( ParamIdE::BINAURAL_SPAN );
        b.m_height = cur( ParamIdE::BINAURAL_HEIGHT );
        m_binAngle += TwoPi * cur( ParamIdE::BINAURAL_ORBIT ) * dtf;
        if ( m_binAngle > Pi ) m_binAngle -= TwoPi;
        if ( m_binAngle < -Pi ) m_binAngle += TwoPi;
        b.m_angle = m_binAngle - m_headYaw;   // the head's turn held off (Phase 30, the headset)
        SpectralEcho &se = m_cloud.spectralEcho();
        const bool    on = cur( ParamIdE::SPEC_MIX ) > 0.0f ||
                           cur( ParamIdE::SPEC_TO_FAR ) * cur( ParamIdE::SPEC_MIX ) > 0.0f || m_prevSpecMix > 0.0f;
        if ( on && !m_specWasOn ) se.m_clear = 1;
        m_specWasOn = on;
        se.m_on = on ? 1 : 0;
        se.m_frames = std::max( 1.0f, ( cur( ParamIdE::SPEC_TIME ) * static_cast<float>( m_cfg.m_sampleRate ) -
                                        static_cast<float>( 1024 - G ) ) /
                                          static_cast<float>( G ) );
        se.m_tilt = cur( ParamIdE::SPEC_TILT );
        se.m_scatter = cur( ParamIdE::SPEC_SCATTER );
        se.m_feedback = cur( ParamIdE::SPEC_FEEDBACK );
        se.m_damp = cur( ParamIdE::SPEC_DAMP );

        // The melt: its time to -60 dB as the held energy's share kept a frame, the spread as a
        // diffusion (after a second the standard deviation is Spread octaves), the bands' pull to
        // their centres and their detuning growing with it.
        Melt      &me = m_cloud.melt();
        const bool meltOn = cur( ParamIdE::MELT_MIX ) > 0.0f || m_prevMeltMix > 0.0f;
        if ( meltOn && !m_meltWasOn ) me.m_clear = 1;
        m_meltWasOn = meltOn;
        me.m_on = meltOn ? 1 : 0;
        const float hopS = static_cast<float>( MeltHop ) / static_cast<float>( m_cfg.m_sampleRate );
        const float spread = cur( ParamIdE::MELT_SPREAD );
        me.m_keep = std::pow( 10.0f, -6.0f * hopS / std::max( cur( ParamIdE::MELT_TIME ), 0.1f ) );
        me.m_widen = spread * 0.693147f * std::sqrt( hopS );
        me.m_pull = 1.0f - std::exp( -2.0f * spread * hopS );
        me.m_detune = ( 0.1f + 0.4f * std::min( spread, 1.0f ) ) * TwoPi / static_cast<float>( MeltN );
    }

    // 5. The GPU: near and far, left and right, the modal hall and the spectral echo.
    // The picture's snapshot about thirty times a second, brought down with the block.
    if ( --m_snapCountdown <= 0 )
    {
        m_snapCountdown = std::max( 1, static_cast<int>( std::lround( 0.033 * m_cfg.m_sampleRate / G ) ) );
        m_cloud.requestSnapshot();
    }
    {   // a hall loaded (or a new one): up with this block, when the message thread is not just writing it
        std::unique_lock<std::mutex> lock( m_snapLock, std::try_to_lock );
        if ( lock.owns_lock() && m_hallPendingSet )
        {
            m_cloud.setHallMemory( m_hallPending.data() );
            m_hallAge = m_hallPendingAge;
            m_snapHall = m_hallPending;
            m_snapHallAge = m_hallAge;
            m_snapHallValid = true;
            m_hallPendingSet = false;
        }
    }
    {   // the layers' mixer on the card (18.12.2026): the world's and the star's gains across this block
        LayerMix &mix = m_cloud.layerMix();
        mix.m_worldFrom = m_mixFrom[static_cast<int>( MixLayerE::WORLD )];
        mix.m_worldTo = m_mixGain[static_cast<int>( MixLayerE::WORLD )];
        mix.m_starFrom = m_mixFrom[static_cast<int>( MixLayerE::SPACE )];
        mix.m_starTo = m_mixGain[static_cast<int>( MixLayerE::SPACE )];
    }
    LARGE_INTEGER qpcLaunch, qpcBack;
    QueryPerformanceCounter( &qpcLaunch );
    if ( const int after = m_cardFailAsked.exchange( -1, std::memory_order_acquire ); after >= 0 )
        m_cloud.failAfter( after );
    m_cloud.launch();
    const float *q = m_cloud.wait();
    if ( m_cloud.fault() )
    {
        renderWithoutCard();
        return;
    }
    m_chimeStrikes.fetch_add( m_cloud.chimeStrikes(), std::memory_order_relaxed );
    if ( m_chorusWas )
    {   // the night chorus's calls, counted (Phase 31)
        float chorus[4];
        m_cloud.chorusStats( chorus );
        m_chorusCalls += static_cast<long long>( chorus[0] );
    }
    QueryPerformanceCounter( &qpcBack );
    {
        const float *dots = nullptr;
        int          per = 0;
        if ( m_cloud.takeSnapshot( dots, per ) )
        {
            std::unique_lock<std::mutex> lock( m_snapLock,
                                               std::try_to_lock );   // the picture is reading: this one is skipped
            if ( lock.owns_lock() )
            {
                const size_t count = static_cast<size_t>( m_cloud.config().m_voices ) * static_cast<size_t>( per ) * 2;
                if ( m_snap.size() != count ) m_snap.resize( count );   // once: the size stays
                std::memcpy( m_snap.data(), dots, count * sizeof( float ) );
                m_snapPer = per;
                if ( const float *cells = m_cloud.lifePicture() )
                    m_snapLife.assign( cells, cells + LifeW * LifeH );
                else
                    m_snapLife.clear();
                if ( m_cloud.ripple().m_depth > 0.0f )
                {   // the ripple's string (once sized: no allocation after)
                    m_snapRipple.resize( static_cast<size_t>( RippleCells ) );
                    std::copy( std::begin( m_rippleNow ), std::end( m_rippleNow ), m_snapRipple.begin() );
                }
                else
                {
                    m_snapRipple.clear();
                }
                if ( m_cloud.hallMemory( m_snapHall.data() ) )
                {   // and the hall's memory
                    m_snapHallValid = true;
                    m_snapHallAge = m_hallAge;
                }
                ++m_snapSeq;
            }
        }
    }
    m_gpuMs.store( m_cloud.lastGpuMs(), std::memory_order_relaxed );
    for ( int s = 0; s < G; ++s )
    {
        const float *f = q + static_cast<size_t>( CloudOutChannels ) * s;
        const size_t k = static_cast<size_t>( s );
        m_nearL[k] = f[0];
        m_nearR[k] = f[1];
        m_farL[k] = f[2] * m_blk.m_farLevel;
        m_farR[k] = f[3] * m_blk.m_farLevel;
        m_modalL[k] = f[4];
        m_modalR[k] = f[5];
        m_specL[k] = f[6];
        m_specR[k] = f[7];
        m_meltL[k] = f[8];
        m_meltR[k] = f[9];
        m_nearL[k] += f[10] + f[16] + f[24];   // the chime field, the weather and the night, near and far, as the
        m_nearR[k] += f[11] + f[17] + f[25];   // voices' planes
        m_farL[k] += ( f[12] + f[18] + f[26] ) * m_blk.m_farLevel;
        m_farR[k] += ( f[13] + f[19] + f[27] ) * m_blk.m_farLevel;
        m_bloomL[k] = f[20];   // the bloom (Phase 28), its level applied on the card
        m_bloomR[k] = f[21];
        m_roomL[k] = f[22];   // the wave room (Phase 29), likewise
        m_roomR[k] = f[23];
        m_phantomL[k] = f[14];   // the phantom layer, heard dry at the end
        m_phantomR[k] = f[15];
    }
    const bool score = m_scoreOn.load( std::memory_order_relaxed );   // a visualiser is told what sounds (ScoreNotes.h)
    auto       keepPlanes = [this]
    {
        const std::vector<float> *planes[4] = { &m_nearL, &m_nearR, &m_farL, &m_farR };
        for ( int c = 0; c < 4; ++c ) std::copy( planes[c]->begin(), planes[c]->end(), m_scoreWas[c].begin() );
    };
    auto joined = [this, G]( ScorePartE part )
    {
        const std::vector<float> *planes[4] = { &m_nearL, &m_nearR, &m_farL, &m_farR };
        for ( int c = 0; c < 4; ++c ) m_scoreMeter[part].addChange( planes[c]->data(), m_scoreWas[c].data(), G );
    };
    if ( score )
    {
        for ( int c = 0; c < 4; ++c ) m_scoreVoices.add( q + c, G, c < 2 ? 1.0f : m_blk.m_farLevel, CloudOutChannels );
        for ( int c : { 10, 16, 24 } )   // the chime field, the weather and the night: near and far, left and right
            for ( int k = 0; k < 4; ++k )
                m_scoreMeter[SCORE_WORLD].add( q + c + k, G, k < 2 ? 1.0f : m_blk.m_farLevel, CloudOutChannels );
    }
    for ( int s = 0; s < G; ++s )
    {   // the wave room's output without its uniform pressure (Phase 36): a one-pole high pass at 10 Hz
        const size_t k = static_cast<size_t>( s );
        const float  l = m_roomL[k], r = m_roomR[k];
        m_roomL[k] = l - m_roomDc[0] + RoomDcPole * m_roomDc[2];
        m_roomR[k] = r - m_roomDc[1] + RoomDcPole * m_roomDc[3];
        m_roomDc[0] = l;
        m_roomDc[1] = r;
        m_roomDc[2] = m_roomL[k];
        m_roomDc[3] = m_roomR[k];
    }
    {   // The time mirror's governor (MirrorRunaway): the voices' energy and the room's at its ears -- after its high
        // pass, so its uniform pressure, never heard, does not count -- its level divided out (the air, not the knob);
        // over the ceiling the mirror's gain goes down within a twentieth of a second, under it back up over seconds.
        const WaveRoom &W = m_cloud.room();
        if ( W.m_on && W.m_mirrorOn && W.m_level > 0.0f )
        {
            double dry = 0.0, wet = 0.0;
            for ( int s = 0; s < G; ++s )
            {
                const float *f = q + static_cast<size_t>( CloudOutChannels ) * s;
                const size_t k = static_cast<size_t>( s );
                dry += static_cast<double>( f[0] ) * f[0] + static_cast<double>( f[1] ) * f[1] +
                       static_cast<double>( f[2] ) * f[2] + static_cast<double>( f[3] ) * f[3];
                wet += static_cast<double>( m_roomL[k] ) * m_roomL[k] + static_cast<double>( m_roomR[k] ) * m_roomR[k];
            }
            const double blockS = static_cast<double>( G ) / m_cfg.m_sampleRate;
            const double a = std::exp( -blockS / MirrorSmooth );
            m_mirrorDrySmooth = a * m_mirrorDrySmooth + ( 1.0 - a ) * dry;
            m_mirrorDry = std::max( m_mirrorDrySmooth, m_mirrorDry * std::exp( -blockS / MirrorHold ) );
            m_mirrorWet = a * m_mirrorWet + ( 1.0 - a ) * wet / ( static_cast<double>( W.m_level ) * W.m_level );
            const bool over = m_mirrorWet > MirrorRunaway * m_mirrorDry;
            m_mirrorGovern =
                static_cast<float>( over ? m_mirrorGovern * std::exp( -blockS / MirrorAttack )
                                         : std::min( 1.0, m_mirrorGovern * std::exp( blockS / MirrorRelease ) ) );
            m_mirrorGovern = std::max( m_mirrorGovern, 1.0e-4f );   // back up from where it can
        }
        else
        {
            m_mirrorDry = m_mirrorDrySmooth = m_mirrorWet = 0.0;
            m_mirrorGovern = 1.0f;
        }
    }
    // The layers' mixer (18.12.2026): while Space is not at full gain its sounds are rendered apart and added along
    // its ramp; at full gain straight into the planes, as they always were.
    const bool spaceApart = m_mixFrom[static_cast<int>( MixLayerE::SPACE )] != 1.0f ||
                            m_mixGain[static_cast<int>( MixLayerE::SPACE )] != 1.0f;
    if ( spaceApart )
        for ( std::vector<float> *b : { &m_mixL, &m_mixR, &m_mixFarL, &m_mixFarR } )
            std::fill( b->begin(), b->end(), 0.0f );
    float *spL = spaceApart ? m_mixL.data() : m_nearL.data(), *spR = spaceApart ? m_mixR.data() : m_nearR.data();
    float *spFarL = spaceApart ? m_mixFarL.data() : m_farL.data();
    float *spFarR = spaceApart ? m_mixFarR.data() : m_farR.data();
    if ( score ) keepPlanes();
    renderWreck( spL, spR, G );     // the wreck (Phase 34), into the near plane as the voices
    renderMagneto( spL, spR, G );   // the magnetosphere and the throats (Phase 35), likewise
    renderThroat( spL, spR, G );
    renderPulsar( spL, spR, G );   // the four sounds of space (Phase 38), likewise
    renderMeteors( spL, spR, G );
    renderPrimordial( spL, spR, G );
    renderRings( spL, spR, spFarL, spFarR, G );
    if ( spaceApart )
        for ( int s = 0; s < G; ++s )
        {
            const size_t k = static_cast<size_t>( s );
            const float  g = mixAt( MixLayerE::SPACE, s, G );
            m_nearL[k] += g * m_mixL[k];
            m_nearR[k] += g * m_mixR[k];
            m_farL[k] += g * m_mixFarL[k];
            m_farR[k] += g * m_mixFarR[k];
        }
    if ( score )
    {
        joined( SCORE_SPACE );
        keepPlanes();
    }
    // The near layer (29.11.2026): Noctuary's voices, on the CPU, into the planes as the card's voices are; their Dry
    // share waits for the end of the effects, their sends for the second echo and the far hall.
    for ( std::vector<float> *b : { &m_nearDryL, &m_nearDryR, &m_nearSendL, &m_nearSendR, &m_nearHallL, &m_nearHallR } )
        std::fill( b->begin(), b->end(), 0.0f );
    const bool nearSounds =
        m_nearLayer.render( G, m_nearL.data(), m_nearR.data(), m_farL.data(), m_farR.data(), m_nearDryL.data(),
                            m_nearDryR.data(), m_nearSendL.data(), m_nearSendR.data(), m_nearHallL.data(),
                            m_nearHallR.data(), m_mixFrom[static_cast<int>( MixLayerE::NEAR_LAYER )],
                            m_mixGain[static_cast<int>( MixLayerE::NEAR_LAYER )] );
    if ( nearSounds )
        for ( int s = 0; s < G; ++s )
        {   // the hall's send: into the far plane, ahead of the hall
            const size_t k = static_cast<size_t>( s );
            m_farL[k] += m_nearHallL[k];
            m_farR[k] += m_nearHallR[k];
        }
    if ( score )
    {
        joined( SCORE_NEAR );
        for ( const std::vector<float> *b : { &m_nearDryL, &m_nearDryR } ) m_scoreMeter[SCORE_NEAR].add( b->data(), G );
        for ( ScoreMeter &m : m_scoreMeter ) m.close( G, m_cfg.m_sampleRate );
        m_scoreVoices.close( G, m_cfg.m_sampleRate );
    }
    // A level from the last block's to this one's, across the block (no zipper when it is modulated).
    auto ramp = [G]( float from, float to, int s )
    { return from + ( to - from ) * static_cast<float>( s + 1 ) / static_cast<float>( G ); };

    // 6. The near plane, as Noctuary's: two echoes, the second in series after the first, receding
    //    partly into the far plane; a small reverb; the early reflections of a room, from the dry voices.
    std::copy( m_nearL.begin(), m_nearL.end(), m_dryL.begin() );
    std::copy( m_nearR.begin(), m_nearR.end(), m_dryR.begin() );
    m_delay.set( cur( ParamIdE::DELAY_TIME_L ), cur( ParamIdE::DELAY_TIME_R ), cur( ParamIdE::DELAY_FEEDBACK ),
                 cur( ParamIdE::DELAY_CROSS ), cur( ParamIdE::DELAY_DAMP ), cur( ParamIdE::DELAY_ABSORB ) );
    m_delay.setDuck( cur( ParamIdE::DELAY_DUCK ) );
    m_delay.process( m_nearL.data(), m_nearR.data(), m_wetL.data(), m_wetR.data(), G );
    {
        const float m1 = cur( ParamIdE::DELAY_MIX ), t1 = cur( ParamIdE::DELAY_TO_FAR );
        for ( int s = 0; s < G; ++s )
        {
            const size_t k = static_cast<size_t>( s );
            const float  m = ramp( m_prevDelayMix, m1, s ), tf = ramp( m_prevDelayToFar, t1, s );
            m_nearL[k] += m_wetL[k] * m;
            m_nearR[k] += m_wetR[k] * m;
            m_farL[k] += m_wetL[k] * tf;
            m_farR[k] += m_wetR[k] * tf;
        }
        m_prevDelayMix = m1;
        m_prevDelayToFar = t1;
    }
    m_delay2.set( cur( ParamIdE::DELAY2_TIME_L ), cur( ParamIdE::DELAY2_TIME_R ), cur( ParamIdE::DELAY2_FEEDBACK ),
                  cur( ParamIdE::DELAY_CROSS ), cur( ParamIdE::DELAY2_DAMP ), cur( ParamIdE::DELAY_ABSORB ) );
    m_delay2.setDuck( cur( ParamIdE::DELAY_DUCK ) );
    if ( nearSounds )
    {   // the near layer's send (29.11.2026): added to what the second echo hears, the near plane left as it is
        for ( int s = 0; s < G; ++s )
        {
            const size_t k = static_cast<size_t>( s );
            m_nearSendL[k] += m_nearL[k];
            m_nearSendR[k] += m_nearR[k];
        }
        m_delay2.process( m_nearSendL.data(), m_nearSendR.data(), m_wetL.data(), m_wetR.data(), G );
    }
    else
        m_delay2.process( m_nearL.data(), m_nearR.data(), m_wetL.data(), m_wetR.data(), G );
    {
        const float m2 = cur( ParamIdE::DELAY2_MIX ), t2 = cur( ParamIdE::DELAY2_TO_FAR );
        for ( int s = 0; s < G; ++s )
        {
            const size_t k = static_cast<size_t>( s );
            const float  m = ramp( m_prevDelay2Mix, m2, s ), tf = ramp( m_prevDelay2ToFar, t2, s );
            m_nearL[k] += m_wetL[k] * m;
            m_nearR[k] += m_wetR[k] * m;
            m_farL[k] += m_wetL[k] * tf;
            m_farR[k] += m_wetR[k] * tf;
        }
        m_prevDelay2Mix = m2;
        m_prevDelay2ToFar = t2;
    }
    {   // The long loop (20.10.2026): the dry voices into many seconds of delay, onto the near plane and into the far.
        const float ml = cur( ParamIdE::LOOP_MIX ), tl = cur( ParamIdE::LOOP_TO_FAR );
        if ( ml > 0.0f || m_prevLoopMix > 0.0f )   // Mix 0: off, To Far too (it is a share of the loop's output)
        {
            m_loop.set( cur( ParamIdE::LOOP_TIME ), cur( ParamIdE::LOOP_FEEDBACK ), cur( ParamIdE::LOOP_TONE ),
                        cur( ParamIdE::LOOP_DRIVE ) );
            m_loop.process( m_dryL.data(), m_dryR.data(), m_wetL.data(), m_wetR.data(), G );
            for ( int s = 0; s < G; ++s )
            {
                const size_t k = static_cast<size_t>( s );
                const float  m = ramp( m_prevLoopMix, ml, s ), tf = ramp( m_prevLoopToFar, tl * ml, s );
                m_nearL[k] += m_wetL[k] * m;
                m_nearR[k] += m_wetR[k] * m;
                m_farL[k] += m_wetL[k] * tf;
                m_farR[k] += m_wetR[k] * tf;
            }
        }
        m_prevLoopMix = ml;
        m_prevLoopToFar = tl * ml;
    }
    {   // the spectral echo, from the GPU: onto the near plane and partly into the far
        const float m3 = cur( ParamIdE::SPEC_MIX ), t3 = cur( ParamIdE::SPEC_TO_FAR ) * m3;
        for ( int s = 0; s < G; ++s )
        {
            const size_t k = static_cast<size_t>( s );
            const float  m = ramp( m_prevSpecMix, m3, s ), tf = ramp( m_prevSpecToFar, t3, s );
            m_nearL[k] += m_specL[k] * m;
            m_nearR[k] += m_specR[k] * m;
            m_farL[k] += m_specL[k] * tf;
            m_farR[k] += m_specR[k] * tf;
        }
        m_prevSpecMix = m3;
        m_prevSpecToFar = t3;
    }
    {   // the melt, from the GPU: onto the near plane and partly into the far
        const float m4 = cur( ParamIdE::MELT_MIX ), t4 = cur( ParamIdE::MELT_TO_FAR ) * m4;
        for ( int s = 0; s < G; ++s )
        {
            const size_t k = static_cast<size_t>( s );
            const float  m = ramp( m_prevMeltMix, m4, s ), tf = ramp( m_prevMeltToFar, t4, s );
            m_nearL[k] += m_meltL[k] * m;
            m_nearR[k] += m_meltR[k] * m;
            m_farL[k] += m_meltL[k] * tf;
            m_farR[k] += m_meltR[k] * tf;
        }
        m_prevMeltMix = m4;
        m_prevMeltToFar = t4;
    }
    m_nearRev.setSpace( 0.3f, 20000.0f, 80.0f );
    m_nearRev.set( 0.6f, cur( ParamIdE::NEAR_DECAY ), cur( ParamIdE::NEAR_DAMP ), 5.0f, false,
                   cur( ParamIdE::NEAR_MIX ) );
    m_nearRev.process( m_nearL.data(), m_nearR.data(), G );
    m_early.setRoom( cur( ParamIdE::EARLY_SIZE ), cur( ParamIdE::EARLY_ABSORB ), 1.0f );
    m_early.setSource( 0.0f, m_srcDistance );
    m_early.setLevel( cur( ParamIdE::EARLY_LEVEL ) );
    if ( m_early.active() ) m_early.process( m_dryL.data(), m_dryR.data(), m_nearL.data(), m_nearR.data(), G );

    // 7. The far plane is heard only through the far reverb: the swell of the diffusion first, the
    //    hall stepping aside for the near plane band by band after (Unmask).
    //    But not its lows (Far Low Cut, 11.11.2026): a hall of half a minute makes mud of the bass and the low mids,
    //    and a far voice's fundamental loses nothing by standing dry. Under the knob the plane is taken out by a low
    //    pass of 12 dB an octave and heard as it is; the hall gets the plane less that, so the two sum to the plane
    //    exactly. At 20 Hz the split is off and the plane goes into the hall whole, as it always did.
    {
        const float fc = cur( ParamIdE::FAR_LOWCUT );
        if ( fc > 21.0f )
        {
            m_farLp[0].setQ( fc, SqrtHalf, static_cast<float>( m_cfg.m_sampleRate ) );
            m_farLp[1].copyCoefficients( m_farLp[0] );
            for ( int s = 0; s < G; ++s )
            {
                const size_t k = static_cast<size_t>( s );
                m_farLowL[k] = m_farLp[0].lp( m_farL[k] );
                m_farLowR[k] = m_farLp[1].lp( m_farR[k] );
                m_farL[k] -= m_farLowL[k];
                m_farR[k] -= m_farLowR[k];
            }
            m_farLowOn = true;
        }
        else if ( m_farLowOn )
        {
            std::fill( m_farLowL.begin(), m_farLowL.end(), 0.0f );
            std::fill( m_farLowR.begin(), m_farLowR.end(), 0.0f );
            m_farLp[0].reset();
            m_farLp[1].reset();
            m_farLowOn = false;
        }
    }
    m_diffuser.set( cur( ParamIdE::FAR_DIFFUSE ) );
    m_diffuser.process( m_farL.data(), m_farR.data(), G );
    m_far.setMode( std::clamp( static_cast<int>( std::lround( cur( ParamIdE::FAR_MODE ) ) ), 0, NumFarModes - 1 ) );
    m_far.set( cur( ParamIdE::FAR_SIZE ), cur( ParamIdE::FAR_DECAY ), cur( ParamIdE::FAR_DAMP ),
               cur( ParamIdE::FAR_PRE_DELAY ), cur( ParamIdE::FAR_FREEZE ) >= 0.5f, 1.0f );
    m_far.setSpace( 0.5f, 9000.0f, 60.0f );
    m_far.process( m_farL.data(), m_farR.data(), G );
    m_unmask.set( cur( ParamIdE::FAR_UNMASK ), 0.3f, 0.5f );
    m_unmask.process( m_nearL.data(), m_nearR.data(), m_farL.data(), m_farR.data(), G );

    // 8. Together: the near plane, the far hall and the modal hall.
    {
        const float ml = cur( ParamIdE::MODAL_LEVEL );
        for ( int s = 0; s < G; ++s )
        {
            const size_t k = static_cast<size_t>( s );
            const float  m = ramp( m_prevModalLevel, ml, s );
            m_nearL[k] += m_farL[k] + m_modalL[k] * m + m_bloomL[k] + m_roomL[k] + m_farLowL[k];
            m_nearR[k] += m_farR[k] + m_modalR[k] * m + m_bloomR[k] + m_roomR[k] + m_farLowR[k];
        }
        m_prevModalLevel = ml;
        if ( nearSounds )   // the near layer's Dry share, past every effect (only then: a silent layer changes no bit)
            for ( int s = 0; s < G; ++s )
            {
                m_nearL[static_cast<size_t>( s )] += m_nearDryL[static_cast<size_t>( s )];
                m_nearR[static_cast<size_t>( s )] += m_nearDryR[static_cast<size_t>( s )];
            }
    }
    // a merger (Phase 33), into the mix as the rooms are (with Space's gain on it)
    renderMerger( m_nearL.data(), m_nearR.data(), G, m_mixFrom[static_cast<int>( MixLayerE::SPACE )],
                  m_mixGain[static_cast<int>( MixLayerE::SPACE )] );
    renderSofar( m_nearL.data(), m_nearR.data(), G );    // the deep channel (Phase 34): all of it heard again
    // Binaural: the master leaves the two ears alone (no mono bass, no width): both would undo the head.
    if ( cur( ParamIdE::BINAURAL ) >= 0.5f )
        m_midSide.set( 20.0f, 0.0f, 1.0f );
    else
        m_midSide.set( cur( ParamIdE::BASS_MONO ), 0.0f, cur( ParamIdE::STEREO_WIDTH ) );
    m_midSide.process( m_nearL.data(), m_nearR.data(), G );
    // The image (20.10.2026, Image.h): the width per band, but not on the two ears of the binaural mode.
    m_image.set( cur( ParamIdE::BINAURAL ) >= 0.5f ? 0.0f : cur( ParamIdE::IMAGE ) );
    m_image.process( m_nearL.data(), m_nearR.data(), G );
    // The phantom layer after everything (Phase 27): the turn of phase between the ears is all there is to hear,
    // and the echoes, the rooms and the width would blur it.
    for ( int s = 0; s < G; ++s )
    {
        m_nearL[static_cast<size_t>( s )] += m_phantomL[static_cast<size_t>( s )];
        m_nearR[static_cast<size_t>( s )] += m_phantomR[static_cast<size_t>( s )];
    }
    // The tonal balance (21.10.2026, Balance.h): the same on both ears, so the binaural mode keeps it too.
    m_balance.set( cur( ParamIdE::BALANCE ) );
    leanBalance( m_balance, BalanceLo, BalanceHi, m_brain.bassPresence(), m_brain.bassSwellDb() );
    m_balance.process( m_nearL.data(), m_nearR.data(), G );
    {   // the mids taken down after the balance (29.11.2026): -6.0 dB at 775 Hz times Balance
        const float dip = -6.0f * std::clamp( cur( ParamIdE::BALANCE ), 0.0f, 1.0f );
        if ( dip != m_midDipDb )
        {
            static const ToneBand Dip[1] = { { ToneBandE::BELL, 775.0f, 1.1f } };
            if ( m_midDipDb > 0.0f ) m_midDip.prepare( m_cfg.m_sampleRate, Dip, 1 );
            m_midDipDb = dip;
            m_midDip.setGains( &m_midDipDb );
        }
    }
    m_midDip.process( m_midDipState, m_nearL.data(), m_nearR.data(), G );
    // the piece's own light and width (31.12.2026); the binaural mode's two ears keep their width
    m_pieceTone.process( dbToGain( m_brain.toneDb() ), cur( ParamIdE::BINAURAL ) >= 0.5f ? 1.0f : dbToGain( m_brain.wideDb() ),
                         m_nearL.data(), m_nearR.data(), G, m_cfg.m_sampleRate );
    // The highs tamed (25.11.2026, Tame.h): what the Balance's four slow decibels leave over Rich's calm presence and air.
    m_tame.process( m_nearL.data(), m_nearR.data(), G, cur( ParamIdE::TAME ) );
    followFloor( m_nearL.data(), m_nearR.data(), G );   // Floor (Phase 32): how much of the mix is the floor
    // Subsonic (29.11.2026): 24 dB/oct under 25 Hz, where a mastering engineer cuts -- nothing to hear down there,
    // but headroom taken, the limiter driven and speaker cones moved for nothing.
    for ( int s = 0; s < G; ++s )
    {
        float lp, bp, hp;
        m_subHpL[0].tick( m_nearL[static_cast<size_t>( s )], lp, bp, hp );
        m_subHpL[1].tick( hp, lp, bp, m_nearL[static_cast<size_t>( s )] );
        m_subHpR[0].tick( m_nearR[static_cast<size_t>( s )], lp, bp, hp );
        m_subHpR[1].tick( hp, lp, bp, m_nearR[static_cast<size_t>( s )] );
    }
    for ( int s = 0; s < G; ++s )
    {   // the master, the soft clip that rounds the sample peaks, then the true-peak limiter for what lies between them
        const size_t k = static_cast<size_t>( s );
        m_nearL[k] = masterClip( m_nearL[k] * m_blk.m_master );
        m_nearR[k] = masterClip( m_nearR[k] * m_blk.m_master );
    }
    m_limiter.process( m_nearL.data(), m_nearR.data(), G );
    {   // The panic's gate, after everything: down within the block it came in, shut while it holds, open again
        // over four blocks (about 10 ms) when the instrument wakes.
        const float to = m_halt == 0 ? std::min( 1.0f, m_haltGain + 0.25f ) : 0.0f;
        if ( m_haltGain != 1.0f || to != 1.0f )
            for ( int s = 0; s < G; ++s )
            {
                const size_t k = static_cast<size_t>( s );
                const float  g = ramp( m_haltGain, to, s );
                m_nearL[k] *= g;
                m_nearR[k] *= g;
            }
        m_haltGain = to;
    }
    for ( int s = 0; s < G; ++s )
    {
        const size_t at = static_cast<size_t>( ( pos + s ) & m_ringMask ) * 2;
        m_ring[at] = m_nearL[static_cast<size_t>( s )];
        m_ring[at + 1] = m_nearR[static_cast<size_t>( s )];
    }
    m_renderPos.store( pos + G, std::memory_order_release );
    LARGE_INTEGER qpcEnd, qpcFreq;
    QueryPerformanceCounter( &qpcEnd );
    QueryPerformanceFrequency( &qpcFreq );
    auto keepWorst = [&]( std::atomic<int> &at, LONGLONG from, LONGLONG to )
    {
        const int us = static_cast<int>( ( to - from ) * 1000000 / qpcFreq.QuadPart );
        int       worst = at.load( std::memory_order_relaxed );
        while ( us > worst && !at.compare_exchange_weak( worst, us, std::memory_order_relaxed ) )
        {
        }
    };
    keepWorst( m_worstBlockUs, qpcStart.QuadPart, qpcEnd.QuadPart );
    keepWorst( m_worstPrepUs, qpcStart.QuadPart, qpcLaunch.QuadPart );
    keepWorst( m_worstWaitUs, qpcLaunch.QuadPart, qpcBack.QuadPart );
    keepWorst( m_worstPostUs, qpcBack.QuadPart, qpcEnd.QuadPart );
}

int Engine::scoreNotes( ScoreNote *out, int most ) const
{
    int n = m_nearLayer.scoreNotes( out, most );   // first: they are the ones the ear follows
    for ( int k = 0; k < n; ++k ) out[k].m_slot += static_cast<std::uint32_t>( MaxViewVoices );
    for ( size_t i = 0; i < static_cast<size_t>( MaxViewVoices ) && n < most; ++i )
    {
        const float hz = m_viewHz[i].load( std::memory_order_relaxed );
        const int   source = m_viewSource[i].load( std::memory_order_relaxed );
        if ( hz <= 0.0f || source > 2 ) continue;
        const bool ground = m_scoreGround[i].load( std::memory_order_relaxed );
        out[n++] = { static_cast<std::uint32_t>( i ), m_scoreBorn[i].load( std::memory_order_relaxed ),
                     static_cast<double>( hz ), m_scoreGain[i].load( std::memory_order_relaxed ),
                     ground ? "foundation" : source == 0 ? "keys" : "pad" };
    }
    return n;
}

void Engine::scoreLayers( ScoreLayer *out ) const
{
    static const char *const Names[SCORE_PARTS] = { "Conductor pad", "Second pad", "Played pad", "Near voices",
                                                    "Foundation",    "World",      "Space" };
    static_assert( SCORE_PARTS <= ScoreLayers, "a layer for every part" );
    ScoreShares shares;
    ScoreNote   notes[ScoreHeardMost];
    const int   n = scoreNotes( notes, ScoreHeardMost );
    for ( int k = 0; k < n; ++k )
        if ( notes[k].m_slot < static_cast<std::uint32_t>( MaxViewVoices ) )
        {
            const int source = m_viewSource[notes[k].m_slot].load( std::memory_order_relaxed );
            shares.add( m_scoreGround[notes[k].m_slot].load( std::memory_order_relaxed ) ? SCORE_FOUNDATION
                        : source == 0                                                    ? SCORE_KEYS
                        : source == 1                                                    ? SCORE_CONDUCTOR
                                                                                         : SCORE_SECOND,
                        notes[k].m_gain, notes[k].m_hz );
        }
    const ScoreLayer voices = m_scoreVoices.layer( "" );
    for ( int k = 0; k < ScoreLayers; ++k ) out[k] = ScoreLayer{};
    for ( int k : { SCORE_CONDUCTOR, SCORE_SECOND, SCORE_KEYS, SCORE_FOUNDATION } )
        out[k] = shares.of( k, voices, Names[k] );
    for ( int k : { SCORE_NEAR, SCORE_WORLD, SCORE_SPACE } ) out[k] = m_scoreMeter[k].layer( Names[k] );
}

}   // namespace additiv
