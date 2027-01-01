/**
 * @file selftest.cpp
 * @brief additiv_selftest: the instrument around the cloud -- the parameter table, the tuning, notes
 *        that begin on their sample, silence, determinism, the conductor's Autoplay, stealing,
 *        release, the real-time path without underruns, the echoes and the modal hall. Needs the
 *        GPU; the cloud's own measurements are probe's selftest.
 * @author Rene Weller
 */
#include "additiv/Clocks.h"
#include "additiv/Engine.h"
#include "additiv/Handover.h"
#include "additiv/Sea.h"
#include "additiv/Search.h"
#include "additiv/Sun.h"
#include "additiv/Journey.h"
#include "additiv/NameList.h"
#include "additiv/NightDirector.h"
#include "additiv/Describe.h"
#include "additiv/Find.h"
#include "additiv/Focus.h"
#include "additiv/Landscape.h"
#include "additiv/Motion.h"
#include "additiv/Presets.h"
#include "additiv/Route.h"
#include "additiv/PresetMap.h"
#include "additiv/Spectrum.h"
#include "TestRate.h"
#include "../Plugin/JamNotes.h"   // the family jam's notes (plan E3): JUCE-free, the plugin's own code

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <complex>
#include <functional>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <memory>
#include <vector>

using namespace additiv;

namespace
{

int g_failures = 0;   ///< checks that failed

/**
 * @brief Prints one check's result and counts a failure.
 * @param[in] good    whether it passed
 * @param[in] what    what was checked
 * @param[in] detail  the measured values
 */
void check( bool good, const char *what, const std::string &detail )
{
    std::printf( "  %s  %-52s %s\n", good ? "ok  " : "FAIL", what, detail.c_str() );
    if ( !good ) ++g_failures;
}

/**
 * @brief A string from a printf format.
 * @param[in] fmt  the format
 * @return the text
 * @param[in] ...   its values
 */
std::string fmt( const char *fmt, ... )
{
    char    buf[512];
    va_list ap;
    va_start( ap, fmt );
    std::vsnprintf( buf, sizeof buf, fmt, ap );
    va_end( ap );
    return buf;
}

constexpr double Rate = additiv::DefaultSampleRate;   ///< the rate every test runs at, Hz
constexpr int    Second = static_cast<int>( Rate );   ///< a second's frames at it

/**
 * @brief An offline engine at 48 kHz with 256-sample host blocks.
 * @param[in,out] e      the engine
 * @param[in]     brain  whether the conductor plays
 * @param[in]     seed   the dice
 * @return true when it is prepared
 */
bool openOffline( Engine &e, bool brain, std::uint64_t seed = 0x5EEDu )
{
    e.setRealtime( false );
    e.setParam( ParamIdE::BRAIN_ON, brain ? 1.0f : 0.0f );
    EngineConfig c;
    c.m_maxHostBlock = 256;
    c.m_realtimeGpuClass = false;
    c.m_seed = seed;
    std::string error;
    if ( e.prepare( c, &error ) ) return true;
    std::printf( "  FAIL  the engine did not prepare: %s\n", error.c_str() );
    ++g_failures;
    return false;
}

/**
 * @brief Renders seconds of an engine into interleaved stereo.
 * @param[in,out] e        the engine
 * @param[in]     seconds  how long
 * @return the samples
 */
std::vector<float> render( Engine &e, double seconds )
{
    const int          n = 256;
    const int          blocks = static_cast<int>( seconds * Rate / n );
    std::vector<float> lr;
    lr.reserve( static_cast<size_t>( blocks ) * n * 2 );
    std::vector<float> L( n ), R( n );
    for ( int b = 0; b < blocks; ++b )
    {
        e.process( L.data(), R.data(), n );
        for ( int i = 0; i < n; ++i )
        {
            lr.push_back( L[i] );
            lr.push_back( R[i] );
        }
    }
    return lr;
}

/**
 * @brief RMS of a stretch of interleaved stereo, in dBFS.
 * @param[in] lr    samples
 * @param[in] from  first frame
 * @param[in] to    end frame
 * @return dBFS
 */
double rmsDb( const std::vector<float> &lr, size_t from, size_t to )
{
    double sq = 0.0;
    to = std::min( to, lr.size() / 2 );
    for ( size_t i = from * 2; i < to * 2; ++i ) sq += static_cast<double>( lr[i] ) * lr[i];
    const double rms = std::sqrt( sq / std::max<double>( 1.0, static_cast<double>( ( to - from ) * 2 ) ) );
    return 20.0 * std::log10( std::max( rms, 1e-12 ) );
}

/**
 * @brief Every effect off: what is heard is the voices alone.
 * @param[in,out] e  the engine (before or after prepare)
 */
void noEffects( Engine &e )
{
    for ( ParamIdE id :
          { ParamIdE::FAR_LEVEL, ParamIdE::EARLY_LEVEL, ParamIdE::NEAR_MIX, ParamIdE::DELAY_MIX, ParamIdE::DELAY_TO_FAR,
            ParamIdE::DELAY2_MIX, ParamIdE::DELAY2_TO_FAR, ParamIdE::MODAL_LEVEL, ParamIdE::FAR_UNMASK, ParamIdE::IMAGE,
            ParamIdE::BALANCE, ParamIdE::FOCUS, ParamIdE::TAME, ParamIdE::KEY_DARK } )
        e.setParam( id, 0.0f );
}

/**
 * @brief The conductors as they were before the harmonic frame (25.11.2026): for the tests of a knob that the frame's
 *        vetoes would otherwise decide for it.
 * @param[in,out] e  the engine
 */
void noFrame( Engine &e )
{
    e.setParam( ParamIdE::BRAIN_FRAME, 0.0f );
}

/**
 * @brief Every effect off, and a short envelope: what is heard is the voice and then only what a test opens.
 * @param[in,out] e  the engine (before or after prepare)
 */
void quietEffects( Engine &e )
{
    noEffects( e );
    e.setParam( ParamIdE::ATTACK, 0.01f );
    e.setParam( ParamIdE::RELEASE, 0.05f );
    e.setParam( ParamIdE::SUSTAIN, 1.0f );
}

/**
 * @brief The level of one frequency in a stretch of the mono sum (a Goertzel filter under a Hann window).
 * @param[in] lr    interleaved stereo
 * @param[in] from  first frame
 * @param[in] to    one past the last frame
 * @param[in] hz    the frequency
 * @return its level in dB (relative; only differences mean anything)
 */
double toneDb( const std::vector<float> &lr, size_t from, size_t to, double hz )
{
    const double w = TwoPiD * hz / Rate, c = 2.0 * std::cos( w );
    double       s1 = 0.0, s2 = 0.0;
    const size_t len = to - from;
    for ( size_t i = 0; i < len; ++i )
    {
        const double win =
            0.5 - 0.5 * std::cos( TwoPiD * static_cast<double>( i ) / static_cast<double>( len ) );
        const double x = win * ( lr[2 * ( from + i )] + lr[2 * ( from + i ) + 1] );
        const double s = x + c * s1 - s2;
        s2 = s1;
        s1 = s;
    }
    return 10.0 * std::log10( std::max( s1 * s1 + s2 * s2 - c * s1 * s2, 1e-30 ) );
}

/**
 * @brief One frequency in one channel of a stretch, as a complex value (Goertzel under a Hann window).
 * @param[in] lr       interleaved stereo
 * @param[in] from     first frame
 * @param[in] to       one past the last frame
 * @param[in] hz       the frequency
 * @param[in] channel  0 left, 1 right
 * @return its complex amplitude (relative; the phase and the ratio between channels mean something)
 */
std::complex<double> toneAt( const std::vector<float> &lr, size_t from, size_t to, double hz, int channel )
{
    const double         w = TwoPiD * hz / Rate;
    std::complex<double> acc( 0.0, 0.0 );
    const size_t         len = to - from;
    for ( size_t i = 0; i < len; ++i )
    {
        const double win =
            0.5 - 0.5 * std::cos( TwoPiD * static_cast<double>( i ) / static_cast<double>( len ) );
        acc += win * static_cast<double>( lr[2 * ( from + i ) + static_cast<size_t>( channel )] ) *
               std::polar( 1.0, -w * static_cast<double>( from + i ) );
    }
    return acc;
}

/**
 * @brief How the bands of a sound move: the levels of seven octaves from 100 Hz in windows of 50 ms, for comparing two
 *        renders of one scene whose samples need not agree.
 * @param[in] lr    interleaved stereo
 * @param[in] rate  its rate, Hz
 * @return per window and octave its level in dB (seven values a window)
 */
std::vector<double> bandCourse( const std::vector<float> &lr, double rate )
{
    constexpr int       Octaves = 7;
    const size_t        n = lr.size() / 2, hop = static_cast<size_t>( std::lround( rate * 0.05 ) ), windows = n / hop;
    std::vector<double> course( windows * Octaves );
    for ( int o = 0; o < Octaves; ++o )
    {   // a band pass of an octave (RBJ), run twice
        const double w = TwoPiD * 100.0 * std::sqrt( 2.0 ) * std::exp2( o ) / rate;
        const double alpha = std::sin( w ) / ( 2.0 * std::sqrt( 2.0 ) ), a0 = 1.0 + alpha;
        const double b0 = alpha / a0, a1 = -2.0 * std::cos( w ) / a0, a2 = ( 1.0 - alpha ) / a0;
        double       x[2][2] = {}, y[2][2] = {};
        for ( size_t f = 0; f < windows; ++f )
        {
            double sq = 0.0;
            for ( size_t i = f * hop; i < ( f + 1 ) * hop; ++i )
            {
                double v = 0.5 * ( static_cast<double>( lr[2 * i] ) + lr[2 * i + 1] );
                for ( int s = 0; s < 2; ++s )
                {
                    const double out = b0 * ( v - x[s][1] ) - a1 * y[s][0] - a2 * y[s][1];
                    x[s][1] = x[s][0];
                    x[s][0] = v;
                    y[s][1] = y[s][0];
                    y[s][0] = out;
                    v = out;
                }
                sq += v * v;
            }
            course[f * Octaves + static_cast<size_t>( o )] =
                10.0 * std::log10( std::max( sq / static_cast<double>( hop ), 1e-12 ) );
        }
    }
    return course;
}

/**
 * @brief How alike two courses are (bandCourse): their correlation, every octave about its own mean.
 * @param[in] a  one
 * @param[in] b  the other
 * @return -1 .. 1
 */
double alike( const std::vector<double> &a, const std::vector<double> &b )
{
    const size_t n = std::min( a.size(), b.size() ) / 7;
    double       ab = 0.0, aa = 0.0, bb = 0.0;
    for ( size_t o = 0; o < 7; ++o )
    {
        double ma = 0.0, mb = 0.0;
        for ( size_t f = 0; f < n; ++f )
        {
            ma += a[f * 7 + o] / static_cast<double>( n );
            mb += b[f * 7 + o] / static_cast<double>( n );
        }
        for ( size_t f = 0; f < n; ++f )
        {
            const double x = a[f * 7 + o] - ma, y = b[f * 7 + o] - mb;
            ab += x * y;
            aa += x * x;
            bb += y * y;
        }
    }
    return ab / std::sqrt( std::max( aa * bb, 1e-30 ) );
}

/**
 * @brief The frequencies of the sounding voices, lowest first.
 * @param[in] e  the engine
 * @return Hz of each voice that sounds
 */
std::vector<double> soundingAll( const Engine &e )
{
    std::vector<double> hz;
    for ( int i = 0; i < 16; ++i )
        if ( e.voiceView( i ).m_hz > 0.0f ) hz.push_back( e.voiceView( i ).m_hz );
    std::sort( hz.begin(), hz.end() );
    return hz;
}

/**
 * @brief The frequency of the first sounding voice.
 * @param[in] e  the engine
 * @return Hz, 0 when none sounds
 */
double soundingHz( const Engine &e )
{
    for ( int i = 0; i < 16; ++i )
        if ( e.voiceView( i ).m_hz > 0.0f ) return e.voiceView( i ).m_hz;
    return 0.0;
}

/**
 * @brief Which tests run, and how long each took.
 *
 * The tests are numbered blocks in main(); each opens with `if ( wanted( n, "title" ) )`. That call
 * closes the clock of the test before it, decides whether test n runs, and when it does, starts its
 * clock (20.11.2026: a full run takes 17 to 20 minutes on the card, and nobody knew where they went).
 */
struct Selection
{
    int                                   m_from = 1;       ///< `--from N`: N and after
    std::vector<std::pair<int, int>>      m_only;           ///< `--only`: inclusive ranges; empty = all
    std::vector<bool>                     m_hit;            ///< per `--only` range: whether a test matched it
    bool                                  m_list = false;   ///< `--list`: print the tests, run none
    int                                   m_current = 0;    ///< the test whose clock runs, 0 = none
    const char                           *m_title = "";     ///< its title
    std::chrono::steady_clock::time_point m_start;          ///< when it began
    std::vector<std::pair<double, int>>   m_times;          ///< (seconds, number) of every test that ran
    std::vector<std::string>              m_titles;         ///< their titles, in the same order
};

Selection g_sel;   ///< the one selection of this run

/**
 * @brief Stops the running test's clock and prints its wall time.
 */
void finishTest()
{
    if ( g_sel.m_current == 0 ) return;
    const double s = std::chrono::duration<double>( std::chrono::steady_clock::now() - g_sel.m_start ).count();
    std::printf( "  [time] %3d  %.1f s\n", g_sel.m_current, s );
    g_sel.m_times.emplace_back( s, g_sel.m_current );
    g_sel.m_titles.emplace_back( g_sel.m_title );
    g_sel.m_current = 0;
}

/**
 * @brief Whether test n runs; starts its clock when it does (and stops the previous one).
 * @param[in] n      the test's number
 * @param[in] title  its title, for `--list` and the timing summary
 * @return true when it is selected
 */
bool wanted( int n, const char *title )
{
    finishTest();
    if ( g_sel.m_list )
    {
        std::printf( "%4d  %s\n", n, title );
        return false;
    }
    if ( n < g_sel.m_from ) return false;
    if ( !g_sel.m_only.empty() )
    {
        bool in = false;
        for ( size_t r = 0; r < g_sel.m_only.size(); ++r )
            if ( n >= g_sel.m_only[r].first && n <= g_sel.m_only[r].second )
            {
                in = true;
                g_sel.m_hit[r] = true;
            }
        if ( !in ) return false;
    }
    std::printf( "[%d] %s\n", n, title );
    g_sel.m_current = n;
    g_sel.m_title = title;
    g_sel.m_start = std::chrono::steady_clock::now();
    return true;
}

/**
 * @brief Reads `--only 62,113-117` into ranges.
 * @param[in] text  numbers and ranges, comma-separated
 * @return true when every item was a number or a range a-b with a <= b
 */
bool parseOnly( const char *text )
{
    std::string       item;
    const std::string all = std::string( text ) + ",";
    for ( char ch : all )
    {
        if ( ch != ',' )
        {
            item += ch;
            continue;
        }
        if ( item.empty() ) continue;
        char      *end = nullptr;
        const long a = std::strtol( item.c_str(), &end, 10 );
        long       b = a;
        if ( end == item.c_str() ) return false;
        if ( *end == '-' )
        {
            const char *second = end + 1;
            b = std::strtol( second, &end, 10 );
            if ( end == second ) return false;
        }
        if ( *end != '\0' || a < 1 || b < a ) return false;
        g_sel.m_only.emplace_back( static_cast<int>( a ), static_cast<int>( b ) );
        item.clear();
    }
    g_sel.m_hit.assign( g_sel.m_only.size(), false );
    return !g_sel.m_only.empty();
}

}   // namespace

/**
 * @brief Runs every check, or those the arguments pick.
 *
 * Arguments (none: every test, which is what ctest runs):
 * - `--from N` runs test N and every one after it;
 * - `--only 62,113-117` runs the tests whose numbers or ranges are listed, comma-separated; an item
 *   that matches no test is an error (exit 2), so a typo never passes as green;
 * - `--list` prints every test's number and title and runs nothing.
 *
 * Each test that runs opens with `[n] title` and closes with `[time] n s`; at the end the five
 * slowest are listed. The last line is `selftest passed` or `selftest: N FAILED`.
 *
 * @param[in] argc  the arguments' count
 * @param[in] argv  the arguments
 * @return 0 when all passed, 1 when a check failed, 2 for arguments it does not understand
 */
int main( int argc, char **argv )
{
    for ( int a = 1; a < argc; ++a )
    {
        if ( std::strcmp( argv[a], "--from" ) == 0 && a + 1 < argc )
            g_sel.m_from = std::max( 1, std::atoi( argv[++a] ) );
        else if ( std::strcmp( argv[a], "--only" ) == 0 && a + 1 < argc )
        {
            if ( !parseOnly( argv[++a] ) )
            {
                std::printf( "selftest: --only takes numbers and ranges, e.g. --only 62,113-117\n" );
                return 2;
            }
        }
        else if ( std::strcmp( argv[a], "--list" ) == 0 )
            g_sel.m_list = true;
        else
        {
            std::printf( "selftest: unknown argument %s (--from N, --only 62,113-117, --list)\n", argv[a] );
            return 2;
        }
    }
    // 1. The parameter table: in ParamId order, defaults inside their ranges, keys found.
    if ( wanted( 1, "The parameter table" ) )
    {
        bool ordered = true, inRange = true;
        for ( int i = 0; i < NumParams; ++i )
        {
            const ParamDesc &d = paramTable()[static_cast<size_t>( i )];
            ordered = ordered && static_cast<int>( d.m_id ) == i;
            inRange = inRange && d.m_def >= d.m_min && d.m_def <= d.m_max;
        }
        const ParamDesc *p = findParam( "purity" );
        check( ordered && inRange && p && p->m_id == ParamIdE::PURITY, "parameter table: order, defaults, keys",
               fmt( "%d parameters", NumParams ) );
    }

    // 2. The tuning (Noctuary's): the root sounds its tempered pitch, the fifth above it 3/2 of that.
    if ( wanted( 2, "The tuning (Noctuary's)" ) )
    {
        FixedScale   s;
        const bool   built = makeBuiltinScale( 3, s );   // JI 7-limit
        const double root = scaleFrequency( s, 62, 62, ConcertA, true );
        const double fifth = scaleFrequency( s, 69, 62, ConcertA, true );
        const double et = ConcertA * std::pow( 2.0, -7.0 / 12.0 );
        check( built && std::fabs( root / et - 1.0 ) < 1e-12 && std::fabs( fifth / root - 1.5 ) < 1e-12,
               "tuning: JI 7-limit root and fifth",
               fmt( "D %.4f Hz, A %.4f Hz, ratio %.9f", root, fifth, fifth / root ) );
    }

    // 3. Without the conductor and without notes the instrument is silent to the last bit.
    if ( wanted( 3, "Without the conductor and without notes the instrument is silent to the last bit" ) )
    {
        Engine e;
        if ( !openOffline( e, false ) ) return 1;
        const std::vector<float> lr = render( e, 2.0 );
        const bool               silent = std::all_of( lr.begin(), lr.end(), []( float x ) { return x == 0.0f; } );
        check( silent, "silence: no conductor, no notes", silent ? "every sample 0" : "noise" );
    }

    // 4. A played note begins on its sample: stamped offset + latency, the GPU ramp starts there.
    if ( wanted( 4, "A played note begins on its sample" ) )
    {
        Engine e;
        if ( !openOffline( e, false ) ) return 1;
        e.setParam( ParamIdE::ATTACK, 0.01f );
        e.noteOn( 69, 1.0f, 37 );
        const std::vector<float> lr = render( e, 1.0 );
        size_t                   first = lr.size();
        for ( size_t i = 0; i < lr.size(); ++i )
            if ( lr[i] != 0.0f )
            {
                first = i / 2;
                break;
            }
        const size_t expect = static_cast<size_t>( e.latencySamples() ) + 37 + 1;
        check( first == expect, "a note begins on its sample (offset + latency)",
               fmt( "first sound at %zu, expected %zu (latency %d)", first, expect, e.latencySamples() ) );
        check( e.lateEvents() == 0, "offline: no note is late",
               fmt( "%llu late", static_cast<unsigned long long>( e.lateEvents() ) ) );
    }

    // 5. The same seed renders the same bits, conductor and all.
    if ( wanted( 5, "The same seed renders the same bits, conductor and all" ) )
    {
        std::vector<float> a, b;
        for ( std::vector<float> *dst : { &a, &b } )
        {
            Engine e;
            if ( !openOffline( e, true, 42 ) ) return 1;
            e.setParam( ParamIdE::AUTO_RATE, 5.0f );
            *dst = render( e, 20.0 );
        }
        const bool same = a.size() == b.size() && std::memcmp( a.data(), b.data(), sizeof( float ) * a.size() ) == 0;
        check( same, "determinism: the conductor's 20 s twice", same ? "bit for bit" : "differs" );
    }

    // 6. Autoplay (Chords): the cluster fills to its density and the piece sounds at a sane level.
    if ( wanted( 6, "Autoplay (Chords)" ) )
    {
        Engine e;
        if ( !openOffline( e, true, 7 ) ) return 1;
        e.setParam( ParamIdE::AUTO_MODE, 1.0f );
        e.setParam( ParamIdE::AUTO_RATE, 5.0f );
        e.setParam( ParamIdE::BRAIN_DENSITY, 5.0f );
        const std::vector<float> lr = render( e, 60.0 );
        const bool               finite =
            std::all_of( lr.begin(), lr.end(), []( float x ) { return std::isfinite( x ) && std::fabs( x ) <= 1.0f; } );
        const double db = rmsDb( lr, 40 * Second, 60 * Second );
        check( finite && e.soundingVoices() >= 5 && db > -45.0 && db < -6.0,
               "autoplay: the cluster fills, the level is sane",
               fmt( "%d voices, %.1f dBFS RMS over 40-60 s, root %d", e.soundingVoices(), db, e.brainRoot() ) );
    }

    // 7. Twenty notes on sixteen voices: the oldest are stolen (faded over a block), nothing breaks.
    if ( wanted( 7, "Twenty notes on sixteen voices" ) )
    {
        Engine e;
        if ( !openOffline( e, false ) ) return 1;
        e.setParam( ParamIdE::ATTACK, 0.01f );
        for ( int k = 0; k < 20; ++k ) e.noteOn( 48 + k, 0.8f, k * 10 );
        const std::vector<float> lr = render( e, 1.5 );
        const bool finite = std::all_of( lr.begin(), lr.end(), []( float x ) { return std::isfinite( x ); } );
        check( finite && e.soundingVoices() == 16, "stealing: 20 notes, 16 voices",
               fmt( "%d voices sounding", e.soundingVoices() ) );
    }

    // 8. Release: a note let go falls silent and its voice is free again.
    if ( wanted( 8, "Release: a note let go falls silent and its voice is free again" ) )
    {
        Engine e;
        if ( !openOffline( e, false ) ) return 1;
        e.setParam( ParamIdE::ATTACK, 0.05f );
        e.setParam( ParamIdE::RELEASE, 0.3f );
        e.noteOn( 60, 1.0f, 0 );
        render( e, 1.0 );
        const int during = e.soundingVoices();
        e.noteOff( 60, 0 );
        render( e, 2.0 );
        check( during == 1 && e.soundingVoices() == 0, "release: the voice falls silent and is freed",
               fmt( "%d voice while held, %d after", during, e.soundingVoices() ) );
    }

    // 9. Real time: a paced callback of 256 samples for 6 s with notes coming and going -- the
    //    worker keeps ahead, nothing underruns, no note is late.
    if ( wanted( 9, "Real time" ) )
    {
        Engine e;
        e.setRealtime( true );
        EngineConfig c;
        c.m_maxHostBlock = 256;
        c.m_realtimeGpuClass = true;
        std::string error;
        if ( !e.prepare( c, &error ) )
        {
            check( false, "real time: prepare", error );
            return 1;
        }
        std::vector<float> L( 256 ), R( 256 );
        LARGE_INTEGER      f, t;
        QueryPerformanceFrequency( &f );
        QueryPerformanceCounter( &t );
        const double    period = 256.0 / Rate;
        const long long start = t.QuadPart;
        double          peak = 0.0;
        for ( int b = 0; b < static_cast<int>( 6.0 / period ); ++b )
        {
            const long long due =
                start + static_cast<long long>( ( b + 1 ) * period * static_cast<double>( f.QuadPart ) );
            do
            {
                std::this_thread::yield();
                QueryPerformanceCounter( &t );
            } while ( t.QuadPart < due );
            if ( b % 40 == 0 ) e.noteOn( 50 + ( b / 40 ) % 24, 0.7f, ( b * 7 ) % 256 );
            if ( b % 40 == 20 ) e.noteOff( 50 + ( b / 40 ) % 24, ( b * 3 ) % 256 );
            e.process( L.data(), R.data(), 256 );
            for ( int i = 0; i < 256; ++i ) peak = std::max( peak, static_cast<double>( std::fabs( L[i] ) ) );
        }
        check( e.underruns() == 0 && e.lateEvents() == 0 && peak > 0.0, "real time: 6 s paced, notes coming and going",
               fmt( "underruns %llu, late %llu, latency %d samples (%.1f ms), GPU %.3f ms/block",
                    static_cast<unsigned long long>( e.underruns() ), static_cast<unsigned long long>( e.lateEvents() ),
                    e.latencySamples(), e.latencySamples() / 48.0, e.lastGpuMs() ) );
    }

    // 10. Brain 2: the second conductor plays its own notes in the background.
    if ( wanted( 10, "Brain 2: the second conductor plays its own notes in the background" ) )
    {
        Engine e;
        if ( !openOffline( e, true, 11 ) ) return 1;
        e.setParam( ParamIdE::AUTO_RATE, 5.0f );
        e.setParam( ParamIdE::BRAIN2_ON, 1.0f );
        e.setParam( ParamIdE::BRAIN2_RATE, 4.0f );
        const std::vector<float> lr = render( e, 60.0 );
        const bool finite = std::all_of( lr.begin(), lr.end(), []( float x ) { return std::isfinite( x ); } );
        check( finite && e.soundingFrom( 1 ) >= 3 && e.soundingFrom( 2 ) >= 1,
               "brain 2: a second conductor in the background",
               fmt( "conductor %d, second conductor %d voices", e.soundingFrom( 1 ), e.soundingFrom( 2 ) ) );
    }

    // 11. The Timbre scale (Sethares) is made from the cloud's own spectrum.
    if ( wanted( 11, "The Timbre scale (Sethares) is made from the cloud's own spectrum" ) )
    {
        BrainSpectrum sp;
        sp.m_count = BrainSpectrum::Max;
        for ( int h = 1; h <= sp.m_count; ++h )
        {
            sp.m_ratio[h - 1] = h * stretchOf( h, 0.02f );
            sp.m_amp[h - 1] = harmonicShape( h, 1.2f, 0.0f, 1.0f );
        }
        FixedScale s;
        const bool built = makeTimbreScale( sp, s );
        Engine     e;
        if ( !openOffline( e, false ) ) return 1;
        e.setParam( ParamIdE::SCALE, static_cast<float>( TimbreScaleIndex ) );
        e.setParam( ParamIdE::ATTACK, 0.05f );
        e.noteOn( 60, 0.8f, 0 );
        e.noteOn( 67, 0.8f, 0 );
        const std::vector<float> lr = render( e, 2.0 );
        const bool finite = std::all_of( lr.begin(), lr.end(), []( float x ) { return std::isfinite( x ); } );
        check( built && s.m_count >= 2 && finite && rmsDb( lr, Second, 96000 ) > -60.0,
               "timbre scale: from the stretched spectrum",
               fmt( "%d degrees per period, plays at %.1f dBFS", s.m_count, rmsDb( lr, Second, 96000 ) ) );
    }

    // 12. The landscape's make-up: the same chord in Aurora sits within 4 dB of the bare cloud;
    //     a low pass at 60 Hz, under every fundamental, takes it far down.
    if ( wanted( 12, "The landscape's make-up" ) )
    {
        auto chordDb = []( float motion, float filterModel )
        {
            Engine e;
            if ( !openOffline( e, false ) ) return -200.0;
            e.setParam( ParamIdE::MOTION, motion );
            e.setParam( ParamIdE::FILTER_MODEL, filterModel );
            e.setParam( ParamIdE::CUTOFF,
                        60.0f );   // below every fundamental: at tilt 1.2 they carry two thirds of the power
            e.setParam( ParamIdE::KEY_TRACK, 0.0f );
            e.setParam( ParamIdE::FILTER_DRIFT, 0.0f );
            e.setParam( ParamIdE::ATTACK, 0.5f );
            for ( int note : { 50, 57, 62, 66 } ) e.noteOn( note, 0.8f, 0 );
            const std::vector<float> lr = render( e, 20.0 );
            return rmsDb( lr, 5 * Second, 20 * Second );
        };
        const double bare = chordDb( 0.0f, 0.0f );
        const double aurora = chordDb( 6.0f, 0.0f );
        const double lp = chordDb( 0.0f, 2.0f );
        check( std::fabs( aurora - bare ) < 4.0 && lp < bare - 10.0, "landscape make-up, and the filter's reach",
               fmt( "bare %.1f, Aurora %.1f, LP 12 at 60 Hz %.1f dBFS", bare, aurora, lp ) );
    }

    // 13. Everything that moves at once -- breath, doppler, tide, air, presence, a resonant filter
    //     with drift and envelope, glissando -- stays finite and sane.
    if ( wanted( 13, "Everything that moves at once" ) )
    {
        Engine e;
        if ( !openOffline( e, true, 5 ) ) return 1;
        e.setParam( ParamIdE::AUTO_RATE, 4.0f );
        e.setParam( ParamIdE::BREATH, 1.0f );
        e.setParam( ParamIdE::BREATH_RATE, 0.2f );
        e.setParam( ParamIdE::DOPPLER, 1.0f );
        e.setParam( ParamIdE::TIDE, 30.0f );
        e.setParam( ParamIdE::TIDE_PERIOD, 1.0f );
        e.setParam( ParamIdE::AIR, 0.7f );
        e.setParam( ParamIdE::PRESENCE, 6.0f );
        e.setParam( ParamIdE::PAD_LOW_CUT, 120.0f );
        e.setParam( ParamIdE::FILTER_MODEL, 8.0f );   // Formant
        e.setParam( ParamIdE::RESONANCE, 0.8f );
        e.setParam( ParamIdE::FILTER_ENV, 2.0f );
        e.setParam( ParamIdE::FILTER_DRIFT, 1.0f );
        e.setParam( ParamIdE::MOTION, 5.0f );   // Glissando
        e.setParam( ParamIdE::INHARMONIC, 0.5f );
        const std::vector<float> lr = render( e, 40.0 );
        const bool               finite =
            std::all_of( lr.begin(), lr.end(), []( float x ) { return std::isfinite( x ) && std::fabs( x ) <= 1.0f; } );
        const double db = rmsDb( lr, 20 * Second, 40 * Second );
        check( finite && db > -50.0 && db < -6.0, "everything moving at once: finite and sane",
               fmt( "%.1f dBFS RMS over 20-40 s", db ) );
    }

    // 14. The matrix as text: written by one engine, read by another, the same rows.
    if ( wanted( 14, "The matrix as text" ) )
    {
        Engine a, b;
        a.setModRow( 0, { ModSourceE::LFO1, static_cast<int>( ParamIdE::CUTOFF ), 0.35f } );
        a.setModRow( 3, { ModSourceE::MACRO2, static_cast<int>( ParamIdE::MOTION_DEPTH ), -0.5f } );
        a.setModRow(
            5, { ModSourceE::ENV1, static_cast<int>( ParamIdE::SCALE ), 0.2f } );   // a choice: not a target, dropped
        const std::string text = a.modText();
        b.setModText( text );
        const ModRow r0 = b.modRow( 0 ), r1 = b.modRow( 1 ), r2 = b.modRow( 2 );
        const bool   same = r0.m_source == ModSourceE::LFO1 && r0.m_target == static_cast<int>( ParamIdE::CUTOFF ) &&
                            std::fabs( r0.m_depth - 0.35f ) < 1e-6f && r1.m_source == ModSourceE::MACRO2 &&
                            r1.m_target == static_cast<int>( ParamIdE::MOTION_DEPTH ) &&
                            std::fabs( r1.m_depth + 0.5f ) < 1e-6f && r2.m_source == ModSourceE::OFF;
        check( same, "modulation: the matrix as text and back", "\"" + text + "\"" );
    }

    // 15. No source ever steps: every LFO shape, a hundred cycles at 1 Hz in millisecond steps.
    if ( wanted( 15, "No source ever steps" ) )
    {
        double worst = 0.0;
        for ( int shape = 0; shape < NumLfoShapes; ++shape )
        {
            Modulators m;
            m.reset( 3 );
            ModInputs in;
            for ( int i = 0; i < 4; ++i )
            {
                in.m_lfoShape[i] = shape;
                in.m_lfoRate[i] = 1.0f;
            }
            m.advance( 0.001f, in );
            float prev = m.value( ModSourceE::LFO1 );
            for ( int s = 0; s < 100000; ++s )
            {
                m.advance( 0.001f, in );
                const float v = m.value( ModSourceE::LFO1 );
                worst = std::max( worst, static_cast<double>( std::fabs( v - prev ) ) );
                prev = v;
            }
        }
        // The steepest a shape may be: a ramp's return over 7 % of a cycle, 2 / 0.07 per cycle.
        check( worst < 0.03, "modulation: no LFO shape steps",
               fmt( "largest move per millisecond at 1 Hz %.4f (a return over 7 %%: 0.029)", worst ) );
    }

    // 16. An LFO on the cutoff moves the level; the live value is where the cutoff plays.
    if ( wanted( 16, "An LFO on the cutoff moves the level; the live value is where the cutoff plays" ) )
    {
        auto swing = []( bool modulated, float *played )
        {
            Engine e;
            if ( !openOffline( e, false ) ) return 0.0;
            noEffects( e );   // the level's swing as the voices make it: a room or a hall would smooth it
            e.setParam( ParamIdE::FILTER_MODEL, 2.0f );   // LP 12
            e.setParam( ParamIdE::CUTOFF, 400.0f );
            e.setParam( ParamIdE::KEY_TRACK, 0.0f );
            e.setParam( ParamIdE::FILTER_DRIFT, 0.0f );
            e.setParam( ParamIdE::ATTACK, 0.1f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::LFO1_SHAPE, 0.0f );
            e.setParam( ParamIdE::LFO1_RATE, 0.5f );
            if ( modulated ) e.setModRow( 0, { ModSourceE::LFO1, static_cast<int>( ParamIdE::CUTOFF ), 0.4f } );
            for ( int note : { 45, 52, 57 } ) e.noteOn( note, 0.8f, 0 );
            const std::vector<float> lr = render( e, 8.0 );
            double                   lo = 1e9, hi = -1e9;
            for ( int w = 8; w < 32; ++w )
            {   // quarter seconds from 2 s on
                const double db = rmsDb( lr, static_cast<size_t>( w ) * 12000, static_cast<size_t>( w + 1 ) * 12000 );
                lo = std::min( lo, db );
                hi = std::max( hi, db );
            }
            if ( played ) *played = e.playedNorm( ParamIdE::CUTOFF );
            return hi - lo;
        };
        float        played = 0.0f, still = 0.0f;
        const double moved = swing( true, &played );
        const double steady = swing( false, &still );
        // Without the row the level still breathes: behind a 400 Hz low pass only the fundamentals' clouds
        // remain, and their members beat. The row must move it far more than that.
        check(
            moved > steady + 6.0 && std::isfinite( played ) && played >= 0.0f && played <= 1.0f && std::isnan( still ),
            "modulation: an LFO on the cutoff, and its live value",
            fmt( "level swings %.1f dB with the row, %.1f dB without; cutoff plays at %.2f", moved, steady, played ) );
    }

    // 17. The factory bank: 64 groups of 64, unique names, every key known and every value in its
    //     range, every matrix row read, and bank select plus program finding each preset again.
    if ( wanted( 17, "The factory bank" ) )
    {
        int                      bad = 0, outOfRange = 0, rowsLost = 0, perGroup[NumPresetGroups] = {};
        std::vector<std::string> names;
        for ( int i = 0; i < numPresets(); ++i )
        {
            const Preset &p = preset( i );
            ++perGroup[std::clamp( p.m_group, 0, NumPresetGroups - 1 )];
            names.push_back( p.m_name );
            int entries = 0;
            for ( const char *s = p.m_params; *s != 0; ++s )
                if ( *s == '=' ) ++entries;
            float       values[NumParams];
            std::string mod;
            if ( presetValues( i, values, &mod ) != entries ) ++bad;
            // In range before the clamp: read each value again and compare.
            for ( const char *s = p.m_params; *s != 0; )
            {
                while ( *s == ' ' ) ++s;
                const char *eq = std::strchr( s, '=' );
                if ( eq == nullptr ) break;
                const std::string key( s, eq );
                const float       v = static_cast<float>( std::atof( eq + 1 ) );
                if ( const ParamDesc *d = findParam( key.c_str() ); d != nullptr && ( v < d->m_min || v > d->m_max ) )
                    ++outOfRange;
                const char *end = std::strchr( eq, ' ' );
                s = end != nullptr ? end : eq + std::strlen( eq );
            }
            ModRow    rows[ModRows];
            const int want = mod.empty() ? 0 : 1 + static_cast<int>( std::count( mod.begin(), mod.end(), ';' ) );
            if ( modRowsFromText( mod, rows, ModRows ) != want ) ++rowsLost;
            if ( presetAt( p.m_group, presetIndexInGroup( i ) ) != i ) ++bad;
        }
        std::sort( names.begin(), names.end() );
        const bool unique = std::adjacent_find( names.begin(), names.end() ) == names.end();
        bool       full = true;
        for ( int g = 0; g < NumPresetGroups; ++g ) full = full && perGroup[g] == 64;
        check( numPresets() == NumPresetGroups * 64 && full && unique && bad == 0 && outOfRange == 0 && rowsLost == 0,
               "presets: the factory bank",
               fmt( "%d presets, %s, %d unreadable, %d out of range, %d with lost rows", numPresets(),
                    unique ? "names unique" : "NAMES REPEAT", bad, outOfRange, rowsLost ) );
    }

    // 18. The family jam, following: the conductor's root comes to the leader's pitch class and stays
    //     there while the conductor plays; the energy's neutral 0.5 changes nothing.
    if ( wanted( 18, "The family jam, following" ) )
    {
        Engine e;
        if ( !openOffline( e, true, 21 ) ) return 1;
        e.setParam( ParamIdE::AUTO_RATE, 4.0f );
        e.setParam( ParamIdE::AUTO_ROOT_MOVE, 1.0f );   // the conductor wants to wander; the jam holds it
        e.setJamRoot( 7 );
        e.setJamEnergy( 0.5f );
        bool held = true;
        for ( int s = 0; s < 30; ++s )
        {
            render( e, 1.0 );
            if ( s >= 1 && ( ( e.brainRoot() % 12 ) + 12 ) % 12 != 7 ) held = false;
        }
        check( held, "family jam: the root held on the leader's",
               fmt( "root %d (pitch class %d) after 30 s", e.brainRoot(), ( ( e.brainRoot() % 12 ) + 12 ) % 12 ) );
    }

    // 19. A preset change fills the chord at speed (requestFill, Noctuary's way): with an event every
    //     two minutes the conductor alone has one or two notes after five seconds, filled it has all five.
    if ( wanted( 19, "A preset change fills the chord at speed (requestFill, Noctuary's way)" ) )
    {
        auto conducted = []( bool fill, int &count )
        {
            Engine e;
            if ( !openOffline( e, true, 23 ) ) return false;
            e.setParam( ParamIdE::AUTO_MODE, 1.0f );
            e.setParam( ParamIdE::BRAIN_RATE, 120.0f );
            e.setParam( ParamIdE::AUTO_RATE, 300.0f );
            e.setParam( ParamIdE::BRAIN_DENSITY, 5.0f );
            render( e, 1.0 );
            if ( fill ) e.requestFill();
            render( e, 4.0 );
            count = e.soundingFrom( 1 );
            return true;
        };
        int slow = 0, filled = 0;
        if ( !conducted( false, slow ) || !conducted( true, filled ) ) return 1;
        check( slow <= 2 && filled >= 5, "preset change: the chord fills within seconds",
               fmt( "%d notes alone, %d filled, after 5 s", slow, filled ) );
    }

    // 20. The modal hall decays at its time: with a decay of 2 s and no damping, 30 dB in a second.
    if ( wanted( 20, "The modal hall decays at its time" ) )
    {
        Engine e;
        quietEffects( e );
        e.setParam( ParamIdE::MODAL_LEVEL, 1.0f );
        e.setParam( ParamIdE::MODAL_DECAY, 2.0f );
        e.setParam( ParamIdE::MODAL_DAMP, 0.0f );
        e.setParam( ParamIdE::MODAL_TUNE, 0.0f );
        e.setParam( ParamIdE::MODAL_DRIFT, 0.0f );
        if ( !openOffline( e, false, 31 ) ) return 1;
        e.noteOn( 62, 0.8f, 0 );
        render( e, 1.0 );
        e.noteOff( 62, 0 );
        const std::vector<float> lr = render( e, 2.0 );
        const double             a = rmsDb( lr, 14400, 24000 ), b = rmsDb( lr, 62400, 72000 );
        check( a - b > 22.0 && a - b < 38.0, "modal hall: it dies at its decay time",
               fmt( "%.1f dB in 1 s at 2 s to -60 dB (30 expected); tail at %.1f dBFS", a - b, a ) );
    }

    // 21. Tuned, it rings on the scale: 15 cents beside the voice's fourth harmonic the tail is
    //     far quieter than on it -- spread over the range it is not.
    if ( wanted( 21, "Tuned, it rings on the scale" ) )
    {
        double ratio[2] = { 0.0, 0.0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::MODAL_LEVEL, 1.0f );
            e.setParam( ParamIdE::MODAL_DECAY, 4.0f );
            e.setParam( ParamIdE::MODAL_DAMP, 0.0f );
            e.setParam( ParamIdE::MODAL_TUNE, static_cast<float>( k ) );
            e.setParam( ParamIdE::MODAL_SPREAD, 0.0f );
            e.setParam( ParamIdE::MODAL_DRIFT, 0.0f );
            if ( !openOffline( e, false, 37 ) ) return 1;
            e.noteOn( 62, 0.8f, 0 );
            render( e, 1.5 );
            const double f4 = 4.0 * soundingHz( e );
            e.noteOff( 62, 0 );
            const std::vector<float> lr = render( e, 1.5 );
            ratio[k] = toneDb( lr, 9600, 57600, f4 * std::pow( 2.0, 15.0 / 1200.0 ) ) - toneDb( lr, 9600, 57600, f4 );
        }
        check( ratio[1] < ratio[0] - 10.0, "modal hall: tuned, it rings on the scale",
               fmt( "15 ct beside the 4th harmonic: %.1f dB spread, %.1f dB tuned", ratio[0], ratio[1] ) );
    }

    // 22. Frozen, it holds: the level three seconds on within 1.5 dB of where it was.
    if ( wanted( 22, "Frozen, it holds" ) )
    {
        Engine e;
        quietEffects( e );
        e.setParam( ParamIdE::MODAL_LEVEL, 1.0f );
        e.setParam( ParamIdE::MODAL_DECAY, 3.0f );
        e.setParam( ParamIdE::MODAL_DRIFT, 0.0f );
        if ( !openOffline( e, false, 41 ) ) return 1;
        e.noteOn( 62, 0.8f, 0 );
        render( e, 1.0 );
        e.noteOff( 62, 0 );
        e.setParam( ParamIdE::MODAL_FREEZE, 1.0f );
        const std::vector<float> lr = render( e, 4.0 );
        const double             a = rmsDb( lr, 24000, Second ), b = rmsDb( lr, 168000, 192000 );
        check( std::fabs( a - b ) < 1.5 && a > -80.0, "modal hall: frozen, it holds",
               fmt( "%.1f dBFS after 0.5 s, %.1f dBFS after 3.5 s", a, b ) );
    }

    // 23. The echo arrives at its time: a tenth of a second of a note, then half a second of
    //     delay; the window around the echo is far louder than the gap before it.
    if ( wanted( 23, "The echo arrives at its time" ) )
    {
        Engine e;
        quietEffects( e );
        e.setParam( ParamIdE::ATTACK, 0.005f );
        e.setParam( ParamIdE::RELEASE, 0.03f );
        e.setParam( ParamIdE::DELAY_MIX, 1.0f );
        e.setParam( ParamIdE::DELAY_TIME_L, 0.5f );
        e.setParam( ParamIdE::DELAY_TIME_R, 0.5f );
        e.setParam( ParamIdE::DELAY_FEEDBACK, 0.0f );
        if ( !openOffline( e, false, 43 ) ) return 1;
        e.noteOn( 62, 0.8f, 0 );
        const std::vector<float> on = render( e, 0.1 );
        e.noteOff( 62, 0 );
        const std::vector<float> lr = render( e, 1.0 );
        const double             gap = rmsDb( lr, 9600, 16800 ), echo = rmsDb( lr, 19200, 26400 );
        check( echo > gap + 10.0, "echo: it arrives at its time",
               fmt( "%.1f dBFS in the gap, %.1f dBFS half a second after the note", gap, echo ) );
    }

    // 24. Everything at once, with the conductor: finite, inside the rails, at a sane level.
    if ( wanted( 24, "Everything at once, with the conductor" ) )
    {
        Engine e;
        for ( const auto &[id, v] :
              std::initializer_list<std::pair<ParamIdE, float>>{ { ParamIdE::DELAY_MIX, 0.4f },
                                                                 { ParamIdE::DELAY2_MIX, 0.3f },
                                                                 { ParamIdE::DELAY_FEEDBACK, 0.7f },
                                                                 { ParamIdE::EARLY_LEVEL, 0.5f },
                                                                 { ParamIdE::NEAR_MIX, 0.4f },
                                                                 { ParamIdE::FAR_DIFFUSE, 0.8f },
                                                                 { ParamIdE::FAR_UNMASK, 0.6f },
                                                                 { ParamIdE::FAR_MODE, 3.0f },
                                                                 { ParamIdE::MODAL_LEVEL, 0.6f },
                                                                 { ParamIdE::MODAL_TUNE, 0.7f },
                                                                 { ParamIdE::MODAL_DECAY, 30.0f },
                                                                 { ParamIdE::AUTO_RATE, 6.0f },
                                                                 { ParamIdE::MODAL_BREATH, 0.7f },
                                                                 { ParamIdE::FIELD_MODE, 2.0f },
                                                                 { ParamIdE::FIELD_STRENGTH, 0.8f },
                                                                 { ParamIdE::DISPERSION, 0.4f } } )
            e.setParam( id, v );
        if ( !openOffline( e, true, 47 ) ) return 1;
        const std::vector<float> lr = render( e, 30.0 );
        const bool               finite =
            std::all_of( lr.begin(), lr.end(), []( float x ) { return std::isfinite( x ) && std::fabs( x ) <= 1.0f; } );
        const double db = rmsDb( lr, 10 * Second, 30 * Second );
        check( finite && db > -45.0 && db < -6.0, "effects: everything at once is finite and sane",
               fmt( "%.1f dBFS RMS over 10-30 s, GPU %.3f ms/block", db, e.lastGpuMs() ) );
    }

    // 25. The Scale field gathers the cloud onto the key: 20 cents beside the fourth harmonic (a
    //     pitch of the scale) a wide cloud has energy, gathered it has far less -- at the same level.
    if ( wanted( 25, "The Scale field gathers the cloud onto the key" ) )
    {
        double ratio[2] = { 0.0, 0.0 }, level[2] = { 0.0, 0.0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.5f );
            e.setParam( ParamIdE::CLOUD_WIDTH, 60.0f );
            e.setParam( ParamIdE::DRIFT, 0.0f );
            e.setParam( ParamIdE::FIELD_MODE, k == 1 ? 1.0f : 0.0f );
            e.setParam( ParamIdE::FIELD_STRENGTH, 0.8f );
            e.setParam( ParamIdE::FIELD_SPRING, 0.0f );
            if ( !openOffline( e, false, 53 ) ) return 1;
            e.noteOn( 62, 0.8f, 0 );
            const std::vector<float> lr = render( e, 4.0 );
            const double             f4 = 4.0 * soundingHz( e );
            ratio[k] =
                toneDb( lr, 96000, 192000, f4 * std::pow( 2.0, 20.0 / 1200.0 ) ) - toneDb( lr, 96000, 192000, f4 );
            level[k] = rmsDb( lr, 96000, 192000 );
        }
        check( ratio[1] < ratio[0] - 8.0 && std::fabs( level[1] - level[0] ) < 1.5,
               "field: Scale gathers the cloud onto the key",
               fmt( "20 ct beside the 4th harmonic: %.1f dB free, %.1f dB gathered; level %.1f / %.1f dBFS", ratio[0],
                    ratio[1], level[0], level[1] ) );
    }

    // 26. Swarm and Scatter: the level stays where it was, and the same seed plays the same (the
    //     attractors' Lorenz systems run on the host, from the seed).
    if ( wanted( 26, "Swarm and Scatter" ) )
    {
        auto play = []( int mode )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.5f );
            e.setParam( ParamIdE::FIELD_MODE, static_cast<float>( mode ) );
            e.setParam( ParamIdE::FIELD_STRENGTH, 0.9f );
            e.setParam( ParamIdE::FIELD_RADIUS, 200.0f );
            e.setParam( ParamIdE::FIELD_RATE, 0.5f );
            if ( !openOffline( e, false, 59 ) ) return std::vector<float>();
            for ( int note : { 50, 57, 62, 66 } ) e.noteOn( note, 0.8f, 0 );
            return render( e, 6.0 );
        };
        const std::vector<float> off = play( 0 ), swarm = play( 2 ), again = play( 2 ), scatter = play( 3 );
        if ( off.empty() || swarm.empty() || again.empty() || scatter.empty() ) return 1;
        const double l0 = rmsDb( off, 96000, 288000 ), l1 = rmsDb( swarm, 96000, 288000 ),
                     l2 = rmsDb( scatter, 96000, 288000 );
        check( std::fabs( l1 - l0 ) < 2.0 && std::fabs( l2 - l0 ) < 2.0 && swarm == again && swarm != off,
               "field: Swarm and Scatter keep the level, the seed decides",
               fmt( "%.1f dBFS free, %.1f swarm, %.1f scatter; the same seed %s", l0, l1, l2,
                    swarm == again ? "identical" : "DIFFERENT" ) );
    }

    // 27. Dispersion: with a second of it the high partials arrive first and the low ones after --
    //     the eighth harmonic sounds while the fundamental is still to come, and the other way round.
    if ( wanted( 27, "Dispersion" ) )
    {
        Engine e;
        quietEffects( e );
        e.setParam( ParamIdE::ATTACK, 0.005f );
        e.setParam( ParamIdE::RELEASE, 0.03f );
        e.setParam( ParamIdE::DISPERSION, 1.0f );
        if ( !openOffline( e, false, 61 ) ) return 1;
        e.noteOn( 62, 0.8f, 0 );
        std::vector<float> lr = render( e, 0.3 );
        const double       f1 = soundingHz( e ), f8 = 8.0 * f1;
        e.noteOff( 62, 0 );
        const std::vector<float> rest = render( e, 1.2 );
        lr.insert( lr.end(), rest.begin(), rest.end() );
        // Late by the share of the range above them: the 8th harmonic by about 0.31 s, the fundamental by 0.61 s.
        const double a1 = toneDb( lr, 17280, 26880, f1 ), b1 = toneDb( lr, 31680, 41280, f1 );
        const double a8 = toneDb( lr, 17280, 26880, f8 ), b8 = toneDb( lr, 31680, 41280, f8 );
        check( b1 > a1 + 15.0 && a8 > b8 + 15.0, "dispersion: the highs arrive first, the lows after",
               fmt( "fundamental %.1f -> %.1f dB, 8th harmonic %.1f -> %.1f dB (0.36-0.56 s -> 0.66-0.86 s)", a1, b1,
                    a8, b8 ) );
    }

    // 28. Binaural: in front the ears hear the same; turned to the right (an orbit of a quarter turn
    //     a second, a second on) the right ear hears the highs louder and everything sooner.
    if ( wanted( 28, "Binaural" ) )
    {
        double ild[2] = { 0.0, 0.0 }, itdMs[2] = { 0.0, 0.0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.2f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::STEREO, 0.0f );
            e.setParam( ParamIdE::BINAURAL, 1.0f );
            e.setParam( ParamIdE::BINAURAL_HEIGHT, 0.0f );
            e.setParam( ParamIdE::BINAURAL_ORBIT, k == 1 ? 0.25f : 0.0f );
            if ( !openOffline( e, false, 67 ) ) return 1;
            e.noteOn( 62, 0.8f, 0 );
            const std::vector<float> lr = render( e, 1.2 );
            const double             f1 = soundingHz( e ), f8 = 8.0 * f1;
            const size_t             a = 43200, b = 52800;   // 0.9 .. 1.1 s
            ild[k] = 20.0 * std::log10( std::abs( toneAt( lr, a, b, f8, 1 ) ) / std::abs( toneAt( lr, a, b, f8, 0 ) ) );
            itdMs[k] = std::arg( toneAt( lr, a, b, f1, 1 ) * std::conj( toneAt( lr, a, b, f1, 0 ) ) ) /
                       ( TwoPiD * f1 ) * 1000.0;
        }
        check( std::fabs( ild[0] ) < 1.0 && std::fabs( itdMs[0] ) < 0.05 && ild[1] > 6.0 && itdMs[1] > 0.3 &&
                   itdMs[1] < 0.9,
               "binaural: in front alike, to the right louder and sooner",
               fmt( "front: %.1f dB, %.2f ms; right: the 8th harmonic %.1f dB louder, the fundamental %.2f ms sooner",
                    ild[0], itdMs[0], ild[1], itdMs[1] ) );
    }

    // 29. The memory: a released chord's ghosts rise over their bloom and are heard long after the
    //     chord; at the moment of release they add almost nothing.
    if ( wanted( 29, "The memory" ) )
    {
        double early[2] = { 0.0, 0.0 }, late[2] = { 0.0, 0.0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.5f );
            e.setParam( ParamIdE::RELEASE, 2.0f );
            e.setParam( ParamIdE::MEMORY_LEVEL, k == 1 ? 0.8f : 0.0f );
            e.setParam( ParamIdE::MEMORY_BLOOM, 4.0f );
            e.setParam( ParamIdE::MEMORY_SINK, 0.0f );
            if ( !openOffline( e, false, 71 ) ) return 1;
            for ( int note : { 50, 57, 62, 66 } ) e.noteOn( note, 0.8f, 0 );
            render( e, 4.0 );
            for ( int note : { 50, 57, 62, 66 } ) e.noteOff( note, 0 );
            const std::vector<float> lr = render( e, 12.0 );
            early[k] = rmsDb( lr, 0, 24000 );
            late[k] = rmsDb( lr, 9 * Second, 11 * Second );
        }
        check( early[1] - early[0] < 3.0 && late[1] - late[0] > 10.0,
               "memory: the ghosts bloom after the chord and linger",
               fmt( "first 0.5 s %.1f -> %.1f dBFS, 9-11 s after %.1f -> %.1f dBFS", early[0], early[1], late[0],
                    late[1] ) );
    }

    // 30. Self-tuning: a C major triad in equal temperament settles towards just intervals -- the
    //     third from 400 towards 386 cents, the fifth from 700 towards 702.
    if ( wanted( 30, "Self-tuning" ) )
    {
        double third[2] = { 0.0, 0.0 }, fifth[2] = { 0.0, 0.0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.3f );
            e.setParam( ParamIdE::SCALE, 0.0f );   // 12-TET
            e.setParam( ParamIdE::TUNE_GRAVITY, k == 1 ? 1.0f : 0.0f );
            e.setParam( ParamIdE::TUNE_ANCHOR, 0.02f );
            if ( !openOffline( e, false, 73 ) ) return 1;
            for ( int note : { 60, 64, 67 } ) e.noteOn( note, 0.8f, 0 );
            render( e, 6.0 );
            const std::vector<double> hz = soundingAll( e );
            if ( hz.size() != 3 )
            {
                check( false, "self-tune: three voices", fmt( "%d sound", static_cast<int>( hz.size() ) ) );
                break;
            }
            third[k] = 1200.0 * std::log2( hz[1] / hz[0] );
            fifth[k] = 1200.0 * std::log2( hz[2] / hz[0] );
        }
        check( std::fabs( third[0] - 400.0 ) < 0.5 && std::fabs( third[1] - 386.3 ) < 5.0 &&
                   std::fabs( fifth[1] - 702.0 ) < 3.0,
               "self-tune: an equal-tempered triad finds just intervals",
               fmt( "third %.1f -> %.1f ct (386.3), fifth %.1f -> %.1f ct (702.0)", third[0], third[1], fifth[0],
                    fifth[1] ) );
    }

    // 31. The spectral echo: its echo comes back at its time; tilted, the low band's echo comes
    //     back before the high band's.
    if ( wanted( 31, "The spectral echo" ) )
    {
        Engine e;
        quietEffects( e );
        e.setParam( ParamIdE::ATTACK, 0.005f );
        e.setParam( ParamIdE::RELEASE, 0.03f );
        e.setParam( ParamIdE::SPEC_MIX, 1.0f );
        e.setParam( ParamIdE::SPEC_TO_FAR, 0.0f );
        e.setParam( ParamIdE::SPEC_TIME, 0.6f );
        e.setParam( ParamIdE::SPEC_TILT, 1.0f );
        e.setParam( ParamIdE::SPEC_SCATTER, 0.0f );
        e.setParam( ParamIdE::SPEC_FEEDBACK, 0.0f );
        if ( !openOffline( e, false, 79 ) ) return 1;
        e.noteOn( 62, 0.8f, 0 );
        std::vector<float> lr = render( e, 0.1 );
        const double       f1 = soundingHz( e ), f8 = 8.0 * f1;
        e.noteOff( 62, 0 );
        const std::vector<float> rest = render( e, 1.4 );
        lr.insert( lr.end(), rest.begin(), rest.end() );
        // Tilted: the fundamental's band back after about 0.52 s, the 8th harmonic's after 0.77 s.
        const double gap = rmsDb( lr, 12000, 20000 );
        const double a1 = toneDb( lr, 24480, 31680, f1 ), b1 = toneDb( lr, 37440, 45120, f1 );
        const double a8 = toneDb( lr, 24480, 31680, f8 ), b8 = toneDb( lr, 37440, 45120, f8 );
        check(
            a1 > b1 + 10.0 && b8 > a8 + 10.0 && rmsDb( lr, 24480, 45120 ) > gap + 10.0,
            "spectral echo: tilted, the lows come back first",
            fmt(
                "fundamental %.1f -> %.1f dB, 8th harmonic %.1f -> %.1f dB (0.51-0.66 s -> 0.78-0.94 s); gap %.1f dBFS",
                a1, b1, a8, b8, gap ) );
    }

    // 32. The painted hall keeps its level (within 3 dB of the unpainted one) while the landscape moves it.
    if ( wanted( 32, "The painted hall keeps its level while the landscape moves it" ) )
    {
        double level[2] = { 0.0, 0.0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.5f );
            e.setParam( ParamIdE::MODAL_LEVEL, 1.0f );
            e.setParam( ParamIdE::MODAL_PAINT, static_cast<float>( k ) );
            e.setParam( ParamIdE::LANDSCAPE, 0.0f );   // Aurora
            if ( !openOffline( e, false, 83 ) ) return 1;
            for ( int note : { 50, 57, 62, 66 } ) e.noteOn( note, 0.8f, 0 );
            const std::vector<float> lr = render( e, 8.0 );
            level[k] = rmsDb( lr, 4 * Second, 8 * Second );
        }
        check( std::fabs( level[1] - level[0] ) < 3.0, "modal hall: painted, it keeps its level",
               fmt( "%.1f dBFS plain, %.1f painted", level[0], level[1] ) );
    }

    // 33. The picture's snapshot: the partials of a sounding note come down from the GPU, at its
    //     harmonics, with their amplitudes; the silent voices' points are empty.
    if ( wanted( 33, "The picture's snapshot" ) )
    {
        Engine e;
        quietEffects( e );
        e.setParam( ParamIdE::ATTACK, 0.05f );
        if ( !openOffline( e, false, 89 ) ) return 1;
        e.noteOn( 62, 0.8f, 0 );
        render( e, 1.0 );
        std::vector<float> dots;
        int                per = 0;
        const bool         got = e.partialSnapshot( dots, per );
        const double       f0 = soundingHz( e );
        int                voice = -1;
        for ( int i = 0; i < 16; ++i )
            if ( e.voiceView( i ).m_hz > 0.0f ) voice = i;
        int onHarmonic = 0, loud = 0, elsewhere = 0;
        if ( got && per > 0 && voice >= 0 )
        {
            for ( int v = 0; v < static_cast<int>( dots.size() / 2 ) / per; ++v )
                for ( int i = 0; i < per; ++i )
                {
                    const size_t at =
                        2 * ( static_cast<size_t>( v ) * static_cast<size_t>( per ) + static_cast<size_t>( i ) );
                    const float hz = dots[at], a = dots[at + 1];
                    if ( v != voice )
                    {
                        if ( a > 0.0f ) ++elsewhere;
                        continue;
                    }
                    if ( a <= 0.0f ) continue;
                    ++loud;
                    const double h = hz / f0;   // a harmonic's cloud lies within 100 cents of it (the air band is off)
                    if ( std::fabs( 1200.0 * std::log2( h / std::max( 1.0, std::round( h ) ) ) ) < 100.0 ) ++onHarmonic;
                }
        }
        check( got && loud > per / 2 && onHarmonic > loud * 9 / 10 && elsewhere == 0,
               "picture: the partials come down from the GPU",
               fmt( "%d of %d points of the sounding voice heard, %d at its harmonics; %d elsewhere", loud, per,
                    onHarmonic, elsewhere ) );
    }

    // 34. Noctuary's sources move and keep to their ranges: each routed to the brightness, its live
    //     value sampled every half second over 40 s of the conductor.
    if ( wanted( 34, "Noctuary's sources move and keep to their ranges" ) )
    {
        const ModSourceE Sources[] = { ModSourceE::LENIA1,     ModSourceE::LORENZ_X, ModSourceE::ROSSLER_Z,
                                       ModSourceE::KURA1,      ModSourceE::ROOT_AGE, ModSourceE::NOTE,
                                       ModSourceE::RANDOM_NOTE };
        std::string      still;
        for ( ModSourceE s : Sources )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::AUTO_RATE, 5.0f );
            e.setParam( ParamIdE::CHAOS_PERIOD, 10.0f );
            e.setParam( ParamIdE::BRIGHTNESS, 0.5f );
            e.setModRow( 0, { s, static_cast<int>( ParamIdE::BRIGHTNESS ), 0.5f } );
            noFrame( e );   // Note and Random Note follow the conductor's notes, which the frame keeps to one chord
            if ( !openOffline( e, true, 97 ) ) return 1;
            float lo = 1e9f, hi = -1e9f;
            bool  sane = true;
            for ( int k = 0; k < 80; ++k )
            {
                render( e, 0.5 );
                const float v = e.playedNorm( ParamIdE::BRIGHTNESS );
                if ( !std::isfinite( v ) || v < -0.001f || v > 1.001f ) sane = false;
                lo = std::min( lo, v );
                hi = std::max( hi, v );
            }
            // Root Age climbs over ten minutes: in forty seconds a fifteenth of the way, at half depth 0.033.
            const float need = s == ModSourceE::ROOT_AGE ? 0.02f : 0.05f;
            if ( !sane || hi - lo < need )
                still += std::string( ModSourceNames[static_cast<int>( s )] ) + fmt( " (%.3f) ", hi - lo );
        }
        check( still.empty(), "modulation: Lenia, chaos, Kuramoto and the piece's sources move",
               still.empty() ? std::string( "all seven swing, all inside the range" ) : still );
    }

    // 35. The Beat: in equal temperament a fifth beats and the source turns; in just intonation it stands.
    if ( wanted( 35, "The Beat" ) )
    {
        float swing[2] = { 0.0f, 0.0f };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.1f );
            e.setParam( ParamIdE::SCALE, k == 0 ? 0.0f : 3.0f );   // 12-TET, JI 7-limit
            e.setParam( ParamIdE::ROOT_NOTE, 0.0f );               // C: C and G a pure fifth in the just scale
            e.setParam( ParamIdE::PURITY, 1.0f );
            e.setParam( ParamIdE::BRIGHTNESS, 0.5f );
            e.setModRow( 0, { ModSourceE::BEAT, static_cast<int>( ParamIdE::BRIGHTNESS ), 0.5f } );
            if ( !openOffline( e, false, 101 ) ) return 1;
            e.noteOn( 60, 0.8f, 0 );
            e.noteOn( 67, 0.8f, 0 );
            render( e, 6.0 );
            float lo = 1e9f, hi = -1e9f;
            for ( int i = 0; i < 40; ++i )
            {
                render( e, 0.1 );
                lo = std::min( lo, e.playedNorm( ParamIdE::BRIGHTNESS ) );
                hi = std::max( hi, e.playedNorm( ParamIdE::BRIGHTNESS ) );
            }
            swing[k] = hi - lo;
        }
        check( swing[0] > 0.2f && swing[1] < 0.02f,
               "modulation: the Beat turns when the fifth beats, stands when it is pure",
               fmt( "swing %.3f in 12-TET, %.3f in just intonation", swing[0], swing[1] ) );
    }

    // 36. The via source scales the depth, and survives the text form.
    if ( wanted( 36, "The via source scales the depth, and survives the text form" ) )
    {
        float swing[2] = { 0.0f, 0.0f };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::LFO1_RATE, 1.0f );
            e.setParam( ParamIdE::BRIGHTNESS, 0.5f );
            e.setParam( ParamIdE::MACRO1, static_cast<float>( k ) );
            ModRow r{ ModSourceE::LFO1, static_cast<int>( ParamIdE::BRIGHTNESS ), 0.5f };
            r.m_via = ModSourceE::MACRO1;
            e.setModRow( 0, r );
            if ( !openOffline( e, false, 103 ) ) return 1;
            float lo = 1e9f, hi = -1e9f;
            for ( int i = 0; i < 30; ++i )
            {
                render( e, 0.1 );
                lo = std::min( lo, e.playedNorm( ParamIdE::BRIGHTNESS ) );
                hi = std::max( hi, e.playedNorm( ParamIdE::BRIGHTNESS ) );
            }
            swing[k] = hi - lo;
        }
        ModRow rows[2];
        modRowsFromText( "lfo1>cutoff:0.35:lenia2;kura3>drift:-0.2", rows, 2 );
        const std::string back = modRowsToText( rows, 2 );
        check( swing[0] < 0.01f && swing[1] > 0.5f && rows[0].m_via == ModSourceE::LENIA2 &&
                   rows[1].m_via == ModSourceE::OFF && back == "lfo1>cutoff:0.35:lenia2;kura3>drift:-0.2",
               "modulation: a via source scales the depth",
               fmt( "swing %.3f at Macro 1 = 0, %.3f at 1; text '%s'", swing[0], swing[1], back.c_str() ) );
    }

    // 37. The living landscapes: Lenia and the Turing field live (the field at 6 s is not the field
    //     at 3 s), keep the level within 2 dB of no field, and the same seed plays the same.
    if ( wanted( 37, "The living landscapes" ) )
    {
        std::string report;
        bool        good = true;
        double      level0 = 0.0;
        for ( int mode = 0; mode < 3; ++mode )
        {
            auto play = [&]( std::vector<float> &f3, std::vector<float> &f6 )
            {
                Engine e;
                quietEffects( e );
                e.setParam( ParamIdE::ATTACK, 0.5f );
                e.setParam( ParamIdE::LIFE_MODE, static_cast<float>( mode ) );
                e.setParam( ParamIdE::LIFE_DEPTH, 0.8f );
                e.setParam( ParamIdE::LIFE_RATE, 0.5f );
                if ( !openOffline( e, false, 107 ) ) return std::vector<float>();
                for ( int note : { 50, 57, 62, 66 } ) e.noteOn( note, 0.8f, 0 );
                std::vector<float> lr = render( e, 3.0 );
                e.lifeSnapshot( f3 );
                const std::vector<float> rest = render( e, 3.0 );
                e.lifeSnapshot( f6 );
                lr.insert( lr.end(), rest.begin(), rest.end() );
                return lr;
            };
            std::vector<float>       a3, a6, b3, b6;
            const std::vector<float> a = play( a3, a6 ), b = play( b3, b6 );
            if ( a.empty() ) return 1;
            const double level = rmsDb( a, 3 * Second, 6 * Second );
            if ( mode == 0 )
            {
                level0 = level;
                continue;
            }
            double moved = 0.0;
            for ( size_t i = 0; i < a3.size() && i < a6.size(); ++i ) moved += std::fabs( a6[i] - a3[i] );
            moved /= std::max<size_t>( 1, a3.size() );
            const bool ok = a3.size() == static_cast<size_t>( LifeW * LifeH ) && moved > 0.01 &&
                            std::fabs( level - level0 ) < 2.0 && a == b;
            good = good && ok;
            report += fmt( "%s: moved %.3f a cell, %.1f dBFS (free %.1f)%s; ", LifeModeNames[mode], moved, level,
                           level0, a == b ? "" : ", NOT identical" );
        }
        check( good, "life: Lenia and Turing live, keep the level, repeat", report );
    }

    // 38. Partial sync: coupled, the members of a harmonic fall into step and the harmonic pulses as
    //     one -- its level in tenths of a second swings far more than uncoupled -- at the same level.
    if ( wanted( 38, "Partial sync" ) )
    {
        double sd[2] = { 0.0, 0.0 }, level[2] = { 0.0, 0.0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.2f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::DRIFT, 0.0f );
            e.setParam( ParamIdE::SYNC_DEPTH, 1.0f );
            e.setParam( ParamIdE::SYNC_RATE, 1.0f );
            e.setParam( ParamIdE::SYNC_COUPLING, static_cast<float>( k ) );
            if ( !openOffline( e, false, 109 ) ) return 1;
            e.noteOn( 62, 0.8f, 0 );
            const std::vector<float> lr = render( e, 12.0 );
            const double             f8 = 8.0 * soundingHz( e );
            double                   s = 0.0, s2 = 0.0;
            const int                windows = 60;
            for ( int w = 0; w < windows; ++w )
            {
                const size_t a = static_cast<size_t>( 6 * Second + w * 4800 );
                const double db = toneDb( lr, a, a + 4800, f8 );
                s += db;
                s2 += db * db;
            }
            sd[k] = std::sqrt( std::max( 0.0, s2 / windows - ( s / windows ) * ( s / windows ) ) );
            level[k] = rmsDb( lr, 6 * Second, 12 * Second );
        }
        check( sd[1] > sd[0] + 2.0 && std::fabs( level[1] - level[0] ) < 1.5,
               "sync: coupled, a harmonic's members pulse as one",
               fmt( "8th harmonic's swing %.1f dB free, %.1f dB coupled; level %.1f / %.1f dBFS", sd[0], sd[1],
                    level[0], level[1] ) );
    }

    // 39. What it hears of itself: louder with a note than in silence, brighter for a bright spectrum,
    //     more change at an attack than in a held note, rougher for a minor second than a pure fifth.
    if ( wanted( 39, "What it hears of itself" ) )
    {
        // A source's value through a row onto the brightness (depth 1 from 0): the live value is the source.
        auto heard = []( ModSourceE s, const std::vector<int> &notes, float tilt, double seconds, float attack,
                         float scale = 3.0f )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, attack );
            e.setParam( ParamIdE::TILT, tilt );
            e.setParam( ParamIdE::SCALE,
                        scale );   // JI 7-limit on C (C and G pure); 12-TET where a semitone must be a semitone
            e.setParam( ParamIdE::ROOT_NOTE, 0.0f );
            e.setParam( ParamIdE::BRIGHTNESS, 0.0f );
            e.setModRow( 0, { s, static_cast<int>( ParamIdE::BRIGHTNESS ), 1.0f } );
            if ( !openOffline( e, false, 113 ) ) return -1.0f;
            for ( int note : notes ) e.noteOn( note, 0.8f, 0 );
            render( e, seconds );
            return e.playedNorm( ParamIdE::BRIGHTNESS );
        };
        const float quiet = heard( ModSourceE::LOUDNESS, {}, 1.2f, 2.0, 0.05f ),
                    loud = heard( ModSourceE::LOUDNESS, { 60, 64, 67 }, 1.2f, 2.0, 0.05f );
        const float dark = heard( ModSourceE::CENTROID, { 48 }, 3.0f, 2.0, 0.05f ),
                    bright = heard( ModSourceE::CENTROID, { 48 }, 0.3f, 2.0, 0.05f );
        // Change right after the attack (the attack's rise lasts a frame or two, the source follows over a fifth of a second).
        const float onset = heard( ModSourceE::FLUX, { 60 }, 1.2f, 0.06, 0.005f ),
                    held = heard( ModSourceE::FLUX, { 60 }, 1.2f, 4.0, 0.005f );
        // In 12-TET: the just scale has no C sharp of its own, so C and C sharp on the keys would be a unison.
        const float pure = heard( ModSourceE::ROUGHNESS, { 60, 67 }, 1.2f, 3.0, 0.05f, 0.0f ),
                    rough = heard( ModSourceE::ROUGHNESS, { 60, 61 }, 1.2f, 3.0, 0.05f, 0.0f );
        check(
            loud > quiet + 0.3f && bright > dark + 0.1f && onset > held + 0.03f && rough > pure + 0.2f,
            "listening: loudness, brightness, change, roughness",
            fmt(
                "loudness %.2f -> %.2f, brightness %.2f -> %.2f, change %.2f at the attack / %.2f held, roughness %.2f fifth / %.2f second",
                quiet, loud, dark, bright, onset, held, pure, rough ) );
    }

    // 40. The flock: a cloud's members move together -- the centre of the 4th harmonic's cloud wanders
    //     over ten seconds by several cents -- but keep their spread (no collapse), at the same level.
    if ( wanted( 40, "The flock" ) )
    {
        double moved[2] = { 0.0, 0.0 }, spread[2] = { 0.0, 0.0 }, level[2] = { 0.0, 0.0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.2f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::DRIFT, 0.0f );
            e.setParam( ParamIdE::FIELD_MODE, k == 1 ? 4.0f : 0.0f );   // Off, Flock
            e.setParam( ParamIdE::FIELD_STRENGTH, 0.8f );
            e.setParam( ParamIdE::FIELD_RATE, 0.3f );
            if ( !openOffline( e, false, 127 ) ) return 1;
            e.noteOn( 62, 0.8f, 0 );
            // The 4th harmonic's points in the snapshot: their mean and spread in cents from it.
            auto cloud4 = [&]( double &mean, double &sd )
            {
                std::vector<float> dots;
                int                per = 0;
                e.partialSnapshot( dots, per );
                const double f4 = 4.0 * soundingHz( e );
                int          voice = -1;
                for ( int i = 0; i < 16; ++i )
                    if ( e.voiceView( i ).m_hz > 0.0f ) voice = i;
                double s = 0.0, s2 = 0.0;
                int    count = 0;
                for ( int i = 0; voice >= 0 && i < per; ++i )
                {
                    const size_t at = 2 * ( static_cast<size_t>( voice ) * per + i );
                    if ( dots[at + 1] <= 0.0f ) continue;
                    const double c = 1200.0 * std::log2( dots[at] / f4 );
                    if ( std::fabs( c ) > 300.0 ) continue;   // another harmonic's
                    s += c;
                    s2 += c * c;
                    ++count;
                }
                mean = count ? s / count : 0.0;
                sd = count ? std::sqrt( std::max( 0.0, s2 / count - mean * mean ) ) : 0.0;
            };
            // The centre twenty times over ten seconds: its span is how far the cloud has wandered.
            std::vector<float> lr = render( e, 2.0 );
            double             lo = 1e9, hi = -1e9, sd = 0.0;
            for ( int w = 0; w < 20; ++w )
            {
                const std::vector<float> part = render( e, 0.5 );
                lr.insert( lr.end(), part.begin(), part.end() );
                double m = 0.0;
                cloud4( m, sd );
                lo = std::min( lo, m );
                hi = std::max( hi, m );
            }
            moved[k] = hi - lo;
            spread[k] = sd;
            level[k] = rmsDb( lr, 2 * Second, 12 * Second );
        }
        check(
            moved[1] > 5.0 && moved[1] > moved[0] + 4.0 && spread[1] > 0.5 * spread[0] &&
                std::fabs( level[1] - level[0] ) < 1.5,
            "field: Flock moves the clouds together, keeping them wide",
            fmt(
                "4th harmonic's centre wandered over %.1f ct (still %.1f), spread %.1f ct (still %.1f), level %.1f / %.1f dBFS",
                moved[1], moved[0], spread[1], spread[0], level[1], level[0] ) );
    }

    // 41. The ripple: notes struck one after another send waves along the spectrum, and a high
    //     harmonic's loudness rides them -- it swings far more than without -- at the same level.
    if ( wanted( 41, "The ripple" ) )
    {
        double sd[2] = { 0.0, 0.0 }, level[2] = { 0.0, 0.0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.2f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::CLOUD_WIDTH, 0.0f );   // one steady sine per harmonic: whatever moves is the ripple
            e.setParam( ParamIdE::DRIFT, 0.0f );
            e.setParam( ParamIdE::RIPPLE_DEPTH, static_cast<float>( k ) );
            e.setParam( ParamIdE::RIPPLE_SPEED, 1.5f );
            e.setParam( ParamIdE::RIPPLE_DECAY, 8.0f );
            if ( !openOffline( e, false, 131 ) ) return 1;
            e.noteOn( 50, 0.8f, 0 );
            std::vector<float> lr = render( e, 1.0 );
            const double       f4 = 4.0 * soundingHz( e );
            for ( int note : { 57, 62, 66 } )
            {   // more strikes, a second apart
                e.noteOn( note, 0.8f, 0 );
                const std::vector<float> part = render( e, 1.0 );
                lr.insert( lr.end(), part.begin(), part.end() );
            }
            const std::vector<float> rest = render( e, 4.0 );
            lr.insert( lr.end(), rest.begin(), rest.end() );
            // Quarter seconds: a passing wave takes about that long; the cloud's own beating, shorter, averages out.
            double    s = 0.0, s2 = 0.0;
            const int windows = 24;
            for ( int w = 0; w < windows; ++w )
            {
                const size_t a = static_cast<size_t>( 1 * Second + w * 12000 );
                const double db = toneDb( lr, a, a + 12000, f4 );
                s += db;
                s2 += db * db;
            }
            sd[k] = std::sqrt( std::max( 0.0, s2 / windows - ( s / windows ) * ( s / windows ) ) );
            level[k] = rmsDb( lr, 4 * Second, 8 * Second );
        }
        check(
            sd[1] > sd[0] + 1.5 && std::fabs( level[1] - level[0] ) < 1.5,
            "ripple: the strikes' waves move the partials",
            fmt( "4th harmonic of the first note swings %.1f dB still, %.1f dB on the ripple; level %.1f / %.1f dBFS",
                 sd[0], sd[1], level[0], level[1] ) );
    }

    // 42. The reservoir: listening to the conductor its readout moves, inside its range, the same on
    //     every run; left alone it comes to rest when its chaos is low and runs on by itself when high.
    if ( wanted( 42, "The reservoir" ) )
    {
        auto run = [&]( float chaos, float input, bool conductor, std::vector<float> &seq )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::AUTO_RATE, 5.0f );
            e.setParam( ParamIdE::BRIGHTNESS, 0.5f );
            e.setParam( ParamIdE::RESERVOIR_CHAOS, chaos );
            e.setParam( ParamIdE::RESERVOIR_INPUT, input );
            e.setParam( ParamIdE::RESERVOIR_MEMORY, 1.0f );
            e.setModRow( 0, { ModSourceE::RESERVOIR1, static_cast<int>( ParamIdE::BRIGHTNESS ), 0.5f } );
            if ( !openOffline( e, conductor, 137 ) ) return false;
            render( e, 10.0 );
            for ( int k = 0; k < 60; ++k )
            {
                render( e, 0.5 );
                seq.push_back( e.playedNorm( ParamIdE::BRIGHTNESS ) );
            }
            return true;
        };
        auto swing = []( const std::vector<float> &s )
        {
            float lo = 1e9f, hi = -1e9f;
            for ( float v : s )
            {
                lo = std::min( lo, v );
                hi = std::max( hi, v );
            }
            return hi - lo;
        };
        std::vector<float> a, b, calm, wild;
        if ( !run( 0.95f, 1.0f, true, a ) || !run( 0.95f, 1.0f, true, b ) || !run( 0.6f, 0.0f, false, calm ) ||
             !run( 1.4f, 0.0f, false, wild ) )
            return 1;
        bool sane = true;
        for ( float v : a )
            if ( !std::isfinite( v ) || v < -0.001f || v > 1.001f ) sane = false;
        check( sane && a == b && swing( a ) > 0.05f && swing( calm ) < 0.01f && swing( wild ) > 0.05f,
               "modulation: the reservoir listens, rests and runs on",
               fmt( "swing %.3f with the conductor (%s on a second run); alone %.4f at chaos 0.6, %.3f at 1.4",
                    swing( a ), a == b ? "the same" : "DIFFERENT", swing( calm ), swing( wild ) ) );
    }

    // 43. The melt: a note let go lingers in it, about as loud as it was; without spread it stays on
    //     its harmonics, with spread it melts into the space between them.
    if ( wanted( 43, "The melt" ) )
    {
        double dry = 0.0, tail[2] = { 0.0, 0.0 }, between[2] = { 0.0, 0.0 }, silent = 0.0;
        for ( int k = 0; k < 3; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.005f );
            e.setParam( ParamIdE::RELEASE, 0.03f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::MELT_MIX, k == 0 ? 0.0f : 1.0f );
            e.setParam( ParamIdE::MELT_TO_FAR, 0.0f );
            e.setParam( ParamIdE::MELT_TIME, 20.0f );
            e.setParam( ParamIdE::MELT_SPREAD, k == 2 ? 1.5f : 0.0f );
            if ( !openOffline( e, false, 139 ) ) return 1;
            e.noteOn( 50, 0.8f, 0 );
            std::vector<float> lr = render( e, 3.0 );
            const double       f1 = soundingHz( e );
            e.noteOff( 50, 0 );
            const std::vector<float> rest = render( e, 2.0 );
            lr.insert( lr.end(), rest.begin(), rest.end() );
            if ( k == 0 )
            {
                dry = rmsDb( lr, 2 * Second, 3 * Second );
                silent = rmsDb( lr, 3 * Second + 9600, 4 * Second );
                continue;
            }
            const size_t a = 3 * Second + 9600, b = 4 * Second;   // 0.2 .. 1 s after the release
            tail[k - 1] = rmsDb( lr, a, b );
            // Between the 3rd and 4th harmonics against on them.
            between[k - 1] =
                toneDb( lr, a, b, 3.5 * f1 ) - 0.5 * ( toneDb( lr, a, b, 3.0 * f1 ) + toneDb( lr, a, b, 4.0 * f1 ) );
        }
        check(
            tail[0] > silent + 30.0 && std::fabs( tail[0] - dry ) < 4.0 && std::fabs( tail[1] - dry ) < 4.0 &&
                between[1] > between[0] + 10.0,
            "melt: a note lingers, and melts between its harmonics",
            fmt(
                "held %.1f dBFS, after the release %.1f / %.1f dBFS spread (without the melt %.1f); between the harmonics %.1f dB still, %.1f dB spread",
                dry, tail[0], tail[1], silent, between[0], between[1] ) );
    }

    // 44. The glide: one sound becomes another. Every number on its way in its own domain, the
    //     filter fading in by its share, the motion through nothing where it changes, the level
    //     stepping no more than either sound does by itself; and at the end exactly the new sound.
    if ( wanted( 44, "The glide" ) )
    {
        Engine e;
        quietEffects( e );
        e.setParam( ParamIdE::ATTACK, 0.2f );
        e.setParam( ParamIdE::TILT, 0.6f );
        e.setParam( ParamIdE::BRIGHTNESS, 0.9f );
        e.setParam( ParamIdE::CLOUD_WIDTH, 10.0f );
        e.setParam( ParamIdE::MOTION, 4.0f );   // Breathe
        e.setParam( ParamIdE::MOTION_DEPTH, 0.8f );
        e.setParam( ParamIdE::SCALE, 0.0f );   // 12-TET
        if ( !openOffline( e, false, 141 ) ) return 1;
        e.noteOn( 50, 0.8f, 0 );
        e.noteOn( 57, 0.8f, 0 );
        render( e, 1.0 );
        // The level in windows of a tenth of a second: its largest step from one to the next.
        double prevDb = 0.0;
        bool   first = true;
        auto   window = [&]( double &worst )
        {
            const std::vector<float> part = render( e, 0.1 );
            const double             db = rmsDb( part, 0, part.size() / 2 );
            if ( !first ) worst = std::max( worst, std::fabs( db - prevDb ) );
            first = false;
            prevDb = db;
            return db;
        };
        double stepA = 0.0, stepGlide = 0.0, stepB = 0.0;
        for ( int k = 0; k < 10; ++k ) window( stepA );
        const ParamDesc &tilt = paramDesc( ParamIdE::TILT );
        e.beginMorph( 4.0 );
        e.setParam( ParamIdE::TILT, 2.0f );
        e.setParam( ParamIdE::BRIGHTNESS, 0.4f );
        e.setParam( ParamIdE::CLOUD_WIDTH, 40.0f );
        e.setParam( ParamIdE::FILTER_MODEL, 3.0f );   // LP 24
        e.setParam( ParamIdE::CUTOFF, 600.0f );
        e.setParam( ParamIdE::MOTION, 6.0f );   // Aurora
        e.setParam( ParamIdE::MOTION_DEPTH, 0.6f );
        e.setParam( ParamIdE::SCALE, 3.0f );   // JI 7-limit
        double worstTilt = 0.0, worstMix = 0.0, depthMid = 1.0;
        bool   switchedAtMiddle = true;
        for ( int k = 0; k < 45; ++k )
        {   // until it arrives (the request is served by the next block)
            window( stepGlide );
            const float w = morphCurve( e.morphProgress() );
            const float want =
                fromNorm( tilt, toNorm( tilt, 0.6f ) + ( toNorm( tilt, 2.0f ) - toNorm( tilt, 0.6f ) ) * w );
            worstTilt =
                std::max( worstTilt, static_cast<double>( std::fabs( e.soundValue( ParamIdE::TILT ) - want ) ) );
            worstMix = std::max( worstMix, static_cast<double>( std::fabs(
                                               e.soundFilterMix() - ( e.morphProgress() < 1.0f ? w : 1.0f ) ) ) );
            if ( std::fabs( w - 0.5f ) < 0.06f )
                depthMid = std::min( depthMid, static_cast<double>( e.soundValue( ParamIdE::MOTION_DEPTH ) ) );
            const bool aurora = std::lround( e.soundValue( ParamIdE::MOTION ) ) == 6;
            const bool pure = std::lround( e.soundValue( ParamIdE::SCALE ) ) == 3;
            if ( e.morphProgress() < 1.0f && ( aurora != ( w >= 0.5f ) || pure != ( w >= 0.5f ) ) )
                switchedAtMiddle = false;
            if ( e.morphProgress() >= 1.0f ) break;
        }
        const bool arrived = e.morphProgress() >= 1.0f && e.soundValue( ParamIdE::TILT ) == 2.0f &&
                             e.soundValue( ParamIdE::CUTOFF ) == 600.0f && e.soundFilterMix() == 1.0f &&
                             e.soundValue( ParamIdE::MOTION ) == 6.0f &&
                             e.soundValue( ParamIdE::MOTION_DEPTH ) == 0.6f && e.soundValue( ParamIdE::SCALE ) == 3.0f;
        for ( int k = 0; k < 60; ++k ) window( stepB );
        check(
            arrived && worstTilt < 1.0e-4 && worstMix < 1.0e-4 && depthMid < 0.1 && switchedAtMiddle &&
                stepGlide < std::max( stepA, stepB ) + 1.5,
            "morph: a glide from one sound into another",
            fmt(
                "tilt on its way within %.1e, the filter's share within %.1e, motion depth %.2f at the middle (motion and scale switched there: %s); "
                "largest step between tenths of a second %.1f dB gliding, %.1f before, %.1f after; arrived: %s",
                worstTilt, worstMix, depthMid, switchedAtMiddle ? "yes" : "NO", stepGlide, stepA, stepB,
                arrived ? "yes" : "NO" ) );
    }

    // 45. The A/B morph: the sound is the blend of two slots at A - B (matrix included); switching
    //     it on and off glides; off, the knobs play again.
    if ( wanted( 45, "The A/B morph" ) )
    {
        Engine e;
        quietEffects( e );
        if ( !openOffline( e, false, 143 ) ) return 1;
        float a[NumParams], b[NumParams];
        for ( const ParamDesc &d : paramTable() )
            a[static_cast<size_t>( d.m_id )] = b[static_cast<size_t>( d.m_id )] = d.m_def;
        a[static_cast<size_t>( ParamIdE::TILT )] = 0.5f;
        b[static_cast<size_t>( ParamIdE::TILT )] = 2.5f;
        b[static_cast<size_t>( ParamIdE::FILTER_MODEL )] = 2.0f;   // LP 12
        b[static_cast<size_t>( ParamIdE::CUTOFF )] = 800.0f;
        e.setMorphSlot( 0, a, "lfo1>cutoff:0.3" );
        e.setMorphSlot( 1, b, "lfo2>brightness:0.4" );
        e.setParam( ParamIdE::MORPH_POS, 0.25f );
        e.setParam( ParamIdE::MORPH_ACTIVE, 1.0f );
        e.noteOn( 55, 0.8f, 0 );
        render( e, 1.5 );   // switching on glides a second
        const ParamDesc &tilt = paramDesc( ParamIdE::TILT );
        const float      want =
            fromNorm( tilt, toNorm( tilt, 0.5f ) + ( toNorm( tilt, 2.5f ) - toNorm( tilt, 0.5f ) ) * 0.25f );
        const float tiltQuarter = e.soundValue( ParamIdE::TILT ), mixQuarter = e.soundFilterMix();
        const bool  quarter = std::fabs( tiltQuarter - want ) < 1.0e-4f && std::fabs( mixQuarter - 0.25f ) < 1.0e-4f &&
                              e.soundValue( ParamIdE::FILTER_MODEL ) == 2.0f;
        e.setParam( ParamIdE::MORPH_POS, 1.0f );
        render( e, 0.1 );
        const bool atB = e.soundValue( ParamIdE::TILT ) == 2.5f && e.soundFilterMix() == 1.0f;
        e.setParam( ParamIdE::MORPH_ACTIVE, 0.0f );
        render( e, 0.5 );
        const float halfway = e.soundValue( ParamIdE::TILT );
        render( e, 1.0 );
        const bool back = e.soundValue( ParamIdE::TILT ) == e.param( ParamIdE::TILT ) &&
                          halfway != e.param( ParamIdE::TILT ) && halfway != 2.5f;
        check(
            quarter && atB && back, "morph: A/B between two slots, gliding on and off",
            fmt(
                "at 0.25 tilt %.3f (want %.3f), filter share %.2f; at B %s; off: %.3f half a second later, then the knob's %.3f",
                tiltQuarter, want, mixQuarter, atB ? "exact" : "NOT", halfway, e.param( ParamIdE::TILT ) ) );
    }

    // 46. The journeys: every one that comes with the instrument reads, names presets the bank has
    //     and reads back from its text; a seeded player repeats; a journey played offline glides into
    //     each of its presets in turn.
    if ( wanted( 46, "The journeys" ) )
    {
        int bad = 0, unknown = 0, steps = 0;
        for ( int i = 0; i < numBuiltinJourneys(); ++i )
        {
            Journey j, k;
            if ( !j.parse( builtinJourneyText( i ) ) || j.m_steps.empty() || !k.parse( j.text().c_str() ) ||
                 k.m_steps.size() != j.m_steps.size() )
                ++bad;
            for ( const JourneyStep &st : j.m_steps )
            {
                ++steps;
                if ( findPreset( st.m_preset.c_str() ) < 0 ) ++unknown;
            }
        }
        Journey j;
        j.parse(
            "journey test\ncyclic on\nVelvet Dreaming | 0:03 | 0:01\nTeeming Garden | 0:03 | 0:01\nFading Frost | 0:03-0:04 | 0:01-0:02\n" );
        JourneyPlayer p1, p2;
        p1.start( j, 7 );
        p2.start( j, 7 );
        bool same = true;
        for ( int k = 0; k < 40; ++k )
        {
            JourneyStep s1, s2;
            double      f1 = 0.0, f2 = 0.0;
            const bool  b1 = p1.advance( 0.5, s1, f1 ), b2 = p2.advance( 0.5, s2, f2 );
            if ( b1 != b2 || ( b1 && ( s1.m_preset != s2.m_preset || f1 != f2 ) ) ) same = false;
        }
        // Played: each step's preset reached (its tilt and its master gain) before the next begins.
        Engine e;
        if ( !openOffline( e, true, 149 ) ) return 1;
        JourneyPlayer p;
        p.start( j, 11 );
        int  reached = 0, begun = 0, current = -1;
        bool checked = true;
        for ( int k = 0; k < 140; ++k )
        {
            JourneyStep st;
            double      fade = 0.0;
            if ( p.advance( 0.1, st, fade ) )
            {
                if ( current >= 0 && checked ) ++reached;
                current = findPreset( st.m_preset.c_str() );
                e.loadPreset( current, fade );
                ++begun;
                checked = false;
            }
            render( e, 0.1 );
            if ( !checked && current >= 0 && e.morphProgress() >= 1.0f )
            {
                float values[NumParams];
                presetValues( current, values, nullptr );
                checked = e.soundValue( ParamIdE::TILT ) == values[static_cast<size_t>( ParamIdE::TILT )] &&
                          e.soundValue( ParamIdE::MASTER_GAIN ) == values[static_cast<size_t>( ParamIdE::MASTER_GAIN )];
            }
        }
        check(
            bad == 0 && unknown == 0 && numBuiltinJourneys() >= 68 && same && begun >= 4 && reached >= 3 &&
                p.passes() >= 1,
            "journeys: read, repeatable, played as glides",
            fmt(
                "%d journeys, %d steps, %d unreadable, %d unknown presets; seeded players %s; played: %d steps begun, %d reached, %d passes",
                numBuiltinJourneys(), steps, bad, unknown, same ? "agree" : "DIFFER", begun, reached, p.passes() ) );
    }

    // 47. Stretch and Shift: stretched by 60 cents an octave, the 4th harmonic sits at 4^1.05 of the
    //     fundamental, not at 4; shifted by 50 Hz, the fundamental sits 50 Hz up.
    if ( wanted( 47, "Stretch and Shift" ) )
    {
        double stretched[2] = { 0.0, 0.0 }, shifted[2] = { 0.0, 0.0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::CLOUD_WIDTH, 4.0f );
            e.setParam( ParamIdE::DRIFT, 0.0f );
            e.setParam( ParamIdE::SCALE, 0.0f );
            e.setParam( ParamIdE::STRETCH, k == 0 ? 1200.0f : 1260.0f );
            if ( !openOffline( e, false, 151 ) ) return 1;
            e.noteOn( 48, 0.8f, 0 );
            const std::vector<float> lr = render( e, 2.0 );
            const double             f0 = soundingHz( e );
            stretched[k] =
                toneDb( lr, Second, 96000, f0 * std::pow( 4.0, 1.05 ) ) - toneDb( lr, Second, 96000, 4.0 * f0 );
        }
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::CLOUD_WIDTH, 4.0f );
            e.setParam( ParamIdE::DRIFT, 0.0f );
            e.setParam( ParamIdE::SCALE, 0.0f );
            e.setParam( ParamIdE::SHIFT, k == 0 ? 0.0f : 50.0f );
            if ( !openOffline( e, false, 153 ) ) return 1;
            e.noteOn( 48, 0.8f, 0 );
            const std::vector<float> lr = render( e, 2.0 );
            const double             f0 = soundingHz( e );
            shifted[k] = toneDb( lr, Second, 96000, f0 + 50.0 ) - toneDb( lr, Second, 96000, f0 );
        }
        check(
            stretched[1] > 10.0 && stretched[0] < -10.0 && shifted[1] > 10.0 && shifted[0] < -10.0,
            "spectrum: Stretch and Shift move the partials",
            fmt(
                "4th harmonic at 4^1.05 against 4: %.1f dB harmonic, %.1f dB stretched; fundamental +50 Hz against itself: %.1f dB, %.1f dB shifted",
                stretched[0], stretched[1], shifted[0], shifted[1] ) );
    }

    // 48. The spectral comb: standing, it cuts some harmonics deep and leaves others; sweeping, a
    //     harmonic dives and surfaces as the notches pass; over whole sweeps the level stays (one
    //     note standing is louder or softer as its fundamental meets a crest or a notch).
    if ( wanted( 48, "The spectral comb" ) )
    {
        double spread = 0.0, swing = 0.0, level[2] = { 0.0, 0.0 }, swept = 0.0;
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::CLOUD_WIDTH, 4.0f );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::COMB_DEPTH, static_cast<float>( k ) );
            e.setParam( ParamIdE::COMB_DENSITY, 1.0f );
            e.setParam( ParamIdE::COMB_SWEEP, 0.0f );
            e.setParam( ParamIdE::COMB_STEREO, 0.0f );
            if ( !openOffline( e, false, 157 ) ) return 1;
            e.noteOn( 48, 0.8f, 0 );
            const std::vector<float> lr = render( e, 2.0 );
            const double             f0 = soundingHz( e );
            level[k] = rmsDb( lr, Second, 96000 );   // standing: for the message
            if ( k == 1 )
            {
                // Against the same note without the comb: how far apart the harmonics are cut.
                Engine o;
                quietEffects( o );
                o.setParam( ParamIdE::MOTION, 0.0f );
                o.setParam( ParamIdE::CLOUD_WIDTH, 4.0f );
                o.setParam( ParamIdE::SHIMMER, 0.0f );
                if ( !openOffline( o, false, 157 ) ) return 1;
                o.noteOn( 48, 0.8f, 0 );
                const std::vector<float> ref = render( o, 2.0 );
                double                   lo = 1e9, hi = -1e9;
                for ( int h = 2; h <= 9; ++h )
                {
                    const double d = toneDb( lr, Second, 96000, h * f0 ) - toneDb( ref, Second, 96000, h * f0 );
                    lo = std::min( lo, d );
                    hi = std::max( hi, d );
                }
                spread = hi - lo;
            }
        }
        double plain = 0.0;
        for ( int k = 0; k < 2; ++k )
        {   // the same note, the same seed, with and without a sweeping comb
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::CLOUD_WIDTH, 4.0f );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::COMB_DEPTH, static_cast<float>( k ) );
            e.setParam( ParamIdE::COMB_DENSITY, 1.0f );
            e.setParam( ParamIdE::COMB_SWEEP, 0.25f );
            e.setParam( ParamIdE::COMB_STEREO, 0.0f );
            if ( !openOffline( e, false, 159 ) ) return 1;
            e.noteOn( 48, 0.8f, 0 );
            const std::vector<float> lr = render( e, 9.0 );
            ( k == 0 ? plain : swept ) =
                rmsDb( lr, Second, 9 * Second );   // two whole sweeps (a notch an octave, a quarter notch a second)
            if ( k == 0 ) continue;
            const double f4 = 4.0 * soundingHz( e );
            double       lo = 1e9, hi = -1e9;
            for ( int w = 0; w < 40; ++w )
            {
                const size_t a = static_cast<size_t>( Second + w * 9600 );
                const double db = toneDb( lr, a, a + 4800, f4 );
                lo = std::min( lo, db );
                hi = std::max( hi, db );
            }
            swing = hi - lo;
        }
        check(
            spread > 15.0 && swing > 15.0 && std::fabs( swept - plain ) < 1.0,
            "comb: notches across the harmonics, travelling",
            fmt(
                "standing: harmonics 2-9 cut %.1f dB apart (one note %.1f dBFS against %.1f); sweeping: the 4th swings %.1f dB; "
                "over two sweeps %.1f dBFS against %.1f",
                spread, level[1], level[0], swing, swept, plain ) );
    }

    // 49. The player's own landscape: one that is bright only around 1 kHz, chosen as Your Own and
    //     read by Aurora, lifts the 8th harmonic (near 1 kHz) far above the 2nd.
    if ( wanted( 49, "The player's own landscape" ) )
    {
        double tilt[2] = { 0.0, 0.0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::CLOUD_WIDTH, 4.0f );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::MOTION, k == 0 ? 0.0f : 6.0f );   // None, Aurora
            e.setParam( ParamIdE::MOTION_DEPTH, 1.0f );
            e.setParam( ParamIdE::LANDSCAPE, static_cast<float>( UserLandscape ) );
            Landscape l;
            l.m_columns = 256;
            l.m_rows = 64;
            l.m_rowSeconds = 0.5f;
            l.m_amps.assign( static_cast<size_t>( l.m_columns ) * l.m_rows, 0.01f );
            for ( int r = 0; r < l.m_rows; ++r )
                for ( int c = 0; c < l.m_columns; ++c )
                    if ( std::fabs( std::log2( landscapeColumnHz( c, l.m_columns ) / 1000.0f ) ) < 0.25f )
                        l.m_amps[static_cast<size_t>( r ) * l.m_columns + c] = 1.0f;
            e.setUserLandscape( l );
            if ( !openOffline( e, false, 161 ) ) return 1;
            e.noteOn( 48, 0.8f, 0 );
            const std::vector<float> lr = render( e, 3.0 );
            const double             f0 = soundingHz( e );
            tilt[k] = toneDb( lr, 96000, 144000, 8.0 * f0 ) - toneDb( lr, 96000, 144000, 2.0 * f0 );
        }
        check( tilt[1] > tilt[0] + 15.0, "landscape: the player's own is read",
               fmt( "8th harmonic against the 2nd: %.1f dB without, %.1f dB reading a landscape bright at 1 kHz",
                    tilt[0], tilt[1] ) );
    }

    // 50. The animated pictures: every one moves (the field at 6 s is not the field at 3 s), stays
    //     finite, keeps the level within 2 dB of no field, and the same seed plays the same.
    if ( wanted( 50, "The animated pictures" ) )
    {
        std::string report;
        bool        good = true;
        double      level0 = 0.0;
        for ( int mode : { 0, 3, 4, 5, 6, 7, 8, 9, 10 } )
        {
            auto play = [&]( std::vector<float> &f3, std::vector<float> &f6 )
            {
                Engine e;
                quietEffects( e );
                e.setParam( ParamIdE::ATTACK, 0.5f );
                e.setParam( ParamIdE::TAME, 0.0f );   // 25.11.2026: the level as the field leaves it
                e.setParam( ParamIdE::KEY_DARK, 0.0f );
                e.setParam( ParamIdE::LIFE_MODE, static_cast<float>( mode ) );
                e.setParam( ParamIdE::LIFE_DEPTH, 0.7f );
                e.setParam( ParamIdE::LIFE_RATE, 0.5f );
                e.setParam( ParamIdE::LIFE_TURN, 1.0f );
                if ( !openOffline( e, false, 163 ) ) return std::vector<float>();
                for ( int note : { 50, 57, 62, 66 } ) e.noteOn( note, 0.8f, 0 );
                std::vector<float> lr = render( e, 3.0 );
                e.lifeSnapshot( f3 );
                const std::vector<float> rest = render( e, 3.0 );
                e.lifeSnapshot( f6 );
                lr.insert( lr.end(), rest.begin(), rest.end() );
                return lr;
            };
            std::vector<float>       a3, a6, b3, b6;
            const std::vector<float> a = play( a3, a6 ), b = play( b3, b6 );
            if ( a.empty() ) return 1;
            const double level = rmsDb( a, 3 * Second, 6 * Second );
            if ( mode == 0 )
            {
                level0 = level;
                continue;
            }
            double moved = 0.0;
            bool   finite = true;
            for ( size_t i = 0; i < a3.size() && i < a6.size(); ++i )
            {
                moved += std::fabs( a6[i] - a3[i] );
                finite = finite && std::isfinite( a6[i] );
            }
            moved /= std::max<size_t>( 1, a3.size() );
            const bool ok = a3.size() == static_cast<size_t>( LifeW * LifeH ) && finite && moved > 0.005 &&
                            std::fabs( level - level0 ) < 2.0 && a == b;
            good = good && ok;
            report += fmt( "%s %.3f %.1f%s%s; ", LifeModeNames[mode], moved, level, a == b ? "" : " NOT identical",
                           ok ? "" : " (FAILED)" );
        }
        check( good, "life: the animated pictures move, keep the level, repeat",
               fmt( "free %.1f dBFS; moved a cell, dBFS: ", level0 ) + report );
    }

    // 51. The preset map: on a preset's own point, at the default radius, the blend is that preset;
    //     half way to a neighbour a number lies between the two; the engine follows the map's target
    //     over Map Glide; the routes that come with it read, write back and walk to their points.
    if ( wanted( 51, "The preset map" ) )
    {
        MapBlender blender;
        float      x = 0.0f, y = 0.0f;
        presetMapPosition( 100, x, y );
        MorphState    at;
        MapNeighbours nb;
        blender.blend( x, y, paramDesc( ParamIdE::MAP_RADIUS ).m_def, at, &nb );
        float values[NumParams];
        presetValues( 100, values, nullptr );
        double worst = 0.0;   // what carries the sound (an amount whose choice is off may differ: it is not heard)
        for ( ParamIdE id :
              { ParamIdE::TILT, ParamIdE::BRIGHTNESS, ParamIdE::CLOUD_WIDTH, ParamIdE::SHIMMER, ParamIdE::ATTACK,
                ParamIdE::RELEASE, ParamIdE::MASTER_GAIN, ParamIdE::DEPTH, ParamIdE::FAR_LEVEL, ParamIdE::DRIFT } )
        {
            const ParamDesc &d = paramDesc( id );
            worst =
                std::max( worst, static_cast<double>( std::fabs( toNorm( d, at.m_values[static_cast<size_t>( id )] ) -
                                                                 toNorm( d, values[static_cast<size_t>( id )] ) ) ) );
        }
        const bool onPoint = nb.m_index[0] == 100 && nb.m_weight[0] > 0.95f && worst < 0.03;
        // Half way to the nearest other preset, a wide blend: the tilt between the two (or equal).
        const int other = nb.m_index[1];
        float     ox = 0.0f, oy = 0.0f;
        presetMapPosition( other, ox, oy );
        MorphState mid;
        blender.blend( 0.5f * ( x + ox ), 0.5f * ( y + oy ), 1.0f, mid );
        float vo[NumParams];
        presetValues( other, vo, nullptr );
        const float ta = values[static_cast<size_t>( ParamIdE::TILT )], tb = vo[static_cast<size_t>( ParamIdE::TILT )],
                    tm = mid.m_values[static_cast<size_t>( ParamIdE::TILT )];
        const bool  between = tm >= std::min( ta, tb ) - 1.0e-3f && tm <= std::max( ta, tb ) + 1.0e-3f;
        // The engine follows the target.
        Engine e;
        quietEffects( e );
        e.setParam( ParamIdE::MAP_GLIDE, 0.3f );
        if ( !openOffline( e, false, 165 ) ) return 1;
        e.noteOn( 55, 0.8f, 0 );
        render( e, 0.5 );
        e.setMapTarget( mid );
        e.setParam( ParamIdE::MAP_ACTIVE, 1.0f );
        render( e, 3.0 );
        const ParamDesc &tilt = paramDesc( ParamIdE::TILT );
        const bool follows = std::fabs( toNorm( tilt, e.soundValue( ParamIdE::TILT ) ) - toNorm( tilt, tm ) ) < 1.0e-3f;
        // The routes.
        int bad = 0;
        for ( int i = 0; i < numRoutePresets(); ++i )
        {
            Route r, back;
            char  buf[4096];
            if ( !r.parse( routePreset( i ).m_points ) || r.count() < 3 || r.write( buf, sizeof( buf ) ) <= 0 ||
                 !back.parse( buf ) || back.count() != r.count() )
                ++bad;
        }
        Route r;
        r.parse( "0.2,0.2|1|1|0.5;0.8,0.6|2|1|1.5" );
        r.start( 0.5f, 0.5f, 0.4f, true );
        float cx = 0.0f, cy = 0.0f, cr = 0.0f;
        bool  reachedA = false, reachedB = false, looped = false;
        for ( int k = 0; k < 160; ++k )
        {   // 8 s at 0.05 s: A after 1 s, B after 4 s, A again after 6 s
            r.update( 0.05f, cx, cy, cr );
            if ( std::fabs( cx - 0.2f ) < 1.0e-4f && std::fabs( cy - 0.2f ) < 1.0e-4f )
            {
                reachedA = true;
                if ( reachedB ) looped = true;
            }
            if ( std::fabs( cx - 0.8f ) < 1.0e-4f && std::fabs( cy - 0.6f ) < 1.0e-4f &&
                 std::fabs( cr - 1.5f ) < 1.0e-5f )
                reachedB = true;
        }
        check(
            onPoint && between && follows && bad == 0 && reachedA && reachedB && looped && r.running(),
            "map: blends, follows, and routes walk",
            fmt(
                "on its point: preset %d weight %.3f, off by %.1e; half way the tilt %.2f between %.2f and %.2f; followed: %s; "
                "%d routes, %d unreadable; walked A %s, B %s, round again %s",
                nb.m_index[0], nb.m_weight[0], worst, tm, ta, tb, follows ? "yes" : "NO", numRoutePresets(), bad,
                reachedA ? "yes" : "NO", reachedB ? "yes" : "NO", looped ? "yes" : "NO" ) );
    }

    // 52. A glide with modulation has no steps. Two sounds use the same LFO differently (a slow sine
    //     on the brightness, quick steps on the width) and modulate the motion's depth while the
    //     motion changes: every modulated number moves per block no more than the modulation
    //     itself does, the motion changes where its depth -- modulation included -- is nothing,
    //     the map's cursor jumping far does not make the partials or the motion jump, and a
    //     picture's landscape changes where the picture is at nothing.
    if ( wanted( 52, "A glide with modulation has no steps" ) )
    {
        Engine e;
        quietEffects( e );
        e.setParam( ParamIdE::ATTACK, 0.2f );
        e.setParam( ParamIdE::MOTION, 4.0f );   // Breathe
        e.setParam( ParamIdE::MOTION_DEPTH, 0.5f );
        e.setParam( ParamIdE::LFO1_SHAPE, 0.0f );   // sine
        e.setParam( ParamIdE::LFO1_RATE, 0.3f );
        e.setParam( ParamIdE::LFO2_SHAPE, 1.0f );   // triangle
        e.setParam( ParamIdE::LFO2_RATE, 0.2f );
        e.setParam( ParamIdE::MACRO1, 1.0f );   // a constant push on the depth: at the change it must be faded too
        e.setModText( "lfo1>brightness:0.4;macro1>motion_depth:0.3" );
        if ( !openOffline( e, false, 167 ) ) return 1;
        e.noteOn( 50, 0.8f, 0 );
        e.noteOn( 57, 0.8f, 0 );
        std::vector<float> L( 128 ), R( 128 );
        // The played value of a number: modulated, or as it stands.
        auto played = [&]( ParamIdE id )
        {
            const float n = e.playedNorm( id );
            return std::isnan( n ) ? toNorm( paramDesc( id ), e.soundValue( id ) ) : n;
        };
        // Each number's largest move per block: before (A's slow sine on the brightness), gliding,
        // after (B's quick steps on the width).
        const ParamIdE watched[] = { ParamIdE::BRIGHTNESS, ParamIdE::CLOUD_WIDTH };
        float          last[2] = {};
        double         before[2] = {}, gliding[2] = {}, after[2] = {}, ignore[2] = {};
        auto           step = [&]( double *worst )
        {
            e.process( L.data(), R.data(), 128 );
            for ( int k = 0; k < 2; ++k )
            {
                const float v = played( watched[k] );
                worst[k] = std::max( worst[k], static_cast<double>( std::fabs( v - last[k] ) ) );
                last[k] = v;
            }
        };
        for ( int k = 0; k < 1500; ++k ) step( k < 10 ? ignore : before );   // 4 s
        e.beginMorph( 4.0 );
        e.setParam( ParamIdE::MOTION, 6.0f );   // Aurora
        e.setParam( ParamIdE::MOTION_DEPTH, 0.6f );
        e.setParam( ParamIdE::LFO1_SHAPE, 6.0f );   // steps
        e.setParam( ParamIdE::LFO1_RATE, 2.0f );
        e.setModText( "lfo1>cloud_width:0.4;macro1>motion_depth:0.3" );
        double depthAtSwitch = 0.0;
        int    prevMotion = 4;
        for ( int k = 0; k < 1700; ++k )
        {   // the glide and a little
            step( gliding );
            const int motion = static_cast<int>( std::lround( e.soundValue( ParamIdE::MOTION ) ) );
            if ( motion != prevMotion )
                depthAtSwitch = std::max( depthAtSwitch, static_cast<double>( played( ParamIdE::MOTION_DEPTH ) ) );
            prevMotion = motion;
        }
        for ( int k = 0; k < 1500; ++k ) step( after );
        // The map: on, then its target far away -- the other end of the bank.
        float       va[NumParams], vb[NumParams];
        std::string ma, mb;
        presetValues( 0, va, &ma );
        presetValues( numPresets() - 1, vb, &mb );
        ModRow     ra[ModRows], rb[ModRows];
        MorphState here, yonder;
        here.set( va, ra, modRowsFromText( ma, ra, ModRows ) );
        yonder.set( vb, rb, modRowsFromText( mb, rb, ModRows ) );
        here.m_values[static_cast<size_t>( ParamIdE::PARTIALS )] = 2000.0f;   // far apart in what can only step
        yonder.m_values[static_cast<size_t>( ParamIdE::PARTIALS )] = 20000.0f;
        e.setParam( ParamIdE::MAP_GLIDE, 2.0f );
        e.setMapTarget( here );
        e.setParam( ParamIdE::MAP_ACTIVE, 1.0f );
        for ( int k = 0; k < 2000; ++k ) e.process( L.data(), R.data(), 128 );   // the map takes over, gliding
        e.setMapTarget( yonder );
        double         partialsJump = 0.0, amountAtSwitch = 0.0;
        float          prevPartials = e.soundValue( ParamIdE::PARTIALS );
        int            prevKind[3] = { static_cast<int>( std::lround( e.soundValue( ParamIdE::MOTION ) ) ),
                                       static_cast<int>( std::lround( e.soundValue( ParamIdE::LIFE_MODE ) ) ),
                                       static_cast<int>( std::lround( e.soundValue( ParamIdE::FIELD_MODE ) ) ) };
        const ParamIdE amounts[3] = { ParamIdE::MOTION_DEPTH, ParamIdE::LIFE_DEPTH, ParamIdE::FIELD_STRENGTH };
        const ParamIdE kinds[3] = { ParamIdE::MOTION, ParamIdE::LIFE_MODE, ParamIdE::FIELD_MODE };
        const float    partialsSpan = paramDesc( ParamIdE::PARTIALS ).m_max - paramDesc( ParamIdE::PARTIALS ).m_min;
        for ( int k = 0; k < 4000; ++k )
        {
            const float amountBefore[3] = { played( amounts[0] ), played( amounts[1] ), played( amounts[2] ) };
            e.process( L.data(), R.data(), 128 );
            const float p = e.soundValue( ParamIdE::PARTIALS );
            partialsJump =
                std::max( partialsJump, static_cast<double>( std::fabs( p - prevPartials ) / partialsSpan ) );
            prevPartials = p;
            for ( int j = 0; j < 3; ++j )
            {
                const int kind = static_cast<int>( std::lround( e.soundValue( kinds[j] ) ) );
                if ( kind != prevKind[j] && prevKind[j] != 0 )
                    amountAtSwitch = std::max( amountAtSwitch, static_cast<double>( amountBefore[j] ) );
                prevKind[j] = kind;
            }
        }
        // A picture over one landscape glides into the same picture over another: where the
        // landscape changes, the picture -- pushed by the matrix too -- is at nothing.
        double lifeAtSwitch = 1.0;
        {
            Engine f;
            quietEffects( f );
            f.setParam( ParamIdE::LIFE_MODE, 3.0f );   // Kaleidoscope
            f.setParam( ParamIdE::LIFE_DEPTH, 0.8f );
            f.setParam( ParamIdE::LANDSCAPE, 0.0f );
            f.setParam( ParamIdE::MACRO1, 1.0f );
            f.setModText( "macro1>life_depth:0.2" );
            if ( !openOffline( f, false, 169 ) ) return 1;
            f.noteOn( 55, 0.8f, 0 );
            for ( int k = 0; k < 400; ++k ) f.process( L.data(), R.data(), 128 );
            f.beginMorph( 2.0 );
            f.setParam( ParamIdE::LANDSCAPE, 2.0f );
            int land = 0;
            for ( int k = 0; k < 1000; ++k )
            {
                f.process( L.data(), R.data(), 128 );
                const int now = static_cast<int>( std::lround( f.soundValue( ParamIdE::LANDSCAPE ) ) );
                if ( now != land )
                {
                    const float n = f.playedNorm( ParamIdE::LIFE_DEPTH );
                    lifeAtSwitch = std::isnan( n ) ? f.soundValue( ParamIdE::LIFE_DEPTH ) : n;
                }
                land = now;
            }
        }
        // The brightness is moved only by A's sine, the width only by B's steps: gliding, neither may
        // move faster than its own modulator does.
        const bool smooth = gliding[0] < 1.5 * before[0] + 1.0e-3 && gliding[1] < 1.5 * after[1] + 1.0e-3;
        check(
            smooth && depthAtSwitch < 0.02 && partialsJump < 0.02 && amountAtSwitch < 0.02 && lifeAtSwitch < 0.02,
            "morph: modulation glides without steps",
            fmt(
                "largest move per block: brightness %.4f gliding (%.4f by A's LFO), width %.4f gliding (%.4f by B's); motion depth %.3f where "
                "the motion changed; the map's far jump: partials %.3f of their range in a block, an amount %.3f where its kind changed; "
                "a picture's depth %.3f where its landscape changed",
                gliding[0], before[0], gliding[1], after[1], depthAtSwitch, partialsJump, amountAtSwitch,
                lifeAtSwitch ) );
    }

    // 53. Chimeras and swarms (Phase 16a). One high note, so that its first harmonic's cloud has a
    //     thousand members, every eighth of them watched through the picture's snapshot. Uncoupled
    //     each pulses on its own; as a chimera an ordered part lies beside a disordered one: some
    //     neighbours' loudness moves alike, others' does not. As a swarm their pitch moves on their
    //     circles by no more than the reach: when like phases gather they all stand as far from the
    //     middle (one place, or two opposite -- the ring model counts them alike, and they pulse
    //     against each other), when they part they scatter round the circle.
    if ( wanted( 53, "Chimeras and swarms (Phase 16a)" ) )
    {
        struct Watch
        {
            std::vector<std::vector<float>> m_amp;   // per watched member its loudness over time
            std::vector<float>              m_hz;    // its last frequency
        };
        auto watch = [&]( int mode, float coupling, float spread, float swarm, float reach, Watch &w )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.05f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::DRIFT, 0.0f );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::SYNC_DEPTH, 1.0f );
            e.setParam( ParamIdE::SYNC_RATE, 0.5f );
            e.setParam( ParamIdE::SYNC_SPREAD, spread );
            e.setParam( ParamIdE::SYNC_COUPLING, coupling );
            e.setParam( ParamIdE::SYNC_MODE, static_cast<float>( mode ) );
            e.setParam( ParamIdE::SYNC_SWARM, swarm );
            e.setParam( ParamIdE::SYNC_REACH, reach );
            e.setParam( ParamIdE::SYNC_LAG, 0.47f );
            if ( !openOffline( e, false, 171 ) ) return false;
            e.noteOn( 84, 0.8f, 0 );
            std::vector<float> L( 128 ), R( 128 ), dots;
            int                per = 0, members = 0;
            for ( int k = 0; k < 375 * 24; ++k )
            {   // 24 s
                e.process( L.data(), R.data(), 128 );
                if ( k < 375 * 4 || !e.partialSnapshot( dots, per ) )
                    continue;   // after four seconds, as the snapshots come
                // The voice that sounds; its first cloud: the watched members up to where the frequency jumps an octave.
                for ( int v = 0; per > 0 && v * per * 2 < static_cast<int>( dots.size() ); ++v )
                {
                    const float *d = dots.data() + static_cast<size_t>( v ) * per * 2;
                    if ( d[0] <= 0.0f ) continue;
                    if ( members == 0 )
                    {
                        while ( members + 1 < per && d[2 * ( members + 1 )] < 1.5f * d[0] ) ++members;
                        ++members;
                        w.m_amp.assign( static_cast<size_t>( members ), {} );
                    }
                    w.m_hz.assign( static_cast<size_t>( members ), 0.0f );
                    for ( int j = 0; j < members; ++j )
                    {
                        w.m_amp[static_cast<size_t>( j )].push_back( d[2 * j + 1] );
                        w.m_hz[static_cast<size_t>( j )] = d[2 * j];
                    }
                    break;
                }
            }
            return members > 8;
        };
        // The share of neighbouring watched members whose loudness correlates over 0.8 (and under 0.5).
        auto together = []( const Watch &w, double *apart = nullptr )
        {
            int pairs = 0, alike = 0, unlike = 0;
            for ( size_t j = 0; j + 1 < w.m_amp.size(); ++j )
            {
                const std::vector<float> &a = w.m_amp[j];
                const std::vector<float> &b = w.m_amp[j + 1];
                const size_t              n = std::min( a.size(), b.size() );
                double                    ma = 0.0, mb = 0.0;
                for ( size_t i = 0; i < n; ++i )
                {
                    ma += a[i];
                    mb += b[i];
                }
                ma /= std::max<double>( 1.0, static_cast<double>( n ) );
                mb /= std::max<double>( 1.0, static_cast<double>( n ) );
                double ab = 0.0, aa = 0.0, bb = 0.0;
                for ( size_t i = 0; i < n; ++i )
                {
                    ab += ( a[i] - ma ) * ( b[i] - mb );
                    aa += ( a[i] - ma ) * ( a[i] - ma );
                    bb += ( b[i] - mb ) * ( b[i] - mb );
                }
                ++pairs;
                const double r = aa > 0.0 && bb > 0.0 ? ab / std::sqrt( aa * bb ) : 0.0;
                if ( r > 0.8 ) ++alike;
                if ( r < 0.5 ) ++unlike;
            }
            if ( apart != nullptr ) *apart = pairs > 0 ? static_cast<double>( unlike ) / pairs : -1.0;
            return pairs > 0 ? static_cast<double>( alike ) / pairs : -1.0;
        };
        Watch        chimera, free, base, gather, part;
        const bool   ran = watch( 1, 1.0f, 0.0f, 0.0f, 0.0f, chimera ) && watch( 0, 0.0f, 0.3f, 0.0f, 0.0f, free ) &&
                           watch( 2, 1.0f, 0.1f, 1.0f, 0.0f, base ) && watch( 2, 1.0f, 0.1f, 1.0f, 40.0f, gather ) &&
                           watch( 2, 1.0f, 0.1f, -1.0f, 40.0f, part );
        double       cApart = 0.0;
        const double c = together( chimera, &cApart ), f = together( free );
        // The swarm's pitch against the same cloud without it: cents per watched member.
        auto offsets = [&]( const Watch &w, double &spread, double &widest )
        {
            std::vector<double> d;
            for ( size_t j = 0; j < w.m_hz.size() && j < base.m_hz.size(); ++j )
                if ( w.m_hz[j] > 0.0f && base.m_hz[j] > 0.0f )
                    d.push_back( 1200.0 * std::log2( static_cast<double>( w.m_hz[j] ) / base.m_hz[j] ) );
            double m = 0.0;
            for ( double x : d ) m += x;
            m /= std::max<double>( 1.0, static_cast<double>( d.size() ) );
            // How far from the middle each stands: the spread of |offset| (the ring counts opposite places alike).
            double ma = 0.0;
            for ( double x : d ) ma += std::fabs( x );
            ma /= std::max<double>( 1.0, static_cast<double>( d.size() ) );
            spread = 0.0;
            widest = 0.0;
            for ( double x : d )
            {
                spread += ( std::fabs( x ) - ma ) * ( std::fabs( x ) - ma );
                widest = std::max( widest, std::fabs( x ) );
            }
            spread = std::sqrt( spread / std::max<double>( 1.0, static_cast<double>( d.size() ) ) );
            (void)m;
        };
        double gSpread = 0.0, gWide = 0.0, pSpread = 0.0, pWide = 0.0;
        offsets( gather, gSpread, gWide );
        offsets( part, pSpread, pWide );
        check(
            ran && f < 0.3 && c > 0.15 && c < 0.9 && cApart > 0.05 && gSpread < 0.15 * 40.0 && pSpread > 0.2 * 40.0 &&
                gWide < 41.0 && pWide < 41.0,
            "sync: chimeras and swarms",
            fmt(
                "neighbours pulsing alike: %.2f as a chimera (%.2f not at all), %.2f free; a swarm of reach 40 ct: distance from the middle "
                "scattered by %.1f ct (widest %.1f) when like phases gather, %.1f ct (widest %.1f) when they part",
                c, cApart, f, gSpread, gWide, pSpread, pWide ) );
    }

    // 54. The Fluid and the Islands (Phase 16b). The Fluid: the ink comes where the notes blow it
    //     (their columns hold more of it than the rest after a few seconds), the flow carries it on,
    //     the level holds, and two runs are the same bit for bit. The Islands: the field gathers --
    //     fewer borders along its rows after forty seconds than after five -- and the level holds.
    if ( wanted( 54, "The Fluid and the Islands (Phase 16b)" ) )
    {
        auto run = [&]( int mode, float character, double seconds, std::vector<float> &early, std::vector<float> &late,
                        std::vector<float> &out )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.2f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::LIFE_MODE, static_cast<float>( mode ) );
            e.setParam( ParamIdE::LIFE_DEPTH, 0.8f );
            e.setParam( ParamIdE::LIFE_RATE, 1.0f );
            e.setParam( ParamIdE::LIFE_CHARACTER, character );
            if ( !openOffline( e, false, 173 ) ) return false;
            for ( int note : { 45, 57, 64 } ) e.noteOn( note, 0.8f, 0 );
            std::vector<float> L( 128 ), R( 128 ), dots;
            int                per = 0;
            out.clear();
            const int blocks = static_cast<int>( seconds * 375.0 );
            for ( int k = 0; k < blocks; ++k )
            {
                e.process( L.data(), R.data(), 128 );
                for ( int i = 0; i < 128; ++i )
                {
                    out.push_back( L[static_cast<size_t>( i )] );
                    out.push_back( R[static_cast<size_t>( i )] );
                }
                if ( e.partialSnapshot( dots, per ) )
                {   // the field comes with the snapshot
                    if ( k < static_cast<int>( 5.0 * 375.0 ) ) e.lifeSnapshot( early );
                    e.lifeSnapshot( late );
                }
            }
            return early.size() == static_cast<size_t>( LifeW * LifeH ) && late.size() == early.size();
        };
        // The Fluid.
        std::vector<float> early, late, out1, out2, e2, l2;
        const bool         fluidRan = run( 11, 0.6f, 20.0, early, late, out1 ) && run( 11, 0.6f, 20.0, e2, l2, out2 );
        const bool         same = out1 == out2;
        // The ink atNotes the notes' columns (a fundamental and its octave each, +-3 cells) against the rest, at five seconds.
        double            atNotes = 0.0, rest = 0.0;
        int               atNotesCells = 0, restCells = 0;
        std::vector<bool> column( static_cast<size_t>( LifeW ), false );
        for ( int note : { 45, 57, 64 } )
        {
            const double hz = ConcertA * std::pow( 2.0, ( note - 69 ) / 12.0 );
            for ( double f : { hz, 2.0 * hz } )
            {
                const int x = static_cast<int>( std::log2( f / 20.0 ) / std::log2( 1000.0 ) * LifeW );
                for ( int d = -3; d <= 3; ++d ) column[static_cast<size_t>( ( x + d ) & ( LifeW - 1 ) )] = true;
            }
        }
        for ( int i = 0; fluidRan && i < LifeW * LifeH; ++i )
        {
            if ( column[static_cast<size_t>( i & ( LifeW - 1 ) )] )
            {
                atNotes += early[static_cast<size_t>( i )];
                ++atNotesCells;
            }
            else
            {
                rest += early[static_cast<size_t>( i )];
                ++restCells;
            }
        }
        atNotes /= std::max( 1, atNotesCells );
        rest /= std::max( 1, restCells );
        double moved = 0.0;
        for ( size_t i = 0; fluidRan && i < early.size(); ++i ) moved += std::fabs( late[i] - early[i] );
        moved /= std::max<size_t>( 1, early.size() );
        const size_t frames = out1.size() / 2;
        const double fluidDb = rmsDb( out1, frames / 2, frames );
        // The Islands: borders along the rows (where the field crosses its middle).
        auto borders = []( const std::vector<float> &f )
        {
            int n = 0;
            for ( int y = 0; y < LifeH; ++y )
                for ( int x = 0; x < LifeW; ++x )
                    n += ( f[static_cast<size_t>( y * LifeW + x )] > 0.5f ) !=
                         ( f[static_cast<size_t>( y * LifeW + ( ( x + 1 ) & ( LifeW - 1 ) ) )] > 0.5f );
            return n;
        };
        std::vector<float> ie, il, iout;
        const bool         islesRan = run( 12, 0.8f, 40.0, ie, il, iout );
        const int          bEarly = islesRan ? borders( ie ) : 0, bLate = islesRan ? borders( il ) : 0;
        const size_t       iframes = iout.size() / 2;
        const double       islesDb = rmsDb( iout, iframes / 2, iframes );
        // Without a living field, for the level.
        std::vector<float> oe, ol, plain;
        run( 0, 0.5f, 10.0, oe, ol, plain );
        const double plainDb = rmsDb( plain, plain.size() / 4, plain.size() / 2 );
        // The level within 4 dB: the field's make-up is measured over the whole field, and the Fluid's ink lies
        // where the loud low harmonics read it (about 3 dB over); a preset is levelled by measurement anyway.
        check(
            fluidRan && same && atNotes > 2.0 * rest && moved > 0.01 && islesRan && bLate < bEarly && bLate > 0 &&
                std::fabs( fluidDb - plainDb ) < 4.0 && std::fabs( islesDb - plainDb ) < 4.0,
            "life: the Fluid and the Islands",
            fmt(
                "Fluid: ink %.3f at the notes, %.3f elsewhere after 5 s, %.3f moved by 20 s, twice %s, %.1f dBFS; Islands: %d borders "
                "after 5 s, %d after 40 s, %.1f dBFS; without a field %.1f dBFS",
                atNotes, rest, moved, same ? "the same" : "DIFFERENT", fluidDb, bEarly, bLate, islesDb, plainDb ) );
    }

    // 55. Turbulence (Phase 16c): a loud chord's energy climbs its harmonics -- its partials' centroid
    //     (power-weighted, from the picture's snapshot) rises -- without the chord growing louder; a soft
    //     chord's climbs far less; turned off, the spectrum settles back.
    if ( wanted( 55, "Turbulence (Phase 16c)" ) )
    {
        // The centroid in octaves above 20 Hz, averaged over the snapshots of a stretch, and the level.
        struct Heard
        {
            double m_centroid = 0.0, m_db = 0.0, m_back = 0.0;
        };
        auto listen = [&]( float turbulence, float velocity, bool thenOff, Heard &h )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.3f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::TILT, 1.2f );
            e.setParam( ParamIdE::TURBULENCE, turbulence );
            e.setParam( ParamIdE::TURBULENCE_TIME, 4.0f );
            if ( !openOffline( e, false, 175 ) ) return false;
            for ( int note : { 48, 55, 60, 64 } ) e.noteOn( note, velocity, 0 );
            std::vector<float> L( 128 ), R( 128 ), dots, lr;
            int                per = 0;
            double             sum = 0.0, back = 0.0;
            int                count = 0, backCount = 0;
            for ( int k = 0; k < 375 * 30; ++k )
            {   // 30 s; off at 10 s when asked
                if ( thenOff && k == 375 * 10 ) e.setParam( ParamIdE::TURBULENCE, 0.0f );
                e.process( L.data(), R.data(), 128 );
                if ( k >= 375 * 8 && k < 375 * 10 )
                    for ( int i = 0; i < 128; ++i )
                    {
                        lr.push_back( L[static_cast<size_t>( i )] );
                        lr.push_back( R[static_cast<size_t>( i )] );
                    }
                if ( !e.partialSnapshot( dots, per ) ) continue;
                double w = 0.0, m = 0.0;
                for ( size_t i = 0; i + 1 < dots.size(); i += 2 )
                    if ( dots[i] > 20.0f && dots[i + 1] > 0.0f )
                    {
                        const double p = static_cast<double>( dots[i + 1] ) * dots[i + 1];
                        w += p;
                        m += p * std::log2( dots[i] / 20.0 );
                    }
                if ( w <= 0.0 ) continue;
                if ( k >= 375 * 8 && k < 375 * 10 )
                {
                    sum += m / w;
                    ++count;
                }
                if ( k >= 375 * 28 )
                {
                    back += m / w;
                    ++backCount;
                }
            }
            h.m_centroid = count > 0 ? sum / count : 0.0;
            h.m_back = backCount > 0 ? back / backCount : 0.0;
            h.m_db = rmsDb( lr, 0, lr.size() / 2 );
            return count > 0;
        };
        Heard        plain, loud, soft, softPlain, settled;
        const bool   ran = listen( 0.0f, 0.9f, false, plain ) && listen( 1.0f, 0.9f, false, loud ) &&
                           listen( 1.0f, 0.15f, false, soft ) && listen( 0.0f, 0.15f, false, softPlain ) &&
                           listen( 1.0f, 0.9f, true, settled );
        const double rise = loud.m_centroid - plain.m_centroid, softRise = soft.m_centroid - softPlain.m_centroid;
        check(
            ran && rise > 0.3 && std::fabs( loud.m_db - plain.m_db ) < 1.5 && softRise < 0.6 * rise &&
                std::fabs( settled.m_back - plain.m_centroid ) < 0.1,
            "turbulence: a loud chord's energy climbs, a soft one's hardly",
            fmt(
                "centroid %.2f octaves higher loud (%.1f against %.1f dBFS), %.2f soft; turned off, %.2f octaves from the plain chord after 20 s",
                rise, loud.m_db, plain.m_db, softRise, settled.m_back - plain.m_centroid ) );
    }

    // 56. The filter morphs by transport (Phase 16d): a glide from a low pass at 300 Hz into a high
    //     pass at 3 kHz. Half way the filter is neither faded out nor both at half: its mass has
    //     travelled into the middle -- the partials between 600 Hz and 1.5 kHz pass more than four
    //     times as strongly as those under 100 Hz and over 8 kHz (a fade would leave them alike).
    //     The filter's gain at a partial: its amplitude against the same voice without a filter.
    if ( wanted( 56, "The filter morphs by transport (Phase 16d)" ) )
    {
        // Every watched partial's (Hz, amplitude) at the start, half way and at the end of the glide.
        auto take = [&]( bool filtered, std::vector<float> &start, std::vector<float> &middle, std::vector<float> &end )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.05f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::DRIFT, 0.0f );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::KEY_TRACK, 0.0f );
            e.setParam( ParamIdE::FILTER_ENV, 0.0f );
            e.setParam( ParamIdE::FILTER_DRIFT, 0.0f );
            e.setParam( ParamIdE::FILTER_MODEL, filtered ? 3.0f : 0.0f );   // LP 24
            e.setParam( ParamIdE::CUTOFF, 300.0f );
            e.setParam( ParamIdE::RESONANCE, 0.2f );
            if ( !openOffline( e, false, 177 ) ) return false;
            e.noteOn( 31, 0.8f, 0 );
            std::vector<float> L( 128 ), R( 128 ), dots;
            int                per = 0;
            for ( int k = 0; k < 375 * 2; ++k )
            {
                e.process( L.data(), R.data(), 128 );
                if ( e.partialSnapshot( dots, per ) ) start = dots;
            }
            e.beginMorph( 6.0 );
            e.setParam( ParamIdE::FILTER_MODEL, filtered ? 4.0f : 0.0f );   // HP 12
            e.setParam( ParamIdE::CUTOFF, 3000.0f );
            bool half = false;
            for ( int k = 0; k < 375 * 8; ++k )
            {
                e.process( L.data(), R.data(), 128 );
                if ( !e.partialSnapshot( dots, per ) ) continue;
                if ( !half && e.morphProgress() >= 0.5f )
                {
                    middle = dots;
                    half = true;
                }
                end = dots;
            }
            return half && !start.empty();
        };
        std::vector<float> s0, m0, e0, s1, m1, e1;
        const bool         ran = take( false, s0, m0, e0 ) && take( true, s1, m1, e1 );
        // The filter's gain in a band, the power mean of the partials in it.
        auto band = []( const std::vector<float> &plain, const std::vector<float> &filtered, double lo, double hi )
        {
            double sum = 0.0;
            int    n = 0;
            for ( size_t i = 0; i + 1 < plain.size() && i + 1 < filtered.size(); i += 2 )
                if ( plain[i] >= lo && plain[i] < hi && plain[i + 1] > 1.0e-9f )
                {
                    const double g = filtered[i + 1] / plain[i + 1];
                    sum += g * g;
                    ++n;
                }
            return n > 0 ? std::sqrt( sum / n ) : 0.0;
        };
        double                    lo[3] = {}, mid[3] = {}, hi[3] = {};
        const std::vector<float> *plain[3] = { &s0, &m0, &e0 };
        const std::vector<float> *filt[3] = { &s1, &m1, &e1 };
        for ( int k = 0; ran && k < 3; ++k )
        {
            lo[k] = band( *plain[k], *filt[k], 40.0, 100.0 );
            mid[k] = band( *plain[k], *filt[k], 600.0, 1500.0 );
            hi[k] = band( *plain[k], *filt[k], 8000.0, 16000.0 );
        }
        auto db = []( double g ) { return 20.0 * std::log10( std::max( g, 1.0e-9 ) ); };
        check(
            ran && lo[0] > 4.0 * hi[0] && mid[1] > 4.0 * lo[1] && mid[1] > 4.0 * hi[1] && hi[2] > 4.0 * lo[2],
            "filter: a morph moves the pass band through the middle",
            fmt(
                "low / middle / high, dB: start %.1f / %.1f / %.1f, half way %.1f / %.1f / %.1f, end %.1f / %.1f / %.1f",
                db( lo[0] ), db( mid[0] ), db( hi[0] ), db( lo[1] ), db( mid[1] ), db( hi[1] ), db( lo[2] ),
                db( mid[2] ), db( hi[2] ) ) );
    }

    // 57. MPE (Phase 16e): two notes on two member channels. A bend on one channel moves its note
    //     alone; a note let go keeps its bend when its channel is bent again for the next; the
    //     master's bend moves every played note. Pressure on Level lifts a note by up to 2^depth
    //     (3 dB at 0.5), slide on Brightness makes it brighter.
    if ( wanted( 57, "MPE (Phase 16e)" ) )
    {
        auto pitches = []( const Engine &e )
        {
            std::vector<double> hz;
            for ( int i = 0; i < 16; ++i )
                if ( e.voiceView( i ).m_hz > 0.0f && e.voiceView( i ).m_source == 0 )
                    hz.push_back( e.voiceView( i ).m_hz );
            std::sort( hz.begin(), hz.end() );
            return hz;
        };
        Engine e;
        quietEffects( e );
        e.setParam( ParamIdE::MOTION, 0.0f );
        e.setParam( ParamIdE::RELEASE, 2.0f );
        bool good = openOffline( e, false, 179 );
        e.noteOn( 60, 0.8f, 0, 1 );
        e.noteOn( 67, 0.8f, 0, 2 );
        render( e, 0.5 );
        const std::vector<double> before = pitches( e );
        e.setChannelBend( 1, 2.0f );
        render( e, 0.2 );
        const std::vector<double> bent = pitches( e );
        e.noteOff( 67, 0, 2 );
        render( e, 0.05 );
        e.setChannelBend( 2, 5.0f );   // the channel's next note would be bent; the released one stays
        render( e, 0.2 );
        const std::vector<double> released = pitches( e );
        e.setChannelBend( -1, -1.0f );   // the master
        render( e, 0.2 );
        const std::vector<double> master = pitches( e );
        auto                      cents = []( double a, double b ) { return 1200.0 * std::log2( a / b ); };
        const bool sizes = before.size() == 2 && bent.size() == 2 && released.size() == 2 && master.size() == 2;
        const bool pitch = sizes && std::fabs( cents( bent[0], before[0] ) - 200.0 ) < 2.0 &&
                           std::fabs( cents( bent[1], before[1] ) ) < 2.0 &&
                           std::fabs( cents( released[1], before[1] ) ) < 2.0 &&
                           std::fabs( cents( master[0], before[0] ) - 100.0 ) < 2.0 &&
                           std::fabs( cents( master[1], before[1] ) + 100.0 ) < 2.0;
        // Pressure on Level, slide on Brightness: a note on channel 3 pressed fully against not at all,
        // slid up against at rest.
        auto play = [&]( float press, float slide, double &db, double &centroid )
        {
            Engine x;
            quietEffects( x );
            x.setParam( ParamIdE::MOTION, 0.0f );
            x.setParam( ParamIdE::MPE_PRESS, static_cast<float>( MpeTargetE::LEVEL ) );
            x.setParam( ParamIdE::MPE_PRESS_DEPTH, 0.5f );
            x.setParam( ParamIdE::MPE_SLIDE, static_cast<float>( MpeTargetE::BRIGHTNESS ) );
            x.setParam( ParamIdE::MPE_SLIDE_DEPTH, 1.0f );
            x.setParam( ParamIdE::BRIGHTNESS, 0.4f );
            if ( !openOffline( x, false, 181 ) ) return false;
            x.setChannelPressure( 3, press );
            x.setChannelSlide( 3, slide );
            x.noteOn( 57, 0.8f, 0, 3 );
            render( x, 1.0 );
            const std::vector<float> lr = render( x, 1.0 );
            db = rmsDb( lr, 0, lr.size() / 2 );
            std::vector<float> dots;
            int                per = 0;
            centroid = 0.0;
            double w = 0.0;
            for ( int k = 0; k < 40 && !x.partialSnapshot( dots, per ); ++k ) render( x, 0.01 );
            for ( size_t i = 0; i + 1 < dots.size(); i += 2 )
                if ( dots[i] > 20.0f )
                {
                    const double pw = static_cast<double>( dots[i + 1] ) * dots[i + 1];
                    w += pw;
                    centroid += pw * std::log2( dots[i] / 20.0 );
                }
            centroid = w > 0.0 ? centroid / w : 0.0;
            return true;
        };
        double dbRest = 0.0, dbPress = 0.0, dbSlide = 0.0, cRest = 0.0, cPress = 0.0, cSlide = 0.0;
        good = good && play( 0.0f, 0.5f, dbRest, cRest ) && play( 1.0f, 0.5f, dbPress, cPress ) &&
               play( 0.0f, 1.0f, dbSlide, cSlide );
        check(
            good && pitch && std::fabs( dbPress - dbRest - 3.01 ) < 0.5 && cSlide > cRest + 0.2,
            "MPE: each note its own bend, pressure and slide",
            fmt(
                "bent %.1f ct (the other %.1f); released, its channel bent again: %.1f ct; the master -1: %.1f / %.1f ct; "
                "pressure %+.2f dB; slide: centroid %+.2f octaves",
                sizes ? cents( bent[0], before[0] ) : 0.0, sizes ? cents( bent[1], before[1] ) : 0.0,
                sizes ? cents( released[1], before[1] ) : 0.0, sizes ? cents( master[0], before[0] ) : 0.0,
                sizes ? cents( master[1], before[1] ) : 0.0, dbPress - dbRest, cSlide - cRest ) );
    }

    // 58. The growing hall (Phase 17a): a chord held for a minute with Grow on teaches the hall its
    //     pitches. Growing, the hall's tail after the chord dies more slowly than a new hall's; eroding,
    //     faster. The memory brought out of the engine and put into a new one rings as the trained hall.
    if ( wanted( 58, "The growing hall (Phase 17a)" ) )
    {
        struct Tail
        {
            double m_slope = 0.0, m_level = 0.0;
        };   // dB a second, dBFS
        std::vector<float> learnt;
        double             age = 0.0;
        double readBack = 1.0;   // the largest difference of the memory read back after a restore, of its value
        auto   play = [&]( float grow, double train, const std::vector<float> *memory, bool keep, Tail &t )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::MODAL_LEVEL, 1.0f );
            e.setParam( ParamIdE::MODAL_DECAY, 6.0f );
            e.setParam( ParamIdE::MODAL_BREATH,
                        0.0f );   // its decays the same at every time: only the memory changes them
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::HALL_GROW, grow );
            e.setParam( ParamIdE::HALL_MEMORY, memory != nullptr ? 14400.0f : 60.0f );
            if ( !openOffline( e, false, 177 ) ) return false;
            if ( memory != nullptr ) e.setHallMemory( *memory, 60.0 );
            for ( int note : { 48, 55, 60, 64 } ) e.noteOn( note, 0.8f, 0 );
            render( e, train );
            if ( keep && !e.hallMemory( learnt, age ) ) return false;
            if ( memory != nullptr )
            {
                std::vector<float> back;
                double             backAge = 0.0;
                e.hallMemory( back, backAge );
                readBack = 0.0;
                for ( size_t b = 0; b < back.size() && b < memory->size(); ++b )
                    readBack = std::max( readBack, std::fabs( static_cast<double>( back[b] ) - ( *memory )[b] ) /
                                                       std::max( 0.1, static_cast<double>( ( *memory )[b] ) ) );
            }
            for ( int note : { 48, 55, 60, 64 } ) e.noteOff( note, 0 );
            const std::vector<float> lr = render( e, 2.5 );
            const double             a = rmsDb( lr, 12000, 36000 ),
                                     b = rmsDb( lr, 84000, 108000 );   // 0.25 .. 0.75 s, 1.75 .. 2.25 s after
            t.m_slope = ( a - b ) / 1.5;
            t.m_level = a;
            return true;
        };
        Tail       plain, grown, eroded, restored;
        const bool ran = play( 0.0f, 6.0, nullptr, false, plain ) && play( 1.0f, 60.0, nullptr, true, grown ) &&
                         play( -1.0f, 60.0, nullptr, false, eroded ) && play( 1.0f, 6.0, &learnt, false, restored );
        // The memory: the chord's root (C3, 130.8 Hz) heard far above the average, the most of the bands below it.
        const int root = static_cast<int>( std::log2( 130.81 / 20.0 ) / 9.96578428 * HallBins );
        double    below = 0.0;
        for ( int b = 0; b < root - 40; ++b )
            below = std::max( below, static_cast<double>( learnt.empty() ? 1.0f : learnt[static_cast<size_t>( b )] ) );
        const double atRoot =
            learnt.empty() ? 0.0 : *std::max_element( learnt.begin() + root - 3, learnt.begin() + root + 4 );
        check(
            ran && atRoot > 2.0 && below < 0.5 && std::fabs( age - 60.0 ) < 2.0 &&
                grown.m_slope < 0.7 * plain.m_slope && eroded.m_slope > 1.25 * plain.m_slope &&
                restored.m_slope < 0.7 * plain.m_slope && readBack < 0.02,
            "hall: it grows into what it hears, erodes, and is kept",
            fmt(
                "memory %.1f at the root, %.2f below it, %.0f s learnt; the tail falls %.1f dB/s new, %.1f grown, %.1f eroded; "
                "restored into a new engine %.1f, read back within %.2f %%",
                atRoot, below, age, plain.m_slope, grown.m_slope, eroded.m_slope, restored.m_slope,
                100.0 * readBack ) );
    }

    // 59. The partials' own time (Phase 17b): where the spectrum is dense their drift slows (Time Bend
    //     positive) or quickens (negative), at the same level. The drift as heard: each partial's move
    //     weighted by its amplitude.
    if ( wanted( 59, "The partials' own time (Phase 17b)" ) )
    {
        double      speed[3] = { 0.0, 0.0, 0.0 }, level[3] = { 0.0, 0.0, 0.0 };
        bool        ran = true;
        const float bends[3] = { 0.0f, 1.0f, -1.0f };
        for ( int k = 0; k < 3; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.2f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::DRIFT, 30.0f );
            e.setParam( ParamIdE::DRIFT_RATE, 0.3f );
            e.setParam( ParamIdE::DOPPLER, 0.0f );
            e.setParam( ParamIdE::BREATH, 0.0f );
            e.setParam( ParamIdE::TIME_BEND, bends[k] );
            if ( !openOffline( e, false, 179 ) ) return 1;
            for ( int note : { 48, 55, 60, 64 } ) e.noteOn( note, 0.8f, 0 );
            render( e, 2.0 );
            std::vector<float> L( 256 ), R( 256 ), dots, last, lr;
            int                per = 0;
            double             moved = 0.0, weight = 0.0;
            long               count = 0;
            for ( int b = 0; b < 750; ++b )
            {   // 4 s
                e.process( L.data(), R.data(), 256 );
                for ( int i = 0; i < 256; ++i )
                {
                    lr.push_back( L[static_cast<size_t>( i )] );
                    lr.push_back( R[static_cast<size_t>( i )] );
                }
                if ( !e.partialSnapshot( dots, per ) ) continue;
                if ( last.size() == dots.size() )
                    for ( size_t i = 0; i + 1 < dots.size(); i += 2 )
                        if ( dots[i] > 20.0f && last[i] > 20.0f && dots[i + 1] > 0.0f )
                        {
                            moved += dots[i + 1] *
                                     std::fabs( 1200.0 * std::log2( static_cast<double>( dots[i] ) / last[i] ) );
                            weight += dots[i + 1];
                            ++count;
                        }
                last = dots;
            }
            ran = ran && count > 100;
            speed[k] = weight > 0.0 ? moved / weight : 0.0;
            level[k] = rmsDb( lr, 0, lr.size() / 2 );
        }
        check( ran && speed[1] < 0.75 * speed[0] && speed[2] > 1.3 * speed[0] &&
                   std::fabs( level[1] - level[0] ) < 1.0 && std::fabs( level[2] - level[0] ) < 1.0,
               "time bend: the partials' drift slower where the spectrum is dense, or faster",
               fmt( "%.2f cents a snapshot plain, %.2f bent slow, %.2f bent fast; %.1f / %.1f / %.1f dBFS", speed[0],
                    speed[1], speed[2], level[0], level[1], level[2] ) );
    }

    // 60. The Orbit field (Phase 17c): a partial circles its well -- its pitch swings about the
    //     scale's pitch, back and forth many times, within the radius -- at the level of no field.
    if ( wanted( 60, "The Orbit field (Phase 17c)" ) )
    {
        double sd[2] = { 0.0, 0.0 }, level[2] = { 0.0, 0.0 }, mean[2] = { 0.0, 0.0 }, widest = 0.0;
        int    crossings = 0;
        bool   ran = true;
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ATTACK, 0.2f );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::DRIFT, 0.0f );
            e.setParam( ParamIdE::CLOUD_WIDTH, 0.0f );
            e.setParam( ParamIdE::DOPPLER, 0.0f );
            e.setParam( ParamIdE::BREATH, 0.0f );
            e.setParam( ParamIdE::FIELD_MODE, k == 0 ? 0.0f : static_cast<float>( FieldModeE::ORBIT ) );
            e.setParam( ParamIdE::FIELD_STRENGTH, 0.5f );
            e.setParam( ParamIdE::FIELD_RADIUS,
                        20.0f );   // orbits of about 10 cents: within the well (wider ones hop to the next pitch)
            e.setParam( ParamIdE::FIELD_SPRING, 0.2f );
            e.setParam( ParamIdE::FIELD_RATE, 0.2f );
            if ( !openOffline( e, false, 181 ) ) return 1;
            e.noteOn( 60, 0.8f, 0 );
            render( e, 2.0 );
            std::vector<float>  L( 256 ), R( 256 ), dots, lr;
            std::vector<double> cents;
            int                 per = 0;
            for ( int b = 0; b < 1875; ++b )
            {   // 10 s
                e.process( L.data(), R.data(), 256 );
                for ( int i = 0; i < 256; ++i )
                {
                    lr.push_back( L[static_cast<size_t>( i )] );
                    lr.push_back( R[static_cast<size_t>( i )] );
                }
                if ( e.partialSnapshot( dots, per ) && dots.size() >= 2 && dots[0] > 20.0f )
                    cents.push_back( 1200.0 * std::log2( dots[0] / MiddleC ) );   // the tuning's C sets the mean
            }
            ran = ran && cents.size() > 200;
            double m = 0.0, m2 = 0.0;
            for ( double c : cents )
            {
                m += c;
                m2 += c * c;
            }
            m /= std::max<size_t>( cents.size(), 1 );
            sd[k] = std::sqrt( std::max( 0.0, m2 / std::max<size_t>( cents.size(), 1 ) - m * m ) );
            level[k] = rmsDb( lr, 0, lr.size() / 2 );
            mean[k] = m;
            if ( k == 1 )
                for ( size_t i = 1; i < cents.size(); ++i )
                {
                    if ( ( cents[i] - m ) * ( cents[i - 1] - m ) < 0.0 ) ++crossings;
                    widest = std::max( widest, std::fabs( cents[i] - mean[0] ) );
                }
        }
        check(
            ran && sd[0] < 1.0 && sd[1] > 3.0 && sd[1] < 25.0 && widest < 60.0 &&
                std::fabs( mean[1] - mean[0] ) < 10.0 && crossings >= 10 && std::fabs( level[1] - level[0] ) < 1.5,
            "orbit: the partials circle the scale's pitches",
            fmt(
                "the fundamental swings %.1f cents (%.2f without a field), at most %.0f from its pitch, mean %+.1f, %d crossings in 10 s; %.1f / %.1f dBFS",
                sd[1], sd[0], widest, mean[1] - mean[0], crossings, level[1], level[0] ) );
    }

    // 61. The ripple's bend (Phase 17b): a struck note's wave lingers where it sounds -- with Bend, 0.6 s
    //     later the string still stands far higher at the note's fundamental; without, the wave has run on.
    //     And the waves leaving the slow zone are no louder for it (the whole string holds no more).
    if ( wanted( 61, "The ripple's bend (Phase 17b)" ) )
    {
        double kept[2] = { 0.0, 0.0 }, whole[2] = { 0.0, 0.0 };
        bool   ran = true;
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::RIPPLE_DEPTH, 1.0f );
            e.setParam( ParamIdE::RIPPLE_SPEED, 1.5f );
            e.setParam( ParamIdE::RIPPLE_DECAY, 8.0f );
            e.setParam( ParamIdE::RIPPLE_BEND, static_cast<float>( k ) );
            if ( !openOffline( e, false, 183 ) ) return 1;
            e.noteOn( 50, 0.8f, 0 );
            float           u[RippleCells];
            constexpr float perOctave = static_cast<float>( RippleCells - 1 ) / 9.96578428f;
            const float     c1 = std::log2( 146.83f / 20.0f ) * perOctave;
            auto atRoot = [&](double& energy) {   // the string's height at the fundamental, and its whole energy
                e.rippleString(u);
                double peak = 0.0;
                energy = 0.0;
                for (int i = 0; i < RippleCells; ++i) {
                    if (std::fabs(static_cast<float>(i) - c1) <= 3.0f) peak = std::max(peak, std::fabs(static_cast<double>(u[i])));
                    energy += static_cast<double>(u[i]) * u[i];
                }
                return peak;
            };
            render( e, 0.05 );   // past the latency: the strike is on the string
            double       energy0 = 0.0, energy1 = 0.0;
            const double start = atRoot( energy0 );
            render( e, 0.6 );
            const double later = atRoot( energy1 );
            ran = ran && start > 0.0 && energy0 > 0.0;
            kept[k] = start > 0.0 ? later / start : 0.0;
            whole[k] = energy0 > 0.0 ? energy1 / energy0 : 0.0;
        }
        check(
            ran && kept[1] > 2.0 * kept[0] && whole[1] < 1.0, "ripple: with Bend its waves linger at the notes",
            fmt(
                "0.6 s after the strike the string stands at %.0f %% of its height at the fundamental plain, %.0f %% bent; "
                "the whole string %.0f / %.0f %% of its energy",
                100.0 * kept[0], 100.0 * kept[1], 100.0 * whole[0], 100.0 * whole[1] ) );
    }

    // 62. Follow Light (Phase 19a): a landscape bright only between 200 and 400 Hz, read by the Aurora
    //     motion. Following the light, the conductor puts far more of its notes there than without
    //     (without, the band is already the middle of its register, which it favours; and its rules
    //     against doublings and crowding keep spreading the chord).
    if ( wanted( 62, "Follow Light (Phase 19a)" ) )
    {
        Landscape band;
        band.m_columns = 128;
        band.m_rows = 64;
        band.m_rowSeconds = 0.5f;
        band.m_amps.assign( static_cast<size_t>( band.m_columns ) * band.m_rows, 0.02f );
        for ( int r = 0; r < band.m_rows; ++r )
            for ( int c = 0; c < band.m_columns; ++c )
            {
                const float hz = landscapeColumnHz( c, band.m_columns );
                if ( hz >= 200.0f && hz <= 400.0f ) band.m_amps[static_cast<size_t>( r ) * band.m_columns + c] = 1.0f;
            }
        double share[2] = { 0.0, 0.0 };
        int    seen[2] = { 0, 0 };
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::MOTION, static_cast<float>( MotionKindE::AURORA ) );
            e.setParam( ParamIdE::MOTION_DEPTH, 1.0f );
            e.setParam( ParamIdE::LANDSCAPE, static_cast<float>( UserLandscape ) );
            e.setParam( ParamIdE::AUTO_MODE, 0.0f );   // Free: notes come and go on their own timers
            noFrame( e );                              // 25.11.2026: the light alone decides where the notes go
            e.setParam( ParamIdE::BRAIN_RATE, 2.0f );
            e.setParam( ParamIdE::BRAIN_HOLD_MIN, 1.0f );
            e.setParam( ParamIdE::BRAIN_HOLD_MAX, 3.0f );
            e.setParam( ParamIdE::BRAIN_LOW, 36.0f );
            e.setParam( ParamIdE::BRAIN_HIGH, 84.0f );
            e.setParam( ParamIdE::BRAIN_LIGHT, static_cast<float>( k ) );
            e.setUserLandscape( band );
            if ( !openOffline( e, true, 191 ) ) return 1;
            std::vector<float> L( 256 ), R( 256 );
            int                inBand = 0, all = 0;
            for ( int b = 0; b < 187 * 120; ++b )
            {   // two minutes, a look every second
                e.process( L.data(), R.data(), 256 );
                if ( b % 187 != 0 || b < 187 * 10 ) continue;
                for ( int i = 0; i < MaxViewVoices; ++i )
                {
                    const VoiceView v = e.voiceView( i );
                    if ( v.m_source != 1 || v.m_hz <= 0.0f || v.m_gain <= 0.0f ) continue;
                    ++all;
                    if ( v.m_hz >= 190.0f && v.m_hz <= 420.0f ) ++inBand;
                }
            }
            seen[k] = all;
            share[k] = all > 0 ? static_cast<double>( inBand ) / all : 0.0;
        }
        check(
            // half (29.11.2026; 0.6 before): a pitch rests thirty seconds again after its release, and at a decision
            // every two seconds one octave of seven pitches cannot take more -- the light pulled twenty points. Since
            // M32 (30.11.2026) the frame keeps the mode at every step: the light can no longer pull a pitch beside it
            // into the band, and it pulls 14 points (35 -> 49 %).
            seen[0] > 100 && seen[1] > 100 && share[1] > 0.45 && share[1] > share[0] + 0.1,
            "conductor: Follow Light puts the notes where the landscape is bright",
            fmt(
                "fundamentals in the bright band (200 .. 400 Hz): %.0f %% without, %.0f %% following the light (%d / %d voices seen)",
                100.0 * share[0], 100.0 * share[1], seen[0], seen[1] ) );
    }

    // The measuring chord as additiv_presets plays it (conductor off, attack at most half a second,
    // master at 0 dB, 512-sample blocks, 14 s): the description of the last eight seconds and the
    // level of the loudest second -- so that what is measured here is what the bank was measured by.
    auto measureLike = [&]( const float *values, const std::string &mod, Description &d, double &db )
    {
        Engine e;
        e.setRealtime( false );
        for ( int i = 0; i < NumParams; ++i ) e.setParam( static_cast<ParamIdE>( i ), values[i] );
        e.setModText( mod );
        e.setParam( ParamIdE::BRAIN_ON, 0.0f );
        e.setParam( ParamIdE::ATTACK, std::min( values[static_cast<int>( ParamIdE::ATTACK )], 0.5f ) );
        e.setParam( ParamIdE::MASTER_GAIN, 0.0f );
        EngineConfig c;
        c.m_maxHostBlock = 512;
        c.m_realtimeGpuClass = false;
        std::string error;
        if ( !e.prepare( c, &error ) ) return false;
        for ( int note : { 50, 57, 62, 66 } ) e.noteOn( note, 0.8f, 0 );
        const int          blocks = static_cast<int>( 14.0 * Rate / 512 ),
                           keepFrom = blocks - static_cast<int>( 8.0 * Rate / 512 );
        std::vector<float> L( 512 ), R( 512 ), keptL, keptR;
        double             sq = 0.0, loudest = 0.0;
        int                inWindow = 0;
        for ( int b = 0; b < blocks; ++b )
        {
            e.process( L.data(), R.data(), 512 );
            if ( b >= keepFrom )
            {
                keptL.insert( keptL.end(), L.begin(), L.end() );
                keptR.insert( keptR.end(), R.begin(), R.end() );
            }
            for ( int i = 0; i < 512; ++i )
                sq += 0.5 * ( static_cast<double>( L[static_cast<size_t>( i )] ) * L[static_cast<size_t>( i )] +
                              static_cast<double>( R[static_cast<size_t>( i )] ) * R[static_cast<size_t>( i )] );
            if ( ++inWindow == 93 )
            {   // Second / 512: about a second
                loudest = std::max( loudest, sq / ( 93.0 * 512.0 ) );
                sq = 0.0;
                inWindow = 0;
            }
        }
        d = describe( keptL, keptR, Rate );
        db = 10.0 * std::log10( std::max( loudest, 1e-20 ) );
        return true;
    };

    // 63. Nudges (Phase 20): around a preset, Brighter raises the measured brightness and Wider the
    //     width, each by a good part of what the measured sensitivities predict, the level held; Calmer
    //     (a rule: the motion measured over eight seconds is too unsteady to steer by) slows every rate
    //     that moves something by 1.23 a quarter step and touches no knob at nothing.
    if ( wanted( 63, "Nudges (Phase 20)" ) )
    {
        const int   index = 64;   // Choirs' first
        float       values[NumParams], up[NumParams], wide[NumParams], calm[NumParams];
        std::string mod;
        presetValues( index, values, &mod );
        const float wantB = nudge( values, 0, 1.0f, 0.5f, up );
        const float wantW = nudge( values, 2, 1.0f, 0.5f, wide );
        nudge( values, 1, -1.0f, 0.25f, calm );
        Description d0, d1, d2;
        double      l0 = 0.0, l1 = 0.0, l2 = 0.0;
        const bool  ran =
            measureLike( values, mod, d0, l0 ) && measureLike( up, mod, d1, l1 ) && measureLike( wide, mod, d2, l2 );
        const double gotB = ( d1.m_brightness - d0.m_brightness ) / measureSpread( MeasureE::BRIGHTNESS );
        const double gotW = ( d2.m_width - d0.m_width ) / measureSpread( MeasureE::WIDTH );
        // The rule: rates down by 1.23 (within their ranges), nothing that was at nothing moved.
        bool rule = values[static_cast<int>( ParamIdE::MOTION_RATE )] > 0.0f;
        for ( ParamIdE id : { ParamIdE::MOTION_RATE, ParamIdE::DRIFT_RATE, ParamIdE::SHIMMER_RATE } )
        {
            const float v = values[static_cast<int>( id )], c = calm[static_cast<int>( id )];
            if ( v > 0.0f && paramHeard( id, values ) )
                rule = rule && ( std::fabs( c - std::max( v / std::exp2( 0.3f ), paramDesc( id ).m_min ) ) < 1.0e-4f );
        }
        for ( int i = 0; i < NumParams; ++i )
            if ( values[i] == 0.0f && paramDesc( static_cast<ParamIdE>( i ) ).m_min == 0.0f )
                rule = rule && calm[i] == 0.0f && up[i] == 0.0f && wide[i] == 0.0f;
        std::string movedB, movedW;   // the knobs each moved, for the report
        for ( int pass = 0; pass < 2; ++pass )
        {
            const float *to = pass == 0 ? up : wide;
            std::string &s = pass == 0 ? movedB : movedW;
            for ( int i = 0; i < NumParams; ++i )
                if ( to[i] != values[i] )
                    s += fmt( "%s %+.2f ", paramTable()[static_cast<size_t>( i )].m_key,
                              toNorm( paramTable()[static_cast<size_t>( i )], to[i] ) -
                                  toNorm( paramTable()[static_cast<size_t>( i )], values[i] ) );
        }
        check(
            ran && rule && wantB > 0.2f && gotB > 0.4 * wantB && wantW > 0.2f && gotW > 0.4 * wantW &&
                std::fabs( l1 - l0 ) < 1.5 && std::fabs( l2 - l0 ) < 1.5,
            "nudge: brighter is brighter, wider is wider, calmer is slower",
            fmt(
                "brighter: predicted %.2f, measured %.2f spreads (%+.1f dB; %s); wider: predicted %.2f, measured %.2f (%+.1f dB; %s); calmer by its rule: %s",
                wantB, gotB, l1 - l0, movedB.c_str(), wantW, gotW, l2 - l0, movedW.c_str(), rule ? "yes" : "NO" ) );
    }

    // 64. Variations: the same dice give the same variation, other dice another; a few heard shaping
    //     knobs move (four to eight), nothing else but the master that holds the level.
    if ( wanted( 64, "Variations" ) )
    {
        float values[NumParams], a[NumParams], b[NumParams], c[NumParams];
        presetValues( 64, values, nullptr );
        vary( values, 0.4f, 7, a );
        vary( values, 0.4f, 7, b );
        vary( values, 0.4f, 8, c );
        int             count = 0;
        const ParamIdE *shaping = nullptr;
        int             shapingCount = 0;
        shaping = shapingParams( shapingCount );
        bool onlyShaping = true, onlyHeard = true;
        for ( int i = 0; i < NumParams; ++i )
        {
            if ( a[i] == values[i] || static_cast<ParamIdE>( i ) == ParamIdE::MASTER_GAIN ) continue;
            ++count;
            onlyShaping = onlyShaping && std::find( shaping, shaping + shapingCount, static_cast<ParamIdE>( i ) ) !=
                                             shaping + shapingCount;
            onlyHeard = onlyHeard && paramHeard( static_cast<ParamIdE>( i ), values );
        }
        const bool same = std::equal( a, a + NumParams, b ), differ = !std::equal( a, a + NumParams, c );
        check( same && differ && count >= 1 && count <= 8 && onlyShaping && onlyHeard,
               "variations: repeatable, different, a few heard knobs",
               fmt( "%d knobs moved, %s, %s, %s", count, same ? "the same dice the same" : "NOT repeatable",
                    differ ? "other dice another" : "other dice the SAME",
                    onlyShaping && onlyHeard ? "all heard shaping knobs" : "some NOT heard or not shaping" ) );
    }

    // 65. A macro taught by example: at its places the knobs stand where they were taught, between them
    //     half way, and the macro's value glides them.
    if ( wanted( 65, "A macro taught by example" ) )
    {
        Engine e;
        quietEffects( e );
        if ( !openOffline( e, false, 199 ) ) return 1;
        MacroLesson lesson;
        float       zero[NumParams] = {}, moved[NumParams] = {};
        moved[static_cast<int>( ParamIdE::TILT )] = -0.2f;
        moved[static_cast<int>( ParamIdE::SHIMMER )] = 0.1f;
        lesson.set( 0.0f, zero );
        lesson.set( 1.0f, moved );
        e.setMacroLesson( 0, lesson );
        const float tilt0 = toNorm( paramDesc( ParamIdE::TILT ), e.param( ParamIdE::TILT ) );
        e.setParam( ParamIdE::MACRO1, 0.5f );
        render( e, 0.5 );
        const float half = e.playedNorm( ParamIdE::TILT );
        e.setParam( ParamIdE::MACRO1, 1.0f );
        render( e, 0.5 );
        const float whole = e.playedNorm( ParamIdE::TILT );
        e.setParam( ParamIdE::MACRO1, 0.0f );
        render( e, 0.5 );
        const float none = e.playedNorm( ParamIdE::TILT );
        check( std::fabs( half - ( tilt0 - 0.1f ) ) < 0.005f && std::fabs( whole - ( tilt0 - 0.2f ) ) < 0.005f &&
                   ( std::isnan( none ) || std::fabs( none - tilt0 ) < 0.005f ) && lesson.knobs() == 2,
               "macro: taught by example, it glides between its places",
               fmt( "tilt %.3f untaught, %.3f at Macro 0.5, %.3f at 1, %.3f at 0 again (%d knobs taught)", tilt0, half,
                    whole, std::isnan( none ) ? tilt0 : none, lesson.knobs() ) );
    }

    // 66. Search by example: a preset measured as the bank was measured is found, nearest first.
    if ( wanted( 66, "Search by example" ) )
    {
        // Hollow Voices (101). The bank described again on 02.12.2026 as the engine plays now (the frame, Tame, Key Dark,
        // the near layer): described on 11./12.11., it had come to sound darker and 6 dB quieter and was found 62nd.
        const int   index = 101;
        float       values[NumParams];
        std::string mod;
        presetValues( index, values, &mod );
        Description d;
        double      db = 0.0;
        int         found[5] = { -1, -1, -1, -1, -1 };
        float       dist[5] = {};
        const bool  ran = measureLike( values, mod, d, db );
        const int   n = ran ? findLike( d, found, 5, dist ) : 0;
        int         rank = -1;
        for ( int i = 0; i < n; ++i )
            if ( found[i] == index ) rank = i;
        check( ran && rank >= 0 && rank < 3 && dist[rank] < 0.05f, "find: a preset is found by its own sound",
               fmt( "%s found %s (distance %.3f); nearest: %s", preset( index ).m_name,
                    rank >= 0 ? fmt( "at %d", rank + 1 ).c_str() : "NOT", rank >= 0 ? dist[rank] : -1.0f,
                    n > 0 ? preset( found[0] ).m_name : "-" ) );
    }

    // 67. Foundation: with it the lowest sounding note is the root's, in the lowest octave of the
    //     register, nearly all the time, and every chord note stands a fifth above it or higher;
    //     without it the conductor's lowest note is only by chance the root.
    if ( wanted( 67, "Foundation" ) )
    {
        double rootShare[2] = { 0.0, 0.0 };
        int    looks[2] = { 0, 0 }, under = 0;
        for ( int k = 0; k < 2; ++k )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::AUTO_MODE, 1.0f );   // Chords, as nearly every preset plays
            e.setParam( ParamIdE::AUTO_RATE, 4.0f );
            e.setParam( ParamIdE::AUTO_ROOT_MOVE, 0.6f );
            e.setParam( ParamIdE::BRAIN_DENSITY, 5.0f );
            e.setParam( ParamIdE::BRAIN_LOW, 36.0f );
            e.setParam( ParamIdE::BRAIN_HIGH, 79.0f );
            e.setParam( ParamIdE::BRAIN_FOUNDATION, k == 0 ? 0.0f : 0.7f );
            if ( !openOffline( e, true, 67 ) ) return 1;
            std::vector<float> L( 256 ), R( 256 );
            int                rootLowest = 0;
            for ( int b = 0; b < 187 * 150; ++b )
            {   // two and a half minutes, a look every second
                e.process( L.data(), R.data(), 256 );
                if ( b % 187 != 0 || b < 187 * 15 ) continue;
                int              lowest = 128, notes = 0;
                std::vector<int> all;
                for ( int i = 0; i < MaxViewVoices; ++i )
                {
                    const VoiceView v = e.voiceView( i );
                    if ( v.m_source != 1 || v.m_hz <= 0.0f || v.m_gain < 0.3f || v.m_note < 0 ) continue;
                    lowest = std::min( lowest, v.m_note );
                    all.push_back( v.m_note );
                    ++notes;
                }
                if ( notes == 0 ) continue;
                ++looks[k];
                const int root = e.brainRoot();
                if ( ( ( lowest - root ) % 12 + 12 ) % 12 == 0 && lowest < 48 ) ++rootLowest;
                if ( k == 1 )
                    for ( int n : all )
                        if ( n != lowest && n < lowest + 7 ) ++under;   // a chord note crowding the foundation
            }
            rootShare[k] = looks[k] > 0 ? static_cast<double>( rootLowest ) / looks[k] : 0.0;
        }
        check(
            looks[0] > 100 && looks[1] > 100 && rootShare[1] > 0.9 && rootShare[1] > rootShare[0] + 0.3 &&
                under < looks[1] / 10,
            "conductor: Foundation holds the root at the bottom of the register",
            fmt(
                "the lowest note the root, under C3: %.0f %% without, %.0f %% with it; chord notes less than a fifth over it: %d of %d looks",
                100.0 * rootShare[0], 100.0 * rootShare[1], under, looks[1] ) );
    }

    // Phase 26: a plain note to listen into -- no motion, drift or shimmer, the effects off -- and what the
    // engine sets every partial to, from the picture's snapshot (every eighth partial's frequency and target
    // amplitude): a cloud's members beat against each other, so its level in the sound wanders by decibels
    // from second to second; its members' targets do not.
    auto plainNote = []( Engine &e )
    {
        quietEffects( e );
        e.setParam( ParamIdE::MOTION, 0.0f );
        e.setParam( ParamIdE::DRIFT, 0.0f );
        e.setParam( ParamIdE::SHIMMER, 0.0f );
        e.setParam( ParamIdE::CLOUD_WIDTH, 4.0f );
        e.setParam( ParamIdE::FILTER_MODEL, 0.0f );
        e.setParam( ParamIdE::ATTACK, 0.05f );
        e.setParam( ParamIdE::RELEASE, 0.5f );
    };
    // The power of the first voice's members within 50 cents of a frequency (0: all of them), from a snapshot.
    auto powerAt = []( const std::vector<float> &dots, int per, double hz )
    {
        double sum = 0.0;
        for ( int i = 0; i < per; ++i )
        {
            const double f = dots[static_cast<size_t>( 2 * i )], a = dots[static_cast<size_t>( 2 * i + 1 )];
            if ( f <= 0.0 ) continue;
            if ( hz <= 0.0 || std::fabs( 1200.0 * std::log2( f / hz ) ) < 50.0 ) sum += a * a;
        }
        return sum;
    };
    // Runs an engine for a while, handing every snapshot after `from` seconds to `look`.
    auto watch = []( Engine &e, double seconds, double from,
                     const std::function<void( const std::vector<float> &, int, double )> &look )
    {
        std::vector<float> L( 128 ), R( 128 ), dots;
        int                per = 0;
        const int          blocks = static_cast<int>( seconds * 375.0 );
        for ( int k = 0; k < blocks; ++k )
        {
            e.process( L.data(), R.data(), 128 );
            const double t = k / 375.0;
            if ( e.partialSnapshot( dots, per ) && t >= from ) look( dots, per, t );
        }
    };
    auto dB = []( double ratio ) { return 10.0 * std::log10( std::max( ratio, 1.0e-30 ) ); };

    // 68. Overblow (Phase 26a): with breath the octave takes over -- the fundamental falls far under the
    //     second harmonic, the voice's power stays. And it holds: a note overblown, then given less breath,
    //     stays up where a note starting with that little breath stays down (hysteresis).
    if ( wanted( 68, "Overblow (Phase 26a)" ) )
    {
        auto play = [&]( float first, float then, double &oneOverTwo, double &power )
        {
            Engine e;
            plainNote( e );
            e.setParam( ParamIdE::OVERBLOW, first );
            if ( !openOffline( e, false, 191 ) ) return false;
            e.noteOn( 45, 0.8f, 0 );
            render( e, 3.0 );
            const double f0 = soundingHz( e );
            e.setParam( ParamIdE::OVERBLOW, then );
            double p1 = 0.0, p2 = 0.0, all = 0.0;
            watch( e, 4.0, 2.0,
                   [&]( const std::vector<float> &dots, int per, double )
                   {
                       p1 += powerAt( dots, per, f0 );
                       p2 += powerAt( dots, per, 2.0 * f0 );
                       all += powerAt( dots, per, 0.0 );
                   } );
            oneOverTwo = dB( p1 / std::max( p2, 1.0e-30 ) );
            power = all;
            return f0 > 0.0 && all > 0.0;
        };
        double     plain = 0.0, blown = 0.0, held = 0.0, low = 0.0, wPlain = 0.0, wBlown = 0.0, w0 = 0.0, w1 = 0.0;
        const bool ran = play( 0.0f, 0.0f, plain, wPlain ) && play( 0.5f, 0.5f, blown, wBlown ) &&
                         play( 0.5f, 0.25f, held, w0 ) && play( 0.25f, 0.25f, low, w1 );
        check( ran && plain > 5.0 && blown < -20.0 && std::fabs( dB( wBlown / wPlain ) ) < 1.0 && held < -15.0 &&
                   low > 5.0,
               "overblow: the octave takes over, the power stays, and it holds (hysteresis)",
               fmt( "fundamental over octave: %+.1f dB plain, %+.1f blown (power %+.2f dB); at the same little breath "
                    "%+.1f after blowing, %+.1f from the start",
                    plain, blown, dB( wBlown / wPlain ), held, low ) );
    }

    // 69. Seasons (Phase 26b): five families take turns -- over a 20 s year, the fifth's family (harmonic 3)
    //     and the third's (harmonic 5) each swing by more than 10 dB, loudest at different times, while the
    //     voice's power holds within a decibel.
    if ( wanted( 69, "Seasons (Phase 26b)" ) )
    {
        Engine e;
        plainNote( e );
        e.setParam( ParamIdE::SEASONS, 1.0f );
        e.setParam( ParamIdE::SEASON_TIME, 20.0f );
        bool ran = openOffline( e, false, 193 );
        e.noteOn( 45, 0.8f, 0 );
        render( e, 0.5 );
        const double f0 = soundingHz( e );
        double       lo3 = 1e9, hi3 = -1e9, lo5 = 1e9, hi5 = -1e9, loW = 1e9, hiW = -1e9, at3 = 0.0, at5 = 0.0;
        watch( e, 50.0, 10.0,
               [&]( const std::vector<float> &dots, int per, double t )
               {
                   const double l3 = dB( powerAt( dots, per, 3.0 * f0 ) ), l5 = dB( powerAt( dots, per, 5.0 * f0 ) ),
                                w = dB( powerAt( dots, per, 0.0 ) );
                   if ( l3 > hi3 )
                   {
                       hi3 = l3;
                       at3 = t;
                   }
                   if ( l5 > hi5 )
                   {
                       hi5 = l5;
                       at5 = t;
                   }
                   lo3 = std::min( lo3, l3 );
                   lo5 = std::min( lo5, l5 );
                   loW = std::min( loW, w );
                   hiW = std::max( hiW, w );
               } );
        ran = ran && f0 > 0.0;
        check(
            ran && hi3 - lo3 > 10.0 && hi5 - lo5 > 10.0 && std::fabs( at3 - at5 ) > 1.0 && hiW - loW < 1.0,
            "seasons: the families take turns, the power holds",
            fmt( "harmonic 3 swings %.1f dB (loudest at %.0f s), harmonic 5 %.1f dB (at %.0f s); power within %.2f dB",
                 hi3 - lo3, at3, hi5 - lo5, at5, hiW - loW ) );
    }

    // 70. Avalanche (Phase 26c): the rice pile on a held note -- over a minute, many moments with a harmonic
    //     glinting 4 dB over its usual level, some with six or more glinting at once; without it none. The
    //     same seed renders the same bits.
    if ( wanted( 70, "Avalanche (Phase 26c)" ) )
    {
        auto play = [&]( float depth, int &events, int &large, std::vector<float> *keep )
        {
            Engine e;
            plainNote( e );
            e.setParam( ParamIdE::AVALANCHE, depth );
            e.setParam( ParamIdE::AVALANCHE_RATE, 1.0f );
            e.setParam( ParamIdE::AVALANCHE_GLOW, 0.4f );
            if ( !openOffline( e, false, 197 ) ) return false;
            e.noteOn( 45, 0.8f, 0 );
            render( e, 0.5 );
            const double                     f0 = soundingHz( e );
            constexpr int                    Hs = 12;
            std::vector<std::vector<double>> lev( Hs );
            std::vector<float>               lr;
            std::vector<float>               L( 128 ), R( 128 ), dots;
            int                              per = 0;
            for ( int k = 0; k < 375 * 60; ++k )
            {
                e.process( L.data(), R.data(), 128 );
                if ( keep && k < 375 * 10 )
                    for ( int i = 0; i < 128; ++i )
                    {
                        lr.push_back( L[static_cast<size_t>( i )] );
                        lr.push_back( R[static_cast<size_t>( i )] );
                    }
                if ( k >= 375 * 4 && e.partialSnapshot( dots, per ) )
                    for ( int h = 0; h < Hs; ++h )
                        lev[static_cast<size_t>( h )].push_back( dB( powerAt( dots, per, ( h + 2 ) * f0 ) ) );
            }
            if ( keep ) *keep = lr;
            events = large = 0;
            const size_t        n = lev[0].size();
            std::vector<double> median( Hs );
            for ( int h = 0; h < Hs; ++h )
            {
                std::vector<double> col = lev[static_cast<size_t>( h )];
                std::nth_element( col.begin(), col.begin() + static_cast<long>( n / 2 ), col.end() );
                median[static_cast<size_t>( h )] = col[n / 2];
            }
            bool wasLit = false;
            for ( size_t w = 0; w < n; ++w )
            {
                int lit = 0;
                for ( int h = 0; h < Hs; ++h )
                    if ( lev[static_cast<size_t>( h )][w] > median[static_cast<size_t>( h )] + 4.0 ) ++lit;
                if ( lit >= 1 && !wasLit ) ++events;   // a glint begins
                if ( lit >= 6 ) ++large;
                wasLit = lit >= 1;
            }
            return f0 > 0.0 && n > 100;
        };
        int                events = 0, large = 0, quiet = 0, quietLarge = 0, e2 = 0, l2 = 0;
        std::vector<float> a, b;
        const bool         ran =
            play( 1.0f, events, large, &a ) && play( 0.0f, quiet, quietLarge, nullptr ) && play( 1.0f, e2, l2, &b );
        const bool same =
            a.size() == b.size() && !a.empty() && std::memcmp( a.data(), b.data(), sizeof( float ) * a.size() ) == 0;
        check( ran && events >= 10 && large >= 3 && quiet == 0 && same,
               "avalanche: glints of every size on the harmonics, the same each time",
               fmt( "in a minute: %d glints, %d moments with six or more harmonics at once; without it %d; %s", events,
                    large, quiet, same ? "bit for bit" : "differs" ) );
    }

    // 71. Subharmonics (Phase 26d): a loud held note grows a cloud an octave under it from nothing --
    //     absent at first, within 15 dB of the fundamental after 20 s -- and it fades again when the pump
    //     stops; without it there is none. The voice's power stays within a decibel.
    if ( wanted( 71, "Subharmonics (Phase 26d)" ) )
    {
        auto play = [&]( float depth, double &early, double &late, double &after, double &power )
        {
            Engine e;
            plainNote( e );
            e.setParam( ParamIdE::SUBHARMONICS, depth );
            e.setParam( ParamIdE::SUB_TIME, 0.5f );
            if ( !openOffline( e, false, 199 ) ) return false;
            e.noteOn( 45, 1.0f, 0 );
            render( e, 0.2 );
            const double f0 = soundingHz( e );
            auto         ratio = [&]( double from, double to, double &sumAll )
            {
                double sub = 0.0, fund = 0.0;
                sumAll = 0.0;
                watch( e, to - from, 0.0,
                       [&]( const std::vector<float> &dots, int per, double )
                       {
                           sub += powerAt( dots, per, 0.5 * f0 );
                           fund += powerAt( dots, per, f0 );
                           sumAll += powerAt( dots, per, 0.0 );
                       } );
                return dB( sub / std::max( fund, 1.0e-30 ) );
            };
            double w = 0.0;
            render( e, 0.3 );
            early = ratio( 0.5, 1.5, w );
            render( e, 17.5 );
            late = ratio( 19.0, 21.0, power );
            e.setParam( ParamIdE::SUBHARMONICS, 0.0f );   // the pump stops: the floor closes
            render( e, 3.0 );
            after = ratio( 24.0, 25.0, w );
            return f0 > 0.0;
        };
        double     early = 0, late = 0, after = 0, w = 0, early0 = 0, late0 = 0, after0 = 0, w0 = 0;
        const bool ran = play( 1.0f, early, late, after, w ) && play( 0.0f, early0, late0, after0, w0 );
        check( ran && early < -35.0 && late > -15.0 && after < late - 10.0 && late0 < -100.0 &&
                   std::fabs( dB( w / w0 ) ) < 1.0,
               "subharmonics: an octave below grows from nothing, and fades",
               fmt( "half the fundamental against it: %+.1f dB at first, %+.1f after 20 s, %+.1f 3 s after the pump "
                    "stopped; without: %+.1f; power %+.2f dB",
                    early, late, after, late0, dB( w / w0 ) ) );
    }

    // 72. Horizon (Phase 26f): bent fully towards a horizon three octaves up, no partial of the note
    //     lies above it (and its cloud), where without it they reach past 10 kHz; the second harmonic
    //     stays within 15 cents of its place (6 bent, the rest its cloud).
    if ( wanted( 72, "Horizon (Phase 26f)" ) )
    {
        auto play = [&]( float amount, double &top, double &second, double &f0 )
        {
            Engine e;
            plainNote( e );
            e.setParam( ParamIdE::HORIZON, amount );
            e.setParam( ParamIdE::HORIZON_HEIGHT, 3.0f );
            if ( !openOffline( e, false, 211 ) ) return false;
            e.noteOn( 45, 0.8f, 0 );
            std::vector<float> L( 128 ), R( 128 ), dots;
            int                per = 0;
            bool               got = false;
            for ( int k = 0; k < 375 * 2; ++k )
            {
                e.process( L.data(), R.data(), 128 );
                if ( k > 375 && e.partialSnapshot( dots, per ) ) got = true;
            }
            f0 = soundingHz( e );
            top = 0.0;
            second = 0.0;
            for ( int i = 0; got && i < per; ++i )
            {
                const double hz = dots[static_cast<size_t>( 2 * i )], amp = dots[static_cast<size_t>( 2 * i + 1 )];
                if ( amp > 0.0 ) top = std::max( top, hz );
                if ( std::fabs( 1200.0 * std::log2( std::max( hz, 1.0 ) / ( 2.0 * f0 ) ) ) < 60.0 )
                    second = std::max( second, std::fabs( 1200.0 * std::log2( hz / ( 2.0 * f0 ) ) ) );
            }
            return got && f0 > 0.0;
        };
        double     topBent = 0, second = 0, topPlain = 0, second0 = 0, f0 = 0, f1 = 0;
        const bool ran = play( 1.0f, topBent, second, f0 ) && play( 0.0f, topPlain, second0, f1 );
        check( ran && topBent < 8.0 * f0 * 1.06 && topPlain > 10000.0 && second < 15.0,
               "horizon: the harmonics crowd under it and never pass it",
               fmt( "the highest partial %.0f Hz bent (the horizon at %.0f Hz), %.0f Hz plain; the second harmonic's "
                    "members within %.1f cents",
                    topBent, 8.0 * f0, topPlain, second ) );
    }

    // 73. Grains (Phase 26g): all partials in grains a tenth of their time -- in the picture most of them
    //     are silent at any moment, where without grains none is; the level stays within 1.5 dB.
    if ( wanted( 73, "Grains (Phase 26g)" ) )
    {
        auto play = [&]( float share, double &silent, double &db )
        {
            Engine e;
            plainNote( e );
            e.setParam( ParamIdE::CLOUD_WIDTH, 25.0f );
            e.setParam( ParamIdE::GRAIN, share );
            e.setParam( ParamIdE::GRAIN_LENGTH, 0.05f );
            e.setParam( ParamIdE::GRAIN_DENSITY, 0.1f );
            if ( !openOffline( e, false, 223 ) ) return false;
            e.noteOn( 45, 0.8f, 0 );
            std::vector<float> L( 128 ), R( 128 ), dots, lr;
            int                per = 0, quiet = 0, all = 0;
            for ( int k = 0; k < 375 * 6; ++k )
            {
                e.process( L.data(), R.data(), 128 );
                if ( k >= 375 * 2 )
                    for ( int i = 0; i < 128; ++i )
                    {
                        lr.push_back( L[static_cast<size_t>( i )] );
                        lr.push_back( R[static_cast<size_t>( i )] );
                    }
                if ( k > 375 && e.partialSnapshot( dots, per ) )
                    for ( int i = 0; i < per; ++i )
                    {
                        if ( dots[static_cast<size_t>( 2 * i )] <= 0.0f ) continue;
                        ++all;
                        if ( dots[static_cast<size_t>( 2 * i + 1 )] < 1.0e-7f ) ++quiet;
                    }
            }
            silent = all > 0 ? static_cast<double>( quiet ) / all : 0.0;
            db = rmsDb( lr, 0, lr.size() / 2 );
            return all > 0;
        };
        double     silent = 0, db = 0, silent0 = 0, db0 = 0;
        const bool ran = play( 1.0f, silent, db ) && play( 0.0f, silent0, db0 );
        check( ran && silent > 0.7 && silent0 < 0.01 && std::fabs( db - db0 ) < 1.5,
               "grains: the partials sound in grains, the level stays",
               fmt( "%.0f %% of the partials silent in the picture with grains, %.1f %% without; level %+.2f dB",
                    100.0 * silent, 100.0 * silent0, db - db0 ) );
    }

    // 74. Breathers (Phase 26e): with the string a sine-Gordon chain a struck note's humps stay where they
    //     fell, drifting slowly -- after 8 s most of the string's (periodic) energy is still within 28 cells
    //     (about an octave) of the note's first four harmonics, where without breathers the waves have run
    //     up and down the whole string.
    if ( wanted( 74, "Breathers (Phase 26e)" ) )
    {
        auto play = [&]( float breathers, double &held )
        {
            Engine e;
            plainNote( e );
            e.setParam( ParamIdE::RIPPLE_DEPTH, 1.0f );
            e.setParam( ParamIdE::RIPPLE_SPEED, 0.8f );
            e.setParam( ParamIdE::RIPPLE_DECAY, 30.0f );
            e.setParam( ParamIdE::RIPPLE_BREATHERS, breathers );
            if ( !openOffline( e, false, 227 ) ) return false;
            e.noteOn( 45, 0.8f, 0 );
            render( e, 0.05 );
            const double f0 = soundingHz( e );
            render( e, 8.0 );
            float           u[RippleCells];
            constexpr float perOctave = static_cast<float>( RippleCells - 1 ) / 9.96578428f;
            e.rippleString( u );
            double inside = 0.0, total = 0.0;
            for ( int i = 0; i < RippleCells; ++i )
            {
                const double w = std::tanh( 2.0 * std::sin( 0.5 * u[i] ) ), en = w * w;
                total += en;
                for ( int k = 1; k <= 4; ++k )
                    if ( std::fabs( static_cast<float>( i ) -
                                    std::log2( static_cast<float>( f0 ) * static_cast<float>( k ) / 20.0f ) *
                                        perOctave ) <= 28.0f )
                    {
                        inside += en;
                        break;
                    }
            }
            held = total > 1.0e-9 ? inside / total : 0.0;
            return f0 > 0.0 && total > 1.0e-9;
        };
        double     withB = 0.0, without = 0.0;
        const bool ran = play( 1.0f, withB ) && play( 0.0f, without );
        check( ran && withB > 0.8 && without < 0.65, "ripple: breathers stay where the note struck",
               fmt( "after 8 s, %.0f %% of the string's energy within an octave of where the note struck with "
                    "breathers, %.0f %% without",
                    100.0 * withB, 100.0 * without ) );
    }

    // 75. Phantom (Phase 27a): the phantom layer alone, carrying its melody. Between the ears the phase is turned
    //     half way round at the pitch it carries and not at all a fifth above, while each ear alone has no peak
    //     there: the pitch is only between them.
    if ( wanted( 75, "Phantom (Phase 27a)" ) )
    {
        Engine e;
        plainNote( e );
        e.setParam( ParamIdE::PHANTOM, 1.0f );
        e.setParam( ParamIdE::PHANTOM_LINE, 0.0f );
        e.setParam( ParamIdE::PHANTOM_WIDTH, 0.12f );
        bool ran = openOffline( e, false, 229 );
        render( e, 1.8 );
        float     hz[PhantomTargets] = {}, w[PhantomTargets] = {};
        const int count = e.phantomPitches( hz, w );
        double    f0 = 0.0;
        for ( int k = 0; k < count; ++k )
            if ( w[k] > 0.99f ) f0 = hz[k];
        const std::vector<float> lr = render( e, 2.0 );   // still its first note (a note holds four to eight seconds)
        const size_t             end = lr.size() / 2;
        auto ipd = [&]( double f )
        {   // the phase of the cross spectrum summed over +-1.5 Hz
            std::complex<double> acc( 0.0, 0.0 );
            for ( double d = -1.5; d <= 1.5; d += 0.5 )
                acc += toneAt( lr, 0, end, f + d, 0 ) * std::conj( toneAt( lr, 0, end, f + d, 1 ) );
            return std::arg( acc );
        };
        auto leftDb = [&]( double f )
        {   // the left ear's power over +-5 Hz
            double p = 0.0;
            for ( double d = -5.0; d <= 5.0; d += 0.5 ) p += std::norm( toneAt( lr, 0, end, f + d, 0 ) );
            return 10.0 * std::log10( std::max( p, 1.0e-30 ) );
        };
        ran = ran && f0 > 0.0;
        const double at = ran ? std::fabs( ipd( f0 ) ) : 0.0, off = ran ? std::fabs( ipd( 1.5 * f0 ) ) : 9.0;
        const double peak = ran ? leftDb( f0 ) - 0.5 * ( leftDb( 0.85 * f0 ) + leftDb( 1.18 * f0 ) ) : 99.0;
        check( ran && at > 2.5 && off < 0.6 && std::fabs( peak ) < 4.0, "phantom: a pitch heard only between the ears",
               fmt( "at its pitch %.0f Hz the ears are %.2f rad apart, a fifth above %.2f; the left ear alone %+.1f dB "
                    "there against beside it",
                    f0, at, off, peak ) );
    }

    // 76. Talbot (Phase 27b): Revival over a 20 s period -- half way the timbre stands upside down (the 24th harmonic
    //     over the fundamental), after the period it is back within two decibels, the voice's power within one.
    //     Bloch: the energy's centre climbs the harmonics half way and comes back.
    if ( wanted( 76, "Talbot (Phase 27b)" ) )
    {
        auto play = [&]( float mode, double p1[3], double p24[3], double all[3], double centre[3] )
        {
            Engine e;
            plainNote( e );
            e.setParam( ParamIdE::TILT, 1.0f );
            e.setParam( ParamIdE::TALBOT, 1.0f );
            e.setParam( ParamIdE::TALBOT_MODE, mode );
            e.setParam( ParamIdE::TALBOT_TIME, 20.0f );
            if ( !openOffline( e, false, 231 ) ) return false;
            e.noteOn( 45, 0.8f, 0 );
            render( e, 0.1 );
            const double f0 = soundingHz( e );
            const double when[3] = { 0.5, 10.5, 20.5 };
            bool         seen[3] = { false, false, false };
            watch( e, 21.0, 0.3,
                   [&]( const std::vector<float> &dots, int per, double t )
                   {
                       for ( int k = 0; k < 3; ++k )
                       {
                           if ( seen[k] || t + 0.1 < when[k] ) continue;
                           seen[k] = true;
                           p1[k] = powerAt( dots, per, f0 );
                           p24[k] = powerAt( dots, per, 24.0 * f0 );
                           all[k] = powerAt( dots, per, 0.0 );
                           double num = 0.0, den = 0.0;
                           for ( int h = 1; h <= 24; ++h )
                           {
                               const double ph = powerAt( dots, per, h * f0 );
                               num += h * ph;
                               den += ph;
                           }
                           centre[k] = den > 0.0 ? num / den : 0.0;
                       }
                   } );
            return f0 > 0.0 && seen[0] && seen[1] && seen[2];
        };
        double       p1[3] = {}, p24[3] = {}, all[3] = {}, c[3] = {}, b1[3] = {}, b24[3] = {}, ball[3] = {}, bc[3] = {};
        const bool   ran = play( 0.0f, p1, p24, all, c ) && play( 1.0f, b1, b24, ball, bc );
        const double before = dB( p1[0] / std::max( p24[0], 1e-30 ) ), half = dB( p1[1] / std::max( p24[1], 1e-30 ) ),
                     back = dB( p1[2] / std::max( p24[2], 1e-30 ) );
        check( ran && before > 10.0 && half < 0.0 && std::fabs( back - before ) < 2.0 &&
                   std::fabs( dB( all[2] / all[0] ) ) < 1.0 && bc[1] > bc[0] + 3.0 && std::fabs( bc[2] - bc[0] ) < 2.0,
               "talbot: the timbre stands upside down half way and comes back",
               fmt( "fundamental over the 24th: %+.1f dB at first, %+.1f half way, %+.1f after the period (power "
                    "%+.2f dB); Bloch's centre: harmonic %.1f, %.1f, %.1f",
                    before, half, back, dB( all[2] / all[0] ), bc[0], bc[1], bc[2] ) );
    }

    // 77. Chimes (Phase 27c): in a wind of 0.6 the chimes strike many times in ten seconds and are heard across the
    //     field (left and right differ); without wind none strikes and the field is silent.
    if ( wanted( 77, "Chimes (Phase 27c)" ) )
    {
        auto play = [&]( float wind, long long &strikes, double &db, double &corr )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::CHIMES, 1.0f );
            e.setParam( ParamIdE::WIND, wind );
            e.setParam( ParamIdE::GUSTS, 0.5f );
            if ( !openOffline( e, false, 233 ) ) return false;
            render( e, 4.0 );
            const long long          s0 = e.chimeStrikes();
            const std::vector<float> lr = render( e, 10.0 );
            strikes = e.chimeStrikes() - s0;
            db = rmsDb( lr, 0, lr.size() / 2 );
            double ll = 0.0, rr = 0.0, l_r = 0.0;
            for ( size_t i = 0; i < lr.size() / 2; ++i )
            {
                ll += static_cast<double>( lr[2 * i] ) * lr[2 * i];
                rr += static_cast<double>( lr[2 * i + 1] ) * lr[2 * i + 1];
                l_r += static_cast<double>( lr[2 * i] ) * lr[2 * i + 1];
            }
            corr = ll > 0.0 && rr > 0.0 ? l_r / std::sqrt( ll * rr ) : 1.0;
            return true;
        };
        long long  windy = 0, calm = 0;
        double     db = 0.0, calmDb = 0.0, corr = 1.0, calmCorr = 1.0;
        const bool ran = play( 0.6f, windy, db, corr ) && play( 0.0f, calm, calmDb, calmCorr );
        check(
            ran && windy > 30 && db > -70.0 && corr < 0.95 && calm == 0 && calmDb < -100.0,
            "chimes: the wind rings them across the field, the calm leaves them still",
            fmt( "in a wind of 0.6: %lld strikes in 10 s, %.1f dBFS, left and right correlated %.2f; in a calm %lld, "
                 "%.0f dBFS",
                 windy, db, corr, calm, calmDb ) );
    }

    // 78. Dream (Phase 27d): two chords heard, then nothing played: the dream keeps them (at least two memories) and
    //     sings what it remembered -- most of its power within 40 cents of the first six harmonics of the notes that
    //     were played.
    if ( wanted( 78, "Dream (Phase 27d)" ) )
    {
        Engine e;
        plainNote( e );
        e.setParam( ParamIdE::DREAM, 1.0f );
        e.setParam( ParamIdE::DREAM_DEPTH, 0.0f );
        e.setParam( ParamIdE::DREAM_FOCUS, 0.6f );
        e.setParam( ParamIdE::DREAM_DRIFT, 0.3f );
        bool                ran = openOffline( e, false, 239 );
        const int           chordA[3] = { 48, 55, 64 }, chordB[3] = { 50, 57, 65 };
        std::vector<double> played;
        for ( const int *chord : { chordA, chordB } )
        {
            for ( int k = 0; k < 3; ++k ) e.noteOn( chord[k], 0.8f, 0 );
            render( e, 0.2 );
            for ( const double f : soundingAll( e ) ) played.push_back( f );
            render( e, 9.8 );
            for ( int k = 0; k < 3; ++k ) e.noteOff( chord[k], 0 );
            render( e, 1.0 );
        }
        render( e, 5.0 );
        const int dreamVoice = 16 + 4 + 1;   // after the voices, the ghosts and the phantom layer
        double    inside = 0.0, total = 0.0;
        watch( e, 4.0, 0.0,
               [&]( const std::vector<float> &dots, int per, double )
               {
                   for ( int i = dreamVoice * per;
                         i < ( dreamVoice + 1 ) * per && 2 * i + 1 < static_cast<int>( dots.size() ); ++i )
                   {
                       const double f = dots[static_cast<size_t>( 2 * i )], a = dots[static_cast<size_t>( 2 * i + 1 )];
                       if ( f <= 0.0 ) continue;
                       total += a * a;
                       bool close = false;
                       for ( const double p : played )
                           for ( int h = 1; h <= 6 && !close; ++h )
                               close = std::fabs( 1200.0 * std::log2( f / ( h * p ) ) ) < 40.0;
                       if ( close ) inside += a * a;
                   }
               } );
        const int memories = e.dreamMemories();
        ran = ran && played.size() >= 6;
        check( ran && memories >= 2 && total > 0.0 && inside / std::max( total, 1e-30 ) > 0.5,
               "dream: it keeps what it heard and sings it when nothing is played",
               fmt( "%d memories; %.0f %% of the dream's power inside the harmonics of the notes played", memories,
                    100.0 * inside / std::max( total, 1e-30 ) ) );
    }

    // 79. Premonition (Phase 27e): the conductor's first note heard coming -- two seconds into its premonition its
    //     cloud is spread three times as far or more as two seconds after it began, and softer.
    if ( wanted( 79, "Premonition (Phase 27e)" ) )
    {
        Engine e;
        plainNote( e );
        e.setParam( ParamIdE::CLOUD_WIDTH, 10.0f );
        e.setParam( ParamIdE::PREMONITION, 1.0f );
        e.setParam( ParamIdE::PREMONITION_TIME, 4.0f );
        e.setParam( ParamIdE::ATTACK, 0.5f );
        bool ran = openOffline( e, true, 241 );
        e.requestFill();
        double before = -1.0, after = -1.0, gainBefore = 0.0, gainAfter = 0.0;
        watch( e, 30.0, 0.0,
               [&]( const std::vector<float> &dots, int per, double )
               {
                   const VoiceView v = e.voiceView( 0 );
                   if ( v.m_hz <= 0.0f ) return;
                   double sum = 0.0, sq = 0.0;
                   int    count = 0;
                   for ( int i = 0; i < per; ++i )
                   {
                       const double f = dots[static_cast<size_t>( 2 * i )], a = dots[static_cast<size_t>( 2 * i + 1 )];
                       if ( f <= 0.0 || a <= 0.0 ) continue;
                       const double c = 1200.0 * std::log2( f / v.m_hz );
                       if ( std::fabs( c ) > 300.0 ) continue;   // the fundamental's cloud only
                       sum += c;
                       sq += c * c;
                       ++count;
                   }
                   if ( count < 5 ) return;
                   const double spread = std::sqrt( std::max( sq / count - ( sum / count ) * ( sum / count ), 0.0 ) );
                   if ( before < 0.0 && v.m_time > 2.0f && v.m_time < 2.5f )
                   {
                       before = spread;
                       gainBefore = v.m_gain;
                   }
                   if ( after < 0.0 && v.m_time > 6.0f && v.m_time < 6.5f )
                   {
                       after = spread;
                       gainAfter = v.m_gain;
                   }
               } );
        ran = ran && before > 0.0 && after > 0.0;
        check( ran && before > 3.0 * after && gainBefore < gainAfter,
               "premonition: the conductor's note is heard coming, wide and soft",
               fmt( "its fundamental's cloud spread %.1f cents two seconds before it began, %.1f two seconds after; "
                    "level %.2f, then %.2f",
                    before, after, gainBefore, gainAfter ) );
    }

    // 80. Rain (Phase 28a): on a tin roof the drops ring long enough to be counted -- four times the rate, about four
    //     times the drops sounding at once -- and the rain is heard; switched off, it falls silent.
    if ( wanted( 80, "Rain (Phase 28a)" ) )
    {
        auto play = [&]( float rate, float rain, float &sounding, double &db )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::RAIN, rain );
            e.setParam( ParamIdE::RAIN_RATE, rate );
            e.setParam( ParamIdE::RAIN_SURFACE, 3.0f );
            e.setParam( ParamIdE::RAIN_SHOWERS, 0.0f );
            if ( !openOffline( e, false, 251 ) ) return false;
            render( e, 4.0 );
            const std::vector<float> lr = render( e, 4.0 );
            float                    nature[10];
            e.natureStats( nature );
            sounding = nature[0];
            db = rmsDb( lr, 0, lr.size() / 2 );
            return true;
        };
        float       few = 0.0f, many = 0.0f, none = 0.0f;
        double      fewDb = 0.0, manyDb = 0.0, noneDb = 0.0;
        const bool  ran = play( 150.0f, 1.0f, few, fewDb ) && play( 600.0f, 1.0f, many, manyDb ) &&
                          play( 600.0f, 0.0f, none, noneDb );
        const float ratio = few > 0.0f ? many / few : 0.0f;
        check( ran && few > 30.0f && ratio > 2.8f && ratio < 5.5f && manyDb > fewDb + 3.0 && fewDb > -70.0 &&
                   noneDb < -100.0,
               "rain: the drops fall at their rate and the rain is heard",
               fmt( "on a tin roof, 150 drops a second: %.0f sounding, %.1f dBFS; 600: %.0f (%.1f times), %.1f dBFS; "
                    "no rain: %.0f dBFS",
                    few, fewDb, many, ratio, manyDb, noneDb ) );
    }

    // 81. Leaves (Phase 28a): in a calm they are silent; they rustle in the wind, louder in a strong one.
    if ( wanted( 81, "Leaves (Phase 28a)" ) )
    {
        auto play = [&]( float wind, double &db )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::LEAVES, 1.0f );
            e.setParam( ParamIdE::WIND, wind );
            if ( !openOffline( e, false, 253 ) ) return false;
            render( e, 6.0 );
            const std::vector<float> lr = render( e, 6.0 );
            db = rmsDb( lr, 0, lr.size() / 2 );
            return true;
        };
        double     calm = 0.0, breeze = 0.0, gale = 0.0;
        const bool ran = play( 0.0f, calm ) && play( 0.3f, breeze ) && play( 0.9f, gale );
        check( ran && calm < -100.0 && breeze > -80.0 && gale > breeze + 3.0,
               "leaves: silent in a calm, rustling in the wind, louder in a gale",
               fmt( "calm %.0f dBFS, wind 0.3 %.1f dBFS, wind 0.9 %.1f dBFS", calm, breeze, gale ) );
    }

    // 82. Surf (Phase 28a): the sea comes in sets -- its loudness over a minute and a half, second by second, rises and
    //     falls by more than 6 dB -- and a wind raises it.
    if ( wanted( 82, "Surf (Phase 28a)" ) )
    {
        auto play = [&]( float wind, double &range, double &db )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::SURF, 1.0f );
            e.setParam( ParamIdE::WIND, wind );
            e.setParam( ParamIdE::SURF_SWELL, 8.0f );
            if ( !openOffline( e, false, 257 ) ) return false;
            render( e, 10.0 );
            const std::vector<float> lr = render( e, 90.0 );
            double                   lo = 1.0e9, hi = -1.0e9;
            for ( size_t s = 0; s + Second <= lr.size() / 2; s += Second )
            {
                const double d = rmsDb( lr, s, s + Second );
                lo = std::min( lo, d );
                hi = std::max( hi, d );
            }
            range = hi - lo;
            db = rmsDb( lr, 0, lr.size() / 2 );
            return true;
        };
        double     range = 0.0, db = 0.0, calmRange = 0.0, calmDb = 0.0;
        const bool ran = play( 0.6f, range, db ) && play( 0.0f, calmRange, calmDb );
        check( ran && range > 6.0 && db > calmDb + 3.0, "surf: the sea comes in sets, and the wind raises it",
               fmt( "in a wind of 0.6: %.1f dBFS, second by second over %.1f dB; in a calm %.1f dBFS", db, range,
                    calmDb ) );
    }

    // 83. Bloom (Phase 28b): a chord struck and let go rings the plate; with its drive, half a second after the chord
    //     ends more of the plate's energy stands above 2 kHz than without -- it has climbed -- and the plate is not
    //     louder for it (the cascade only moves energy).
    if ( wanted( 83, "Bloom (Phase 28b)" ) )
    {
        auto play = [&]( float drive, float &high, double &db )
        {
            Engine e;
            plainNote( e );
            e.setParam( ParamIdE::BLOOM, 1.0f );
            e.setParam( ParamIdE::BLOOM_DRIVE, drive );
            e.setParam( ParamIdE::BLOOM_GLIDE, 0.0f );
            e.setParam( ParamIdE::ATTACK, 0.01f );
            e.setParam( ParamIdE::RELEASE, 0.2f );
            e.setParam( ParamIdE::MASTER_GAIN, 6.0f );
            if ( !openOffline( e, false, 259 ) ) return false;
            e.noteOn( 45, 1.0f, 0 );
            e.noteOn( 52, 1.0f, 0 );
            e.noteOn( 57, 1.0f, 0 );
            render( e, 1.0 );
            e.noteOff( 45, 0 );
            e.noteOff( 52, 0 );
            e.noteOff( 57, 0 );
            const std::vector<float> lr = render( e, 0.5 );
            float                    nature[10];
            e.natureStats( nature );
            high = nature[5];
            const std::vector<float> tail = render( e, 4.0 );
            db = rmsDb( tail, 0, tail.size() / 2 );
            return true;
        };
        float      still = 0.0f, bloom = 0.0f;
        double     stillDb = 0.0, bloomDb = 0.0;
        const bool ran = play( 0.0f, still, stillDb ) && play( 1.0f, bloom, bloomDb );
        check( ran && bloom > 2.0f * still + 0.02f && bloomDb < stillDb + 0.5,
               "bloom: the plate's energy climbs into the high modes, and it is not louder for it",
               fmt( "half a second after the chord: above 2 kHz %.1f %% of the plate's energy without drive, %.1f %% "
                    "with; its tail %.1f dBFS, then %.1f dBFS",
                    100.0f * still, 100.0f * bloom, stillDb, bloomDb ) );
    }

    // 84. Swarmalators (Phase 28c): O'Keeffe's states. Like phases gathering and nothing else: a ring whose phase
    //     follows its angle (S high, R low); falling into step too: all pulse as one (R near 1); falling out of step
    //     twice as strongly as they gather: a still disc of phases (both low). (At J = 1, K = -1 the ring turns
    //     instead -- the active phase wave, S 0.55: the disc lies past K = -1.2 J.)
    if ( wanted( 84, "Swarmalators (Phase 28c)" ) )
    {
        auto play = [&]( float j, float k, float &R, float &S )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::SWARMAL, 1.0f );
            e.setParam( ParamIdE::SWARMAL_GATHER, j );
            e.setParam( ParamIdE::SWARMAL_SYNC, k );
            e.setParam( ParamIdE::SWARMAL_SPEED, 10.0f );
            e.setParam( ParamIdE::SWARMAL_SPREAD, 0.0f );
            if ( !openOffline( e, false, 263 ) ) return false;
            e.noteOn( 57, 0.8f, 0 );
            render( e, 30.0 );   // 300 of the swarm's time units: out of step it settles last
            float nature[10];
            e.natureStats( nature );
            R = nature[6];
            S = nature[7];
            return true;
        };
        float      waveR = 0.0f, waveS = 0.0f, syncR = 0.0f, syncS = 0.0f, asyncR = 0.0f, asyncS = 0.0f;
        const bool ran =
            play( 1.0f, 0.0f, waveR, waveS ) && play( 1.0f, 1.0f, syncR, syncS ) && play( 0.5f, -1.0f, asyncR, asyncS );
        check( ran && waveS > 0.8f && waveR < 0.2f && syncR > 0.9f && asyncR < 0.2f && asyncS < 0.3f,
               "swarmalators: a phase wave, a synchronised swarm, a still disc",
               fmt( "gathering alone R %.2f S %.2f; falling into step R %.2f; out of step R %.2f S %.2f", waveR, waveS,
                    syncR, asyncR, asyncS ) );
    }

    // 85. Physarum (Phase 28d): a note's partials as crawlers with a long sensor leave the harmonics -- a fifth of
    //     their power or more stands between them after fifteen seconds (without the physarum almost none) -- and the
    //     trail they leave is veined (its spread over its mean well above an even trail's).
    if ( wanted( 85, "Physarum (Phase 28d)" ) )
    {
        auto play = [&]( bool phys, double &between, float &spread )
        {
            Engine e;
            plainNote( e );
            e.setParam( ParamIdE::FIELD_MODE, phys ? 6.0f : 0.0f );
            e.setParam( ParamIdE::PHYSARUM_SHARE, 1.0f );
            e.setParam( ParamIdE::FIELD_STRENGTH, 0.6f );
            e.setParam( ParamIdE::FIELD_RADIUS, 200.0f );
            e.setParam( ParamIdE::FIELD_SPRING, 0.0f );
            if ( !openOffline( e, false, 269 ) ) return false;
            e.noteOn( 45, 0.8f, 0 );
            render( e, 0.2 );
            const double f0 = soundingHz( e );
            double       off = 0.0, all = 0.0;
            watch( e, 15.0, 14.0,
                   [&]( const std::vector<float> &dots, int per, double )
                   {
                       for ( int i = 0; i < per; ++i )
                       {
                           const double f = dots[static_cast<size_t>( 2 * i )],
                                        a = dots[static_cast<size_t>( 2 * i + 1 )];
                           if ( f <= 0.0 || f0 <= 0.0 ) continue;
                           const double h = std::max( 1.0, std::round( f / f0 ) );
                           all += a * a;
                           if ( std::fabs( 1200.0 * std::log2( f / ( h * f0 ) ) ) > 35.0 ) off += a * a;
                       }
                   } );
            float nature[10];
            e.natureStats( nature );
            spread = nature[9];
            between = all > 0.0 ? off / all : 0.0;
            return f0 > 0.0;
        };
        double     between = 0.0, home = 0.0;
        float      spread = 0.0f, unused = 0.0f;
        const bool ran = play( true, between, spread ) && play( false, home, unused );
        check(
            ran && between > 0.2 && home < 0.05 && spread > 1.0f,
            "physarum: the crawlers leave the harmonics along a veined trail",
            fmt( "after fifteen seconds %.0f %% of the power between the harmonics (without it %.1f %%); the trail's "
                 "spread %.2f",
                 100.0 * between, 100.0 * home, spread ) );
    }

    // 86. Wave room (Phase 29a): a short chord in the room, the room alone (the render with it less the render without:
    //     the engine renders the same, sample for sample) -- its sound lies below 2.5 kHz (the grid's band), and with
    //     rigid walls its tail half a second to a second and a half after the chord is far louder than with walls that
    //     take it up.
    if ( wanted( 86, "Wave room (Phase 29a)" ) )
    {
        auto play = [&]( float room, float absorb, std::vector<float> &out )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::WAVE_ROOM, room );
            e.setParam( ParamIdE::ROOM_ABSORB, absorb );
            e.setParam( ParamIdE::ROOM_SIZE, 0.6f );
            e.setParam( ParamIdE::ATTACK, 0.01f );
            e.setParam( ParamIdE::RELEASE, 0.15f );
            if ( !openOffline( e, false, 271 ) ) return false;
            e.noteOn( 45, 1.0f, 0 );
            e.noteOn( 52, 1.0f, 0 );
            render( e, 0.3 );
            e.noteOff( 45, 0 );
            e.noteOff( 52, 0 );
            out = render( e, 2.0 );
            return true;
        };
        std::vector<float> dry, rigid, soft;
        const bool         ran = play( 0.0f, 0.0f, dry ) && play( 1.0f, 0.0f, rigid ) && play( 1.0f, 1.0f, soft );
        double             tailRigid = 0.0, tailSoft = 0.0, low = 0.0, all = 0.0;
        if ( ran )
        {
            std::vector<float> r( dry.size() ), s( dry.size() );
            for ( size_t i = 0; i < dry.size(); ++i )
            {
                r[i] = rigid[i] - dry[i];
                s[i] = soft[i] - dry[i];
            }
            tailRigid = rmsDb( r, 24000, 72000 );
            tailSoft = rmsDb( s, 24000, 72000 );
            // its band: a one-pole split at 2.5 kHz, the power below against all of it
            double       lp = 0.0;
            const double k = 1.0 - std::exp( -TwoPiD * 2500.0 / Rate );
            for ( size_t i = 0; i < r.size() / 2; ++i )
            {
                const double x = 0.5 * ( r[2 * i] + r[2 * i + 1] );
                lp += k * ( x - lp );
                low += lp * lp;
                all += x * x;
            }
        }
        const double share = all > 0.0 ? low / all : 0.0;
        check(
            ran && tailRigid > -90.0 && tailRigid > tailSoft + 6.0 && share > 0.7,
            "wave room: the room rings below 2.5 kHz, longer between rigid walls",
            fmt( "the room's tail a second after the chord %.1f dBFS between rigid walls, %.1f with soft ones; %.0f %% "
                 "of it below 2.5 kHz",
                 tailRigid, tailSoft, 100.0 * share ) );
    }

    // 87. Topological halo (Phase 29b): a note struck and let go -- its halo stays on the rim and runs round, counter-
    //     clockwise or clockwise as asked, more than a quarter of the way in three seconds; made trivial, the gap holds
    //     nothing and it moves less than a third as far (what moves at all is the strike's edges, outside the gap:
    //     measured -35 degrees against +142).
    if ( wanted( 87, "Topological halo (Phase 29b)" ) )
    {
        auto play = [&]( float turn, float topology, float &moved, float &rim )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::HALO, 1.0f );
            e.setParam( ParamIdE::HALO_SPEED, 8.0f );
            e.setParam( ParamIdE::HALO_TURN, turn );
            e.setParam( ParamIdE::HALO_TOPOLOGY, topology );
            e.setParam( ParamIdE::ATTACK, 0.01f );
            e.setParam( ParamIdE::RELEASE, 0.1f );
            if ( !openOffline( e, false, 277 ) ) return false;
            e.noteOn( 60, 1.0f, 0 );
            render( e, 0.5 );
            e.noteOff( 60, 0 );
            render( e, 0.2 );
            float energy[HaloCarriers], angle[HaloCarriers], rims[HaloCarriers];
            e.haloStats( energy, angle, rims );
            int c = 0;
            for ( int k = 1; k < HaloCarriers; ++k )
                if ( energy[k] > energy[c] ) c = k;
            const float from = angle[c];
            render( e, 3.0 );
            e.haloStats( energy, angle, rims );
            float d = angle[c] - from;
            while ( d > Pi ) d -= TwoPi;
            while ( d < -Pi ) d += TwoPi;
            moved = d * 57.29578f;
            rim = rims[c];
            return energy[c] > 0.0f;
        };
        float      ccw = 0.0f, cw = 0.0f, still = 0.0f, rimCcw = 0.0f, rimCw = 0.0f, rimStill = 0.0f;
        const bool ran =
            play( 0.0f, 0.0f, ccw, rimCcw ) && play( 1.0f, 0.0f, cw, rimCw ) && play( 0.0f, 1.0f, still, rimStill );
        check( ran && ccw > 90.0f && cw < -90.0f && rimCcw > 0.8f && rimCw > 0.8f && std::fabs( still ) < ccw / 3.0f,
               "halo: it runs round the rim one way or the other; trivial, it stays",
               fmt( "in three seconds %+.0f degrees counter-clockwise (%.0f %% on the rim), %+.0f clockwise (%.0f %%); "
                    "trivial %+.0f",
                    ccw, 100.0f * rimCcw, cw, 100.0f * rimCw, still ) );
    }

    // 88. Quantum walk (Phase 29c): the root moves on the Tonnetz, and how often to a neighbour there (a fifth or a
    //     fourth, a major or minor third or sixth) does not fall steadily as the wave spreads further between two
    //     looks: at a phase of 2 radians more of the moves go to a neighbour than at 0.5 -- interference, which a
    //     random walk cannot do (simulated: 78 % against 47 %). With it off the root does not move by it.
    if ( wanted( 88, "Quantum walk (Phase 29c)" ) )
    {
        auto play = [&]( float spread, long long &moves, long long &toNeighbour )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::QUANTUM, 1.0f );
            e.setParam( ParamIdE::QUANTUM_TIME, 5.0f );
            e.setParam( ParamIdE::QUANTUM_SPREAD, spread );
            if ( !openOffline( e, true, 281 ) ) return false;
            e.requestFill();
            moves = toNeighbour = 0;
            for ( int k = 0; k < 90; ++k )
            {
                render( e, 5.0 );
                int             step = 0;
                const long long m = e.quantumMoves( step );
                if ( m > moves )
                {
                    moves = m;
                    if ( step == 3 || step == 4 || step == 5 || step == 7 || step == 8 || step == 9 ) ++toNeighbour;
                }
            }
            return true;
        };
        long long  m05 = 0, n05 = 0, m2 = 0, n2 = 0;
        const bool ran = play( ( 0.5f - 0.15f ) / 5.85f, m05, n05 ) && play( ( 2.0f - 0.15f ) / 5.85f, m2, n2 );
        Engine     off;
        quietEffects( off );
        bool ranOff = openOffline( off, true, 281 );
        off.requestFill();
        render( off, 60.0 );
        int             unused = 0;
        const long long offMoves = off.quantumMoves( unused );
        const double    s05 = m05 > 0 ? static_cast<double>( n05 ) / m05 : 0.0,
                        s2 = m2 > 0 ? static_cast<double>( n2 ) / m2 : 0.0;
        check( ran && ranOff && m05 >= 20 && m2 >= 20 && s2 > s05 + 0.15 && offMoves == 0,
               "quantum walk: the root moves on the Tonnetz, its steps shaped by interference",
               fmt( "a phase of 0.5 rad: %lld moves, %.0f %% to a neighbour; 2 rad: %lld, %.0f %%; off: %lld", m05,
                    100.0 * s05, m2, 100.0 * s2, offMoves ) );
    }

    // 89. Aeolian harp (Phase 30a): silent in a calm; in a wind its strings sing -- each locked onto a harmonic of its
    //     tuning --, and in a stronger wind higher harmonics (Strouhal's frequency grows with the wind's speed).
    if ( wanted( 89, "Aeolian harp (Phase 30a)" ) )
    {
        auto play = [&]( float wind, double &db, float &harmonic )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::HARP, 1.0f );
            e.setParam( ParamIdE::WIND, wind );
            e.setParam( ParamIdE::GUSTS, 0.0f );
            if ( !openOffline( e, false, 281 ) ) return false;
            render( e, 12.0 );
            const std::vector<float> lr = render( e, 6.0 );
            db = rmsDb( lr, 0, lr.size() / 2 );
            float night[6];
            e.nightStats( night );
            harmonic = night[1];
            return true;
        };
        double     calm = 0.0, breeze = 0.0, gale = 0.0;
        float      hCalm = 0.0f, hBreeze = 0.0f, hGale = 0.0f;
        const bool ran = play( 0.0f, calm, hCalm ) && play( 0.3f, breeze, hBreeze ) && play( 0.9f, gale, hGale );
        check( ran && calm < -100.0 && breeze > -50.0 && gale > -50.0 && hGale > hBreeze + 1.0,
               "harp: silent in a calm, it sings in the wind, higher harmonics in a gale",
               fmt( "calm %.0f dBFS; wind 0.3 %.1f dBFS at harmonic %.1f; wind 0.9 %.1f dBFS at harmonic %.1f", calm,
                    breeze, hBreeze, gale, hGale ) );
    }

    // 90. Thunder (Phase 30b): a strike is heard as late as it is far (three seconds a kilometre, nothing before), deep
    //     (most of its energy below 400 Hz), and from where it struck: the head turned round (the headset) swaps the
    //     ears.
    if ( wanted( 90, "Thunder (Phase 30b)" ) )
    {
        auto play = [&]( float yaw, double &delay, double &distance, double &low, double &balance )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::THUNDER, 0.3f );
            e.setParam( ParamIdE::THUNDER_DISTANCE, 1.5f );
            e.setParam( ParamIdE::HEAD_TRACKING, 1.0f );
            e.setParam( ParamIdE::BASS_MONO, 40.0f );   // the rumble is low: not folded to mono at 150 Hz
            if ( !openOffline( e, false, 283 ) ) return false;
            HeadsetPose pose;
            pose.m_valid = true;
            pose.m_yaw = yaw;
            e.setHeadsetPose( pose );
            std::vector<float> all;
            double             strikeAt = -1.0, heardAt = -1.0;
            for ( int k = 0; k < 160 && heardAt < 0.0; ++k )
            {   // a tenth of a second at a time: when it struck, when it is heard
                const std::vector<float> lr = render( e, 0.1 );
                float                    night[6];
                e.nightStats( night );
                if ( strikeAt < 0.0 && night[4] >= 1.0f )
                {
                    strikeAt = 0.1 * k;
                    distance = night[5];
                }
                if ( strikeAt >= 0.0 && rmsDb( lr, 0, lr.size() / 2 ) > -90.0 ) heardAt = 0.1 * k;
            }
            if ( strikeAt < 0.0 || heardAt < 0.0 ) return false;
            delay = heardAt - strikeAt;
            const std::vector<float> lr = render( e, 4.0 );
            // its energy below 400 Hz (a one-pole split), and its balance between the ears
            double       lowE = 0.0, allE = 0.0, l2 = 0.0, r2 = 0.0, y = 0.0;
            const double a = 1.0 - std::exp( -TwoPiD * 400.0 / Rate );
            for ( size_t i = 0; i + 1 < lr.size(); i += 2 )
            {
                const double x = 0.5 * ( lr[i] + lr[i + 1] );
                y += a * ( x - y );
                lowE += y * y;
                allE += x * x;
                l2 += static_cast<double>( lr[i] ) * lr[i];
                r2 += static_cast<double>( lr[i + 1] ) * lr[i + 1];
            }
            low = allE > 0.0 ? lowE / allE : 0.0;
            balance = 10.0 * std::log10( std::max( l2, 1e-30 ) / std::max( r2, 1e-30 ) );
            return true;
        };
        // The head turned round and turned to either side: a strike ahead or behind shows in the second pair, one to a
        // side in the first; the stronger contrast must swap the ears.
        double       delay = 0.0, distance = 0.0, low = 0.0, b[4] = {}, unused[3] = {};
        const bool   ran = play( 0.0f, delay, distance, low, b[0] ) &&
                           play( Pi, unused[0], unused[1], unused[2], b[1] ) &&
                           play( 0.5f * Pi, unused[0], unused[1], unused[2], b[2] ) &&
                           play( -0.5f * Pi, unused[0], unused[1], unused[2], b[3] );
        const bool   first = std::fabs( b[0] - b[1] ) >= std::fabs( b[2] - b[3] );
        const double balance = first ? b[0] : b[2], balanceR = first ? b[1] : b[3];
        const double expect = distance / static_cast<double>( SpeedOfSound );
        check( ran && std::fabs( delay - expect ) < 0.4 && low > 0.6 && balance * balanceR < 0.0 &&
                   std::fabs( balance - balanceR ) > 2.0,
               "thunder: heard as late as it is far, deep, and from where it struck",
               fmt( "struck %.0f m off, heard %.1f s later (%.1f s at the speed of sound); %.0f %% below 400 Hz; the "
                    "ears %+.1f dB, the head turned the other way %+.1f dB",
                    distance, delay, expect, 100.0 * low, balance, balanceR ) );
    }

    // 91. Singing ice (Phase 30c): its cracks come as often as the cold says, and each is a chirp that falls -- its
    //     highs arrive first, then lower and lower (flexural waves are dispersive).
    if ( wanted( 91, "Singing ice (Phase 30c)" ) )
    {
        auto play = [&]( float cold, float &chirps, std::vector<float> &lr )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::ICE, 1.0f );
            e.setParam( ParamIdE::ICE_COLD, cold );
            e.setParam( ParamIdE::ICE_THICKNESS, 0.1f );
            if ( !openOffline( e, false, 285 ) ) return false;
            lr = render( e, 20.0 );
            float night[6];
            e.nightStats( night );
            chirps = night[3];
            return true;
        };
        std::vector<float> few, many;
        float              cFew = 0.0f, cMany = 0.0f;
        const bool         ran = play( 0.2f, cFew, few ) && play( 0.9f, cMany, many );
        // In the sparse one, each chirp's zero crossings a second near its start against a tenth of a second later.
        auto zcr = [&]( size_t from, size_t to )
        {
            int crossings = 0;
            for ( size_t i = from + 1; i < to && i < few.size() / 2; ++i )
                if ( ( few[2 * i] + few[2 * i + 1] >= 0.0f ) !=
                     ( few[2 * ( i - 1 )] + few[2 * ( i - 1 ) + 1] >= 0.0f ) )
                    ++crossings;
            return static_cast<double>( crossings ) / ( static_cast<double>( to - from ) / Rate );
        };
        int    falls = 0, chirpsSeen = 0;
        size_t quietSince = 0;
        for ( size_t f = 0; f + 480 < few.size() / 2; f += 480 )
        {
            const double db = rmsDb( few, f, f + 480 );
            if ( db < -70.0 )
            {
                ++quietSince;
                continue;
            }
            if ( quietSince >= 20 && f + Second / 4 < few.size() / 2 )
            {   // an onset after a fifth of a second of quiet
                ++chirpsSeen;
                if ( zcr( f, f + 1920 ) > zcr( f + 4800, f + 6720 ) ) ++falls;
            }
            quietSince = 0;
        }
        check( ran && cMany > 2.0f * cFew && cFew >= 2.0f && chirpsSeen >= 2 && falls * 10 >= chirpsSeen * 7,
               "ice: cracks as often as the cold says, each a falling chirp",
               fmt( "in 20 s at cold 0.2 %.0f chirps, at 0.9 %.0f; %d of %d onsets fall", cFew, cMany, falls,
                    chirpsSeen ) );
    }

    // 92. Streams (Phase 30d): with Fusion at nothing the odd and the even harmonics move apart (their envelopes unlike:
    //     two streams), at full they move as one (alike: one sound).
    if ( wanted( 92, "Streams (Phase 30d)" ) )
    {
        auto play = [&]( float fusion, double &corr )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::DRIFT, 0.0f );
            e.setParam( ParamIdE::CLOUD_WIDTH, 0.0f );
            e.setParam( ParamIdE::MOTION_DEPTH, 0.0f );
            e.setParam( ParamIdE::AIR, 0.0f );
            e.setParam( ParamIdE::STREAMS, 0.0f );
            e.setParam( ParamIdE::STREAM_DEPTH, 1.0f );
            e.setParam( ParamIdE::STREAM_RATE, 3.0f );
            e.setParam( ParamIdE::FUSION, fusion );
            if ( !openOffline( e, false, 287 ) ) return false;
            e.noteOn( 57, 1.0f, 0 );
            render( e, 1.0 );
            const std::vector<float> lr = render( e, 6.0 );
            const double             f0 = soundingHz( e );
            std::vector<double>      a, b;
            for ( size_t s = 0; s + 1920 <= lr.size() / 2; s += 960 )
            {
                a.push_back( std::pow( 10.0, toneDb( lr, s, s + 1920, f0 ) / 20.0 ) );
                b.push_back( std::pow( 10.0, toneDb( lr, s, s + 1920, 2.0 * f0 ) / 20.0 ) );
            }
            double ma = 0.0, mb = 0.0;
            for ( size_t k = 0; k < a.size(); ++k )
            {
                ma += a[k];
                mb += b[k];
            }
            ma /= static_cast<double>( a.size() );
            mb /= static_cast<double>( b.size() );
            double sab = 0.0, saa = 0.0, sbb = 0.0;
            for ( size_t k = 0; k < a.size(); ++k )
            {
                sab += ( a[k] - ma ) * ( b[k] - mb );
                saa += ( a[k] - ma ) * ( a[k] - ma );
                sbb += ( b[k] - mb ) * ( b[k] - mb );
            }
            corr = sab / std::sqrt( std::max( saa * sbb, 1e-30 ) );
            return f0 > 0.0;
        };
        double     apart = 0.0, fused = 0.0;
        const bool ran = play( 0.0f, apart ) && play( 1.0f, fused );
        check( ran && fused > 0.8 && apart < 0.5, "streams: apart the harmonics move each their own way, fused as one",
               fmt( "the envelopes of harmonics 1 and 2 correlate %.2f apart, %.2f fused", apart, fused ) );
    }

    // 93. Risset's rhythm (Phase 30e): the voices pulse, and over an octave's time the comb of the pulse's tempi slides
    //     down -- by 0.7 of an octave between 15 % and 85 % of it, so its strongest tempo lies 0.3 octaves (mod 1) up
    //     from where it began --, quickening the other way (0.7); it never arrives: the octave starts over.
    if ( wanted( 93, "Risset's rhythm (Phase 30e)" ) )
    {
        auto play = [&]( float way, double &shift, double &depth )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::RISSET, 1.0f );
            e.setParam( ParamIdE::RISSET_RATE, 2.0f );
            e.setParam( ParamIdE::RISSET_TIME, 60.0f );
            e.setParam( ParamIdE::RISSET_WAY, way );
            if ( !openOffline( e, false, 289 ) ) return false;
            for ( int note : { 48, 55, 60, 64 } ) e.noteOn( note, 1.0f, 0 );
            const std::vector<float> lr = render( e, 60.0 );
            std::vector<double>      env;   // the level every 10 ms
            for ( size_t s = 0; s + 480 <= lr.size() / 2; s += 480 )
            {
                double sq = 0.0;
                for ( size_t i = s; i < s + 480; ++i )
                    sq += static_cast<double>( lr[2 * i] ) * lr[2 * i] +
                          static_cast<double>( lr[2 * i + 1] ) * lr[2 * i + 1];
                env.push_back( std::sqrt( sq / 960.0 ) );
            }
            double lo = 1e9, hi = 0.0;
            for ( size_t k = 500; k < env.size(); ++k )
            {
                lo = std::min( lo, env[k] );
                hi = std::max( hi, env[k] );
            }
            depth = hi > 0.0 ? 20.0 * std::log10( hi / std::max( lo, 1e-9 ) ) : 0.0;
            // the strongest tempo between 1 and 4 Hz in eight seconds about 9 s and 51 s (15 % and 85 % of the octave)
            auto tempo = [&]( size_t mid )
            {
                const size_t from = mid - 400, to = mid + 400;
                double       mean = 0.0;
                for ( size_t k = from; k < to; ++k ) mean += env[k];
                mean /= static_cast<double>( to - from );
                double best = 0.0, at = 0.0;
                for ( double f = 1.0; f <= 4.0; f += 0.005 )
                {
                    std::complex<double> acc( 0.0, 0.0 );
                    for ( size_t k = from; k < to; ++k )
                    {
                        const double w = 0.5 - 0.5 * std::cos( TwoPiD * static_cast<double>( k - from ) /
                                                               static_cast<double>( to - from ) );
                        acc += w * ( env[k] - mean ) *
                               std::polar( 1.0, -TwoPiD * f * 0.01 * static_cast<double>( k ) );
                    }
                    if ( std::abs( acc ) > best )
                    {
                        best = std::abs( acc );
                        at = f;
                    }
                }
                return at;
            };
            const double a = tempo( 900 ), b = tempo( 5100 );
            const double oct = std::log2( b / a );
            shift = oct - std::floor( oct );
            return a > 0.0 && b > 0.0;
        };
        double     slowing = 0.0, quickening = 0.0, depth = 0.0, depthQ = 0.0;
        const bool ran = play( 0.0f, slowing, depth ) && play( 1.0f, quickening, depthQ );
        check( ran && std::fabs( slowing - 0.3 ) < 0.15 && std::fabs( quickening - 0.7 ) < 0.15 && depth > 6.0,
               "risset: the pulse's tempi slide down an octave and start over",
               fmt( "the strongest tempo moved %.2f octaves (mod 1) slowing, %.2f quickening; the pulse %.0f dB deep",
                    slowing, quickening, depth ) );
    }

    // 94. Night arc (Phase 30f): the sun where it should be -- Berlin at noon on the June solstice about 61 degrees up,
    //     at midnight on the December one about 61 below --, and at night the arc darkens the sound; by day it changes
    //     nothing.
    if ( wanted( 94, "Night arc (Phase 30f)" ) )
    {
        const double june = 1782000000.0 + 11.0 * 3600.0 + 8.0 * 60.0;       // 2026-06-21 11:08 UTC, the sun due south
        const double december = 1797811200.0 + 23.0 * 3600.0 + 8.0 * 60.0;   // 2026-12-21 23:08 UTC
        const double up = sunElevation( june, 52.52, 13.40 ), down = sunElevation( december, 52.52, 13.40 );
        auto         play = [&]( double clock, float arc, double &bright )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::NIGHT_ARC, arc );
            e.setParam( ParamIdE::BRIGHTNESS, 0.8f );
            e.setLocation( 52.52, 13.40 );
            e.setRealtime( false );
            e.setParam( ParamIdE::BRAIN_ON, 0.0f );
            EngineConfig c;
            c.m_maxHostBlock = 256;
            c.m_realtimeGpuClass = false;
            c.m_seed = 291;
            c.m_sunClock = clock;
            std::string error;
            if ( !e.prepare( c, &error ) ) return false;
            for ( int note : { 48, 55, 64 } ) e.noteOn( note, 1.0f, 0 );
            render( e, 1.0 );
            const std::vector<float> lr = render( e, 2.0 );
            double                   hiE = 0.0, allE = 0.0, y = 0.0;
            const double             a = 1.0 - std::exp( -TwoPiD * 2000.0 / Rate );
            for ( size_t i = 0; i + 1 < lr.size(); i += 2 )
            {   // the share of the energy above 2 kHz
                const double x = 0.5 * ( lr[i] + lr[i + 1] );
                y += a * ( x - y );
                hiE += ( x - y ) * ( x - y );
                allE += x * x;
            }
            bright = allE > 0.0 ? hiE / allE : 0.0;
            return true;
        };
        double     dayOff = 0.0, dayOn = 0.0, nightOff = 0.0, nightOn = 0.0;
        const bool ran = play( june, 0.0f, dayOff ) && play( june, 1.0f, dayOn ) && play( december, 0.0f, nightOff ) &&
                         play( december, 1.0f, nightOn );
        check( ran && std::fabs( up - 60.9 ) < 1.0 && std::fabs( down + 60.9 ) < 1.0 &&
                   std::fabs( dayOn - dayOff ) < 0.02 * dayOff && nightOn < 0.8 * nightOff,
               "night arc: the sun where it stands, and the night darkens the sound",
               fmt( "Berlin: %.1f degrees at the June noon, %.1f at the December midnight; above 2 kHz by day %.1f %% "
                    "(arc %.1f %%), at night %.1f %% (arc %.1f %%)",
                    up, down, 100.0 * dayOff, 100.0 * dayOn, 100.0 * nightOff, 100.0 * nightOn ) );
    }

    // 95. Dream journal (Phase 30g): what the dream kept comes down as a journal, and an instrument given it dreams from
    //     the same memories.
    if ( wanted( 95, "Dream journal (Phase 30g)" ) )
    {
        std::vector<std::uint8_t> journal;
        int                       kept = 0, restored = -1;
        std::uint32_t             count = 0;
        bool                      ran = false;
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::DREAM, 1.0f );
            if ( openOffline( e, false, 293 ) )
            {
                const int chords[4][3] = { { 48, 55, 64 }, { 50, 57, 65 }, { 45, 52, 60 }, { 53, 60, 69 } };
                for ( int k = 0; k < 16; ++k )
                {   // a chord every four seconds, the dream listening
                    for ( int n : chords[k % 4] ) e.noteOn( n, 0.9f, 0 );
                    render( e, 4.0 );
                    for ( int n : chords[k % 4] ) e.noteOff( n, 0 );
                }
                kept = e.dreamMemories();
                ran = e.dreamJournal( journal );
                if ( ran ) std::memcpy( &count, journal.data() + 4, 4 );
            }
        }
        if ( ran )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::DREAM, 1.0f );
            if ( openOffline( e, false, 295 ) )
            {
                e.setDreamJournal( journal );
                render( e, 0.2 );
                restored = e.dreamMemories();
            }
        }
        check( ran && count >= 2 && static_cast<int>( count ) <= kept && restored == static_cast<int>( count ),
               "dream journal: the memories come down and dream on in another instrument",
               fmt( "kept %d, the journal %u (%zu bytes), dreamt from in another: %d", kept, count, journal.size(),
                    restored ) );
    }

    // 96. The headset (Phase 30h): the head turned right, a voice ahead moves into the left ear (the binaural cloud
    //     stays put in the room); a hand at the height of 490 Hz feeds the slime mould there, and its partials gather.
    if ( wanted( 96, "The headset (Phase 30h)" ) )
    {
        auto turn = [&]( float yaw, double &balance )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::BINAURAL, 1.0f );
            e.setParam( ParamIdE::STEREO, 0.0f );
            e.setParam( ParamIdE::BINAURAL_HEIGHT, 0.0f );
            e.setParam( ParamIdE::HEAD_TRACKING, 1.0f );
            if ( !openOffline( e, false, 297 ) ) return false;
            HeadsetPose pose;
            pose.m_valid = true;
            pose.m_yaw = yaw;
            e.setHeadsetPose( pose );
            e.noteOn( 57, 1.0f, 0 );
            render( e, 0.5 );
            const std::vector<float> lr = render( e, 2.0 );
            double                   l2 = 0.0, r2 = 0.0;
            for ( size_t i = 0; i + 1 < lr.size(); i += 2 )
            {
                l2 += static_cast<double>( lr[i] ) * lr[i];
                r2 += static_cast<double>( lr[i + 1] ) * lr[i + 1];
            }
            balance = 10.0 * std::log10( std::max( l2, 1e-30 ) / std::max( r2, 1e-30 ) );
            return true;
        };
        auto feed = [&]( bool hand, double &db )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::FIELD_MODE, 6.0f );   // Physarum
            e.setParam( ParamIdE::PHYSARUM_SHARE, 1.0f );
            e.setParam( ParamIdE::VR_HANDS, hand ? 1.0f : 0.0f );
            if ( !openOffline( e, false, 299 ) ) return false;
            HeadsetPose pose;
            pose.m_valid = true;
            pose.m_tracked[0] = true;
            pose.m_hand[0][0] = -0.3f;
            pose.m_hand[0][1] = -0.1f;   // 490 Hz: halfway between 60 Hz and 4 kHz on the log axis
            pose.m_hand[0][2] = 0.4f;
            e.setHeadsetPose( pose );
            e.noteOn( 45, 1.0f, 0 );   // A2: harmonics at 110, 220 .. 440, 550 Hz, none at 490
            render( e, 8.0 );
            const std::vector<float> lr = render( e, 2.0 );
            db = toneDb( lr, 0, lr.size() / 2, 490.0 );
            return true;
        };
        double     ahead = 0.0, turned = 0.0, fed = 0.0, unfed = 0.0;
        const bool ran = turn( 0.0f, ahead ) && turn( 0.5f * Pi, turned ) && feed( true, fed ) && feed( false, unfed );
        check( ran && std::fabs( ahead ) < 2.0 && turned > ahead + 3.0 && fed > unfed + 6.0,
               "headset: the head turned, the cloud stays; a hand feeds the slime mould at its height",
               fmt( "the ears %+.1f dB with the head ahead, %+.1f turned right; at 490 Hz %.1f dB with the hand, %.1f "
                    "without",
                    ahead, turned, fed, unfed ) );
    }

    // 97. Night chorus (Phase 31): warm crickets call faster than cold ones (Dolbear's law), and callers that answer
    //     each other fall into step -- the most numerous kind's clocks gather.
    if ( wanted( 97, "Night chorus (Phase 31)" ) )
    {
        auto play = [&]( float warmth, float sync, double &perSecond, double &order )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::CHORUS, 1.0f );
            e.setParam( ParamIdE::CHORUS_KIND, 0.0f );   // a meadow: crickets
            e.setParam( ParamIdE::CHORUS_WARMTH, warmth );
            e.setParam( ParamIdE::CHORUS_SYNC, sync );
            if ( !openOffline( e, false, 301 ) ) return false;
            render( e, 4.0 );
            float s[4];
            e.chorusStats( s );
            const double from = s[0];
            double       sum = 0.0;
            for ( int k = 0; k < 80; ++k )
            {
                render( e, 0.1 );
                e.chorusStats( s );
                sum += s[2];
            }
            e.chorusStats( s );
            perSecond = ( s[0] - from ) / 8.0;
            order = sum / 80.0;
            return true;
        };
        double     warm = 0.0, cold = 0.0, unused = 0.0, apart = 0.0, together = 0.0;
        const bool ran = play( 28.0f, 0.5f, warm, unused ) && play( 10.0f, 0.5f, cold, unused ) &&
                         play( 18.0f, 0.0f, unused, apart ) && play( 18.0f, 1.0f, unused, together );
        check(
            ran && warm > 2.0 * cold && cold > 0.0 && together > apart + 0.1,
            "chorus: warm crickets call faster, and answering they fall into step",
            fmt( "%.0f calls a second at 28 degrees, %.0f at 10; the kind's order %.2f not answering, %.2f answering",
                 warm, cold, apart, together ) );
    }

    // 98. Time mirror (Phase 31): a chord struck and let go in the wave room; without the mirror the room dies away,
    //     with it what the mirror heard comes back reversed in the next window, swelling towards its end.
    if ( wanted( 98, "Time mirror (Phase 31)" ) )
    {
        auto play = [&]( float mirror, double &chord, double &early, double &late )
        {
            Engine e;
            quietEffects( e );
            e.setParam( ParamIdE::WAVE_ROOM, 1.0f );
            e.setParam( ParamIdE::ROOM_ABSORB, 0.6f );
            e.setParam( ParamIdE::MIRROR, mirror );
            e.setParam( ParamIdE::MIRROR_TIME, 2.0f );
            e.setParam( ParamIdE::MEMORY_LEVEL, 0.0f );   // no ghosts rising after the chord: the room alone
            if ( !openOffline( e, false, 303 ) ) return false;
            for ( int note : { 48, 55, 64 } ) e.noteOn( note, 1.0f, 0 );
            const std::vector<float> a = render( e, 0.3 );
            for ( int note : { 48, 55, 64 } ) e.noteOff( note, 0 );
            const std::vector<float> b = render( e, 3.7 );   // to 4 s: the second window
            early =
                rmsDb( b, static_cast<size_t>( 1.8 * Second ), static_cast<size_t>( 2.5 * Second ) );   // 2.1 .. 2.8 s
            late =
                rmsDb( b, static_cast<size_t>( 2.9 * Second ), static_cast<size_t>( 3.6 * Second ) );   // 3.2 .. 3.9 s
            chord = rmsDb( a, static_cast<size_t>( 0.1 * Second ), static_cast<size_t>( 0.3 * Second ) );
            return !a.empty();
        };
        double     chord = 0.0, early = 0.0, late = 0.0, chord0 = 0.0, early0 = 0.0, late0 = 0.0;
        const bool ran = play( 1.0f, chord, early, late ) && play( 0.0f, chord0, early0, late0 );
        check( ran && late > early + 6.0 && late > late0 + 10.0 && late < chord + 3.0,
               "time mirror: what the room heard comes back reversed, swelling",
               fmt( "the chord %.1f dBFS; with the mirror %.1f early in the next window, %.1f late; without %.1f, %.1f",
                    chord, early, late, early0, late0 ) );
    }

    // 99. The floor (Phase 32). A chord through a formant filter, which takes every voice's bass: the foundation keeps
    //     its depth through it. A loud harp over it: Floor raises the foundation until the share under 150 Hz is near
    //     its own. Pedal at 1 holds the foundation on the key's tonic while the conductor's root moves. Pressure
    //     makes the floor beat; Sub Octave puts power an octave under it.
    if ( wanted( 99, "The floor (Phase 32)" ) )
    {
        // power under fc, a second-order low pass (RBJ, Q 0.707) over interleaved stereo, per window of w frames
        auto lowWindows = []( const std::vector<float> &lr, double fc, size_t w, int passes = 1 )
        {
            const double        w0 = TwoPiD * fc / Rate, alpha = std::sin( w0 ) / ( 2.0 * SqrtHalfD ),
                                cw = std::cos( w0 );
            const double        a0 = 1.0 + alpha, b0 = ( 1.0 - cw ) / 2.0 / a0, b1 = ( 1.0 - cw ) / a0, b2 = b0,
                                a1 = -2.0 * cw / a0, a2 = ( 1.0 - alpha ) / a0;
            double              z[2][4][2] = {};   // per channel, per pass (the low pass in series: 12 dB an octave each)
            std::vector<double> out;
            double              sq = 0.0;
            for ( size_t i = 0; i < lr.size() / 2; ++i )
            {
                for ( int c = 0; c < 2; ++c )
                {
                    double x = lr[2 * i + static_cast<size_t>( c )];
                    for ( int k = 0; k < passes && k < 4; ++k )
                    {
                        const double y = b0 * x + z[c][k][0];
                        z[c][k][0] = b1 * x - a1 * y + z[c][k][1];
                        z[c][k][1] = b2 * x - a2 * y;
                        x = y;
                    }
                    sq += x * x;
                }
                if ( ( i + 1 ) % w == 0 )
                {
                    out.push_back( sq / ( 2.0 * static_cast<double>( w ) ) );
                    sq = 0.0;
                }
            }
            return out;
        };
        auto power = []( const std::vector<float> &lr )
        {
            double sq = 0.0;
            for ( float x : lr ) sq += static_cast<double>( x ) * x;
            return sq / std::max<double>( 1.0, static_cast<double>( lr.size() ) );
        };
        auto mean = []( const std::vector<double> &v )
        {
            double s = 0.0;
            for ( double x : v ) s += x;
            return v.empty() ? 0.0 : s / static_cast<double>( v.size() );
        };
        struct Floor
        {
            double share = 0.0, deep = 0.0, swing = 0.0, tonic = 0.0, moved = 0.0, voices = 0.0;
        };
        auto play = [&]( float foundation, float floor, float harp, float pedal, float pressure, float sub, Floor &f )
        {
            auto    held = std::make_unique<Engine>();   // on the heap: main's frame holds enough of them
            Engine &e = *held;
            quietEffects( e );
            noFrame( e );   // 25.11.2026: the chords this was measured on
            e.setParam( ParamIdE::AUTO_MODE, 1.0f );
            e.setParam( ParamIdE::AUTO_RATE, 4.0f );
            e.setParam( ParamIdE::AUTO_ROOT_MOVE, 0.8f );
            e.setParam( ParamIdE::BRAIN_DENSITY, 4.0f );
            e.setParam( ParamIdE::BRAIN_LOW, 36.0f );
            e.setParam( ParamIdE::BRAIN_HIGH, 79.0f );
            e.setParam( ParamIdE::FILTER_MODEL, static_cast<float>( FilterModelE::FORMANT ) );
            e.setParam( ParamIdE::CUTOFF, 1200.0f );
            e.setParam( ParamIdE::BASS_MONO, 40.0f );
            e.setParam( ParamIdE::MOTION_DEPTH, 0.0f );   // the floor itself, not the clouds breathing through it
            e.setParam( ParamIdE::BRAIN_FOUNDATION, foundation );
            e.setParam( ParamIdE::FLOOR, floor );
            e.setParam( ParamIdE::HARP, harp );
            e.setParam( ParamIdE::PEDAL, pedal );
            e.setParam( ParamIdE::PRESSURE, pressure );
            e.setParam( ParamIdE::PRESSURE_RATE, 0.25f );
            e.setParam( ParamIdE::FLOOR_SUB, sub );
            if ( pedal > 0.0f )
            {   // the root moved by the quantum walk, every five seconds
                e.setParam( ParamIdE::QUANTUM, 1.0f );
                e.setParam( ParamIdE::QUANTUM_TIME, 5.0f );
                e.setParam( ParamIdE::QUANTUM_SPREAD, 0.8f );
            }
            if ( !openOffline( e, true, 99 ) ) return false;
            e.requestFill();
            (void)render( e, 20.0 );   // the chord within seconds, the floor followed
            std::vector<float> all;
            int                looks = 0, onTonic = 0, moved = 0;
            for ( int s = 0; s < 40; ++s )
            {   // forty seconds, a look at the foundation and the root each second
                const std::vector<float> a = render( e, 1.0 );
                all.insert( all.end(), a.begin(), a.end() );
                f.voices += e.soundingFrom( 1 ) / 40.0;   // the conductor's voices, on average
                const int fn = e.foundationNow();
                if ( fn < 0 ) continue;
                ++looks;
                if ( fn % 12 == 2 ) ++onTonic;   // the key's tonic: D, Root's default
                if ( ( ( e.brainRoot() % 12 ) + 12 ) % 12 != 2 ) ++moved;
            }
            const std::vector<double> low = lowWindows( all, 150.0, 12000 );   // quarter seconds
            const std::vector<double> deep = lowWindows( all, 55.0, Second, 3 );   // steep: see the check below
            f.share = mean( low ) / std::max( power( all ), 1e-20 );
            f.deep = 10.0 * std::log10( std::max( mean( deep ) / std::max( power( all ), 1e-20 ), 1e-12 ) );
            // the floor's envelope (quarter seconds): its autocorrelation at Pressure's period (4 s at 0.25 Hz) less
            // that at half of it -- a beat is alike after a period and opposite after half of one; a random swell
            // neither
            const std::vector<double> sub90 = lowWindows( all, 90.0, 12000 );   // the fundamental, not its octave
            std::vector<double>       env( sub90.size() );
            double                    m = 0.0;
            for ( size_t k = 0; k < sub90.size(); ++k ) m += env[k] = std::sqrt( sub90[k] );
            m /= std::max<size_t>( 1, env.size() );
            auto corr = [&]( size_t lag )
            {
                double xy = 0.0, xx = 0.0;
                for ( size_t k = 0; k + lag < env.size(); ++k ) xy += ( env[k] - m ) * ( env[k + lag] - m );
                for ( double x : env ) xx += ( x - m ) * ( x - m );
                return xx > 0.0 ? xy / xx * static_cast<double>( env.size() ) / static_cast<double>( env.size() - lag )
                                : 0.0;
            };
            f.swing = corr( 16 ) - corr( 8 );
            f.tonic = looks > 0 ? static_cast<double>( onTonic ) / looks : 0.0;
            f.moved = looks > 0 ? static_cast<double>( moved ) / looks : 0.0;
            return foundation <= 0.0f || looks > 20;   // without a foundation there is nothing to look at
        };
        Floor      none, kept, covered, raised, pedal, beat, sub;
        const bool ran =
            play( 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, none ) && play( 0.7f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, kept ) &&
            play( 0.7f, 0.0f, 0.9f, 0.0f, 0.0f, 0.0f, covered ) && play( 0.7f, 1.0f, 0.9f, 0.0f, 0.0f, 0.0f, raised ) &&
            play( 0.7f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, pedal ) && play( 0.7f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, beat ) &&
            play( 0.7f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, sub );
        check( ran && kept.share > 0.06 && kept.share > 4.0 * none.share,
               "floor: the foundation keeps its depth through a formant filter",
               fmt( "under 150 Hz %.1f %% of the power with the foundation, %.1f %% without", 100.0 * kept.share,
                    100.0 * none.share ) );
        check( ran && raised.share > covered.share + 0.05, "floor: Floor raises the foundation while a harp covers it",
               fmt( "under 150 Hz with the harp %.1f %%, with Floor %.1f %%", 100.0 * covered.share,
                    100.0 * raised.share ) );
        check( ran && pedal.tonic > 0.95 && pedal.moved > 0.2,
               "floor: Pedal holds the foundation on the tonic while the root moves",
               fmt( "on the tonic %.0f %% of the looks, the root elsewhere %.0f %%", 100.0 * pedal.tonic,
                    100.0 * pedal.moved ) );
        check( ran && beat.swing > 0.6 && beat.swing > kept.swing + 0.4,
               "floor: Pressure makes the floor beat at its rate",
               fmt( "the floor's envelope alike after 4 s less after 2 s: %.2f with Pressure, %.2f without", beat.swing,
                    kept.swing ) );
        // Under 55 Hz through a low pass of 36 dB an octave (20.11.2026; 12 until then). The foundation stands at D2,
        // 73 Hz, and a low pass of 12 dB an octave at 55 Hz lets a quarter of its power through: "without the sub" was
        // mostly the foundation itself, a share that moved with every chord the conductor chose (-17.2 dB of the whole,
        // then -13.6, then -13.9), and the threshold followed it down from 6 dB to 4 and failed again at 3.7 -- the
        // sub itself where it had always stood. Steeper, the foundation's share is out of the measure and the sub
        // octave at 37 Hz is what is left.
        check( ran && sub.deep > kept.deep + 6.0, "floor: Sub Octave puts power an octave under the foundation",
               fmt( "under 55 Hz against the whole: %.1f dB with it, %.1f dB without (the conductor's voices %.1f)",
                    sub.deep, kept.deep, kept.voices ) );
    }

    // 100. Star (Phase 33): a sun's modes stand where asteroseismology puts them -- the radial ones at
    //      dnu (n + 1.4), dnu the root's (D2) two octaves down -- and between them is little.
    if ( wanted( 100, "Star (Phase 33)" ) )
    {
        auto    held = std::make_unique<Engine>();   // on the heap: main's frame holds enough of them
        Engine &e = *held;
        quietEffects( e );
        e.setParam( ParamIdE::STAR, 1.0f );
        e.setParam( ParamIdE::STAR_KIND, 0.0f );
        e.setParam( ParamIdE::STAR_PITCH, -2.0f );
        if ( !openOffline( e, false, 100 ) ) return 1;
        (void)render( e, 4.0 );
        const std::vector<float> a = render( e, 10.0 );
        const double             dnu = e.noteHz( 38 ) * 0.25;
        double                   on = 0.0, off = 0.0;
        for ( int n = 15; n <= 27; ++n )
        {
            on += std::pow( 10.0, 0.1 * toneDb( a, 0, a.size() / 2, dnu * ( n + 1.4 ) ) );
            off += std::pow( 10.0, 0.1 * toneDb( a, 0, a.size() / 2, dnu * ( n + 1.6 ) ) );
        }
        const double ratio = 10.0 * std::log10( std::max( on, 1e-30 ) / std::max( off, 1e-30 ) );
        check( ratio > 10.0 && rmsDb( a, 0, a.size() / 2 ) > -50.0, "star: a sun's radial modes on dnu (n + eps)",
               fmt( "dnu %.2f Hz: the radial modes %.1f dB over the gaps between them; the star %.1f dBFS", dnu, ratio,
                    rmsDb( a, 0, a.size() / 2 ) ) );
    }

    // 101. Black hole (Phase 33): a note held at 440 Hz; with the hole a share of its partials falls, redshifted, so
    //      power appears far under the note where there was none.
    if ( wanted( 101, "Black hole (Phase 33)" ) )
    {
        auto under = [&]( float hole )
        {
            auto    held = std::make_unique<Engine>();   // on the heap: main's frame holds enough of them
            Engine &e = *held;
            quietEffects( e );
            e.setParam( ParamIdE::BLACK_HOLE, hole );
            e.setParam( ParamIdE::HOLE_FALL, 10.0f );
            e.setParam( ParamIdE::MOTION_DEPTH, 0.0f );
            if ( !openOffline( e, false, 101 ) ) return 0.0;
            e.noteOn( 69, 1.0f, 0 );
            (void)render( e, 6.0 );
            const std::vector<float> a = render( e, 8.0 );
            double                   p = 0.0;
            for ( double hz : { 150.0, 200.0, 250.0, 300.0 } )
                p += std::pow( 10.0, 0.1 * toneDb( a, 0, a.size() / 2, hz ) );
            return 10.0 * std::log10( std::max( p, 1e-30 ) ) - toneDb( a, 0, a.size() / 2, e.noteHz( 69 ) );
        };
        const double without = under( 0.0f ), with = under( 1.0f );
        check( with > without + 10.0, "black hole: falling partials redshifted far under their note",
               fmt( "150 .. 300 Hz against the note: %.1f dB with the hole, %.1f dB without", with, without ) );
    }

    // 102. Merger (Phase 33): asked for at once with a 20 s inspiral and a 70 Hz ringdown -- the field's width swings
    //      while the wave is too slow to hear (a swing of its own on top of the note's, the two adding as powers), and
    //      the ringdown stands far over the bass before it.
    if ( wanted( 102, "Merger (Phase 33)" ) )
    {
        double loudest = -200.0;   // dBFS: the loudest sample of a render with a merger
        auto   play = [&]( float merger, double &peak, double &before, double &swing )
        {
            auto    held = std::make_unique<Engine>();   // on the heap: main's frame holds enough of them
            Engine &e = *held;
            quietEffects( e );
            e.setParam( ParamIdE::MERGER, merger );
            e.setParam( ParamIdE::MERGER_TIME, 20.0f );
            e.setParam( ParamIdE::MERGER_MASS, 70.0f );
            e.setParam( ParamIdE::MERGER_RATIO, 1.0f );
            e.setParam( ParamIdE::MOTION_DEPTH, 0.0f );
            if ( !openOffline( e, false, 102 ) ) return false;
            e.noteOn( 72, 0.8f, 0 );
            e.beginMerger();
            const std::vector<float> a = render( e, 24.0 );
            peak = -200.0;
            for ( size_t s = 0; s + 4800 <= a.size() / 2; s += 2400 )
                peak = std::max( peak, toneDb( a, s, s + 4800, 70.0 ) );
            before = toneDb( a, 2 * Second, 2 * Second + 4800, 70.0 );
            if ( merger > 0.0f )
                for ( float x : a )
                    loudest = std::max( loudest,
                                        20.0 * std::log10( std::max( static_cast<double>( std::abs( x ) ), 1e-12 ) ) );
            // the width: side over mid in tenths of a second, 4 .. 12 s, its spread
            std::vector<double> r;
            for ( size_t s = 4 * Second; s + 4800 <= 12 * Second; s += 4800 )
            {
                double m = 0.0, d = 0.0;
                for ( size_t i = s; i < s + 4800; ++i )
                {
                    const double l = a[2 * i], rr = a[2 * i + 1];
                    m += ( l + rr ) * ( l + rr );
                    d += ( l - rr ) * ( l - rr );
                }
                r.push_back( 10.0 * std::log10( std::max( d, 1e-30 ) / std::max( m, 1e-30 ) ) );
            }
            double mean = 0.0, sq = 0.0;
            for ( double x : r ) mean += x;
            mean /= std::max<size_t>( 1, r.size() );
            for ( double x : r ) sq += ( x - mean ) * ( x - mean );
            swing = std::sqrt( sq / std::max<size_t>( 1, r.size() ) );
            return true;
        };
        double     peak = 0.0, before = 0.0, swing = 0.0, peak0 = 0.0, before0 = 0.0, swing0 = 0.0;
        const bool ran = play( 1.0f, peak, before, swing ) && play( 0.0f, peak0, before0, swing0 );
        check( ran && peak > before + 20.0 && peak > peak0 + 20.0 && swing * swing - swing0 * swing0 > 1.5 &&
                   loudest < -6.0,
               "merger: the inspiral swings the field's width, the ringdown rings in the bass",
               fmt( "70 Hz at its height %.1f dB, before %.1f, without a merger %.1f; the width's swing %.2f dB, "
                    "without %.2f; the loudest sample %.1f dBFS",
                    peak, before, peak0, swing, swing0, loudest ) );
    }

    // 103. Redshift hall (Phase 33): a chord into the modal hall and let go; with Redshift the tail sinks -- three
    //      seconds on, its power lies lower than without.
    if ( wanted( 103, "Redshift hall (Phase 33)" ) )
    {
        auto tail = [&]( float red )
        {
            auto    held = std::make_unique<Engine>();   // on the heap: main's frame holds enough of them
            Engine &e = *held;
            quietEffects( e );
            e.setParam( ParamIdE::MODAL_LEVEL, 1.0f );
            e.setParam( ParamIdE::MODAL_DECAY, 12.0f );
            e.setParam( ParamIdE::REDSHIFT, red );
            e.setParam( ParamIdE::REDSHIFT_TIME, 2.0f );
            e.setParam( ParamIdE::RELEASE, 0.2f );
            if ( !openOffline( e, false, 103 ) ) return 0.0;
            for ( int note : { 60, 64, 67, 72 } ) e.noteOn( note, 1.0f, 0 );
            (void)render( e, 0.6 );
            for ( int note : { 60, 64, 67, 72 } ) e.noteOff( note, 0 );
            const std::vector<float> a = render( e, 5.0 );
            // the power-weighted mean octave of the tail, 3 .. 5 s, over a comb of tones every sixth of an octave
            double w = 0.0, sum = 0.0;
            for ( double oct = 0.0; oct <= 7.0; oct += 1.0 / 6.0 )
            {
                const double p = std::pow( 10.0, 0.1 * toneDb( a, 3 * Second, 5 * Second, 60.0 * std::exp2( oct ) ) );
                w += p;
                sum += p * oct;
            }
            return w > 0.0 ? sum / w : 0.0;
        };
        const double plain = tail( 0.0f ), sunk = tail( 1.0f );
        check( sunk < plain - 0.7, "redshift hall: the tail sinks as it dies",
               fmt( "the tail's centre %.2f octaves over 60 Hz with Redshift, %.2f without", sunk, plain ) );
    }

    // 104. Scintillation (Phase 34): a note held, rendered twice alike but for the screen; its harmonics' levels in
    //      half seconds differ between the two by the screen's patches -- by several decibels, back and forth -- and
    //      on the whole stay as loud.
    if ( wanted( 104, "Scintillation (Phase 34)" ) )
    {
        auto levels = [&]( float scint, std::vector<double> &db )
        {
            auto    held = std::make_unique<Engine>();   // on the heap: main's frame holds enough of them
            Engine &e = *held;
            quietEffects( e );
            e.setParam( ParamIdE::MOTION_DEPTH, 0.0f );
            e.setParam( ParamIdE::SHIMMER, 0.0f );
            e.setParam( ParamIdE::SCINTILLATION, scint );
            e.setParam( ParamIdE::SCINT_STRENGTH, 0.8f );
            e.setParam( ParamIdE::SCINT_SPEED, 1.0f );
            if ( !openOffline( e, false, 104 ) ) return false;
            e.noteOn( 57, 1.0f, 0 );
            (void)render( e, 10.0 );   // the screen's means settle
            const std::vector<float> a = render( e, 12.0 );
            const double             f0 = e.noteHz( 57 );
            for ( int h : { 2, 3, 5, 8, 12 } )
                for ( size_t s = 0; s + 24000 <= a.size() / 2; s += 24000 )
                    db.push_back( toneDb( a, s, s + 24000, f0 * h ) );
            return true;
        };
        std::vector<double> plain, twinkle;
        const bool          ran = levels( 0.0f, plain ) && levels( 1.0f, twinkle ) && plain.size() == twinkle.size();
        double              mean = 0.0, sq = 0.0;
        for ( size_t k = 0; ran && k < plain.size(); ++k ) mean += twinkle[k] - plain[k];
        mean /= std::max<size_t>( 1, plain.size() );
        for ( size_t k = 0; ran && k < plain.size(); ++k )
            sq += ( twinkle[k] - plain[k] - mean ) * ( twinkle[k] - plain[k] - mean );
        const double spread = std::sqrt( sq / std::max<size_t>( 1, plain.size() ) );
        check( ran && spread > 3.0 && mean > -5.0, "scintillation: the harmonics twinkle through the screen",
               fmt( "with the screen against without: %.1f dB back and forth, %+.1f dB on the whole", spread, mean ) );
    }

    // 105. Lines (Phase 34): A2 with Lines: the eleventh harmonic's place is empty and Balmer alpha (11.36 times the
    //      lowest line, Pfund alpha, on the note) sounds; without, the other way round.
    if ( wanted( 105, "Lines (Phase 34)" ) )
    {
        auto at = [&]( float lines, double &balmer, double &eleventh )
        {
            auto    held = std::make_unique<Engine>();
            Engine &e = *held;
            quietEffects( e );
            e.setParam( ParamIdE::MOTION_DEPTH, 0.0f );
            e.setParam( ParamIdE::LINES, lines );
            e.setParam( ParamIdE::TILT, 0.5f );
            if ( !openOffline( e, false, 105 ) ) return false;
            e.noteOn( 45, 1.0f, 0 );
            (void)render( e, 1.0 );
            const std::vector<float> a = render( e, 4.0 );
            const double             f0 = e.noteHz( 45 );
            const double             ratio = ( 1.0 / 4.0 - 1.0 / 9.0 ) / ( 1.0 / 25.0 - 1.0 / 36.0 );
            balmer = toneDb( a, 0, a.size() / 2, f0 * ratio );
            eleventh = toneDb( a, 0, a.size() / 2, f0 * 11.0 );
            return true;
        };
        double     b1 = 0.0, e1 = 0.0, b0 = 0.0, e0 = 0.0;
        const bool ran = at( 1.0f, b1, e1 ) && at( 0.0f, b0, e0 );
        check(
            ran && b1 > e1 + 10.0 && e0 > b0 + 10.0, "lines: the harmonics on hydrogen's lines",
            fmt( "Balmer alpha against the 11th harmonic: %+.1f dB with Lines, %+.1f dB without", b1 - e1, b0 - e0 ) );
    }

    // 106. Absorption (Phase 34): a band of air round 440 Hz; with Absorption, Balmer alpha's place (on the root, D) is
    //      dark against the air beside it.
    if ( wanted( 106, "Absorption (Phase 34)" ) )
    {
        auto dip = [&]( float absorb )
        {
            auto    held = std::make_unique<Engine>();
            Engine &e = *held;
            quietEffects( e );
            e.setParam( ParamIdE::AIR, 1.0f );
            e.setParam( ParamIdE::AIR_CENTER, 4.0f );
            e.setParam( ParamIdE::AIR_WIDTH, 2400.0f );
            e.setParam( ParamIdE::AIR_JITTER, 0.5f );   // the air's flicker slow: fast, its FM would smear the line
            e.setParam( ParamIdE::ABSORPTION, absorb );
            e.setParam( ParamIdE::LINE_HEAT, 0.3f );
            if ( !openOffline( e, false, 106 ) ) return 0.0;
            e.noteOn( 45, 1.0f, 0 );
            (void)render( e, 1.0 );
            const std::vector<float> a = render( e, 6.0 );
            const double             line = e.noteHz( 26 ) * ( 1.0 / 4.0 - 1.0 / 9.0 ) / ( 1.0 / 25.0 - 1.0 / 36.0 );
            double on = 0.0, off = 0.0;   // across the line (its half width some 2 Hz), and as wide beside it
            for ( int k = -8; k <= 8; ++k )
            {
                on += std::pow( 10.0, 0.1 * toneDb( a, 0, a.size() / 2, line + 0.2 * k ) );
                off += std::pow( 10.0, 0.1 * toneDb( a, 0, a.size() / 2, line * 1.1 + 0.2 * k ) );
            }
            return 10.0 * std::log10( std::max( on, 1e-30 ) / std::max( off, 1e-30 ) );
        };
        const double clear = dip( 0.0f ), dark = dip( 1.0f );
        check( dark < clear - 8.0, "absorption: a dark line at Balmer alpha",
               fmt( "the line's place against the air beside it: %+.1f dB with Absorption, %+.1f dB without", dark,
                    clear ) );
    }

    // 107. Wreck (Phase 34): struck sixty times a minute, a hull rings at its modes -- its lowest eight stand far over
    //      the gaps between them.
    if ( wanted( 107, "Wreck (Phase 34)" ) )
    {
        auto    held = std::make_unique<Engine>();
        Engine &e = *held;
        quietEffects( e );
        e.setParam( ParamIdE::WRECK, 1.0f );
        e.setParam( ParamIdE::WRECK_SHAPE, 0.0f );
        e.setParam( ParamIdE::WRECK_SIZE, 0.0f );
        e.setParam( ParamIdE::WRECK_HITS, 60.0f );
        e.setParam( ParamIdE::WRECK_SNAP, 0.0f );
        if ( !openOffline( e, false, 107 ) ) return 1;
        const std::vector<float> a = render( e, 12.0 );
        const double             f1 = e.noteHz( 38 );   // the root, D2: the lowest mode at Size 0
        const double             ratios[8] = { 1.0, 1.30829, 1.92036, 2.08520, 2.15744, 2.34476, 2.67375, 2.80016 };
        double                   on = 0.0, off = 0.0;
        for ( int k = 0; k < 8; ++k )
        {
            on += std::pow( 10.0, 0.1 * toneDb( a, 0, a.size() / 2, f1 * ratios[k] ) );
            off += std::pow( 10.0, 0.1 * toneDb( a, 0, a.size() / 2, f1 * ratios[k] * 1.015 ) );
        }
        const double ratio = 10.0 * std::log10( std::max( on, 1e-30 ) / std::max( off, 1e-30 ) );
        check( ratio > 10.0 && rmsDb( a, 0, a.size() / 2 ) > -60.0, "wreck: a hull rings at its modes",
               fmt( "its lowest eight modes %.1f dB over the gaps; the wreck %.1f dBFS", ratio,
                    rmsDb( a, 0, a.size() / 2 ) ) );
    }

    // 108. Deep channel (Phase 34): a short note across 800 km of ocean comes back as a swell -- the arrivals spread over
    //      seconds, the loudest late -- and it ends at once.
    if ( wanted( 108, "Deep channel (Phase 34)" ) )
    {
        auto    held = std::make_unique<Engine>();
        Engine &e = *held;
        quietEffects( e );
        e.setParam( ParamIdE::SOFAR, 1.0f );
        e.setParam( ParamIdE::SOFAR_RANGE, 800.0f );
        e.setParam( ParamIdE::SOFAR_DEPTH, 0.3f );
        e.setParam( ParamIdE::ATTACK, 0.01f );
        e.setParam( ParamIdE::RELEASE, 0.1f );
        if ( !openOffline( e, false, 108 ) ) return 1;
        e.noteOn( 50, 1.0f, 0 );
        const std::vector<float> a = render( e, 0.2 );
        e.noteOff( 50, 0 );
        const std::vector<float> b = render( e, 12.0 );
        // tenths of a second after the note has died (0.5 s on)
        double loud = -200.0, at = 0.0, early = -200.0, last = 0.0;
        for ( size_t s = static_cast<size_t>( 0.3 * Second ); s + 4800 <= b.size() / 2; s += 4800 )
        {
            const double db = rmsDb( b, s, s + 4800 ), t = static_cast<double>( s ) / Rate + 0.2;
            if ( db > loud )
            {
                loud = db;
                at = t;
            }
            if ( t < 1.0 ) early = std::max( early, db );
            if ( db > loud - 30.0 ) last = t;
        }
        check(
            !a.empty() && at > 1.0 && loud > early + 3.0 && last - at < 1.5,
            "deep channel: a note comes back as a swell that ends at once",
            fmt( "the loudest arrival %.1f s after the note (%.1f dBFS), %.1f dB over the first second's; 30 dB down "
                 "%.1f s later",
                 at, loud, loud - early, last - at ) );
    }

    // 109. Magnetosphere (Phase 35): whistlers fall -- the loudest pitch from one twentieth of a second to the next goes
    //      down far more often than up --, and the dawn chorus rises.
    if ( wanted( 109, "Magnetosphere (Phase 35)" ) )
    {
        // the share of steps, between neighbouring 50 ms windows that both sound, where the loudest pitch (on a grid
        // of sixths of an octave, 200 Hz .. 10 kHz) falls, and where it rises
        auto glide = [&]( float whistlers, float dawn, double &down, double &up )
        {
            auto    held = std::make_unique<Engine>();   // on the heap: main's frame holds enough of them
            Engine &e = *held;
            quietEffects( e );
            e.setParam( ParamIdE::MAGNETO, 1.0f );
            e.setParam( ParamIdE::WHISTLERS, whistlers );
            e.setParam( ParamIdE::WHISTLER_DISPERSION, 50.0f );
            e.setParam( ParamIdE::DAWN_CHORUS, dawn );
            e.setParam( ParamIdE::HISS, 0.0f );
            if ( !openOffline( e, false, 109 ) ) return false;
            const std::vector<float> a = render( e, 40.0 );
            std::vector<int>         peak;
            for ( size_t s = 0; s + 2400 <= a.size() / 2; s += 2400 )
            {
                if ( rmsDb( a, s, s + 2400 ) < -80.0 )
                {
                    peak.push_back( -1 );
                    continue;
                }
                int    best = 0;
                double most = -1e9;
                for ( int k = 0; k <= 34; ++k )
                {
                    const double db = toneDb( a, s, s + 2400, 200.0 * std::exp2( k / 6.0 ) );
                    if ( db > most )
                    {
                        most = db;
                        best = k;
                    }
                }
                peak.push_back( best );
            }
            int fall = 0, rise = 0, steps = 0;
            for ( size_t k = 1; k < peak.size(); ++k )
            {
                if ( peak[k] < 0 || peak[k - 1] < 0 ) continue;
                ++steps;
                if ( peak[k] < peak[k - 1] ) ++fall;
                if ( peak[k] > peak[k - 1] ) ++rise;
            }
            down = steps > 0 ? static_cast<double>( fall ) / steps : 0.0;
            up = steps > 0 ? static_cast<double>( rise ) / steps : 0.0;
            return steps > 20;
        };
        double     wDown = 0.0, wUp = 0.0, cDown = 0.0, cUp = 0.0;
        const bool ran =
            glide( 8.0f, 0.0f, wDown, wUp ) && glide( 0.0f, 1.0f, cDown, cUp );   // few whistlers: seldom two at once
        check(
            ran && wDown > 2.0 * wUp && cUp > 2.0 * cDown, "magnetosphere: whistlers fall, the dawn chorus rises",
            fmt( "whistlers: the loudest pitch falls in %.0f %% of the steps, rises in %.0f %%; the chorus: rises in "
                 "%.0f %%, falls in %.0f %%",
                 100.0 * wDown, 100.0 * wUp, 100.0 * cUp, 100.0 * cDown ) );
    }

    // 110. Throat (Phase 35): one throat on D2; with Kargyraa an octave below sounds; its vowel i has a second formant
    //      far up, u not.
    if ( wanted( 110, "Throat (Phase 35)" ) )
    {
        auto sing = [&]( float sub, float vowel, double &below, double &centre )
        {
            auto    held = std::make_unique<Engine>();
            Engine &e = *held;
            quietEffects( e );
            e.setParam( ParamIdE::THROAT, 1.0f );
            e.setParam( ParamIdE::THROAT_VOICES, 1.0f );
            e.setParam( ParamIdE::THROAT_SIZE, 30.0f );
            e.setParam( ParamIdE::THROAT_SUB, sub );
            e.setParam( ParamIdE::THROAT_VOWEL, vowel );
            if ( !openOffline( e, false, 110 ) ) return false;
            (void)render( e, 2.0 );
            const std::vector<float> a = render( e, 6.0 );
            const double             f0 = e.noteHz( 38 );
            below = toneDb( a, 0, a.size() / 2, f0 * 0.5 ) - toneDb( a, 0, a.size() / 2, f0 );
            // the second formant's region (1 .. 2.5 kHz) against the first's (150 .. 600 Hz), over the harmonics
            double hi = 0.0, lo = 0.0;
            for ( int h = 1; h <= 60; ++h )
            {
                const double f = f0 * h, p = std::pow( 10.0, 0.1 * toneDb( a, 0, a.size() / 2, f ) );
                if ( f >= 1000.0 && f <= 2500.0 ) hi += p;
                if ( f >= 150.0 && f <= 600.0 ) lo += p;
            }
            centre = 10.0 * std::log10( std::max( hi, 1e-30 ) / std::max( lo, 1e-30 ) );
            return rmsDb( a, 0, a.size() / 2 ) > -60.0;
        };
        double     subOn = 0.0, subOff = 0.0, cU = 0.0, cI = 0.0, dummy = 0.0;
        const bool ran = sing( 1.0f, 0.2f, subOn, dummy ) && sing( 0.0f, 0.2f, subOff, dummy ) &&
                         sing( 0.0f, 0.0f, dummy, cU ) && sing( 0.0f, 1.0f, dummy, cI );
        check( ran && subOn > subOff + 15.0 && cI > cU + 6.0, "throat: kargyraa an octave below, the vowels apart",
               fmt( "f0 / 2 against f0: %+.1f dB with Kargyraa, %+.1f dB without; 1 .. 2.5 kHz against 150 .. 600 Hz: "
                    "i %+.1f dB, u %+.1f dB",
                    subOn, subOff, cI, cU ) );
    }

    // 111. The time mirror stays bounded (Phase 36): the conductor playing into a wave room whose walls take little,
    //      the mirror at its fullest -- the loop that drove 44 of 48 mirror presets to full scale within a minute --
    //      sounds after 40 seconds within a few dB of the same room without the mirror, never near full scale.
    if ( wanted( 111, "The time mirror stays bounded (Phase 36)" ) )
    {
        auto play = [&]( float mirror, double &early, double &late, double &peakDb )
        {
            auto    held = std::make_unique<Engine>();
            Engine &e = *held;
            quietEffects( e );
            e.setParam( ParamIdE::WAVE_ROOM, 1.0f );
            e.setParam( ParamIdE::ROOM_ABSORB, 0.1f );
            e.setParam( ParamIdE::MIRROR, mirror );
            e.setParam( ParamIdE::MIRROR_TIME, 2.0f );
            if ( !openOffline( e, true, 111 ) ) return false;
            e.requestFill();
            const std::vector<float> a = render( e, 10.0 );
            (void)render( e, 30.0 );
            const std::vector<float> b = render( e, 10.0 );
            early = rmsDb( a, 0, a.size() / 2 );
            late = rmsDb( b, 0, b.size() / 2 );
            double peak = 0.0;
            for ( float v : b ) peak = std::max( peak, static_cast<double>( std::fabs( v ) ) );
            peakDb = 20.0 * std::log10( std::max( peak, 1e-12 ) );
            return true;
        };
        double     early = -200.0, late = -200.0, peak = 0.0, early0 = -200.0, late0 = -200.0, peak0 = 0.0;
        const bool ran = play( 1.0f, early, late, peak ) && play( 0.0f, early0, late0, peak0 );
        // peak under -2 dBFS (-3 until 30.11.2026: with the conductors' notes lower, M35, the room's peak stood at
        // -3.0 with and without the mirror alike -- the mirror is not what the margin guards against)
        check( ran && std::fabs( late - late0 ) < 6.0 && late < early + 6.0 && peak < -2.0,
               "time mirror: bounded with the conductor playing",
               fmt( "with the mirror %.1f dBFS the first 10 s, %.1f at 40 .. 50 s (peak %.1f); without %.1f, %.1f",
                    early, late, peak, early0, late0 ) );
    }

    // 112. The panic (11.11.2026): with the conductor playing into the halls, the echoes, the modal hall and a wave
    //      room, a panic makes the output digital silence within two blocks and keeps it so; woken with the conductor
    //      off nothing rings on (the tails were emptied, not only gated); a played note wakes it by itself; and All
    //      Sound Off silences as deep but plays on.
    if ( wanted( 112, "The panic (11.11.2026)" ) )
    {
        auto    held = std::make_unique<Engine>();
        Engine &e = *held;
        e.setParam( ParamIdE::MODAL_LEVEL, 0.8f );
        e.setParam( ParamIdE::DELAY_MIX, 0.6f );
        e.setParam( ParamIdE::WAVE_ROOM, 1.0f );
        e.setParam( ParamIdE::ROOM_ABSORB, 0.1f );
        e.setParam( ParamIdE::BLOOM, 0.6f );
        if ( !openOffline( e, true, 112 ) ) return 1;
        auto peakOf = []( const std::vector<float> &lr, size_t fromFrame )
        {
            float p = 0.0f;
            for ( size_t i = fromFrame * 2; i < lr.size(); ++i ) p = std::max( p, std::fabs( lr[i] ) );
            return p;
        };
        e.requestFill();
        const std::vector<float> before = render( e, 12.0 );
        const double             loud = rmsDb( before, before.size() / 4, before.size() / 2 );
        // the panic: silence from the third block on (the block it came in fades, a host block of slack), and held
        e.panic();
        const std::vector<float> after = render( e, 3.0 );
        const float              leak = peakOf( after, 768 );
        const bool               holds = e.halted() && e.soundingVoices() == 0;
        // woken with the conductors off: nothing may ring on
        e.setParam( ParamIdE::BRAIN_ON, 0.0f );
        e.resume();
        const std::vector<float> woken = render( e, 2.0 );
        const double             rest = rmsDb( woken, 0, woken.size() / 2 );
        const bool               awake = !e.halted();
        // a panic again, then a played note: it wakes the instrument and sounds
        e.panic();
        (void)render( e, 0.5 );
        const bool heldAgain = e.halted();
        e.noteOn( 62, 0.8f, 0 );
        const std::vector<float> played = render( e, 8.0 );
        const double             note = rmsDb( played, played.size() / 4, played.size() / 2 );
        const bool               byNote = !e.halted() && e.soundingFrom( 0 ) == 1;
        // All Sound Off: the note and the tails gone at once, nothing held, the next note sounds. (It is an event
        // on the timeline as a note is, so it takes effect the engine's latency after the call: a tenth of a
        // second is left out.)
        e.allSoundOff( 0 );
        const std::vector<float> hushed = render( e, 0.5 );
        const double             gone = rmsDb( hushed, 4800, hushed.size() / 2 );
        const bool               open = !e.halted() && e.soundingVoices() == 0;
        e.noteOn( 62, 0.8f, 0 );
        const std::vector<float> again = render( e, 8.0 );
        const double             back = rmsDb( again, again.size() / 4, again.size() / 2 );
        check( loud > -50.0 && leak == 0.0f && holds && awake && rest < -100.0 && heldAgain && byNote && note > -60.0 &&
                   open && gone < note - 60.0 && back > note - 6.0,
               "panic: silent at once and held, the tails emptied, a note wakes it; All Sound Off plays on",
               fmt( "%.1f dBFS before, peak %.1e held, %.1f dBFS woken without the conductor; a note %.1f dBFS, "
                    "%.1f after All Sound Off, %.1f played again (%d %d %d %d %d)",
                    loud, static_cast<double>( leak ), rest, note, gone, back, holds ? 1 : 0, awake ? 1 : 0,
                    heldAgain ? 1 : 0, byNote ? 1 : 0, open ? 1 : 0 ) );
    }

    // 115. The two conductors hear each other (19.11.2026): the second on the fifth, both in Free mode with chords
    //      of their own, three seeds of ten minutes. The share of the time a note of one stands a semitone, a major
    //      seventh or a tritone from a note of the other (within two octaves) is small. Before, they shared the root
    //      and nothing else: 46 % of the time; now none.
    if ( wanted( 115, "The two conductors hear each other (19.11.2026)" ) )
    {
        int rubbing = 0, both = 0;
        for ( std::uint64_t seed : { 1151u, 1152u, 1153u } )
        {
            auto    held = std::make_unique<Engine>();
            Engine &e = *held;
            e.setParam( ParamIdE::AUTO_MODE, 0.0f );   // Free
            e.setParam( ParamIdE::BRAIN_RATE, 20.0f );
            e.setParam( ParamIdE::BRAIN_DENSITY, 3.0f );
            e.setParam( ParamIdE::BRAIN2_ON, 1.0f );
            e.setParam( ParamIdE::BRAIN2_INTERVAL, 7.0f );
            e.setParam( ParamIdE::BRAIN2_DENSITY, 2.0f );
            e.setParam( ParamIdE::BRAIN2_RATE, 15.0f );
            if ( !openOffline( e, true, seed ) ) return 1;
            e.requestFill();
            for ( int s = 0; s < 600; ++s )
            {
                (void)render( e, 1.0 );
                if ( s < 30 ) continue;   // the chords fill first
                ++both;
                if ( e.conductorsRubbing() > 0 ) ++rubbing;
            }
        }
        const double share = 100.0 * rubbing / std::max( both, 1 );
        check( share < 5.0, "conductors: the two hear each other and seldom rub",
               fmt( "%.1f %% of %d seconds with a semitone, a major seventh or a tritone across them", share, both ) );
    }

    // 116. A conductor hears its own notes (19.11.2026): Free mode weighed a candidate against the root alone, so a
    //      conductor set strictly consonant could still put a note a semitone beside one of its own. Consonance at
    //      0.95, three notes, three seeds of ten minutes: the share of the time with a minor second or a minor ninth
    //      among its own notes is small. Before: 9.6 %; now none.
    if ( wanted( 116, "A conductor hears its own notes (19.11.2026)" ) )
    {
        int rubbing = 0, chords = 0;
        for ( std::uint64_t seed : { 1161u, 1162u, 1163u } )
        {
            auto    held = std::make_unique<Engine>();
            Engine &e = *held;
            e.setParam( ParamIdE::AUTO_MODE, 0.0f );   // Free
            e.setParam( ParamIdE::BRAIN_RATE, 12.0f );
            e.setParam( ParamIdE::BRAIN_DENSITY, 3.0f );
            e.setParam( ParamIdE::BRAIN_CONSONANCE, 0.95f );
            if ( !openOffline( e, true, seed ) ) return 1;
            e.requestFill();
            for ( int s = 0; s < 600; ++s )
            {
                (void)render( e, 1.0 );
                if ( s < 30 ) continue;
                ++chords;
                if ( e.conductorRubbingItself() > 0 ) ++rubbing;
            }
        }
        const double share = 100.0 * rubbing / std::max( chords, 1 );
        check( share < 3.0, "conductor: a minor second among its own notes is rare when it is set consonant",
               fmt( "%.1f %% of %d seconds with a minor second or ninth among the conductor's notes", share, chords ) );
    }

    // 118. An exchange is a move (20.11.2026). Chords mode replaces one voice by the note that sits best within Voice
    //      Lead of it, and the note being replaced was barred by its key alone. In a just scale whose keys snap the
    //      neighbouring key can play the same pitch -- in JI 7-limit on C# key 50 is 138.75 Hz beside 49's 138.59,
    //      two cents -- and being the smallest move it won: the old voice let go and the same note struck again
    //      (Breathy Flute: three of its first three exchanges). JI 7-limit on C and on C#, the chord moving every
    //      eight seconds: no note begins within 25 cents of the one let go at that instant.
    if ( wanted( 118, "An exchange is a move (20.11.2026)" ) )
    {
        static double offAt = -1.0, offHz = 0.0;
        static int    exchanges = 0, same = 0;
        exchanges = same = 0;
        Engine::M_NoteTrace = []( double t, int, int source, bool on, double hz )
        {
            if ( source != 1 ) return;
            if ( !on )
            {
                offAt = t;
                offHz = hz;
                return;
            }
            if ( offAt >= 0.0 && t - offAt < 0.05 )
            {
                ++exchanges;
                if ( std::fabs( 1200.0 * std::log2( hz / offHz ) ) < 25.0 ) ++same;
            }
        };
        bool opened = true;
        for ( int root : { 0, 1 } )
        {
            auto    held = std::make_unique<Engine>();
            Engine &e = *held;
            offAt = -1.0;
            e.setParam( ParamIdE::SCALE, 3.0f );   // JI 7-limit
            e.setParam( ParamIdE::ROOT_NOTE, static_cast<float>( root ) );
            e.setParam( ParamIdE::AUTO_MODE, 1.0f );
            e.setParam( ParamIdE::AUTO_RATE, 8.0f );
            opened = opened && openOffline( e, true, static_cast<std::uint64_t>( 1180 + root ) );
            if ( !opened ) break;
            e.requestFill();
            (void)render( e, 240.0 );
        }
        Engine::M_NoteTrace = nullptr;
        if ( !opened ) return 1;
        check( exchanges > 30 && same == 0, "conductor: an exchange in Chords mode never lands on the pitch it replaces",
               fmt( "%d exchanges, %d of them within 25 cents of the note let go", exchanges, same ) );
    }

    // 119. The audit (20.11.2026): Engine::auditConductor plays, without the card, the notes a render plays -- both
    //      conductors and the foundation, note for note and sample for sample. A preset with the second conductor,
    //      two minutes; what the render logs after the audit's end is left out.
    if ( wanted( 119, "The audit plays what the render plays (20.11.2026)" ) )
    {
        using Note = std::array<long long, 4>;   // the sample, the source, on, the note
        static std::vector<Note> heard;
        heard.clear();
        Engine::M_NoteTrace = []( double t, int note, int source, bool on, double )
        { heard.push_back( { std::llround( t * Rate ), source, on ? 1 : 0, note } ); };
        const int index = findPreset( "Crimson Giant" );
        bool      opened = index >= 0;
        if ( opened )
        {
            auto e = std::make_unique<Engine>();
            e->loadPreset( index );
            // dense on their own (29.11.2026: the figures, which had filled the minute, are gone): short attacks, so
            // the holds (at least the attack and 4 s) are short, and a decision every two seconds
            e->setParam( ParamIdE::ATTACK, 0.3f );
            e->setParam( ParamIdE::BRAIN_HOLD_MIN, 5.0f );
            e->setParam( ParamIdE::BRAIN_HOLD_MAX, 6.0f );
            e->setParam( ParamIdE::BRAIN_RATE, 2.0f );
            e->setParam( ParamIdE::AUTO_RATE, 2.0f );
            e->setParam( ParamIdE::AUTO_MODE, 0.0f );   // Free: a note at every decision
            opened = openOffline( *e, true );
            if ( opened ) (void)render( *e, 120.0 );
        }
        Engine::M_NoteTrace = nullptr;
        if ( !opened ) return 1;
        std::vector<Note> audited;
        {
            auto e = std::make_unique<Engine>();
            e->loadPreset( index );
            // dense on their own (29.11.2026: the figures, which had filled the minute, are gone): short attacks, so
            // the holds (at least the attack and 4 s) are short, and a decision every two seconds
            e->setParam( ParamIdE::ATTACK, 0.3f );
            e->setParam( ParamIdE::BRAIN_HOLD_MIN, 5.0f );
            e->setParam( ParamIdE::BRAIN_HOLD_MAX, 6.0f );
            e->setParam( ParamIdE::BRAIN_RATE, 2.0f );
            e->setParam( ParamIdE::AUTO_RATE, 2.0f );
            e->setParam( ParamIdE::AUTO_MODE, 0.0f );   // Free: a note at every decision
            e->setParam( ParamIdE::BRAIN_ON, 1.0f );
            EngineConfig c;
            c.m_maxHostBlock = 256;
            c.m_realtimeGpuClass = false;
            c.m_seed = 0x5EEDu;
            e->auditConductor(
                120.0, c, c.m_gpuBlock / c.m_sampleRate, 0,
                [&]( const Engine::AuditNote &n )
                { audited.push_back( { std::llround( n.m_seconds * Rate ), n.m_source, n.m_on ? 1 : 0, n.m_note } ); },
                {} );
        }
        const long long end = 119 * Second;
        std::erase_if( heard, [end]( const Note &n ) { return n[0] >= end; } );
        std::erase_if( audited, [end]( const Note &n ) { return n[0] >= end; } );
        int sources[6] = {};
        for ( const Note &n : heard ) ++sources[std::clamp<long long>( n[1], 0, 5 )];
        check( heard.size() > 15 && heard == audited && sources[2] > 0,
               "audit: the conductors without the card, note for note",
               fmt( "render %zu notes (conductor %d, brain 2 %d, foundation %d), audit %zu", heard.size(), sources[1],
                    sources[2], sources[4], audited.size() ) );
    }

    // 120. A pitch is one voice (20.11.2026, plan A4, as Noctuary 5eca327 and 444c05d): in a scale whose keys snap,
    //      the neighbouring key mostly plays a pitch 2 to 10 cents beside the one held, and the conductor took it as
    //      a second voice -- two voices beating, the same note struck again. Nor may one conductor take the pitch the
    //      other still sounds out of an exchange's Overlap. JI Major, JI Minor and JI 7-limit, Free and Chords, two
    //      roots, both conductors, a quarter of an hour each, and the five presets of the music audit's golden sample
    //      that did it most (62 of their onsets at cd1bad8), an hour each -- on the audit's clock (no card).
    if ( wanted( 120, "A pitch is one voice (20.11.2026)" ) )
    {
        int ons = 0, unison = 0, doubled = 0;
        // Twelve made for it, and the five presets of the music audit's sample that did it most (an hour each).
        static const char *const Worst[] = { "Satellite Circuit", "Marble Cloister", "Remote Spacetime Wave",
                                             "Hollow-Hulled Airlock", "F-Layer Sky Mirror" };
        for ( int setup = 0; setup < 17; ++setup )
                {
                    auto         e = std::make_unique<Engine>();
                    EngineConfig c;
                    double       seconds = 900.0;
                    if ( setup < 12 )
                    {
                        const int scale = 1 + setup / 4, mode = ( setup / 2 ) % 2, root = setup % 2 ? 9 : 0;
                        e->setParam( ParamIdE::SCALE, static_cast<float>( scale ) );   // JI Major, Minor, 7-limit
                        e->setParam( ParamIdE::ROOT_NOTE, static_cast<float>( root ) );
                        e->setParam( ParamIdE::AUTO_MODE, static_cast<float>( mode ) );
                        e->setParam( ParamIdE::AUTO_RATE, 10.0f );
                        e->setParam( ParamIdE::BRAIN_RATE, 6.0f );
                        e->setParam( ParamIdE::BRAIN_DENSITY, 6.0f );
                        e->setParam( ParamIdE::BRAIN2_ON, 1.0f );
                        e->setParam( ParamIdE::BRAIN2_RATE, 12.0f );
                        e->setParam( ParamIdE::BRAIN2_INTERVAL, 0.0f );
                        c.m_seed = static_cast<std::uint64_t>( 1200 + setup );
                    }
                    else
                    {
                        const int index = findPreset( Worst[setup - 12] );
                        if ( index < 0 ) continue;
                        e->loadPreset( index );
                        seconds = 3600.0;
                    }
                    std::vector<std::pair<int, double>> held[3];   // per conductor: (key, Hz) sounding
                    e->auditConductor(
                        seconds, c, c.m_gpuBlock / c.m_sampleRate, 1,
                        [&]( const Engine::AuditNote &n )
                        {
                            if ( n.m_source != 1 && n.m_source != 2 ) return;
                            auto &own = held[n.m_source];
                            if ( !n.m_on )
                            {
                                for ( size_t i = 0; i < own.size(); ++i )
                                    if ( own[i].first == n.m_note )
                                    {
                                        own.erase( own.begin() + static_cast<std::ptrdiff_t>( i ) );
                                        break;
                                    }
                                return;
                            }
                            ++ons;
                            auto within = [&]( const std::vector<std::pair<int, double>> &v )
                            {
                                for ( const auto &h : v )
                                    if ( std::fabs( 1200.0 * std::log2( n.m_hz / h.second ) ) < 25.0 ) return true;
                                return false;
                            };
                            unison += within( own ) ? 1 : 0;
                            doubled += within( held[3 - n.m_source] ) ? 1 : 0;
                            own.emplace_back( n.m_note, n.m_hz );
                        },
                        {} );
                }
        check( ons > 600 && unison == 0 && doubled == 0, "conductors: a pitch held is never struck as a second voice",
               fmt( "%d onsets; %d within 25 cents of a pitch the same conductor holds, %d of one the other holds", ons,
                    unison, doubled ) );
    }

    // 121. The ticker tells what was played (20.11.2026, the open point of E1): the panel's list of the last notes
    //      (Engine::recentNotes, a ring of atomics the render thread fills) against what Engine::M_NoteTrace saw in the
    //      same render -- a preset with both conductors, read after 15 s and after a minute. The newest TickerSize
    //      notes of the conductors, newest first: the same source, key, onset or release, and time to the millisecond.
    if ( wanted( 121, "The ticker tells what was played (20.11.2026)" ) )
    {
        using Note = std::array<long long, 4>;   // milliseconds, the source, on, the note
        static std::vector<Note> traced;
        traced.clear();
        Engine::M_NoteTrace = []( double t, int note, int source, bool on, double )
        {
            if ( source == 1 || source == 2 )
                traced.push_back( { std::llround( t * 1000.0 ), source, on ? 1 : 0, note } );
        };
        const int index = findPreset( "Crimson Giant" );
        bool      opened = index >= 0;
        auto      e = std::make_unique<Engine>();
        if ( opened )
        {
            e->loadPreset( index );
            // dense on their own (29.11.2026: the figures, which had filled the minute, are gone): short attacks, so
            // the holds (at least the attack and 4 s) are short, and a decision every two seconds
            e->setParam( ParamIdE::ATTACK, 0.3f );
            e->setParam( ParamIdE::BRAIN_HOLD_MIN, 5.0f );
            e->setParam( ParamIdE::BRAIN_HOLD_MAX, 6.0f );
            e->setParam( ParamIdE::BRAIN_RATE, 2.0f );
            e->setParam( ParamIdE::AUTO_RATE, 2.0f );
            e->setParam( ParamIdE::AUTO_MODE, 0.0f );   // Free: a note at every decision
            // the conductors as dense as before Form and Answer (27.11.2026): the ring fills within the first minute
            e->setParam( ParamIdE::PIECE_FORM, 0.0f );
            e->setParam( ParamIdE::BRAIN2_ANSWER, 0.0f );
            opened = openOffline( *e, true );
        }
        if ( !opened ) Engine::M_NoteTrace = nullptr;
        if ( !opened ) return 1;
        // Read twice: after 15 s (the conductors' chord among the last notes) and after a minute.
        int shown = 0, same = 0, compared = 0, expected = 0, sources[6] = {};
        for ( double seconds : { 15.0, 45.0 } )
        {
            (void)render( *e, seconds );
            TickerNote ticker[Engine::TickerSize];
            shown = e->recentNotes( ticker, Engine::TickerSize );
            expected += std::min( static_cast<int>( traced.size() ), Engine::TickerSize );
            for ( int k = 0; k < shown && k < static_cast<int>( traced.size() ); ++k, ++compared )
            {
                const Note       &want = traced[traced.size() - 1 - static_cast<size_t>( k )];
                const TickerNote &got = ticker[k];
                if ( std::llabs( std::llround( got.m_seconds * 1000.0 ) - want[0] ) <= 1 && got.m_source == want[1] &&
                     ( got.m_on ? 1 : 0 ) == want[2] && got.m_note == want[3] )
                    ++same;
                ++sources[std::clamp( got.m_source, 0, 5 )];
            }
        }
        Engine::M_NoteTrace = nullptr;
        check( shown == Engine::TickerSize && compared == expected && same == compared && sources[1] > 0,
               "ticker: the last notes as the trace saw them, newest first",
               fmt( "%d traced; the ticker read at 15 s and at 60 s (%d then): %d of %d the same (conductor %d, "
                    "brain 2 %d)",
                    static_cast<int>( traced.size() ), shown, same, compared, sources[1], sources[2] ) );
    }

    // 122. The night director (20.11.2026, plan D3): a night of 3, 8 and 10 hours, three seeds each, from the groups
    //      the Whole Nights draw from. It lasts what was asked (at the middle of its ranges, within 5 %), plays no
    //      preset twice, follows its curve -- its presets' stillness in the rank order of the curve's (Spearman at
    //      least 0.8; the same presets in a random order stay far below, which is what the yardstick is for), stiller
    //      at the end of falling asleep than at its start, brighter in the morning than in the middle -- and glides
    //      no further than the shipped Whole Nights (their mean step between neighbours, 10 % margin). The same request
    //      gives the same night, another seed another; favourites come more often with the bonus than without; an
    //      excluded preset never. A family of five groups follows its curve too (Spearman at least 0.6: 320
    //      presets, the deep's few soon used up). No card: the director is pure.
    if ( wanted( 122, "The night director (20.11.2026, plan D3)" ) )
    {
        auto spearman = []( const std::vector<double> &a, const std::vector<double> &b )
        {
            auto ranks = []( const std::vector<double> &v )
            {
                std::vector<size_t> o( v.size() );
                for ( size_t i = 0; i < o.size(); ++i ) o[i] = i;
                std::stable_sort( o.begin(), o.end(), [&]( size_t x, size_t y ) { return v[x] < v[y]; } );
                std::vector<double> r( v.size() );
                for ( size_t k = 0; k < o.size(); ++k ) r[o[k]] = static_cast<double>( k );
                return r;
            };
            const std::vector<double> ra = ranks( a ), rb = ranks( b );
            const double              m = 0.5 * ( static_cast<double>( a.size() ) - 1.0 );
            double                    sab = 0.0, saa = 0.0, sbb = 0.0;
            for ( size_t i = 0; i < a.size(); ++i )
            {
                sab += ( ra[i] - m ) * ( rb[i] - m );
                saa += ( ra[i] - m ) * ( ra[i] - m );
                sbb += ( rb[i] - m ) * ( rb[i] - m );
            }
            return saa > 0.0 && sbb > 0.0 ? sab / std::sqrt( saa * sbb ) : 0.0;
        };
        // The shipped Whole Nights' mean step between neighbours, in the director's measure.
        double wholeSum = 0.0;
        int    wholeSteps = 0;
        for ( int i = 0; i < numBuiltinJourneys(); ++i )
        {
            Journey j;
            if ( !j.parse( builtinJourneyText( i ) ) || j.m_name.rfind( "Whole Night", 0 ) != 0 ) continue;
            for ( size_t k = 1; k < j.m_steps.size(); ++k, ++wholeSteps )
                wholeSum += nightDistance( findPreset( j.m_steps[k - 1].m_preset.c_str() ),
                                           findPreset( j.m_steps[k].m_preset.c_str() ) );
        }
        const double whole = wholeSteps ? wholeSum / wholeSteps : 0.0;
        double       worstLength = 0.0, worstRho = 1.0, controlRho = -1.0, worstStep = 0.0, smallRho = 1.0;
        int          repeats = 0, asleepFails = 0, morningFails = 0, nights = 0, steps = 0;
        bool         same = true, differ = true;
        std::uint64_t shuffle = 0x2545F4914F6CDD1Dull;
        auto          follow = [&]( const NightPlan &p, double &rho, double &control )
        {
            std::vector<double> got, want;
            for ( const NightStep &s : p.m_steps )
            {
                got.push_back( s.m_still );
                want.push_back( s.m_targetStill );
            }
            rho = spearman( got, want );
            for ( size_t i = got.size(); i > 1; --i )   // the same presets in a random order
            {
                shuffle ^= shuffle << 13;
                shuffle ^= shuffle >> 7;
                shuffle ^= shuffle << 17;
                std::swap( got[i - 1], got[static_cast<size_t>( shuffle % i )] );
            }
            control = spearman( got, want );
        };
        for ( double hours : { 3.0, 8.0, 10.0 } )
            for ( std::uint64_t seed : { 1ull, 2ull, 3ull } )
            {
                NightRequest r;
                r.m_hours = hours;
                r.m_seed = seed;
                const NightPlan p = composeNight( r );
                ++nights;
                steps += static_cast<int>( p.m_steps.size() );
                worstLength = std::max( worstLength,
                                        std::fabs( p.m_journey.meanLength() - hours * 3600.0 ) / ( hours * 3600.0 ) );
                std::vector<int> seen;
                for ( const NightStep &s : p.m_steps )
                {
                    if ( std::find( seen.begin(), seen.end(), s.m_preset ) != seen.end() ) ++repeats;
                    seen.push_back( s.m_preset );
                }
                double rho = 0.0, control = 0.0;
                follow( p, rho, control );
                worstRho = std::min( worstRho, rho );
                controlRho = std::max( controlRho, control );
                double asleep = 0.0, morning = 0.0;
                int    waves = 1;
                nightPhases( hours, asleep, morning, waves );
                const double     total = hours * 3600.0;
                const NightStep *firstAsleep = nullptr, *lastAsleep = nullptr;
                double           brightMid = 0.0, brightMorning = 0.0, dist = 0.0;
                int              mid = 0, morn = 0;
                for ( size_t k = 0; k < p.m_steps.size(); ++k )
                {
                    const NightStep &s = p.m_steps[k];
                    if ( s.m_at < asleep * total )
                    {
                        if ( !firstAsleep ) firstAsleep = &s;
                        lastAsleep = &s;
                    }
                    else if ( s.m_at >= ( 1.0 - morning ) * total )
                    {
                        brightMorning += s.m_bright;
                        ++morn;
                    }
                    else
                    {
                        brightMid += s.m_bright;
                        ++mid;
                    }
                    if ( k ) dist += nightDistance( p.m_steps[k - 1].m_preset, s.m_preset );
                }
                if ( !firstAsleep || firstAsleep == lastAsleep || lastAsleep->m_still >= firstAsleep->m_still )
                    ++asleepFails;
                if ( !mid || !morn || brightMorning / morn <= brightMid / mid ) ++morningFails;
                worstStep = std::max( worstStep, p.m_steps.size() > 1 ? dist / ( p.m_steps.size() - 1 ) : 1e9 );
                same = same && composeNight( r ).m_journey.text() == p.m_journey.text();
                r.m_seed = seed + 100;
                differ = differ && composeNight( r ).m_journey.text() != p.m_journey.text();
            }
        // Favourites: every 23rd preset of the bank, with the bonus and without.
        std::vector<std::string> favourites;
        for ( int i = 0; i < numPresets(); i += 23 ) favourites.emplace_back( preset( i ).m_name );
        int withBonus = 0, without = 0;
        for ( double hours : { 3.0, 8.0, 10.0 } )
            for ( std::uint64_t seed : { 1ull, 2ull, 3ull } )
            {
                NightRequest r;
                r.m_hours = hours;
                r.m_seed = seed;
                for ( const NightStep &s : composeNight( r ).m_steps )
                    without += s.m_preset % 23 == 0 ? 1 : 0;
                r.m_prefer = favourites;
                for ( const NightStep &s : composeNight( r ).m_steps ) withBonus += s.m_preferred ? 1 : 0;
            }
        // Excluded: a night without the presets of the first night.
        NightRequest r;
        const NightPlan first = composeNight( r );
        for ( const NightStep &s : first.m_steps ) r.m_exclude.emplace_back( preset( s.m_preset ).m_name );
        const NightPlan again = composeNight( r );
        int             banned = 0;
        for ( const NightStep &s : again.m_steps )
            for ( const NightStep &f : first.m_steps ) banned += s.m_preset == f.m_preset ? 1 : 0;
        // A family of five groups.
        for ( std::uint64_t seed : { 1ull, 2ull, 3ull } )
        {
            NightRequest small;
            small.m_family = 0;
            small.m_seed = seed;
            double rho = 0.0, control = 0.0;
            follow( composeNight( small ), rho, control );
            smallRho = std::min( smallRho, rho );
        }
        check( worstLength < 0.05 && repeats == 0, "night director: as long as asked, no preset twice",
               fmt( "%d nights (3, 8, 10 h x 3 seeds), %d steps; length off by %.2f %% at most; %d repeated", nights,
                    steps, 100.0 * worstLength, repeats ) );
        check( worstRho >= 0.8 && controlRho < 0.8 && asleepFails == 0 && morningFails == 0 && smallRho >= 0.6,
               "night director: follows its curve",
               fmt( "stillness against the curve: Spearman %.2f at the least (the same presets shuffled: %.2f at the "
                    "most; a family of five groups %.2f); falling asleep not stiller %d, morning not brighter %d",
                    worstRho, controlRho, smallRho, asleepFails, morningFails ) );
        check( worstStep <= 1.1 * whole && same && differ && withBonus > without && banned == 0 && !again.m_steps.empty(),
               "night director: gentle glides, its dice, favourites, exclusions",
               fmt( "mean step %.2f at the most (Whole Nights %.2f); a seed repeats %s, another differs %s; favourites "
                    "%d with the bonus, %d without; %d excluded played",
                    worstStep, whole, same ? "yes" : "NO", differ ? "yes" : "NO", withBonus, without, banned ) );
    }

    // 125. Never again (20.11.2026, plan C2/D3): the player's list of presets never wanted again, a plain text file
    //      (NameList.h). It comes back as written; a missing file is an empty list, and a garbled one (a byte order
    //      mark, CR LF, blank lines, control characters, broken UTF-8, a line too long, repeats) gives the names in it
    //      and nothing else. The night director, given the list read back, takes none of them; a journey passes over a
    //      step that names one -- cyclic and not, set before it starts and while it runs -- and plays every step when
    //      every one is on the list. No card.
    if ( wanted( 125, "Never again (20.11.2026)" ) )
    {
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / "additiv_selftest_125";
        std::error_code             ec;
        std::filesystem::remove_all( dir, ec );
        const std::string file = ( dir / "sub" / "never_again.txt" ).string();   // the folder is made when missing
        // The first night's presets, and a name with letters beyond ASCII.
        NightRequest first;
        first.m_hours = 3.0;
        const NightPlan          firstNight = composeNight( first );
        std::vector<std::string> names;
        for ( const NightStep &st : firstNight.m_steps ) names.push_back( preset( st.m_preset ).m_name );
        names.push_back( "Br\xC3\xBC"
                         "cke \xE2\x80\x93 Nacht" );
        const bool missingEmpty = readNameList( file ).empty();
        const bool written = writeNameList( file, names );
        const bool back = readNameList( file ) == names;
        bool       noTemp = !std::filesystem::exists( file + ".new" );
        // garbled: what a hand, an editor or a broken disk could leave
        {
            std::ofstream g( std::filesystem::path( file ), std::ios::binary | std::ios::trunc );
            g << "\xEF\xBB\xBF" << names[0] << "\r\n\r\n   \t\n"
              << names[1] << "  \r\n"
              << "bad\x01name\n"
              << "broken \xC3\n"
              << "overlong \xC0\xAF\n"
              << std::string( 400, 'x' ) << "\n"
              << names[0] << "\n"
              << std::string( "\0\0\xFF\xFE", 4 ) << "\n";
            for ( size_t i = 2; i < names.size(); ++i ) g << names[i] << "\n";
        }
        const bool garbled = readNameList( file ) == names;
        // the director, from the list as read
        NightRequest r;
        r.m_hours = 8.0;
        r.m_exclude = readNameList( file );
        const NightPlan night = composeNight( r );
        int             banned = 0;
        for ( const NightStep &st : night.m_steps )
            banned += std::find( names.begin(), names.end(), preset( st.m_preset ).m_name ) != names.end() ? 1 : 0;
        // a journey of eight steps, three of them never again
        Journey j;
        j.m_name = "Test";
        for ( int k = 0; k < 8; ++k )
        {
            JourneyStep st;
            st.m_preset = preset( 100 * k ).m_name;
            st.m_dwellLo = st.m_dwellHi = 60.0;
            st.m_fadeLo = st.m_fadeHi = 10.0;
            j.m_steps.push_back( st );
        }
        const std::vector<std::string> skip = { j.m_steps[0].m_preset, j.m_steps[3].m_preset, j.m_steps[7].m_preset };
        auto play = [&]( bool cyclic, const std::vector<std::string> &s, int midway, std::vector<std::string> &heard )
        {
            Journey jj = j;
            jj.m_cyclic = cyclic;
            JourneyPlayer p;
            if ( midway < 0 ) p.setSkip( s );
            p.start( jj, 7 );
            JourneyStep st;
            double      fade = 0.0;
            for ( int t = 0; t < 2000 && p.running(); ++t )
            {
                if ( t == midway ) p.setSkip( s );
                if ( p.advance( t == 0 ? 0.0 : 30.0, st, fade ) ) heard.push_back( st.m_preset );
            }
        };
        auto none = [&]( const std::vector<std::string> &heard, size_t from )
        {
            for ( size_t i = from; i < heard.size(); ++i )
                if ( std::find( skip.begin(), skip.end(), heard[i] ) != skip.end() ) return false;
            return true;
        };
        std::vector<std::string> cyclic, once, midway, all;
        play( true, skip, -1, cyclic );
        play( false, skip, -1, once );
        play( true, skip, 9, midway );   // marked while it runs: from the next step on
        std::vector<std::string> every;
        for ( const JourneyStep &st : j.m_steps ) every.push_back( st.m_preset );
        play( false, every, -1, all );
        size_t marked = 0;   // the steps begun before the list was set (the advance at t = 9 begins none)
        {
            JourneyPlayer p;
            Journey       jj = j;
            p.start( jj, 7 );
            JourneyStep st;
            double      fade = 0.0;
            for ( int t = 0; t < 9; ++t )
                if ( p.advance( t == 0 ? 0.0 : 30.0, st, fade ) ) ++marked;
        }
        const bool journeys = cyclic.size() > 100 && none( cyclic, 0 ) && once.size() == 5 && none( once, 0 ) &&
                              once.front() == j.m_steps[1].m_preset && none( midway, marked ) &&
                              midway.size() > marked && all.size() == 8;
        std::filesystem::remove_all( dir, ec );
        check( missingEmpty && written && back && noTemp && garbled,
               "never again: the list round-trips, garbled is harmless",
               fmt( "missing file empty %s, written %s, read back %s (%zu names), no file left half-written %s, a "
                    "garbled file gives the names in it %s",
                    missingEmpty ? "yes" : "NO", written ? "yes" : "NO", back ? "yes" : "NO", names.size(),
                    noTemp ? "yes" : "NO", garbled ? "yes" : "NO" ) );
        check( banned == 0 && !night.m_steps.empty() && journeys,
               "never again: the night director takes none, a journey passes over them",
               fmt( "night of %zu presets, %d of the %zu never again; journey cyclic %zu steps, once %zu (of 8, 3 "
                    "passed over), marked while running %zu, all marked %zu -- a passed-over step played: %s",
                    night.m_steps.size(), banned, names.size(), cyclic.size(), once.size(), midway.size(), all.size(),
                    journeys ? "no" : "YES" ) );
    }

    // 126. The family jam: a follower hears the leader (plan E3, 20.11.2026; Plugin/JamNotes.h, Engine::setJamHeard,
    //      ClusterBrain::hearAlso). The notes go over the wire and come back exactly, a malformed, late or doubled
    //      message is turned away and the notes are forgotten two seconds after the last; with no notes heard the
    //      conductors play note for note what they played without; with the leader's chord heard (Consonance 1) no
    //      onset stands a semitone or a tritone from it or on its very pitch, and the follower still plays. No card.
    if ( wanted( 126, "The family jam: a follower hears the leader (20.11.2026, plan E3)" ) )
    {
        using frame::JamNotes;
        JamNotes set;
        set.m_seq = 3;
        set.m_count = 2;
        set.m_hz[0] = 146.83f;
        set.m_hz[1] = 220.0f;
        char      bytes[JamNotes::MaxBytes], id[24];
        const int len = frame::encodeJamNotes( bytes, sizeof( bytes ), "e3", set );
        JamNotes  got, bad;
        const bool wire = len > 0 && frame::decodeJamNotes( bytes, len, id, sizeof( id ), got ) && got.sameNotes( set ) &&
                          got.m_seq == 3 && std::strcmp( id, "e3" ) == 0 &&
                          !frame::decodeJamNotes( bytes, len - 4, id, sizeof( id ), bad );
        frame::JamNotesOrder order;
        const bool           ordered = order.accept( "e3", 3, 100 ) && !order.accept( "e3", 2, 110 ) &&
                             !order.accept( "e3", 3, 120 ) && order.accept( "e3", 4, 130 ) &&
                             !order.accept( "other", 9, 140 ) && order.accept( "other", 9, 130 + JamNotes::ForgetMs );
        frame::JamNotesHeld held;
        double              hz[JamNotes::MaxNotes];
        held.take( set, 1000 );
        const bool forgets = held.notesAt( 1000 + JamNotes::ForgetMs - 1, hz ) == 2 &&
                             held.notesAt( 1000 + JamNotes::ForgetMs, hz ) == 0;
        // the conductors with nothing heard, and with the leader's chord on D heard
        auto run = [&]( int mode, int &ons, int &rubs, int &unisons, std::vector<double> &stream )
        {
            auto         e = std::make_unique<Engine>();
            EngineConfig c;
            c.m_seed = 1261;
            noFrame( *e );   // 25.11.2026: the jam's hearing alone, as it was measured
            e->setParam( ParamIdE::AUTO_RATE, 6.0f );
            e->setParam( ParamIdE::BRAIN_DENSITY, 4.0f );
            e->setParam( ParamIdE::BRAIN_CONSONANCE, 1.0f );
            e->setParam( ParamIdE::BRAIN2_ON, 1.0f );
            std::vector<double> leader;
            for ( int oct = 0; oct < 3; ++oct )
                for ( int st : { 0, 4, 7 } ) leader.push_back( 73.4162 * std::pow( 2.0, oct + st / 12.0 ) );
            Engine *eng = e.get();
            e->auditConductor(
                1800.0, c, c.m_gpuBlock / c.m_sampleRate, 1,
                [&]( const Engine::AuditNote &n )
                {
                    stream.push_back( n.m_seconds );
                    stream.push_back( n.m_note );
                    if ( !n.m_on || ( n.m_source != 1 && n.m_source != 2 ) ) return;
                    ++ons;
                    for ( double l : leader )
                    {
                        const double d = std::fabs( 1200.0 * std::log2( n.m_hz / l ) );
                        if ( d < 25.0 ) ++unisons;
                        if ( d >= 2400.0 ) continue;
                        double k = std::fmod( d, 1200.0 );
                        k = std::min( k, 1200.0 - k );
                        if ( ( k > 25.0 && k < 150.0 ) || ( k > 550.0 && k < 650.0 ) )
                        {
                            ++rubs;
                            break;
                        }
                    }
                },
                {}, nullptr,
                [&, mode]( double )
                {
                    eng->setJamRoot( 2 );
                    eng->setJamEnergy( 0.5f );
                    if ( mode > 0 ) eng->setJamHeard( leader.data(), mode == 1 ? 0 : static_cast<int>( leader.size() ) );
                } );
        };
        int ons0 = 0, rubs0 = 0, uni0 = 0, ons1 = 0, rubs1 = 0, uni1 = 0, ons2 = 0, rubs2 = 0, uni2 = 0;
        std::vector<double> s0, s1, s2;
        run( 0, ons0, rubs0, uni0, s0 );   // the leader's root, nothing else (the jam before plan E3)
        run( 1, ons1, rubs1, uni1, s1 );   // and no notes handed over ("Hear leader" off)
        run( 2, ons2, rubs2, uni2, s2 );   // and the leader's chord heard
        check( wire && ordered && forgets, "family jam: the leader's notes on the wire",
               fmt( "round trip and a cut message %s, late and doubled turned away %s, forgotten after 2 s %s",
                    wire ? "yes" : "NO", ordered ? "yes" : "NO", forgets ? "yes" : "NO" ) );
        check( s0 == s1, "family jam: no notes heard, every note as before",
               fmt( "%zu note events without, %zu with an empty set handed over every step", s0.size() / 2,
                    s1.size() / 2 ) );
        check( ons1 > 0 && rubs1 > 0 && ons2 >= ons1 / 3 && rubs2 == 0 && uni2 == 0,
               "family jam: a follower that hears the leader takes no note against it",
               fmt( "not heard: %d onsets, %d a semitone or tritone from the leader's chord, %d on its pitch; heard: "
                    "%d onsets, %d, %d",
                    ons1, rubs1, uni1, ons2, rubs2, uni2 ) );
    }

    // 127. Sounding notes keep their pitch where a glide changes the tuning (plan D2b, on by default since 20.11.2026;
    //      Engine::setHoldPitch). Deep Hours glides into Slow Hours (Harmonic 8-16 on F# into JI Major on A: a key
    //      moved by up to a whole tone) as a journey's step does, the conductors audited without the card. On -- the
    //      default -- notes are kept, each at the pitch its key had just before the tuning changed (within 5 cents:
    //      Purity glides on up to the middle); off, none is kept and everything is retuned as before 20.11.2026.
    if ( wanted( 127, "Sounding notes keep their pitch in a glide (20.11.2026, plan D2b)" ) )
    {
        static std::vector<std::pair<int, double>> pinned;   // M_PinTrace is a plain function: (key, Hz kept)
        auto run = []( int mode, double &worstCents, bool &defaultOn )
        {
            pinned.clear();
            auto e = std::make_unique<Engine>();
            defaultOn = e->holdPitch() == 1;
            if ( mode >= 0 ) e->setHoldPitch( mode );
            e->setRealtime( false );
            const int    from = findPreset( "Deep Hours" ), to = findPreset( "Slow Hours" );
            EngineConfig c;
            e->loadPreset( from );
            e->setParam( ParamIdE::BRAIN_ON, 1.0f );
            double  snapshot[128] = {};
            bool    loaded = false;
            Engine *eng = e.get();
            Engine::M_PinTrace = []( double, int note, int, double hz ) { pinned.emplace_back( note, hz ); };
            size_t seen = 0;
            worstCents = 0.0;
            e->auditConductor( 240.0, c, c.m_gpuBlock / c.m_sampleRate, 1, []( const Engine::AuditNote & ) {}, {},
                               [&]( double t )
                               {
                                   // what the last step kept, against the keys' pitch as that step began
                                   for ( ; seen < pinned.size(); ++seen )
                                   {
                                       const auto &[key, hz] = pinned[seen];
                                       worstCents =
                                           std::max( worstCents, std::fabs( 1200.0 * std::log2( hz / snapshot[key] ) ) );
                                   }
                                   if ( !loaded && t >= 120.0 )
                                   {
                                       eng->loadPreset( to, 90.0 );
                                       eng->setParam( ParamIdE::BRAIN_ON, 1.0f );
                                       loaded = true;
                                   }
                                   for ( int k = 0; k < 128; ++k ) snapshot[k] = eng->keyHz( k );
                               } );
            Engine::M_PinTrace = nullptr;
            return pinned.size();
        };
        double     worstOn = 0.0, worstZero = 0.0;
        bool       defaultOn = false, unused = false;
        const auto on = run( -1, worstOn, defaultOn ), zero = run( 0, worstZero, unused );
        check( defaultOn && on > 0 && worstOn < 5.0 && zero == 0,
               "glide: sounding notes keep their pitch (on by default), and 0 retunes them as before",
               fmt( "default %s; kept on: %zu notes, the farthest %.1f cents from its key's pitch before the change; "
                    "kept with 0: %zu",
                    defaultOn ? "on" : "OFF", on, worstOn, zero ) );
    }

    // 128. The cast (27.11.2026, plan M1 .. M3, M8): guests lend their sound to some of the conductors' notes. With
    //      guests set but Cast off the render is the one without guests, bit for bit (the cast draws from its own
    //      dice); with every note forced on the first guest its notes are there and the sound differs; a new guest
    //      for that place waits while the old one's voices sound (the notes meanwhile go home) and is seated once
    //      they have rung out.
    if ( wanted( 128, "The cast: guests lend their sound (27.11.2026, plan M1)" ) )
    {
        static std::vector<std::array<int, 2>> cast;   // M_CastTrace is a plain function: (sound, after the swap)
        static bool                            swapped = false;
        static const Engine                   *watched = nullptr;   // whose first place may be waiting
        cast.clear();
        swapped = false;
        const int index = findPreset( "Crimson Giant" );
        int       pool[Engine::CastGuests] = {};
        const int n = index >= 0 ? Engine::castPool( index, {}, 0, false, pool ) : 0;
        std::vector<std::vector<float>> values( Engine::CastGuests, std::vector<float>( NumParams ) );
        const float                    *ptr[Engine::CastGuests] = {};
        for ( int k = 0; k < n; ++k )
        {
            presetValues( pool[k], values[static_cast<size_t>( k )].data(), nullptr );
            ptr[k] = values[static_cast<size_t>( k )].data();
        }
        bool opened = n == Engine::CastGuests;
        auto play = [&]( int mode, std::vector<float> &out ) -> std::unique_ptr<Engine>
        {   // 0 no guests, 1 guests but Cast off, 2 guests and every note on the first
            auto e = std::make_unique<Engine>();
            e->loadPreset( index );
            if ( mode > 0 ) e->setCastGuests( ptr, n );
            if ( mode == 1 ) e->setParam( ParamIdE::CAST_ON, 0.0f );
            if ( mode == 2 ) e->forceCast( 1 );
            if ( !openOffline( *e, true, 1281 ) ) return nullptr;
            e->requestFill();
            out = render( *e, 20.0 );
            return e;
        };
        std::vector<float> plain, off, forced;
        if ( opened ) opened = play( 0, plain ) != nullptr && play( 1, off ) != nullptr;
        // after the swap only the notes that begin while the first place still waits count (once seated, the forced
        // notes take its new guest)
        Engine::M_CastTrace = []( double, int, int, int sound )
        {
            if ( !swapped || ( watched != nullptr && watched->castWaiting( 1 ) ) )
                cast.push_back( { sound, swapped ? 1 : 0 } );
        };
        bool   waited = false, homeMeanwhile = true, seated = false;
        int    under = 0;
        double seatedAfter = 0.0;
        if ( opened )
        {
            std::unique_ptr<Engine> e = play( 2, forced );
            opened = e != nullptr;
            if ( opened )
            {   // a new set: the first place's guest changes while its voices sound; the set's other two (in
                // another order) stay where they sit and never wait
                under = e->castVoices( 1 );
                watched = e.get();
                std::vector<float> fresh( NumParams );
                presetValues( index, fresh.data(), nullptr );
                const float *again[Engine::CastGuests] = { ptr[2], fresh.data(), ptr[1] };
                e->setCastGuests( again, n );
                swapped = true;
                (void)render( *e, 2.0 );
                waited = e->castWaiting( 1 ) && e->castVoices( 1 ) > 0 && !e->castWaiting( 2 ) &&
                         !e->castWaiting( 3 );
                // both conductors stop: the old guest's notes let go and ring out (a long release), the place is seated
                e->setParam( ParamIdE::BRAIN_ON, 0.0f );
                e->setParam( ParamIdE::BRAIN2_ON, 0.0f );
                for ( int k = 0; k < 15 && !seated; ++k )
                {
                    (void)render( *e, 20.0 );
                    seated = !e->castWaiting( 1 );
                    seatedAfter = 20.0 * ( k + 1 );
                }
                watched = nullptr;
            }
        }
        Engine::M_CastTrace = nullptr;
        if ( !opened ) return 1;
        int guestNotes = 0, notesBefore = 0;
        for ( const auto &c : cast )
        {
            if ( c[1] == 0 )
            {
                ++notesBefore;
                guestNotes += c[0] == 1 ? 1 : 0;
            }
            else if ( c[0] == 1 )
                homeMeanwhile = false;
        }
        const bool same = plain.size() == off.size() &&
                          std::memcmp( plain.data(), off.data(), sizeof( float ) * plain.size() ) == 0;
        double diff = 0.0;
        for ( size_t i = 0; i < std::min( plain.size(), forced.size() ); ++i )
            diff = std::max( diff, static_cast<double>( std::fabs( plain[i] - forced[i] ) ) );
        check( same && guestNotes > 0 && guestNotes == notesBefore && diff > 1.0e-3 && under > 0 && waited &&
                   homeMeanwhile && seated,
               "cast: Cast off is bit for bit no guests; forced, every conductor's note takes the guest; a new guest "
               "waits for the old one's voices",
               fmt( "Cast off %s; forced %d of %d notes on the guest, the sound %.4f apart; %d voices under the swap, "
                    "waited %s, notes meanwhile home %s, seated %s (%.0f s after the conductor stopped)",
                    same ? "identical" : "DIFFERS", guestNotes, notesBefore, diff, under, waited ? "yes" : "NO",
                    homeMeanwhile ? "yes" : "NO", seated ? "yes" : "NO", seatedAfter ) );
    }

    // 130. Noctuary's near layer (29.11.2026, Core/near, NearLayer.h). The bank reads as Noctuary's: 512 near presets,
    //      Airy Flute a Flute Note at 0.55 held by the conductor, Cistern's night guard -5.5 dB. Auto draws the same
    //      for a preset every time, a foreground for most of the bank, every group from a table, and no recording
    //      while the recordings are not here. A layer at level 0 changes no bit of a render; Airy Flute every 12 s
    //      plays its events (the first comes after 20 to 40 s: two in the minute) and they are heard: the difference to the render
    //      without them, the conductor not held, stands over the background during them. And where Noctuary's library
    //      is installed, Quiet, Please loads a pool of its recordings and plays them (part two).
    if ( wanted( 130, "Noctuary's near layer: bank, Auto, silent at 0, heard at Airy Flute (29.11.2026)" ) )
    {
        const int flute = findNearPreset( "Airy Flute" ), cistern = findNearPreset( "Cistern" );
        std::vector<float> nv( NumParams );
        for ( int k = 0; k < NumParams; ++k ) nv[static_cast<size_t>( k )] = paramDesc( static_cast<ParamIdE>( k ) ).m_def;
        const bool parsed = flute > 0 && nearPresetValues( flute, nv.data() );
        const float level = nv[static_cast<size_t>( ParamIdE::FORE_LEVEL )];
        const int   type = static_cast<int>( nv[static_cast<size_t>( ParamIdE::FORE_TYPE )] ),
                    kind = static_cast<int>( nv[static_cast<size_t>( ParamIdE::FORE_KIND )] );
        const bool  bank = numNearPresets() == 512 && parsed && std::fabs( level - 0.55f ) < 1.0e-6f &&
                          std::strcmp( paramDesc( ParamIdE::FORE_TYPE ).m_choices[type], "Flute" ) == 0 && kind == 0 &&
                          nv[static_cast<size_t>( ParamIdE::FORE_HOLD )] >= 0.5f && cistern > 0 &&
                          std::fabs( nearGuardOf( cistern ).m_gainDb + 5.5f ) < 1.0e-4f;
        // Auto over the bank
        int  brings = 0, clips = 0, groupsOff = 0;
        bool same = true;
        for ( int i = 0; i < numPresets(); ++i )
        {
            float     f1 = 0.0f, f2 = 0.0f;
            const int a = nearAutoPick( i, f1 ), b = nearAutoPick( i, f2 );
            same = same && a == b && f1 == f2;
            if ( a > 0 ) ++brings;
            if ( a > 0 && !nearPresetPlayable( a ) ) ++clips;   // a recording that is not installed here
        }
        for ( int g = 0; g < NumPresetGroups; ++g )
        {
            float f = 0.0f;
            if ( nearGroupPack( g ) == nullptr || nearAutoPick( presetAt( g, 0 ), f ) < 0 ) ++groupsOff;
        }
        const double share = static_cast<double>( brings ) / numPresets();
        // the renders: the same seed, the conductor not held
        auto play = [&]( float lv, bool nearOn, int &events, int &notes ) -> std::vector<float>
        {
            auto e = std::make_unique<Engine>();
            e->loadPreset( 0 );
            e->setParam( ParamIdE::PIECE_RESTS, 0.0f );   // no episodes: the near layer's own clock is what is asked here
            if ( nearOn )
            {
                e->applyNearPreset( flute );
                e->setParam( ParamIdE::FORE_RATE, 12.0f );
                e->setParam( ParamIdE::FORE_HOLD, 0.0f );
                e->setParam( ParamIdE::FORE_LEVEL, lv );
            }
            std::vector<float> out;
            if ( openOffline( *e, true, 1303 ) ) out = render( *e, 60.0 );
            events = e->nearEvents();
            notes = e->nearNotes();
            return out;
        };
        int                      ev0 = 0, nt0 = 0, evz = 0, ntz = 0, ev = 0, nt = 0;
        const std::vector<float> plain = play( 0.0f, false, ev0, nt0 );
        const std::vector<float> zero = play( 0.0f, true, evz, ntz );
        const std::vector<float> heard = play( 0.55f, true, ev, nt );
        const bool silent = !plain.empty() && plain.size() == zero.size() &&
                            std::memcmp( plain.data(), zero.data(), sizeof( float ) * plain.size() ) == 0 && evz == 0;
        double diff = 0.0, bg = 0.0;
        for ( size_t i = 0; i < std::min( plain.size(), heard.size() ); ++i )
        {
            const double d = static_cast<double>( heard[i] ) - plain[i];
            diff += d * d;
            bg += static_cast<double>( plain[i] ) * plain[i];
        }
        const double over = 10.0 * std::log10( std::max( diff, 1.0e-30 ) / std::max( bg, 1.0e-30 ) );
        // Part two: a Clip preset plays Noctuary's recordings where its library is installed -- Quiet, Please, a pool
        // of the radio play's phrases, every 12 s; without the library the check is skipped.
        const bool library = nearClipsReady();
        int        pool = 0, clipEvents = 0;
        double     clipEnergy = 0.0;
        if ( library )
        {
            auto e = std::make_unique<Engine>();
            e->loadPreset( 0 );
            e->setParam( ParamIdE::PIECE_RESTS, 0.0f );   // no episodes: the near layer's own clock is what is asked here
            e->applyNearPreset( findNearPreset( "Quiet, Please" ) );
            e->setParam( ParamIdE::FORE_RATE, 12.0f );
            e->setParam( ParamIdE::FORE_HOLD, 0.0f );
            std::vector<float> out;
            const bool         opened = openOffline( *e, true, 1303 );
            pool = e->nearClips();   // asked for live, there once the engine is offline (25.12.2026)
            if ( opened ) out = render( *e, 60.0 );
            clipEvents = e->nearEvents();
            for ( size_t i = 0; i < std::min( plain.size(), out.size() ); ++i )
            {
                const double d = static_cast<double>( out[i] ) - plain[i];
                clipEnergy += d * d;
            }
        }
        const double clipOver =
            10.0 * std::log10( std::max( clipEnergy, 1.0e-30 ) / std::max( bg, 1.0e-30 ) );
        const bool clipsOk = !library || ( pool > 1 && clipEvents >= 2 && clipOver > -20.0 );
        // the events fill about a third of the minute, so over the whole minute they stand some 5 dB under their peak
        check( bank && same && share > 0.8 && clips == 0 && groupsOff == 0 && silent && ev >= 2 && nt >= ev &&
                   over > -12.0 && over < 6.0 && clipsOk,
               "near layer: Noctuary's bank and Auto; silent at level 0, Airy Flute heard over the minute",
               fmt( "bank %s (Airy Flute level %.2f, %s, kind %d; Cistern %.2f dB); Auto the same %s, %.0f %% bring one, "
                    "%d recordings, %d groups without a table; level 0 %s (%d events); Airy Flute %d events, %d notes, "
                    "the layer %+.1f dB against the background over the minute; recordings %s (Quiet, Please: %d in "
                    "the pool, %d events, %+.1f dB)",
                    bank ? "ok" : "WRONG", level, paramDesc( ParamIdE::FORE_TYPE ).m_choices[std::clamp( type, 0, 24 )],
                    kind, cistern > 0 ? nearGuardOf( cistern ).m_gainDb : 0.0f, same ? "yes" : "NO", 100.0 * share,
                    clips, groupsOff, silent ? "bit for bit" : "DIFFERS", evz, ev, nt, over,
                    library ? "installed" : "not installed (skipped)", pool, clipEvents, clipOver ) );
    }

    // 131 .. 134. The four sounds of space (Phase 38, 02.12.2026): each alone, on C in 12-TET, the conductor off -- so
    //      a note of the chord is a C.
    auto skyEngine = [&]( std::unique_ptr<Engine> &held, std::initializer_list<std::pair<ParamIdE, float>> set,
                          std::uint64_t seed )
    {
        held = std::make_unique<Engine>();   // on the heap: main's frame holds enough of them
        quietEffects( *held );
        held->setParam( ParamIdE::ROOT_NOTE, 0.0f );
        held->setParam( ParamIdE::SCALE, 0.0f );
        for ( const auto &kv : set ) held->setParam( kv.first, kv.second );
        return openOffline( *held, false, seed );
    };
    // a band's level: the Goertzel powers over +-cents round hz, averaged (one bin of a noise jumps by 5 dB)
    auto bandDb = [&]( const std::vector<float> &a, size_t from, size_t to, double hz, double cents )
    {
        double sum = 0.0;
        int    count = 0;
        for ( double c = -cents; c <= cents + 1e-9; c += cents / 4.0, ++count )
            sum += std::pow( 10.0, toneDb( a, from, to, hz * std::exp2( c / 1200.0 ) ) / 10.0 );
        return 10.0 * std::log10( std::max( sum / count, 1e-30 ) );
    };
    // the loudest pitch, on a grid of sixths of an octave from lo, in 50 ms windows: how often it falls and rises
    auto glides = [&]( const std::vector<float> &a, double lo, int steps, double &down, double &up )
    {
        std::vector<int> peak;
        for ( size_t s = 0; s + 2400 <= a.size() / 2; s += 2400 )
        {
            if ( rmsDb( a, s, s + 2400 ) < -80.0 )
            {
                peak.push_back( -1 );
                continue;
            }
            int    best = 0;
            double most = -1e9;
            for ( int k = 0; k <= steps; ++k )
            {
                const double db = toneDb( a, s, s + 2400, lo * std::exp2( k / 6.0 ) );
                if ( db > most )
                {
                    most = db;
                    best = k;
                }
            }
            peak.push_back( best );
        }
        int fall = 0, rise = 0, n = 0;
        for ( size_t k = 1; k < peak.size(); ++k )
        {
            if ( peak[k] < 0 || peak[k - 1] < 0 ) continue;
            ++n;
            if ( peak[k] < peak[k - 1] ) ++fall;
            if ( peak[k] > peak[k - 1] ) ++rise;
        }
        down = n > 0 ? static_cast<double>( fall ) / n : 0.0;
        up = n > 0 ? static_cast<double>( rise ) / n : 0.0;
        return n;
    };

    // 131. Pulsar: tuned, a fast one hums on C (40 a second -> 32.7 Hz, C1: its harmonics stand 12 dB over the
    //      gaps between them); a slow one's dispersed pulses fall.
    if ( wanted( 131, "Pulsar (Phase 38)" ) )
    {
        std::unique_ptr<Engine> hum, slow;
        double                  lines = 0.0, down = 0.0, up = 0.0;
        int                     steps = 0;
        if ( skyEngine( hum, { { ParamIdE::PULSAR, 1.0f }, { ParamIdE::PULSAR_PERIOD, 0.025f }, { ParamIdE::PULSAR_DM, 0.0f },
                               { ParamIdE::PULSAR_NULLING, 0.0f }, { ParamIdE::PULSAR_TUNE, 1.0f } },
                         131 ) )
        {
            const std::vector<float> a = render( *hum, 4.0 );
            const size_t             from = static_cast<size_t>( Rate ), to = a.size() / 2;
            for ( int k = 3; k <= 8; ++k )
                lines += ( toneDb( a, from, to, 32.703 * k ) - toneDb( a, from, to, 32.703 * ( k + 0.5 ) ) ) / 6.0;
        }
        if ( skyEngine( slow, { { ParamIdE::PULSAR, 1.0f }, { ParamIdE::PULSAR_PERIOD, 1.5f }, { ParamIdE::PULSAR_DM, 0.8f },
                                { ParamIdE::PULSAR_NULLING, 0.0f }, { ParamIdE::PULSAR_TUNE, 0.0f } },
                          131 ) )
            steps = glides( render( *slow, 20.0 ), 150.0, 30, down, up );
        check( lines > 12.0 && steps > 20 && down > 2.0 * up, "pulsar: a fast one hums on the root, a slow one's pulses fall",
               fmt( "harmonics of 32.7 Hz %+.1f dB over the gaps; slow: the loudest pitch falls in %.0f %% of %d steps, "
                    "rises in %.0f %%",
                    lines, 100.0 * down, steps, 100.0 * up ) );
    }

    // 132. Meteors: 30 a minute, underdense (a dense trail's ping hides the next onset: 9 counted of 20 with Trails
    //      0.3), about as many pings heard in 40 s (10 .. 40), on Cs: the Cs round C6 stand 15 dB over the F sharps.
    if ( wanted( 132, "Meteors (Phase 38)" ) )
    {
        std::unique_ptr<Engine> held;
        int                     pings = 0;
        double                  onC = -200.0, onFs = -200.0;
        if ( skyEngine( held, { { ParamIdE::METEORS, 1.0f }, { ParamIdE::METEOR_RATE, 30.0f }, { ParamIdE::METEOR_TRAIL, 0.0f },
                                { ParamIdE::METEOR_PITCH, 0.0f }, { ParamIdE::METEOR_SHOWER, 0.0f } },
                          132 ) )
        {
            const std::vector<float> a = render( *held, 40.0 );
            double                   was = -200.0;
            for ( size_t s = 0; s + 4800 <= a.size() / 2; s += 4800 )
            {
                const double db = rmsDb( a, s, s + 4800 );
                if ( db > was + 15.0 && db > -70.0 ) ++pings;
                was = db;
            }
            const size_t to = a.size() / 2;
            double       c = 0.0, fs = 0.0;
            for ( double hz : { 523.25, 1046.50, 2093.00 } ) c += std::pow( 10.0, bandDb( a, 0, to, hz, 10.0 ) / 10.0 );
            for ( double hz : { 739.99, 1479.98, 2959.96 } ) fs += std::pow( 10.0, bandDb( a, 0, to, hz, 10.0 ) / 10.0 );
            onC = 10.0 * std::log10( std::max( c, 1e-30 ) );
            onFs = 10.0 * std::log10( std::max( fs, 1e-30 ) );
        }
        check( pings >= 10 && pings <= 40 && onC > onFs + 15.0, "meteors: pings at their rate, on the chord's notes",
               fmt( "%d pings in 40 s (30 a minute set); the Cs %+.1f dB over the F sharps", pings, onC - onFs ) );
    }

    // 133. Primordial: still (Expansion 0) and sharp (Peaks 1), its second acoustic peak (2.44 x C3) stands 10 dB over
    //      the trough between the first two (1.8 x C3); at level 0 it is silent.
    if ( wanted( 133, "Primordial sound (Phase 38)" ) )
    {
        std::unique_ptr<Engine> held, off;
        double                  peak = -200.0, trough = -200.0, level = -200.0, silent = 0.0;
        if ( skyEngine( held, { { ParamIdE::PRIMORDIAL, 1.0f }, { ParamIdE::PRIMORDIAL_FALL, 0.0f },
                                { ParamIdE::PRIMORDIAL_PEAKS, 1.0f }, { ParamIdE::PRIMORDIAL_TIME, 120.0f } },
                          133 ) )
        {
            const std::vector<float> a = render( *held, 10.0 );
            const size_t             from = 2 * static_cast<size_t>( Rate ), to = a.size() / 2;
            peak = bandDb( a, from, to, 130.81 * 2.44, 20.0 );
            trough = bandDb( a, from, to, 130.81 * 1.8, 20.0 );
            level = rmsDb( a, from, to );
        }
        if ( skyEngine( off, { { ParamIdE::PRIMORDIAL, 0.0f } }, 133 ) )
        {
            const std::vector<float> b = render( *off, 2.0 );
            for ( float x : b ) silent = std::max( silent, static_cast<double>( std::fabs( x ) ) );
        }
        check( peak > trough + 10.0 && level > -45.0 && silent == 0.0, "primordial sound: its acoustic peaks, silent at 0",
               fmt( "second peak %+.1f dB over the trough; %.1f dBFS; level 0: %s", peak - trough, level,
                    silent == 0.0 ? "silent" : "NOT SILENT" ) );
    }

    // 134. Ring particles: their collisions on the chord's notes (C6 12 dB over F sharp 6) and moving round -- the
    //      balance of the ears over half-second windows spreads, both ways.
    if ( wanted( 134, "Ring particles (Phase 38)" ) )
    {
        std::unique_ptr<Engine> held;
        double                  onC = -200.0, onFs = -200.0, spread = 0.0, level = -200.0;
        int                     left = 0, right = 0;
        if ( skyEngine( held, { { ParamIdE::RINGS, 1.0f }, { ParamIdE::RING_DENSITY, 80.0f }, { ParamIdE::RING_SIZE, 0.5f },
                                { ParamIdE::RING_SHEAR, 1.0f }, { ParamIdE::RING_CLUMPS, 1.0f } },
                          134 ) )
        {
            const std::vector<float> a = render( *held, 30.0 );
            const size_t             to = a.size() / 2;
            onC = bandDb( a, 0, to, 1046.50, 10.0 );
            onFs = bandDb( a, 0, to, 1479.98, 10.0 );
            level = rmsDb( a, 0, to );
            std::vector<double> bal;
            for ( size_t s = 0; s + 24000 <= to; s += 24000 )
            {
                double pl = 0.0, pr = 0.0;
                for ( size_t i = s; i < s + 24000; ++i )
                {
                    pl += static_cast<double>( a[2 * i] ) * a[2 * i];
                    pr += static_cast<double>( a[2 * i + 1] ) * a[2 * i + 1];
                }
                if ( pl + pr <= 1e-20 ) continue;
                const double b = ( pl - pr ) / ( pl + pr );
                bal.push_back( b );
                left += b > 0.2;
                right += b < -0.2;
            }
            double mean = 0.0;
            for ( double b : bal ) mean += b / std::max<size_t>( 1, bal.size() );
            for ( double b : bal ) spread += ( b - mean ) * ( b - mean ) / std::max<size_t>( 1, bal.size() );
            spread = std::sqrt( spread );
        }
        check( onC > onFs + 12.0 && level > -60.0 && spread > 0.15 && left > 0 && right > 0,
               "ring particles: on the chord's notes, circling",
               fmt( "C6 %+.1f dB over F sharp 6, %.1f dBFS; the ears' balance spreads %.2f (%d windows left, %d right)",
                    onC - onFs, level, spread, left, right ) );
    }

    // 135. What a host lists (18.12.2026, as in Noctuary 09b1afd): a host shows a parameter by its name alone, and
    //      "Width" four times over, "Spread" six, told an automation lane nothing. Every name it lists is its own.
    if ( wanted( 135, "Every parameter has a host name of its own" ) )
    {
        std::vector<std::string> names;
        for ( const ParamDesc &d : paramTable() ) names.push_back( hostName( d ) );
        std::vector<std::string> sorted = names;
        std::sort( sorted.begin(), sorted.end() );
        int         twice = 0, empty = 0;
        std::string first;
        for ( size_t i = 0; i < sorted.size(); ++i )
        {
            empty += sorted[i].empty();
            if ( i > 0 && sorted[i] == sorted[i - 1] )
            {
                if ( twice == 0 ) first = sorted[i];
                ++twice;
            }
        }
        const auto has = [&names]( const char *n ) { return std::find( names.begin(), names.end(), n ) != names.end(); };
        check( twice == 0 && empty == 0 && has( "Cloud Width" ) && !has( "Width" ) && has( "Memory" ) &&
                   has( "Brightness" ),
               "every host name is its own",
               fmt( "%d of %d listed more than once%s%s; Cloud Width %s, Width %s", twice, NumParams,
                    twice > 0 ? ", the first " : "", first.c_str(), has( "Cloud Width" ) ? "there" : "missing",
                    has( "Width" ) ? "still alone" : "gone" ) );
    }

    // 136. The layers' mixer (18.12.2026, as in Noctuary 1296098): a held note (the cloud), rain (the world) and the
    //      primordial sound (space, on the CPU). Each Solo leaves its layer alone -- the three solos' powers add up to
    //      the whole --, Mute takes exactly its layer away, Mute wins over Solo on the same layer, letting go brings
    //      back what a twin never touched plays at that moment, and no parameter moves.
    if ( wanted( 136, "The layers' mixer (18.12.2026)" ) )
    {
        std::unique_ptr<Engine> held[2];
        for ( auto &h : held )
        {
            h = std::make_unique<Engine>();
            quietEffects( *h );
            h->setParam( ParamIdE::ROOT_NOTE, 0.0f );
            h->setParam( ParamIdE::SCALE, 0.0f );
            h->setParam( ParamIdE::RAIN, 0.3f );   // the three about as loud: Mute's check sees the cloud go
            h->setParam( ParamIdE::RAIN_SHOWERS, 0.0f );
            h->setParam( ParamIdE::PRIMORDIAL, 0.3f );
            if ( !openOffline( *h, false, 136 ) ) return 1;
        }
        Engine &e = *held[0], &twin = *held[1];
        std::vector<float> before( NumParams );
        for ( int i = 0; i < NumParams; ++i ) before[static_cast<size_t>( i )] = e.param( static_cast<ParamIdE>( i ) );
        e.noteOn( 62, 1.0f, 0 );
        twin.noteOn( 62, 1.0f, 0 );
        (void)render( e, 3.0 );
        (void)render( twin, 3.0 );
        double twinDb = 0.0;   // the twin over the last window
        const unsigned cloud = 1u << static_cast<int>( MixLayerE::CLOUD ),
                       world = 1u << static_cast<int>( MixLayerE::WORLD ),
                       space = 1u << static_cast<int>( MixLayerE::SPACE );
        auto measure = [&]( unsigned mute, unsigned solo )
        {   // past the fade and the engine's latency, then two seconds
            e.setLayerMix( mute, solo );
            (void)render( e, 0.6 );
            (void)render( twin, 0.6 );
            const std::vector<float> lr = render( e, 2.0 ), tw = render( twin, 2.0 );
            twinDb = rmsDb( tw, 0, tw.size() / 2 );
            return rmsDb( lr, 0, lr.size() / 2 );
        };
        auto sumDb = []( std::initializer_list<double> dbs )
        {
            double p = 0.0;
            for ( double d : dbs ) p += std::pow( 10.0, d / 10.0 );
            return 10.0 * std::log10( std::max( p, 1e-30 ) );
        };
        const double all = measure( 0u, 0u );
        const double c = measure( 0u, cloud ), w = measure( 0u, world ), sp = measure( 0u, space );
        const double noCloud = measure( cloud, 0u );
        const double none = measure( cloud, cloud );   // Mute wins: the cloud soloed and muted, the others soloed out
        const double back = measure( 0u, 0u );
        int          moved = 0;
        for ( int i = 0; i < NumParams; ++i )
            moved += before[static_cast<size_t>( i )] != e.param( static_cast<ParamIdE>( i ) ) ? 1 : 0;
        check( c > -80.0 && w > -80.0 && sp > -80.0 && std::fabs( sumDb( { c, w, sp } ) - all ) < 1.5 &&
                   std::fabs( sumDb( { w, sp } ) - noCloud ) < 1.0 && all - noCloud > 1.5 && none < all - 60.0 &&
                   std::fabs( back - twinDb ) < 0.5 && moved == 0 && e.layerMuteMask() == 0u && e.layerSoloMask() == 0u,
               "mixer: Solo leaves a layer alone, Mute takes one away, Mute wins, nothing moves",
               fmt( "all %.1f dBFS; solo cloud %.1f, world %.1f, space %.1f (sum %.1f); cloud muted %.1f (world+space "
                    "%.1f); muted and soloed %.1f; let go %.1f (the twin %.1f); %d parameters moved",
                    all, c, w, sp, sumDb( { c, w, sp } ), noCloud, sumDb( { w, sp } ), none, back, twinDb, moved ) );
    }

    // 137. The foundation's fifth gives way (23.12.2026). It moved with the root whatever still sounded over it, and
    //      stood a semitone or a minor ninth under the chord before. A key a semitone over the fifth, held: the fifth
    //      lets go and stays away; the key let go and sounded out: it comes back. A key an octave over it: it stays.
    if ( wanted( 137, "The foundation's fifth gives way to a rub (23.12.2026)" ) )
    {
        static int fifth = -1;   // the fifth's note while it sounds
        fifth = -1;
        Engine::M_NoteTrace = []( double, int note, int source, bool on, double )
        {
            if ( source == 4 && note % 12 == 7 ) fifth = on ? note : -1;   // on C the fifth is the G
        };
        auto    held = std::make_unique<Engine>();
        Engine &e = *held;
        e.setParam( ParamIdE::SCALE, 0.0f );
        e.setParam( ParamIdE::ROOT_NOTE, 0.0f );
        e.setParam( ParamIdE::BRAIN_FOUNDATION, 0.7f );
        e.setParam( ParamIdE::FLOOR_FIFTH, 0.6f );
        e.setParam( ParamIdE::FLOOR_SPREAD, 0.0f );
        e.setParam( ParamIdE::FLOOR_SUB, 0.0f );
        e.setParam( ParamIdE::PEDAL, 1.0f );   // the root stays, so that only the keys move the fifth
        e.setParam( ParamIdE::AUTO_RATE, 60.0f );
        e.setParam( ParamIdE::RELEASE, 0.5f );
        const bool opened = openOffline( e, true, 137 );
        int        at = -1, kept = -1, away = -1, still = -1, back = -1;
        if ( opened )
        {
            for ( int k = 0; k < 20 && fifth < 0; ++k ) (void)render( e, 1.0 );
            at = fifth;
            e.noteOn( at + 12, 0.8f, 0 );
            (void)render( e, 2.0 );
            kept = fifth;
            e.noteOff( at + 12, 0 );
            e.noteOn( at + 1, 0.8f, 0 );
            (void)render( e, 1.0 );
            away = fifth;
            (void)render( e, 4.0 );
            still = fifth;
            e.noteOff( at + 1, 0 );
            (void)render( e, 4.0 );
            back = fifth;
        }
        Engine::M_NoteTrace = nullptr;
        if ( !opened ) return 1;
        check( at >= 0 && kept == at && away == -1 && still == -1 && back == at,
               "floor: the fifth gives way to a note that rubs with it and comes back after",
               fmt( "the fifth on key %d; an octave over it held: %d; a semitone: %d, five seconds on %d; let go: %d", at,
                    kept, away, still, back ) );
    }

    // 138. The conductor hears the floor (24.12.2026): with the foundation's G2 handed to it no note of two hours is a
    //      minor second or ninth over it, without there are some. And a foundation whose root moves waits for a key it
    //      would rub with: C under a held G#, the root sent to G -- it stays on C; the key let go, it goes.
    if ( wanted( 138, "The conductor hears the foundation, and it waits for the music (24.12.2026)" ) )
    {
        auto freqOf = []( int n ) { return ConcertA * std::pow( 2.0, ( n - 69 ) / 12.0 ); };
        int  rubs[2] = { 0, 0 }, notes[2] = { 0, 0 };
        for ( int with = 0; with < 2; ++with )
            for ( std::uint64_t seed = 1; seed <= 4; ++seed )
            {
                ClusterBrain b;
                BrainParams  p;
                p.m_on = true;
                p.m_consonance = 0.6f;
                p.m_low = 48;
                p.m_high = 72;
                b.reset( seed, 43 );
                const double floor[2] = { freqOf( 31 ), freqOf( 43 ) };
                for ( double t = 0.0; t < 1800.0; t += 0.05 )
                {
                    b.setRoot( 43 );
                    b.hearFloor( floor, with ? 2 : 0 );
                    b.update( 0.05, p, -1, freqOf,
                              [&]( const BrainEvent &e )
                              {
                                  if ( e.m_type != BrainEvent::TypeE::NOTE_ON ) return;
                                  ++notes[with];
                                  rubs[with] += e.m_note == 44 || e.m_note == 56;
                              } );
                }
            }
        check( rubs[0] > 0 && rubs[1] == 0 && notes[1] > notes[0] * 8 / 10,
               "conductor: no minor second or ninth over the foundation it hears",
               fmt( "deaf to it %d of %d notes, hearing it %d of %d", rubs[0], notes[0], rubs[1], notes[1] ) );

        static int floorNote = -1;   // the foundation's note while it sounds
        floorNote = -1;
        Engine::M_NoteTrace = []( double, int note, int source, bool on, double )
        {
            if ( source != 4 ) return;
            if ( on ) floorNote = note;
            else if ( floorNote == note ) floorNote = -1;
        };
        auto    held = std::make_unique<Engine>();
        Engine &e = *held;
        e.setParam( ParamIdE::SCALE, 0.0f );
        e.setParam( ParamIdE::ROOT_NOTE, 0.0f );
        e.setParam( ParamIdE::BRAIN_FOUNDATION, 0.7f );
        e.setParam( ParamIdE::FLOOR_FIFTH, 0.0f );
        e.setParam( ParamIdE::FLOOR_SPREAD, 0.0f );
        e.setParam( ParamIdE::FLOOR_SUB, 0.0f );
        e.setParam( ParamIdE::BRAIN_DENSITY, 1.0f );
        e.setParam( ParamIdE::AUTO_RATE, 60.0f );
        e.setParam( ParamIdE::RELEASE, 0.5f );
        e.setJamRoot( 0 );
        const bool opened = openOffline( e, true, 138 );
        int        at = -1, waits = -1, goes = -1;
        if ( opened )
        {
            for ( int k = 0; k < 20 && floorNote < 0; ++k ) (void)render( e, 1.0 );
            at = floorNote;
            // the G nearest under the C, and the G# a semitone over it and over its octave: one of them rubs wherever
            // audibleFoundation() puts the G
            for ( int k : { 32, 44, 56 } ) e.noteOn( k, 0.8f, 0 );
            (void)render( e, 1.0 );
            e.setJamRoot( 7 );
            (void)render( e, 5.0 );
            waits = floorNote;
            for ( int k : { 32, 44, 56 } ) e.noteOff( k, 0 );
            (void)render( e, 5.0 );
            goes = floorNote;
        }
        Engine::M_NoteTrace = nullptr;
        if ( !opened ) return 1;
        check( at >= 0 && at % 12 == 0 && waits == at && goes >= 0 && goes % 12 == 7,
               "floor: the foundation waits for a note it would rub with",
               fmt( "on key %d; the root gone to G under a held G#: %d; let go: %d", at, waits, goes ) );
    }

    // 139. A journey's step is the same wherever it is taken (25.12.2026, Handover.h). The instrument carries
    //      composeStep()'s plan out knob by knob through its host's parameters and then finishes it; the command line and
    //      the journeys' renderer hand it to applyStep(). Two steps, the first at once, the second in a glide: the note
    //      logs and the near events agree to the last one. And the renderer's blocks of 512: the near events are there
    //      -- until this day it had none -- and of the same kinds.
    if ( wanted( 139, "A journey's step: the instrument's path and the programs' (25.12.2026)" ) )
    {
        static std::vector<std::array<int, 4>> notes;   // begun and let go: ms, note, source, on
        struct Heard
        {
            std::vector<std::array<int, 4>> m_notes;
            std::vector<int>                m_kinds;   // the near events' sources in their order
            int                             m_events = 0, m_near = 0, m_root = -1;
            bool                            m_ok = false;
        };
        // A flute comes near in the first (Overblown), falling drops in the second (Cistern).
        const std::vector<int> steps = { findPreset( "Lulled Swing" ), findPreset( "Calming Swell" ) };
        auto                   play = [&]( bool instrument, int block )
        {
            Heard h;
            notes.clear();
            Engine::M_NoteTrace = []( double t, int note, int source, bool on, double )
            { notes.push_back( { static_cast<int>( std::lround( t * 1000.0 ) ), note, source, on ? 1 : 0 } ); };
            auto                         held = std::make_unique<Engine>();
            Engine                      &e = *held;
            e.setParam( ParamIdE::PIECE_RESTS, 0.0f );   // no episodes: near events are to be compared, not waited for
            std::array<float, NumParams> host{};         // the instrument's own parameters, as a host keeps them
            for ( int k = 0; k < NumParams; ++k )
                host[static_cast<size_t>( k )] = e.param( static_cast<ParamIdE>( k ) );
            auto step = [&]( int s, double glide )
            {
                StepRequest r;
                r.m_preset = steps[static_cast<size_t>( s )];
                r.m_glide = glide;
                r.m_journey = true;
                r.m_atOnce = s == 0;
                r.m_keyed = s > 0;
                r.m_steps = steps;
                r.m_step = s;
                if ( instrument )
                {
                    const StepPlan p =
                        composeStep( r, [&host]( ParamIdE id ) { return host[static_cast<size_t>( id )]; } );
                    if ( p.m_glide > 0.0 ) e.beginMorph( p.m_glide );
                    for ( const auto &[id, v] : p.m_set )
                    {
                        host[static_cast<size_t>( id )] = v;
                        e.setParam( id, v );
                    }
                    e.finishStep( p );
                }
                else
                    e.applyStep( composeStep( r, e.knobs() ) );
            };
            e.setRealtime( false );
            step( 0, 0.0 );
            EngineConfig c;
            c.m_maxHostBlock = 256;
            c.m_gpuBlock = block;
            c.m_realtimeGpuClass = false;
            c.m_seed = 139;
            std::string error;
            h.m_ok = steps[0] >= 0 && steps[1] >= 0 && e.prepare( c, &error );
            int last = -1;
            for ( int k = 0; h.m_ok && k < 1200; ++k )
            {
                if ( k == 600 ) step( 1, 8.0 );
                (void)render( e, 0.1 );
                if ( e.nearEvents() != h.m_events && e.nearSource() >= 0 )
                {
                    h.m_events = e.nearEvents();
                    h.m_kinds.push_back( last = e.nearSource() );
                }
            }
            h.m_near = e.nearNotes();
            h.m_root = static_cast<int>( std::lround( e.param( ParamIdE::ROOT_NOTE ) ) );
            h.m_notes = notes;
            Engine::M_NoteTrace = nullptr;
            return h;
        };
        const Heard a = play( true, 128 ), b = play( false, 128 ), c = play( false, 512 );
        if ( !a.m_ok || !b.m_ok || !c.m_ok ) return 1;
        const bool two = std::any_of( a.m_kinds.begin(), a.m_kinds.end(), [&a]( int k ) { return k != a.m_kinds[0]; } );
        auto       kinds = []( const Heard &h )
        {
            std::string s;
            for ( int k : h.m_kinds )
                s += ( s.empty() ? "" : ", " ) + std::string( paramDesc( ParamIdE::FORE_TYPE ).m_choices[k] );
            return s.empty() ? std::string( "none" ) : s;
        };
        check(
            a.m_notes.size() > 10 && a.m_notes == b.m_notes && a.m_near > 0 && a.m_near == b.m_near &&
                a.m_kinds == b.m_kinds && a.m_root == b.m_root && two,
            "step: the instrument's path and the programs' play the same notes and near events",
            fmt(
                "%zu and %zu notes begun or let go in two minutes, %s; near events %d (%s) and %d (%s), their notes %d "
                "and %d; the root %d and %d",
                a.m_notes.size(), b.m_notes.size(), a.m_notes == b.m_notes ? "the same" : "DIFFERENT", a.m_events,
                kinds( a ).c_str(), b.m_events, kinds( b ).c_str(), a.m_near, b.m_near, a.m_root, b.m_root ) );
        const double share = static_cast<double>( c.m_notes.size() ) / static_cast<double>( a.m_notes.size() );
        check( c.m_events > 0 && std::abs( c.m_events - a.m_events ) <= 1 && c.m_root == a.m_root && share > 0.7 &&
                   share < 1.4 && !c.m_kinds.empty() && c.m_kinds.front() == a.m_kinds.front() &&
                   c.m_kinds.back() == a.m_kinds.back(),
               "step: in the renderer's blocks of 512 as well",
               fmt( "near events %d (%s; 128: %d), notes %.2f of as many, the root %d and %d", c.m_events,
                    kinds( c ).c_str(), a.m_events, share, c.m_root, a.m_root ) );
    }

    // 140. Nothing runs at another speed because of the block or the rate (25.12.2026, FieldTicksPerSecond). The
    //      feedback picture, the pond, the islands and the wind with its chimes stepped once or twice a block: in the
    //      renderer's 512 they ran at a quarter of their speed, at 96 kHz at twice. Now the octaves of the sound move
    //      the same way in all three.
    if ( wanted( 140, "Pictures and wind: one speed at 128, 512 and 96 kHz (25.12.2026)" ) )
    {
        struct Scene
        {
            const char                             *m_name;
            std::vector<std::pair<ParamIdE, float>> m_set;
        };
        auto life = []( LifeModeE m, float rate ) -> std::vector<std::pair<ParamIdE, float>>
        {
            return { { ParamIdE::LIFE_MODE, static_cast<float>( m ) },
                     { ParamIdE::LIFE_DEPTH, 1.0f },
                     { ParamIdE::LIFE_RATE, rate } };
        };
        const Scene scenes[] = {
            { "feedback", life( LifeModeE::FEEDBACK, 0.6f ) },
            { "rain", life( LifeModeE::RAIN, 0.6f ) },
            { "islands", life( LifeModeE::ISLANDS, 0.8f ) },
            { "chimes",
              { { ParamIdE::CHIMES, 1.0f },
                { ParamIdE::WIND, 0.6f },
                { ParamIdE::GUSTS, 0.7f },
                { ParamIdE::DEPTH, 0.0f } } },
        };
        std::string told;
        bool        good = true;
        for ( const Scene &s : scenes )
        {
            std::vector<double> course[3];
            const double        rates[3] = { Rate, Rate, 2.0 * Rate };
            const int           blocks[3] = { 128, 512, 128 };
            const bool          notes = s.m_set.size() == 3;   // the pictures shape a chord, the chimes sound alone
            for ( int k = 0; k < 3; ++k )
            {
                auto    held = std::make_unique<Engine>();
                Engine &e = *held;
                quietEffects( e );
                e.setParam( ParamIdE::MOTION, 0.0f );
                e.setParam( ParamIdE::BRAIN_ON, 0.0f );
                for ( const auto &[id, v] : s.m_set ) e.setParam( id, v );
                e.setRealtime( false );
                EngineConfig c;
                c.m_sampleRate = rates[k];
                c.m_maxHostBlock = 256;
                c.m_gpuBlock = blocks[k];
                c.m_realtimeGpuClass = false;
                c.m_seed = 140;
                std::string error;
                if ( !e.prepare( c, &error ) ) return 1;
                if ( notes )
                    for ( int n : { 45, 52, 57, 64 } ) e.noteOn( n, 0.8f, 0 );
                course[k] = bandCourse( render( e, 16.0 * rates[k] / Rate ), rates[k] );
                course[k].erase( course[k].begin(), course[k].begin() + 7 * 20 );   // the first second: the notes begin
            }
            const double wide = alike( course[0], course[1] ), fast = alike( course[0], course[2] );
            good = good && wide > 0.9 && fast > 0.8;
            told += fmt( "%s%s %.3f and %.3f", told.empty() ? "" : "; ", s.m_name, wide, fast );
        }
        check( good, "fields: the octaves' levels move alike in blocks of 512 and at 96 kHz", told );
    }

    // 141. The sea keeps its pace (25.12.2026, Sea.h). A swell of 14 s glides to one of 6 s in a minute, five hours into
    //      a night: the waves that come in at the middle of the shore are counted before, in and after the glide. The way
    //      it was worked out until then stands beside it, k x - w t with a t summed in single precision block by block.
    if ( wanted( 141, "The swell glides, after five hours (25.12.2026)" ) )
    {
        constexpr double Dt = 128.0 / Rate, Hours = 5.0, From = 14.0, To = 6.0, Glide = 60.0;
        Swell            sea;
        float            clock = 0.0f;
        std::int64_t     taken = 0;
        auto             sail = [&]( double seconds )
        {
            for ( auto n = static_cast<std::int64_t>( seconds / Dt ); n > 0; --n, ++taken )
            {
                sea.step( From, Dt, taken == 0 );
                clock += static_cast<float>( Dt );
            }
        };
        // The old clock's speed is that of the last minute: over the hours, what it runs too fast and too slow cancels.
        // Two loops, and not one that notes the clock at a mark: MSVC 19.52 drops all that comes before the mark there.
        sail( Hours * 3600.0 - 60.0 );
        const float minuteAgo = clock;
        sail( 60.0 );
        const double ran = static_cast<double>( clock - minuteAgo ) / 60.0;
        int          waves[3] = {}, raced[3] = {};
        double       now = sea.height( 40.0 ), old = 0.0, was = now, wasOld = 0.0, step = 0.0;
        const double spans[3] = { 120.0, Glide, 120.0 };
        double       t = Hours * 3600.0;   // the old formula's clock as it should have run: the racing alone
        for ( int part = 0; part < 3; ++part )
            for ( double s = 0.0; s < spans[part]; s += Dt, t += Dt )
            {
                const double period = part == 0 ? From : part == 2 ? To : From + ( To - From ) * s / Glide;
                sea.step( period, Dt, false );
                now = sea.height( 40.0 );
                old = std::sin( -TwoPiD / period * t );
                waves[part] += was < 0.0 && now >= 0.0;
                raced[part] += wasOld < 0.0 && old >= 0.0;
                step = std::max( step, std::fabs( now - was ) );
                was = now;
                wasOld = old;
            }
        const double pace[3] = { waves[0] / 2.0, waves[1] / ( Glide / 60.0 ), waves[2] / 2.0 };
        check(
            taken > 6700000 && pace[0] > 3.0 && pace[0] < 7.0 && pace[1] > 4.0 && pace[1] < 12.0 && pace[2] > 7.0 && pace[2] < 14.0 &&
                raced[1] > 60 && ran < 0.8 && step < 0.02,
            "sea: the waves keep their pace while the swell glides",
            fmt( "a minute: %.1f, in the glide %.1f, after it %.1f; as it was %.1f, %.0f, %.1f, and its clock ran at "
                 "%.0f %% after five hours",
                 pace[0], pace[1], pace[2], raced[0] / 2.0, raced[1] / ( Glide / 60.0 ), raced[2] / 2.0,
                 100.0 * ran ) );
    }

    // 142. A held note's slow oscillators after eight hours (25.12.2026, Clocks.h): where each stands is right to a ten
    //      thousandth of a turn, and when its rate glides it turns at that rate, not at the rate's change times the hours.
    if ( wanted( 142, "A voice's clocks after eight hours (25.12.2026)" ) )
    {
        constexpr double Dt = 128.0 / Rate, Hours = 8.0;
        VoiceClock       clock;
        VoiceRates       r;
        r.m_drift = 0.11f;
        r.m_shimmer = 1.7f;
        r.m_stream = 0.05f;
        r.m_grain = 12.5f;
        float       plain = 0.0f;   // as m_time was summed
        double      drift = 0.0, shimmer = 0.0;
        VoiceClocks c;
        const auto  night = static_cast<std::int64_t>( Hours * 3600.0 / Dt );
        for ( std::int64_t b = 0; b < night; ++b )
        {
            c = clock.advance( Dt, r );
            plain += static_cast<float>( Dt );
        }
        drift = static_cast<double>( r.m_drift ) * Dt * static_cast<double>( night );
        shimmer = static_cast<double>( r.m_shimmer ) * Dt * static_cast<double>( night );
        double worst = 0.0;
        for ( int k = 0; k < 2000; ++k )
        {   // a partial's own share of the rate and its phase, as the card draws them
            const float  factor = 0.5f + 0.001f * static_cast<float>( k ), phase = 0.0005f * static_cast<float>( k );
            const double want[2] = { factor * drift + phase, factor * shimmer + phase };
            const float  got[2] = { turnOf( factor, c.m_drift, phase ), turnOf( factor, c.m_shimmer, phase ) };
            for ( int j = 0; j < 2; ++j )
            {
                double d = got[j] - ( want[j] - std::floor( want[j] ) );
                d -= std::round( d );
                worst = std::max( worst, std::fabs( d ) );
            }
        }
        const double late = 1.0 - plain / ( Dt * static_cast<double>( night ) );
        // the rate glides from 0.11 to 0.21 Hz in a minute
        double     most = 0.0, mostOld = 0.0, t = Dt * static_cast<double>( night );
        float      at = turnOf( 1.0f, c.m_drift, 0.0f );
        double     atOld = r.m_drift * t;
        const auto minute = static_cast<int>( 60.0 / Dt );
        for ( int b = 1; b <= minute; ++b )
        {
            r.m_drift = 0.11f + 0.1f * static_cast<float>( b ) / static_cast<float>( minute );
            c = clock.advance( Dt, r );
            t += Dt;
            const float next = turnOf( 1.0f, c.m_drift, 0.0f );
            float       d = next - at;
            d -= std::round( d );
            most = std::max( most, static_cast<double>( std::fabs( d ) ) / Dt );
            mostOld = std::max( mostOld, std::fabs( r.m_drift * t - atOld ) / Dt );
            at = next;
            atOld = r.m_drift * t;
        }
        check( worst < 1.0e-4 && most < 0.25 && mostOld > 10.0 && late > 0.1,
               "clocks: a held note's slow oscillators are right after a night, also while their rate glides",
               fmt( "off by at most %.6f of a turn after %.0f h (the old clock was %.0f %% late); a rate gliding from "
                    "0.11 to 0.21 Hz turns at most %.3f times a second (as it was: %.1f)",
                    worst, Hours, 100.0 * late, most, mostOld ) );
    }

    // 143. A near event keeps what it is until it ends (25.12.2026, NearLayer.h). A low cello of 18 seconds sounds when a
    //      glide of six seconds into a preset with falling drops begins: its source stays the bow to its last breath, and
    //      the next event is the drops. And a step's recordings are read on a thread of the layer's own.
    if ( wanted( 143, "A near event in a glide; the recordings off the message thread (25.12.2026)" ) )
    {
        const int bow = findNearPreset( "Cello Under" );
        const int into = findPreset( "Calming Swell" );   // Auto brings Cistern
        auto      held = std::make_unique<Engine>();
        Engine   &e = *held;
        e.applyNearPreset( bow );
        e.setParam( ParamIdE::PIECE_RESTS, 0.0f );   // no episodes: the near layer's own clock is what is asked here
        e.setParam( ParamIdE::FORE_RATE, 10.0f );
        e.setParam( ParamIdE::FORE_CHANCE, 1.0f );
        const bool opened = bow > 0 && into >= 0 && openOffline( e, true, 143 );
        const int  first = static_cast<int>( std::lround( e.param( ParamIdE::FORE_TYPE ) ) );
        int        second = -1, kept = 0, turned = 0, after = -1, events = 0;
        double     longest = 0.0;
        if ( opened )
        {
            for ( int k = 0; k < 600 && e.nearSource() < 0; ++k ) (void)render( e, 0.1 );
            (void)render( e, 2.0 );
            StepRequest r;
            r.m_preset = into;
            r.m_glide = 6.0;
            r.m_journey = true;
            const StepPlan p = composeStep( r, e.knobs() );
            events = e.nearEvents();
            e.applyStep( p );
            second = static_cast<int>( std::lround( e.param( ParamIdE::FORE_TYPE ) ) );
            for ( int k = 0; k < 1500 && after < 0; ++k )
            {
                (void)render( e, 0.1 );
                const int s = e.nearSource();
                if ( e.nearEvents() > events && s >= 0 )
                    after = s;
                else if ( s >= 0 )
                {
                    s == first ? ++kept : ++turned;
                    longest = 0.1 * ( k + 1 );
                }
            }
        }
        if ( !opened ) return 1;
        check( first != second && kept > 80 && turned == 0 && longest > 8.0 && after == second,
               "near: an event keeps its source through a glide, the next takes the new one",
               fmt( "%s for %.1f s after the step began, %d blocks as anything else; the next: %s",
                    paramDesc( ParamIdE::FORE_TYPE ).m_choices[first], longest, turned,
                    after >= 0 ? paramDesc( ParamIdE::FORE_TYPE ).m_choices[after] : "none" ) );

        if ( nearClipsReady() )
        {
            NearLayer layer;
            layer.prepare( Rate, 143 );
            const auto t0 = std::chrono::steady_clock::now();
            layer.requestClips( "Archive/Radio/Quiet-Please/" );
            const auto t1 = std::chrono::steady_clock::now();
            for ( int k = 0; k < 3000 && layer.loadingClips(); ++k )
                std::this_thread::sleep_for( std::chrono::milliseconds( 10 ) );
            const auto t2 = std::chrono::steady_clock::now();
            const int  there = layer.clips();
            layer.requestClips( nullptr );
            auto ms = []( auto d ) { return std::chrono::duration<double, std::milli>( d ).count(); };
            check(
                ms( t1 - t0 ) < 20.0 && there > 1 && !layer.loadingClips(),
                "near: a step's recordings are read behind its back",
                fmt( "asked for in %.2f ms, %d recordings there after %.0f ms", ms( t1 - t0 ), there, ms( t2 - t0 ) ) );
        }
        else
            std::printf( "  --    near: the recordings are not installed here (skipped)\n" );
    }

    // 144. Binaural tells front from back and high from low (25.12.2026, Pinna.h). Both ears hear a source in the middle
    //      alike, so all there is to tell is its colour between 3 and 12 kHz -- which the power norm took out again. Front
    //      against behind and flat against raised differ there now by several dB and below 1 kHz hardly; the loudness is
    //      what it was; and with Binaural off its knobs change nothing.
    if ( wanted( 144, "Binaural: front, back and height (25.12.2026)" ) )
    {
        auto play = [&]( bool on, float height, bool behind, double &f1 )
        {
            auto    held = std::make_unique<Engine>();
            Engine &e = *held;
            quietEffects( e );
            e.setParam( ParamIdE::MOTION, 0.0f );
            e.setParam( ParamIdE::STEREO, 0.0f );
            e.setParam( ParamIdE::TILT, 0.6f );
            e.setParam( ParamIdE::BINAURAL, on ? 1.0f : 0.0f );
            e.setParam( ParamIdE::BINAURAL_HEIGHT, height );
            e.setParam( ParamIdE::BINAURAL_ORBIT, behind ? 0.25f : 0.0f );
            std::vector<float> lr;
            if ( !openOffline( e, false, 144 ) ) return lr;
            e.noteOn( 62, 0.8f, 0 );
            (void)render( e, 2.0 );   // half round at a quarter turn a second
            e.setParam( ParamIdE::BINAURAL_ORBIT, 0.0f );
            (void)render( e, 0.5 );
            lr = render( e, 1.0 );
            f1 = soundingHz( e );
            return lr;
        };
        double                   f1 = 0.0;
        const std::vector<float> front = play( true, 0.0f, false, f1 ), back = play( true, 0.0f, true, f1 ),
                                 high = play( true, 1.0f, false, f1 ), off = play( false, 0.0f, false, f1 ),
                                 same = play( false, 1.0f, true, f1 );
        if ( front.empty() || back.empty() || high.empty() || off.empty() || same.empty() ) return 1;
        auto apart = [&]( const std::vector<float> &a, const std::vector<float> &b, double lo, double hi, double &at )
        {
            double most = 0.0;
            for ( int k = 1; k * f1 < hi; ++k )
            {
                if ( k * f1 < lo ) continue;
                double power[2] = { 0.0, 0.0 };
                for ( int c = 0; c < 2; ++c )
                {
                    power[0] += std::norm( toneAt( a, 0, a.size() / 2, k * f1, c ) );
                    power[1] += std::norm( toneAt( b, 0, b.size() / 2, k * f1, c ) );
                }
                const double d = 10.0 * std::log10( power[1] / power[0] );
                if ( std::fabs( d ) > std::fabs( most ) )
                {
                    most = d;
                    at = k * f1;
                }
            }
            return most;
        };
        double       at[4] = {};
        const double behind = apart( front, back, 3000.0, 12000.0, at[0] ),
                     low = apart( front, back, 0.0, 700.0, at[1] ), up = apart( front, high, 3000.0, 12000.0, at[2] );
        const double on = rmsDb( front, 0, front.size() / 2 ), without = rmsDb( off, 0, off.size() / 2 );
        const bool   untouched =
            off.size() == same.size() && std::memcmp( off.data(), same.data(), sizeof( float ) * off.size() ) == 0;
        check( std::fabs( behind ) > 4.0 && std::fabs( behind ) < 25.0 && std::fabs( low ) < 1.5 &&
                   std::fabs( up ) > 3.0 && std::fabs( on - without ) < 2.0 && untouched,
               "binaural: behind and above sound different from in front",
               fmt( "behind %+.1f dB at %.0f Hz (under 700 Hz %+.1f), raised %+.1f dB at %.0f Hz; the mode %+.1f dB "
                    "louder than without; off: %s",
                    behind, at[0], low, up, at[2], on - without, untouched ? "bit for bit" : "CHANGED" ) );
    }

    // 145. The card stops working in the middle of a sound (25.12.2026): it ends in a short fade, there is silence from
    //      then on, the engine says what happened, and closing it does not hang. A driver cannot be broken for a test, so
    //      the failure is injected (failCardAfter), offline and on the worker's thread.
    if ( wanted( 145, "The graphics card fails while the sound plays (25.12.2026)" ) )
    {
        for ( int live = 0; live < 2; ++live )
        {
            auto    held = std::make_unique<Engine>();
            Engine &e = *held;
            quietEffects( e );
            e.setParam( ParamIdE::BRAIN_ON, 0.0f );
            e.setRealtime( live == 1 );
            EngineConfig c;
            c.m_maxHostBlock = 256;
            c.m_realtimeGpuClass = false;
            c.m_seed = 145;
            std::string error;
            if ( !e.prepare( c, &error ) ) return 1;
            const bool         fine = e.cardError().empty();
            std::vector<float> lr;
            auto               run = [&]( double seconds )
            {
                const auto blocks = static_cast<int>( seconds * Rate / 256 );
                for ( int b = 0; b < blocks; ++b )
                {
                    const std::vector<float> one = render( e, 256.5 / Rate );
                    lr.insert( lr.end(), one.begin(), one.end() );
                    if ( live == 1 ) std::this_thread::sleep_for( std::chrono::milliseconds( 5 ) );
                }
            };
            for ( int n : { 50, 57, 62 } ) e.noteOn( n, 0.8f, 0 );
            run( 1.5 );
            const size_t before = lr.size() / 2;
            e.failCardAfter( 20 );
            run( 1.5 );
            const std::string said = e.cardError();
            const size_t      end = lr.size() / 2;
            size_t            last = 0;
            for ( size_t i = 0; i < end; ++i )
                if ( std::fabs( lr[2 * i] ) + std::fabs( lr[2 * i + 1] ) > 1.0e-6f ) last = i;
            auto steepest = [&lr]( size_t from, size_t to )
            {   // the largest second difference: what a click has and a tone has not
                double most = 0.0;
                for ( size_t i = from + 2; i < to; ++i )
                    for ( size_t ch = 0; ch < 2; ++ch )
                        most = std::max( most, std::fabs( static_cast<double>( lr[2 * i + ch] ) -
                                                          2.0 * lr[2 * ( i - 1 ) + ch] + lr[2 * ( i - 2 ) + ch] ) );
                return most;
            };
            const double sound = steepest( before / 2, before ), ending = steepest( before, end );
            const auto   t0 = std::chrono::steady_clock::now();
            held.reset();
            const double closing = std::chrono::duration<double>( std::chrono::steady_clock::now() - t0 ).count();
            check( fine && !said.empty() && last > before && last < before + Second / 2 && ending < 1.5 * sound &&
                       closing < 2.0,
                   live == 1 ? "card: it fails on the worker's thread, the sound fades, then silence"
                             : "card: it fails offline, the sound fades, then silence",
                   fmt( "the last sound %.0f ms after the failure was asked for; the steepest corner %.5f, before it "
                        "%.5f; closed in %.2f s; \"%s\"",
                        ( static_cast<double>( last ) - static_cast<double>( before ) ) * 1000.0 / Rate, ending, sound,
                        closing, said.c_str() ) );
        }
        auto       again = std::make_unique<Engine>();
        const bool opened = openOffline( *again, true, 145 );
        check( opened && again->cardError().empty() && rmsDb( render( *again, 20.0 ), 0, 20 * Second ) > -80.0,
               "card: a failure asked for by a test does not last", opened ? "the next engine plays" : "NOT OPENED" );
    }

    // 146. The preset search finds what sounds (25.12.2026, Search.h): ten words, how many presets each finds by name or
    //      group as it was, and now.
    if ( wanted( 146, "The preset search: names first, then what sounds (25.12.2026)" ) )
    {
        const PresetSearch index;
        std::string        told, why;
        bool               good = index.size() == numPresets();
        int                more = 0;
        for ( const char *w :
              { "chimes", "thunder", "harp", "sea", "rain", "bells", "choir", "Regen", "Glocken", "Fl\xC3\xB6te" } )
        {
            const auto        ask = index.ask( w );
            const std::string text = PresetSearch::fold( w );
            int               before = 0, now = 0;
            for ( int i = 0; i < index.size(); ++i )
            {
                const bool named =
                    PresetSearch::fold( preset( i ).m_name ).find( text ) != std::string::npos ||
                    PresetSearch::fold( PresetGroupNames[preset( i ).m_group] ).find( text ) != std::string::npos;
                const FoundE f = index.find( ask, i, &why );
                before += named;
                now += f != FoundE::NOT;
                good = good && ( !named || f >= FoundE::GROUP ) &&
                       ( f == FoundE::SOUND || f == FoundE::EVENT ) == !why.empty();
            }
            more += now > before;
            told += fmt( "%s%s %d -> %d", told.empty() ? "" : ", ", text.c_str(), before, now );
        }
        // every preset with a sounding rain is found by it, in both languages, and one without is not found by its sound
        float      v[NumParams];
        int        wrong = 0;
        const auto rain = index.ask( "Regen" );
        for ( int i = 0; i < numPresets(); i += 7 )
        {
            presetValues( i, v, nullptr );
            const FoundE f = index.find( rain, i, &why );
            if ( v[static_cast<int>( ParamIdE::RAIN )] > 0.0f && f == FoundE::NOT ) ++wrong;
            if ( v[static_cast<int>( ParamIdE::RAIN )] <= 0.0f && f == FoundE::SOUND ) ++wrong;
        }
        check( good && more >= 9 && wrong == 0, "search: found by what sounds in it, the names first",
               told + fmt( "; %d wrong", wrong ) );
    }

    finishTest();
    if ( g_sel.m_list ) return 0;
    for ( size_t r = 0; r < g_sel.m_only.size(); ++r )
        if ( !g_sel.m_hit[r] )
        {
            std::printf( "selftest: --only %d-%d matches no test\n", g_sel.m_only[r].first, g_sel.m_only[r].second );
            return 2;
        }
    std::vector<size_t> order( g_sel.m_times.size() );
    for ( size_t i = 0; i < order.size(); ++i ) order[i] = i;
    std::sort( order.begin(), order.end(),
               []( size_t a, size_t b ) { return g_sel.m_times[a].first > g_sel.m_times[b].first; } );
    double total = 0.0;
    for ( const auto &t : g_sel.m_times ) total += t.first;
    std::printf( "%zu tests in %.1f s; the slowest:\n", g_sel.m_times.size(), total );
    for ( size_t i = 0; i < order.size() && i < 5; ++i )
        std::printf( "  %4d  %7.1f s  %s\n", g_sel.m_times[order[i]].second, g_sel.m_times[order[i]].first,
                     g_sel.m_titles[order[i]].c_str() );
    std::printf( g_failures == 0 ? "selftest passed\n" : "selftest: %d FAILED\n", g_failures );
    return g_failures == 0 ? 0 : 1;
}
