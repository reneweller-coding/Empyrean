/**
 * @file main.cpp
 * @brief empy_render: the instrument offline, without a window -- the conductor alone for minutes
 *        or hours, a chord played and held, or a journey for a whole night -- into 24-bit WAVs,
 *        with a line every ten seconds.
 *
 *     empy_render [--seconds S (120)] [--out FILE] [--seed N] [--preset NAME|N] [--set key=value]... [--mod ROWS]
 *                    [--chord 50,57,62,66] [--hold S] [--no-brain] [--journey NAME|FILE] [--journey-seed N]
 *                    [--route NAME|FILE] [--route-speed X] [--fill] [--log S] [--note-log]
 *                    [--then NAME|N --at S --glide S [--then-only LIST]] [--hold-pitch N]
 *                    [--jam-lead FILE | --jam-follow FILE [--jam-hear 0|1] [--jam-seed N] [--jam-loss P]]
 *     empy_render --dump-params        (the parameter table as JSON, for Tools/manual/make_manual.py)
 *     empy_render --search WORDS       (what the panel's preset search finds, and why; no sound, no card)
 *
 * --preset loads a factory preset (its name, or its number 0 .. 2047) with its matrix; --set takes any
 * key of the parameter table (Core/include/additiv/Params.h) after it; a choice takes its index or its
 * name ("--set auto_mode=Free", "--set motion=Aurora"). --journey plays a journey (Journey.h): one that
 * comes with the instrument by its name ("Whole Night - Deep Space"), or a .journey file; each step
 * glides into its preset as the instrument does. --route walks a route over the preset map (Route.h):
 * one that comes with the instrument by its name ("Dawn") or a .route file, the sound the blend of
 * the presets round the cursor, followed over Map Glide. --fill lets the conductor's chord arrive within
 * seconds, as a preset chosen on the panel does, instead of entering one voice at a time. The WAV is written as it is rendered; beyond an hour
 * it is cut into files of an hour (render-01.wav, render-02.wav, ...). --then glides into a second preset at --at
 * seconds over --glide seconds, as a journey's step does (the conductor kept on): one transition of a journey, for
 * Tools/presets/journey_transitions.py. --then-only glides only some of the second preset's parameters in and keeps
 * the first's for the rest, to find which part of a glide does something (plan D2b): a comma list of sections of the
 * parameter table ("Filter", "Motion"; any case), parameter keys ("cutoff") and "mod" (the matrix); a list that
 * begins with "-" takes everything but what it names. --hold-pitch sets Engine::setHoldPitch (plan D2b), 1 by default
 * as in the instrument (since 20.11.2026): a note that sounds where a glide changes the tuning keeps its pitch until
 * it ends; --note-log then prints each such note as `H,<s>,<source>,<note>,<Hz kept>`. --hold-pitch 0 renders as the
 * instrument did before, every sounding note retuned into the new tuning.
 *
 * The family jam offline (plan E3, 20.11.2026; JamSim.h, as additiv_brain_audit): --jam-lead FILE writes what a
 * leader's audio thread posts before each block (the conductor's root and the notes both conductors sound, on a
 * change: Engine::jamNotes with setJamLead on); --jam-follow FILE plays the engine as a follower of such a file over
 * the simulated network, the leader's root held (setJamRoot) and with --jam-hear 1 ("Hear leader") its notes heard
 * (setJamHeard), as PluginProcessor hands them over before each block.
 * @author Rene Weller
 */
#include "additiv/Engine.h"
#include "additiv/Journey.h"
#include "additiv/PresetMap.h"
#include "additiv/Route.h"
#include "additiv/Presets.h"
#include "additiv/Scene.h"
#include "additiv/Search.h"
#include "JamSim.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;
using namespace additiv;

namespace
{

/** @brief The repository root: the first folder above the program that holds CMakeLists.txt and Core. @return the root (the working directory as a fallback) */
fs::path repoRoot()
{
    wchar_t buf[MAX_PATH] = {};
    GetModuleFileNameW( nullptr, buf, MAX_PATH );
    fs::path p = fs::path( buf ).parent_path();
    for ( int up = 0; up < 5 && !p.empty(); ++up )
    {
        if ( fs::exists( p / "CMakeLists.txt" ) && fs::exists( p / "Core" ) ) return p;
        p = p.parent_path();
    }
    return fs::current_path();
}

/** @brief A 24-bit stereo WAV written as it comes: the header first with no length, the length set at close(). */
class WavStream
{
public:
    /**
     * @brief Opens the file and writes a header.
     * @param[in] path        the file
     * @param[in] sampleRate  Hz
     * @return true when it is open
     */
    bool open( const fs::path &path, int sampleRate )
    {
        m_f.open( path, std::ios::binary | std::ios::trunc );
        m_frames = 0;
        const std::uint32_t sr = static_cast<std::uint32_t>( sampleRate );
        unsigned char       h[44] = {};
        auto                put = [&]( int at, const char *s ) { std::memcpy( h + at, s, 4 ); };
        auto                u32 = [&]( int at, std::uint32_t x )
        {
            for ( int i = 0; i < 4; ++i ) h[at + i] = static_cast<unsigned char>( x >> ( 8 * i ) );
        };
        auto u16 = [&]( int at, std::uint16_t x )
        {
            h[at] = static_cast<unsigned char>( x );
            h[at + 1] = static_cast<unsigned char>( x >> 8 );
        };
        put( 0, "RIFF" );
        put( 8, "WAVE" );
        put( 12, "fmt " );
        u32( 16, 16 );
        u16( 20, 1 );
        u16( 22, 2 );
        u32( 24, sr );
        u32( 28, sr * 6 );
        u16( 32, 6 );
        u16( 34, 24 );
        put( 36, "data" );
        m_f.write( reinterpret_cast<const char *>( h ), 44 );
        return static_cast<bool>( m_f );
    }
    /**
     * @brief Appends frames.
     * @param[in] L  left
     * @param[in] R  right
     * @param[in] n  frames
     */
    void write( const float *L, const float *R, int n )
    {
        m_buf.resize( static_cast<size_t>( n ) * 6 );
        for ( int i = 0; i < n; ++i )
            for ( int c = 0; c < 2; ++c )
            {
                const float        x = c == 0 ? L[i] : R[i];
                const std::int32_t q =
                    static_cast<std::int32_t>( std::lround( std::clamp( x, -1.0f, 1.0f ) * 8388607.0f ) );
                unsigned char *o = &m_buf[static_cast<size_t>( i ) * 6 + static_cast<size_t>( c ) * 3];
                o[0] = static_cast<unsigned char>( q );
                o[1] = static_cast<unsigned char>( q >> 8 );
                o[2] = static_cast<unsigned char>( q >> 16 );
            }
        m_f.write( reinterpret_cast<const char *>( m_buf.data() ), static_cast<std::streamsize>( m_buf.size() ) );
        m_frames += n;
    }
    /** @brief Sets the lengths in the header and closes. @return true when everything was written */
    bool close()
    {
        const std::uint32_t data = static_cast<std::uint32_t>( m_frames * 6 );
        auto                u32 = [&]( std::streamoff at, std::uint32_t x )
        {
            unsigned char b[4];
            for ( int i = 0; i < 4; ++i ) b[i] = static_cast<unsigned char>( x >> ( 8 * i ) );
            m_f.seekp( at );
            m_f.write( reinterpret_cast<const char *>( b ), 4 );
        };
        u32( 4, 36 + data );
        u32( 40, data );
        const bool ok = static_cast<bool>( m_f );
        m_f.close();
        return ok;
    }
    /** @brief Frames written so far. @return the count */
    std::int64_t frames() const { return m_frames; }

private:
    std::ofstream              m_f;            ///< the file
    std::int64_t               m_frames = 0;   ///< frames written
    std::vector<unsigned char> m_buf;          ///< a block's bytes
};

/**
 * @brief Applies one --set key=value: a number, or for a choice also its name.
 * @param[in,out] e    the engine
 * @param[in]     arg  "key=value"
 * @return true when the key exists and the value was read
 */
bool applySet( Engine &e, const std::string &arg )
{
    const size_t eq = arg.find( '=' );
    if ( eq == std::string::npos ) return false;
    const std::string key = arg.substr( 0, eq ), val = arg.substr( eq + 1 );
    const ParamDesc  *d = findParam( key.c_str() );
    if ( !d ) return false;
    if ( d->m_kind == ParamKindE::CHOICE )
        for ( int i = 0; i < d->m_numChoices; ++i )
            if ( val == d->m_choices[i] )
            {
                e.setParam( d->m_id, static_cast<float>( i ) );
                return true;
            }
    if ( d->m_kind == ParamKindE::BOOL && ( val == "on" || val == "off" ) )
    {
        e.setParam( d->m_id, val == "on" ? 1.0f : 0.0f );
        return true;
    }
    char       *end = nullptr;
    const float x = std::strtof( val.c_str(), &end );
    if ( end == val.c_str() ) return false;
    e.setParam( d->m_id, x );
    return true;
}

/**
 * @brief Whether --then-only takes a parameter (or, with id < 0, the matrix) from the second preset.
 * @param[in] list  the list as given: sections, keys and "mod", comma-separated; a leading "-" inverts it
 * @param[in] id    the parameter's index, -1 for the matrix
 * @return true when the parameter glides into the second preset's value
 */
bool thenTakes( const std::string &list, int id )
{
    const bool  invert = !list.empty() && list[0] == '-';
    const auto  lower = []( std::string t )
    {
        for ( char &ch : t ) ch = static_cast<char>( std::tolower( static_cast<unsigned char>( ch ) ) );
        return t;
    };
    const std::string body = lower( invert ? list.substr( 1 ) : list );
    bool              named = false;
    for ( size_t p = 0; p <= body.size(); )
    {
        const size_t      c = body.find( ',', p );
        const std::string item = body.substr( p, c == std::string::npos ? std::string::npos : c - p );
        if ( id < 0 )
            named = named || item == "mod";
        else
        {
            const ParamDesc &d = paramDesc( static_cast<ParamIdE>( id ) );
            named = named || item == lower( d.m_section ) || item == d.m_key;
        }
        if ( c == std::string::npos ) break;
        p = c + 1;
    }
    return named != invert;
}

/**
 * @brief A string as a JSON literal.
 * @param[in] s  the text
 * @return it quoted, with quotes and backslashes escaped
 */
std::string jsonString( const char *s )
{
    std::string r = "\"";
    for ( const char *c = s ? s : ""; *c; ++c )
    {
        if ( *c == '"' || *c == '\\' ) r += '\\';
        r += *c;
    }
    return r + "\"";
}

/**
 * @brief What the panel's preset search finds, on stdout: how many as the search was until 25.12.2026 (the words as they
 *        stand, in the name or the group), how many now and by what, and some of those that only their sound finds.
 * @param[in] words  the search (umlauts written out: the command line is not UTF-8)
 */
void search( const char *words )
{
    const auto               t0 = std::chrono::steady_clock::now();
    const PresetSearch       index;
    const auto               t1 = std::chrono::steady_clock::now();
    const auto               ask = index.ask( words );
    const std::string        text = PresetSearch::fold( words );
    int                      before = 0, by[5] = {};
    std::vector<std::string> some;
    std::string              why;
    for ( int i = 0; i < index.size(); ++i )
    {
        const Preset &p = preset( i );
        if ( PresetSearch::fold( p.m_name ).find( text ) != std::string::npos ||
             PresetSearch::fold( PresetGroupNames[p.m_group] ).find( text ) != std::string::npos )
            ++before;
        const FoundE f = index.find( ask, i, &why );
        ++by[static_cast<int>( f )];
        if ( f == FoundE::SOUND || f == FoundE::EVENT ) some.push_back( std::string( p.m_name ) + "  [" + why + "]" );
    }
    const auto t2 = std::chrono::steady_clock::now();
    auto       ms = []( auto d ) { return std::chrono::duration<double, std::milli>( d ).count(); };
    std::printf( "%s: before %d, now %d (name %d, group %d, sound %d, near %d); index %.0f ms, search %.1f ms\n", words,
                 before, index.size() - by[0], by[4], by[3], by[2], by[1], ms( t1 - t0 ), ms( t2 - t1 ) );
    for ( size_t k = 0; k < 6 && k < some.size(); ++k )
        std::printf( "    %s\n", some[k * some.size() / std::min<size_t>( 6, some.size() )].c_str() );
}

/** @brief Writes every row of the parameter table as JSON to stdout (key, name, section, kind, range, default, skew, unit, choices). */
void dumpParams()
{
    static const char *const Kinds[] = { "float", "int", "bool", "choice" };
    std::printf( "[\n" );
    const auto &table = paramTable();
    for ( size_t i = 0; i < table.size(); ++i )
    {
        const ParamDesc &d = table[i];
        std::printf(
            "  {\"key\": %s, \"name\": %s, \"section\": %s, \"kind\": \"%s\", \"min\": %g, \"max\": %g, \"default\": %g, \"skew\": %g, \"unit\": %s, \"choices\": [",
            jsonString( d.m_key ).c_str(), jsonString( d.m_name ).c_str(), jsonString( d.m_section ).c_str(),
            Kinds[static_cast<int>( d.m_kind )], static_cast<double>( d.m_min ), static_cast<double>( d.m_max ),
            static_cast<double>( d.m_def ), static_cast<double>( d.m_skew ), jsonString( d.m_unit ).c_str() );
        for ( int c = 0; c < d.m_numChoices; ++c )
            std::printf( "%s%s", c ? ", " : "", jsonString( d.m_choices[c] ).c_str() );
        std::printf( "]}%s\n", i + 1 < table.size() ? "," : "" );
    }
    std::printf( "]\n" );
}

/**
 * @brief Loads a factory preset into the engine: every parameter and the matrix.
 * @param[in,out] e     the engine
 * @param[in]     what  the preset's name, or its number
 * @return the preset's index, -1 when there is none of that name or number
 */
int applyPreset( Engine &e, const std::string &what )
{
    int index = findPreset( what.c_str() );
    if ( index < 0 && !what.empty() && what.find_first_not_of( "0123456789" ) == std::string::npos )
        index = std::atoi( what.c_str() );
    if ( index < 0 || index >= numPresets() ) return -1;
    e.loadPreset( index );
    e.applyNearAuto( index );   // its foreground, where the instrument draws it (29.11.2026)
    return index;
}

/**
 * @brief A journey by name (one that comes with the instrument) or from a file.
 * @param[in]  what  the name or the path
 * @param[out] j     receives it
 * @return true when it was found and read
 */
bool findJourney( const std::string &what, Journey &j )
{
    for ( int i = 0; i < numBuiltinJourneys(); ++i )
    {
        Journey b;
        if ( b.parse( builtinJourneyText( i ) ) && b.m_name == what )
        {
            j = b;
            return true;
        }
    }
    return j.load( what.c_str() ) && !j.m_steps.empty();
}

}   // namespace

/**
 * @brief Reads the options, renders, writes the WAV.
 * @param[in]     argc  argument count
 * @param[in,out] argv  arguments
 * @return 0 on success
 */
int main( int argc, char **argv )
{
    double                   seconds = 120.0, hold = -1.0, logEvery = 10.0;
    fs::path                 out = repoRoot() / "work" / "renders" / "render.wav";
    std::uint64_t            seed = 0x5EEDu;
    std::vector<std::string> sets;
    std::string              modRows;   // --mod
    std::vector<int>         chord;
    std::string              presetName, journeyName, routeName;
    double                   routeSpeed = 1.0;
    std::uint64_t            journeySeed = 1;
    std::string              thenName;                  // --then: a second preset glided into
    double                   thenAt = 60.0, thenGlide = 30.0;
    std::string              thenOnly;                  // --then-only: the parts of the second preset glided into
    int                      holdPitch = 1;             // --hold-pitch: Engine::setHoldPitch (the instrument's 1)
    bool                     brain = true, fill = false, noteLog = false;
    std::string              nearName;          // --near-preset: a near preset of the bank, after the preset's Auto
    bool                     nearLog = false;   // --near-log: a line per near event, as Noctuary's ambient_render
    std::string              jamLead, jamFollow;        // plan E3: the family jam offline (JamSim.h)
    int                      jamHear = 0;
    frame::JamNetwork        jamNet;
    std::string              cast = "off";    // --cast: auto, off, or "Name;Name;Name" (plan M8)
    int                      pieceKind = -1, pieceFigure = 0;   // --pieces deep|mystic, --figure N (Engine::setPieces())
    int                      castForce = -1;  // --cast-force: every conductor's note on one sound (plan M1's check)
    for ( int i = 1; i < argc; ++i )
    {
        const std::string a = argv[i];
        const bool        has = i + 1 < argc;
        if ( a == "--seconds" && has )
            seconds = std::atof( argv[++i] );
        else if ( a == "--out" && has )
            out = argv[++i];
        else if ( ( a == "--pieces" || a == "--figure" ) && has )
        {
            const std::string v = argv[++i];
            ( a == "--figure" ? pieceFigure : pieceKind ) = v == "deep" ? 1 : v == "mystic" ? 2 : v == "dark" ? 3 : v == "light" ? 4 : v == "auto" ? 5 : std::atoi( v.c_str() );
        }
        else if ( a == "--seed" && has )
            seed = std::strtoull( argv[++i], nullptr, 10 );
        else if ( a == "--set" && has )
            sets.push_back( argv[++i] );
        else if ( a == "--mod" && has )
            modRows = argv[++i];   // matrix rows in the text form, after the preset's (Modulation.h)
        else if ( a == "--hold" && has )
            hold = std::atof( argv[++i] );
        else if ( a == "--no-brain" )
            brain = false;
        else if ( a == "--fill" )
            fill = true;
        else if ( a == "--cast" && has )
            cast = argv[++i];
        else if ( a == "--cast-force" && has )
            castForce = std::atoi( argv[++i] );
        else if ( a == "--near-preset" && has )
            nearName = argv[++i];
        else if ( a == "--near-log" )
            nearLog = true;
        else if ( a == "--note-log" )   // every note begun and let go, as N,<s>,<note>,<source>,<on>,<Hz> on stdout
            noteLog = true;
        else if ( a == "--log" && has )
            logEvery = std::max( 0.1, std::atof( argv[++i] ) );   // seconds between the log's lines
        else if ( a == "--preset" && has )
            presetName = argv[++i];
        else if ( a == "--journey" && has )
            journeyName = argv[++i];
        else if ( a == "--journey-seed" && has )
            journeySeed = std::strtoull( argv[++i], nullptr, 10 );
        else if ( a == "--then" && has )
            thenName = argv[++i];
        else if ( a == "--at" && has )
            thenAt = std::atof( argv[++i] );
        else if ( a == "--glide" && has )
            thenGlide = std::atof( argv[++i] );
        else if ( a == "--then-only" && has )
            thenOnly = argv[++i];
        else if ( a == "--hold-pitch" && has )
            holdPitch = std::atoi( argv[++i] );
        else if ( a == "--jam-lead" && has )
            jamLead = argv[++i];
        else if ( a == "--jam-follow" && has )
            jamFollow = argv[++i];
        else if ( a == "--jam-hear" && has )
            jamHear = std::atoi( argv[++i] );
        else if ( a == "--jam-seed" && has )
            jamNet.m_seed = std::strtoull( argv[++i], nullptr, 10 );
        else if ( a == "--jam-loss" && has )
            jamNet.m_loss = std::atof( argv[++i] );
        else if ( a == "--route" && has )
            routeName = argv[++i];
        else if ( a == "--route-speed" && has )
            routeSpeed = std::atof( argv[++i] );
        else if ( a == "--dump-params" )
        {
            dumpParams();
            return 0;
        }
        else if ( a == "--search" && has )
        {
            search( argv[++i] );
            return 0;
        }
        else if ( a == "--chord" && has )
        {
            std::string s = argv[++i];
            for ( size_t p = 0; p <= s.size(); )
            {
                const size_t c = s.find( ',', p );
                chord.push_back(
                    std::atoi( s.substr( p, c == std::string::npos ? std::string::npos : c - p ).c_str() ) );
                if ( c == std::string::npos ) break;
                p = c + 1;
            }
        }
        else
        {
            std::fprintf(
                stderr,
                "empy_render [--seconds S] [--out FILE] [--seed N] [--preset NAME|N] [--set key=value]... [--mod ROWS] [--chord 50,57,62] [--hold S] [--no-brain]\n"
                "            [--journey NAME|FILE] [--journey-seed N] [--route NAME|FILE] [--route-speed X]\n"
                "            [--then NAME --at S --glide S [--then-only LIST]] [--hold-pitch N] [--fill] [--log S] [--note-log]\n"
                "            [--cast auto|off|\"NAME;NAME;NAME\"] [--cast-force SOUND]\n"
                "empy_render --dump-params\n"
                "empy_render --search WORDS\n" );
            return 1;
        }
    }

    Engine e;
    e.setRealtime( false );
    e.setHoldPitch( holdPitch );
    if ( noteLog )
    {
        Engine::M_NoteTrace = []( double t, int note, int source, bool on, double hz )
        { std::printf( "N,%.4f,%d,%d,%d,%.3f\n", t, note, source, on ? 1 : 0, hz ); };
        // --hold-pitch: each note kept at its pitch where the glide changes the tuning, as H,<s>,<source>,<note>,<Hz>
        Engine::M_PinTrace = []( double t, int note, int source, double hz )
        { std::printf( "H,%.4f,%d,%d,%.3f\n", t, source, note, hz ); };
        // the cast (plan M8): the sound each conductor's note took, as C,<s>,<note>,<source>,<sound> (0 home)
        Engine::M_CastTrace = []( double t, int note, int source, int sound )
        { std::printf( "C,%.4f,%d,%d,%d\n", t, note, source, sound ); };
    }
    const int thenIndex = thenName.empty() ? -1 : findPreset( thenName.c_str() );
    if ( !thenName.empty() && thenIndex < 0 )
    {
        std::fprintf( stderr, "empy_render: no preset %s\n", thenName.c_str() );
        return 1;
    }
    bool thenDone = thenIndex < 0;
    int  homeIndex = -1;   // the preset --preset loaded (the cast's home)
    if ( !presetName.empty() )
    {
        const int index = applyPreset( e, presetName );
        homeIndex = index;
        if ( index < 0 )
        {
            std::fprintf( stderr, "empy_render: no preset %s\n", presetName.c_str() );
            return 1;
        }
        std::printf( "preset %d: %s (%s)\n", index, preset( index ).m_name, PresetGroupNames[preset( index ).m_group] );
        float     factor = 1.0f;
        const int nearPick = nearAutoPick( index, factor );   // what loadPreset's Auto drew (29.11.2026)
        if ( nearPick > 0 && e.param( ParamIdE::FORE_AUTO ) >= 0.5f )
            std::printf( "near: %s (%s), every %.0f s\n", nearPresetName( nearPick ),
                         nearGroupPack( preset( index ).m_group ), e.param( ParamIdE::FORE_RATE ) );
    }
    Journey       journey;
    JourneyPlayer player;
    bool          keyed = false;   // a step has played: the next comes in its key
    if ( !journeyName.empty() )
    {
        if ( !findJourney( journeyName, journey ) )
        {
            std::fprintf( stderr, "empy_render: no journey %s\n", journeyName.c_str() );
            return 1;
        }
        player.start( journey, journeySeed );
        JourneyStep st;
        double      glide = 0.0;
        if ( player.advance( 0.0, st, glide ) )
        {   // the first at once
            StepRequest r;
            r.m_preset = findPreset( st.m_preset.c_str() );
            r.m_journey = true;
            r.m_atOnce = true;
            StepPlan plan = composeStep( r, e.knobs() );
            plan.m_fill = false;   // --fill's to ask for, below
            plan.m_cast.clear();   // --cast's to choose, below
            e.applyStep( plan );
            keyed = plan.m_ok;
        }
        std::printf( "journey %s: %zu steps, a pass about %s\n", journey.m_name.c_str(), journey.m_steps.size(),
                     Journey::timeText( journey.meanLength() ).c_str() );
    }
    Route      route;
    MapBlender blender;
    float      mapX = -1.0f, mapY = -1.0f, mapR = -1.0f;
    if ( !routeName.empty() )
    {
        std::string text;
        for ( int i = 0; i < numRoutePresets() && text.empty(); ++i )
            if ( routeName == routePreset( i ).m_name ) text = routePreset( i ).m_points;
        if ( text.empty() )
        {
            std::ifstream     f( routeName, std::ios::binary );
            std::stringstream ss;
            ss << f.rdbuf();
            text = ss.str();
        }
        if ( !route.parse( text.c_str() ) )
        {
            std::fprintf( stderr, "empy_render: no route %s\n", routeName.c_str() );
            return 1;
        }
        // Starting on the first waypoint's preset, the map on.
        const Waypoint &w = route.point( 0 );
        if ( w.m_preset >= 0 )
        {
            e.loadPreset( w.m_preset );
            e.applyNearAuto( w.m_preset );
        }
        e.setParam( ParamIdE::BRAIN_ON, 1.0f );   // a route keeps the conductor playing (as the instrument does)
        route.start( w.m_x, w.m_y, w.m_radius, true );
        e.setParam( ParamIdE::MAP_ACTIVE, 1.0f );
        std::printf( "route %s: %d waypoints\n", routeName.c_str(), route.count() );
    }
    if ( !nearName.empty() )
    {   // a near preset by name, over whatever Auto drew (29.11.2026)
        const int k = findNearPreset( nearName.c_str() );
        if ( k < 0 )
        {
            std::fprintf( stderr, "empy_render: no near preset %s\n", nearName.c_str() );
            return 1;
        }
        e.applyNearPreset( k );
        std::printf( "near preset %d: %s\n", k, nearPresetName( k ) );
    }
    for ( const std::string &s : sets )
    {
        if ( !applySet( e, s ) )
        {
            std::fprintf( stderr, "empy_render: cannot apply --set %s\n", s.c_str() );
            return 1;
        }
        if ( s.rfind( "scene=", 0 ) == 0 )
        {   // a scene sets its knobs here, so a later --set wins (Scene.h)
            int                 count = 0;
            const SceneSetting *k = sceneSettings( static_cast<int>( e.param( ParamIdE::SCENE ) ), count );
            for ( int i = 0; i < count; ++i )
                if ( const ParamDesc *t = findParam( k[i].m_key ) ) e.setParam( t->m_id, k[i].m_value );
        }
    }
    if ( !modRows.empty() ) e.setModText( modRows );   // replaces the preset's matrix
    // The cast (plan M8): the guests by the instrument's rule (auto), by name, or none.
    std::vector<int> journeyIndex;
    for ( const JourneyStep &st : journey.m_steps ) journeyIndex.push_back( findPreset( st.m_preset.c_str() ) );
    auto castNow = [&]( int home, int step )
    {
        int n = 0, pool[Engine::CastGuests] = {};
        if ( cast == "auto" )
            n = Engine::castPool( home, journeyIndex, step, journey.m_cyclic, pool );
        else if ( cast != "off" )
        {
            for ( size_t p = 0; p <= cast.size() && n < Engine::CastGuests; )
            {
                const size_t      c = cast.find( ';', p );
                const std::string name = cast.substr( p, c == std::string::npos ? std::string::npos : c - p );
                if ( const int k = findPreset( name.c_str() ); k >= 0 )
                    pool[n++] = k;
                else if ( !name.empty() )
                    std::fprintf( stderr, "empy_render: --cast: no preset %s\n", name.c_str() );
                if ( c == std::string::npos ) break;
                p = c + 1;
            }
        }
        std::vector<std::vector<float>> values( static_cast<size_t>( n ), std::vector<float>( NumParams ) );
        const float                    *ptr[Engine::CastGuests] = {};
        std::vector<float> homeValues( NumParams );
        if ( home >= 0 ) presetValues( home, homeValues.data(), nullptr );
        std::printf( "cast:" );
        for ( int k = 0; k < n; ++k )
        {
            presetValues( pool[k], values[static_cast<size_t>( k )].data(), nullptr );
            ptr[k] = values[static_cast<size_t>( k )].data();
            std::printf( "%s %d %s%s", k ? "," : "", k + 1, preset( pool[k] ).m_name,
                         Engine::castFits( home >= 0 ? homeValues.data() : nullptr, ptr[k] )
                             ? ""
                             : " (needs what home holds otherwise: a landscape, the seasons, Talbot)" );
        }
        std::printf( "%s\n", n ? "" : " none" );
        e.setCastGuests( ptr, n );
    };
    if ( cast != "off" )
        castNow( homeIndex >= 0 ? homeIndex
                 : !journey.m_steps.empty() ? journeyIndex[static_cast<size_t>( std::max( player.step(), 0 ) )]
                                            : -1,
                 std::max( player.step(), 0 ) );
    e.forceCast( castForce );
    e.setPieces( pieceKind, pieceFigure );
    if ( !brain ) e.setParam( ParamIdE::BRAIN_ON, 0.0f );
    EngineConfig c;
    c.m_sampleRate = DefaultSampleRate;
    c.m_maxHostBlock = 512;
    c.m_realtimeGpuClass = false;
    c.m_seed = seed;
    std::string error;
    if ( !e.prepare( c, &error ) )
    {
        std::fprintf( stderr, "empy_render: %s\n", error.c_str() );
        return 1;
    }
    if ( fill ) e.requestFill();
    std::printf( "%s, latency %d samples, scale %s, motion %s, autoplay %s, %.0f s\n", e.deviceName().c_str(),
                 e.latencySamples(), ScaleNames[static_cast<int>( e.param( ParamIdE::SCALE ) )],
                 MotionNames[static_cast<int>( e.param( ParamIdE::MOTION ) )],
                 e.param( ParamIdE::BRAIN_ON ) >= 0.5f
                     ? BrainModeNames[static_cast<int>( e.param( ParamIdE::AUTO_MODE ) )]
                     : "off",
                 seconds );
    for ( int note : chord ) e.noteOn( note, 0.8f, 0 );

    const int          n = 512;
    const std::int64_t total = static_cast<std::int64_t>( seconds * c.m_sampleRate );
    // Beyond an hour, a file an hour: name-01.wav, name-02.wav, ...
    const std::int64_t perFile = static_cast<std::int64_t>( 3600.0 * c.m_sampleRate );
    const bool         parts = total > perFile;
    fs::create_directories( out.parent_path() );
    auto partPath = [&]( int k )
    {
        if ( !parts ) return out;
        char suffix[16];
        std::snprintf( suffix, sizeof( suffix ), "-%02d", k );
        return out.parent_path() / ( out.stem().string() + suffix + out.extension().string() );
    };
    WavStream wav;
    int       part = 1;
    if ( !wav.open( partPath( part ), static_cast<int>( c.m_sampleRate ) ) )
    {
        std::fprintf( stderr, "empy_render: cannot write %s\n", partPath( part ).string().c_str() );
        return 1;
    }
    std::vector<float> L( n ), R( n );
    double             sq = 0.0, peak = 0.0, gpu = 0.0;
    int                nearSeen = 0;   // --near-log: the events printed
    int                blocks = 0;
    bool               released = chord.empty();
    const auto         t0 = std::chrono::steady_clock::now();
    std::unique_ptr<frame::JamSim>                       jamSim;
    std::unique_ptr<std::FILE, int ( * )( std::FILE * )> jamOut( nullptr, &std::fclose );
    frame::JamLeadPost                                   jamPosted;
    bool                                                 jamHavePosted = false;
    if ( !jamFollow.empty() )
    {
        std::vector<frame::JamLeadPost> posts;
        if ( !frame::readJamLeadPosts( jamFollow.c_str(), posts ) )
        {
            std::fprintf( stderr, "empy_render: cannot read %s\n", jamFollow.c_str() );
            return 1;
        }
        jamSim = std::make_unique<frame::JamSim>( posts, static_cast<double>( total ) / c.m_sampleRate, jamNet,
                                                  jamHear != 0 );
    }
    if ( !jamLead.empty() )
    {
        jamOut.reset( std::fopen( jamLead.c_str(), "w" ) );
        if ( !jamOut )
        {
            std::fprintf( stderr, "empy_render: cannot write %s\n", jamLead.c_str() );
            return 1;
        }
        e.setJamLead( true );
    }
    for ( std::int64_t done = 0; done < total; done += n )
    {
        if ( jamSim )
        {   // plan E3: what the follower's audio thread hands the engine before the block (PluginProcessor)
            const double t = static_cast<double>( done ) / c.m_sampleRate;
            jamSim->advance( t );
            const int r = jamSim->root( t );
            e.setJamRoot( r );
            e.setJamEnergy( 0.5f );   // JamState's energy when the leader sends no sections
            double    hz[frame::JamNotes::MaxNotes];
            const int k = jamSim->notes( t, hz );
            e.setJamHeard( hz, k );
        }
        if ( jamOut )
        {   // plan E3: what the leader's audio thread posts before the block
            frame::JamLeadPost p;
            p.m_t = static_cast<double>( done ) / c.m_sampleRate;
            p.m_root = ( ( e.brainRoot() % 12 ) + 12 ) % 12;
            p.m_notes.m_count = e.jamNotes( p.m_notes.m_hz, frame::JamNotes::MaxNotes );
            if ( !jamHavePosted || p.m_root != jamPosted.m_root || !p.m_notes.sameNotes( jamPosted.m_notes ) )
            {
                frame::writeJamLeadPost( jamOut.get(), p );
                jamPosted = p;
                jamHavePosted = true;
            }
        }
        if ( !released && hold >= 0.0 && done >= static_cast<std::int64_t>( hold * c.m_sampleRate ) )
        {
            for ( int note : chord ) e.noteOff( note, 0 );
            released = true;
        }
        if ( route.running() )
        {   // the route moves the cursor; a moved cursor is blended anew
            const int seg = route.segment();
            float     x = 0.0f, y = 0.0f, r = 0.0f;
            route.update( static_cast<float>( n / c.m_sampleRate * routeSpeed ), x, y, r );
            if ( x != mapX || y != mapY || r != mapR )
            {
                MorphState s;
                blender.blend( x, y, r, s );
                e.setMapTarget( s );
                mapX = x;
                mapY = y;
                mapR = r;
            }
            if ( route.segment() != seg )
            {
                const Waypoint &w = route.point( route.segment() );
                std::printf( "  %5.0f s: towards %d, %s\n", done / c.m_sampleRate, route.segment() + 1,
                             w.m_preset >= 0 ? preset( w.m_preset ).m_name : "a place" );
            }
        }
        if ( !thenDone && done >= static_cast<std::int64_t>( thenAt * c.m_sampleRate ) )
        {   // --then: a journey's step, alone
            if ( thenOnly.empty() )
            {
                e.loadPreset( thenIndex, std::max( thenGlide, 0.5 ) );
                e.applyNearAuto( thenIndex );
            }
            else
            {   // --then-only: as loadPreset, the parameters not named kept at the first preset's
                float       values[NumParams];
                std::string mod;
                presetValues( thenIndex, values, &mod );
                e.beginMorph( std::max( thenGlide, 0.5 ) );
                for ( int k = 0; k < NumParams; ++k )
                    if ( !keptByPresets( static_cast<ParamIdE>( k ) ) && thenTakes( thenOnly, k ) )
                        e.setParam( static_cast<ParamIdE>( k ), values[k] );
                if ( thenTakes( thenOnly, -1 ) ) e.setModText( mod );
            }
            e.setParam( ParamIdE::BRAIN_ON, 1.0f );
            thenDone = true;
            std::printf( "  %5.0f s: glide into %s, %.0f s\n", done / c.m_sampleRate, preset( thenIndex ).m_name,
                         thenGlide );
        }
        if ( player.running() )
        {   // the journey: a step glides into its preset
            JourneyStep st;
            double      glide = 0.0;
            if ( player.advance( n / c.m_sampleRate, st, glide ) )
            {
                StepRequest r;   // what a step brings, as in the instrument (Handover.h)
                r.m_preset = findPreset( st.m_preset.c_str() );
                r.m_glide = glide;
                r.m_journey = true;
                r.m_keyed = keyed;
                StepPlan plan = composeStep( r, e.knobs() );
                plan.m_cast.clear();   // --cast's to choose
                if ( plan.m_ok )
                {
                    e.applyStep( plan );
                    if ( cast != "off" ) castNow( r.m_preset, player.step() );
                    keyed = true;
                }
                std::printf( "  %5.0f s: step %d, %s, glide %.0f s\n", done / c.m_sampleRate, player.step() + 1,
                             st.m_preset.c_str(), glide );
            }
        }
        e.setStay( player.stay() );
        e.process( L.data(), R.data(), n );
        if ( wav.frames() >= perFile )
        {
            wav.close();
            wav.open( partPath( ++part ), static_cast<int>( c.m_sampleRate ) );
        }
        wav.write( L.data(), R.data(), n );
        for ( int i = 0; i < n; ++i )
        {
            sq += 0.5 * ( static_cast<double>( L[i] ) * L[i] + static_cast<double>( R[i] ) * R[i] );
            peak = std::max( peak, static_cast<double>( std::max( std::fabs( L[i] ), std::fabs( R[i] ) ) ) );
        }
        gpu += e.lastGpuMs();
        ++blocks;
        if ( nearLog )
            for ( ; nearSeen < e.nearEvents(); ++nearSeen )   // at the block it began in (Noctuary's line, in short)
                std::printf( "near event %d at %.1f s: every %.0f s, type %d, length %.1f s\n", nearSeen + 1,
                             static_cast<double>( done + n ) / c.m_sampleRate, e.param( ParamIdE::FORE_RATE ),
                             static_cast<int>( e.param( ParamIdE::FORE_TYPE ) ), e.param( ParamIdE::FORE_LENGTH ) );
        const std::int64_t now = done + n;
        const std::int64_t every = std::max<std::int64_t>( n, static_cast<std::int64_t>( c.m_sampleRate * logEvery ) );
        if ( now % every < n )
        {
            const double rms = std::sqrt( sq / ( blocks * static_cast<double>( n ) ) );
            std::printf( "  %5.0f s: %6.1f dBFS RMS, peak %6.1f dBFS, %2d voices, root %3d, GPU %.3f ms/block\n",
                         now / c.m_sampleRate, 20.0 * std::log10( std::max( rms, 1e-9 ) ),
                         20.0 * std::log10( std::max( peak, 1e-9 ) ), e.soundingVoices(), e.brainRoot(), gpu / blocks );
            float nature[10];   // Phase 28: what the weather, the bloom, the swarm and the physarum did
            e.natureStats( nature );
            if ( nature[0] + nature[2] + nature[4] + nature[5] + nature[6] + nature[8] > 0.0f )
                std::printf(
                    "         drops %.0f, wind %.4f, rustle %.2f, foam %.2f, bloom above 2 kHz %.2f, swarm R %.2f S "
                    "%.2f, trail %.2f spread %.2f\n",
                    nature[0], nature[2], nature[3], nature[4], nature[5], nature[6], nature[7], nature[8], nature[9] );
            float energy[HaloCarriers], angle[HaloCarriers], rim[HaloCarriers];   // Phase 29: the halo's carriers
            e.haloStats( energy, angle, rim );
            int             qwStep = 0;
            const long long qwMoves = e.quantumMoves( qwStep );
            if ( energy[0] + energy[1] + energy[2] > 0.0f || qwMoves > 0 )
                std::printf( "         halo: energy %.3g %.3g %.3g, at %+.0f %+.0f %+.0f degrees, on the rim %.2f %.2f "
                             "%.2f; quantum walk %lld moves (last %d)\n",
                             energy[0], energy[1], energy[2], angle[0] * 57.29578f, angle[1] * 57.29578f,
                             angle[2] * 57.29578f, rim[0], rim[1], rim[2], qwMoves, qwStep );
            float chorus[4];   // Phase 31: the night chorus
            e.chorusStats( chorus );
            if ( chorus[1] > 0.0f )
                std::printf( "         chorus: %.0f calls begun, %.0f calling, order %.2f, %.0f %% waiting\n",
                             chorus[0], chorus[1], chorus[2], 100.0f * chorus[3] );
            float night[6];   // Phase 30: the harp, the ice, thunder
            e.nightStats( night );
            if ( night[0] + night[3] + night[4] > 0.0f )
                std::printf(
                    "         harp: wake %.2f, harmonic %.1f; ice: last crack %.0f, chirps %.0f; strikes %.0f\n",
                    night[0], night[1], night[2], night[3], night[4] );
            sq = 0.0;
            peak = 0.0;
            gpu = 0.0;
            blocks = 0;
        }
    }
    const double took = std::chrono::duration<double>( std::chrono::steady_clock::now() - t0 ).count();
    if ( !wav.close() )
    {
        std::fprintf( stderr, "empy_render: cannot write %s\n", partPath( part ).string().c_str() );
        return 1;
    }
    if ( e.nearEvents() > 0 ) std::printf( "near events %d, notes %d\n", e.nearEvents(), e.nearNotes() );
    std::printf( "%.0f s in %.1f s (%.0fx real time), late notes %llu -> %s%s\n", seconds, took,
                 seconds / std::max( took, 1e-9 ), static_cast<unsigned long long>( e.lateEvents() ),
                 out.string().c_str(), parts ? " (in parts of an hour)" : "" );
    return 0;
}
