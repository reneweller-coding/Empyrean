/**
 * @file NearLayer.cpp
 * @brief Noctuary's near layer in Empyrean: the scheduler and the voices (Core/near), driven as Noctuary drives them.
 *
 * What Noctuary's Engine does with its near layer -- EngineControl.cpp's "the near layer" block, Engine.cpp's
 * startNearNote and nearEmit, Engine.h's stepNear and EngineRender.cpp's near voices -- done here the same way, on
 * voices of its own. Where Noctuary's near voice takes the sound preset's voice (m_vpNear = m_vp, its four slots put
 * out), Empyrean has no Noctuary sound preset: the voice takes Noctuary's Init voice (VoiceParams' defaults are its
 * parameters' defaults), the slots put out the same way.
 * @author Rene Weller
 */
#include "additiv/NearLayer.h"
#include "additiv/Constants.h"
#include "additiv/Params.h"
#include "additiv/Presets.h"
#include "ambient/Near.h"
#include "ambient/Voice.h"
#include "dr_flac.h"   // the recordings (ThirdParty/dr_libs; the implementation is Landscape.cpp's)
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <thread>
#include <vector>

namespace additiv
{

/** @brief Noctuary's three bank tables, read as Noctuary declares them (Core/near/src/Near*.inc). */
namespace nearbank
{
/** @brief A near preset of Noctuary's bank (NearPresets.inc): its name, its settings, the clip folder it plays. */
struct Preset
{
    const char *m_name;                ///< the name
    const char *m_settings;            ///< "key=value;key=value", choices by name
    const char *m_texture = nullptr;   ///< a Clip preset's library folder
};
#include "../near/src/NearPresets.inc"

/** @brief A near preset's night guard (NearNight.inc). */
struct NearGuardRow
{
    const char *m_name;     ///< the near preset it is for (the bank's order)
    float       m_fade;     ///< seconds of fade-in
    float       m_gainDb;   ///< dB
};
#include "../near/src/NearNight.inc"

/** @brief One candidate foreground of an artist's near table (NearAuto.inc). */
struct NearAutoEntry
{
    const char *m_preset;   ///< the near preset's name
    float       m_weight;   ///< its share of the draw within the pack's list
    float       m_rateLo,   ///< the lowest factor its Every is multiplied by
        m_rateHi;           ///< and the highest; drawn uniformly between the two
};
/** @brief One pack's near table: the share of its presets with a foreground, and where its candidates lie. */
struct NearAutoPack
{
    const char *m_pack;    ///< Noctuary's pack name
    float       m_share;   ///< 0 .. 1, the fraction of the pack's presets that bring a foreground
    int         m_first,   ///< index of the pack's first entry in NearAutoEntries
        m_count;           ///< how many entries follow it there
};
#include "../near/src/NearAuto.inc"
}   // namespace nearbank

#include "NearGroups.inc"   // NearGroupPacks: each factory group's pack (Tools/presets/make_near_groups.py)

namespace
{
using nearbank::NearPresets;
constexpr int NumNear = static_cast<int>( sizeof( NearPresets ) / sizeof( NearPresets[0] ) );   ///< 512
static_assert( sizeof( NearGroupPacks ) / sizeof( NearGroupPacks[0] ) == NumPresetGroups, "a pack per group" );

/**
 * @brief Noctuary's hashUnit: a number in [0, 1) from a text and a salt (FNV-1a, folded), the same in both.
 * @param[in] text  the preset's name
 * @param[in] salt  which question (1, 2 or 3)
 * @return the draw
 */
double hashUnit( const char *text, unsigned salt )
{
    std::uint64_t h = 1469598103934665603ull ^ ( static_cast<std::uint64_t>( salt ) * 0x9E3779B97F4A7C15ull );
    for ( const unsigned char *c = reinterpret_cast<const unsigned char *>( text ); *c; ++c )
    {
        h ^= *c;
        h *= 1099511628211ull;
    }
    h ^= h >> 29;
    h *= 0xBF58476D1CE4E5B9ull;
    h ^= h >> 32;
    return static_cast<double>( h >> 11 ) * ( 1.0 / 9007199254740992.0 );
}

/**
 * @brief Noctuary's paramValueFromText: a choice name, a switch's on/off, or a number clamped to the range.
 * @param[in] d     the parameter
 * @param[in] text  the value as written
 * @return the value
 */
float valueFromText( const ParamDesc &d, const char *text )
{
    if ( d.m_kind == ParamKindE::CHOICE )
        for ( int i = 0; i < d.m_numChoices; ++i )
            if ( std::strcmp( text, d.m_choices[i] ) == 0 ) return static_cast<float>( i );
    if ( d.m_kind == ParamKindE::BOOL )
    {
        if ( !std::strcmp( text, "on" ) || !std::strcmp( text, "true" ) || !std::strcmp( text, "yes" ) ) return 1.0f;
        if ( !std::strcmp( text, "off" ) || !std::strcmp( text, "false" ) || !std::strcmp( text, "no" ) ) return 0.0f;
    }
    const float v = static_cast<float>( std::atof( text ) );
    if ( std::isnan( v ) ) return d.m_def;
    return std::clamp( v, d.m_min, d.m_max );
}

/**
 * @brief What a near preset carries: the Near Source and Near Events but Auto and Night (Noctuary's isNearParam).
 * @param[in] id  the parameter
 * @return true for those
 */
bool carried( ParamIdE id )
{
    return isNearParam( static_cast<int>( id ) ) && id != ParamIdE::FORE_AUTO && id != ParamIdE::FORE_NIGHT;
}

/**
 * @brief Every entry of the artists' tables to its near preset's index in the bank (-1 for a name it lacks), once.
 * @return the indices, in the order of NearAutoEntries
 */
const std::vector<int> &autoBankIndex()
{
    static const std::vector<int> index = []
    {
        constexpr int entries =
            static_cast<int>( sizeof( nearbank::NearAutoEntries ) / sizeof( nearbank::NearAutoEntries[0] ) );
        std::vector<int> out( static_cast<size_t>( entries ), -1 );
        for ( int e = 0; e < entries; ++e )
            out[static_cast<size_t>( e )] = findNearPreset( nearbank::NearAutoEntries[e].m_preset );
        return out;
    }();
    return index;
}

constexpr int OwnerNear = 3;   ///< Noctuary's owner of a near event's notes (its Engine.h OWNER_NEAR)
/// Noctuary's voice in Empyrean's mix: +3.5 dB. Measured 29.11.2026 by difference -- the same seed rendered with and
/// without the near layer, the conductor not held, so the background is the same to the bit and the difference is
/// the layer alone; per event its K-weighted power over the background's in the loudest 3 s: Airy Flute and Singing
/// Bowl stood 3.6 and 4.7 dB over Noctuary's Somnus Field, and 6.5 and 7.0 dB over Empyrean's Lunar Hall at +6 dB
/// (0.5 and 1.0 dB at 0 dB). +3.5 dB puts them where Noctuary has them.
constexpr float NearLevel = 1.5f;

/**
 * @brief A seed for one voice from the instrument's (splitmix64).
 * @param[in] seed  the instrument's
 * @param[in] k     the voice
 * @return its seed
 */
std::uint64_t voiceSeed( std::uint64_t seed, int k )
{
    std::uint64_t z = seed + 0x9E3779B97F4A7C15ull * static_cast<std::uint64_t>( k + 1 ) + 0x4E454152ull;
    z = ( z ^ ( z >> 30 ) ) * 0xBF58476D1CE4E5B9ull;
    z = ( z ^ ( z >> 27 ) ) * 0x94D049BB133111EBull;
    return z ^ ( z >> 31 );
}
}   // namespace

// ---------------------------------------------------------------- the bank

int numNearPresets()
{
    return NumNear;
}

const char *nearPresetName( int index )
{
    return index >= 0 && index < NumNear ? NearPresets[index].m_name : "";
}

const char *nearPresetClip( int index )
{
    return index >= 0 && index < NumNear ? NearPresets[index].m_texture : nullptr;
}

int findNearPreset( const char *name )
{
    if ( name == nullptr ) return -1;
    for ( int i = 0; i < NumNear; ++i )
        if ( std::strcmp( NearPresets[i].m_name, name ) == 0 ) return i;
    return -1;
}

bool isNearParam( int id )
{
    return id >= static_cast<int>( ParamIdE::FORE_TYPE ) && id <= static_cast<int>( ParamIdE::FORE_NIGHT );
}

bool nearPresetValues( int index, float *values )
{
    if ( index < 0 || index >= NumNear || values == nullptr ) return false;
    for ( const ParamDesc &d : paramTable() )
        if ( carried( d.m_id ) ) values[static_cast<int>( d.m_id )] = d.m_def;
    const char *s = NearPresets[index].m_settings;
    while ( s && *s )
    {   // Noctuary's applyPreset: "key=value;...", stopping at the first malformed item, an unknown key skipped
        const char *eq = s;
        while ( *eq && *eq != '=' && *eq != ';' ) ++eq;
        if ( *eq != '=' ) break;
        char      key[64], val[64];
        const int klen = static_cast<int>( eq - s );
        if ( klen <= 0 || klen >= 64 ) break;
        std::memcpy( key, s, static_cast<size_t>( klen ) );
        key[klen] = 0;
        const char *vs = eq + 1, *ve = vs;
        while ( *ve && *ve != ';' ) ++ve;
        const int vlen = static_cast<int>( ve - vs );
        if ( vlen >= 64 ) break;
        std::memcpy( val, vs, static_cast<size_t>( vlen ) );
        val[vlen] = 0;
        if ( const ParamDesc *d = findParam( key ) )
            if ( carried( d->m_id ) ) values[static_cast<int>( d->m_id )] = valueFromText( *d, val );
        s = *ve == ';' ? ve + 1 : ve;
    }
    return true;
}

NearGuardRowE nearGuardOf( int index )
{
    using nearbank::NearGuardRows;
    constexpr int rows = static_cast<int>( sizeof( NearGuardRows ) / sizeof( NearGuardRows[0] ) );
    NearGuardRowE g;
    // The table is in the bank's order; a row that names another preset guards nothing rather than the wrong one.
    if ( index <= 0 || index >= rows || index >= NumNear ||
         std::strcmp( NearGuardRows[index].m_name, NearPresets[index].m_name ) != 0 )
        return g;
    g.m_fade = std::max( 0.0f, NearGuardRows[index].m_fade );
    g.m_gainDb = std::min( 0.0f, NearGuardRows[index].m_gainDb );
    return g;
}

namespace
{
/**
 * @brief A path as UTF-8 text.
 * @param[in] p  the path
 * @return its text
 */
std::string utf8Of( const std::filesystem::path &p )
{
    const std::u8string u = p.u8string();
    return std::string( u.begin(), u.end() );
}

/**
 * @brief A path from UTF-8 text.
 * @param[in] s  the text
 * @return the path
 */
std::filesystem::path pathOf( const std::string &s )
{
    return std::filesystem::path( std::u8string( s.begin(), s.end() ) );
}

/**
 * @brief Where Noctuary's library may be (its rootsOfTheLibrary without the packs Empyrean does not load):
 *        AMBIENT_LIBRARY, Documents/Noctuary, ProgramData/Noctuary, LocalAppData/Noctuary.
 * @return the roots, in that order
 */
std::vector<std::filesystem::path> libraryRoots()
{
    std::vector<std::filesystem::path> roots;
    if ( const char *env = std::getenv( "AMBIENT_LIBRARY" ) ) roots.emplace_back( env );
    if ( const char *home = std::getenv( "USERPROFILE" ) )
        roots.push_back( std::filesystem::path( home ) / "Documents" / "Noctuary" );
    if ( const char *shared = std::getenv( "ProgramData" ) )
        roots.push_back( std::filesystem::path( shared ) / "Noctuary" );
    if ( const char *local = std::getenv( "LOCALAPPDATA" ) )
        roots.push_back( std::filesystem::path( local ) / "Noctuary" );
    return roots;
}
}   // namespace

bool nearClipsReady()
{
    static const bool ready = []
    {
        std::error_code ec;
        for ( const auto &r : libraryRoots() )
            if ( std::filesystem::is_directory( r / "Archive", ec ) ) return true;
        return false;
    }();
    return ready;
}

std::string resolveNearClip( const char *relative )
{
    if ( relative == nullptr || *relative == 0 ) return {};
    const std::string rel( relative );
    const bool        folder = rel.back() == '/' || rel.back() == '\\';
    std::error_code   ec;
    for ( const auto &root : libraryRoots() )
    {
        const std::filesystem::path p = root / pathOf( rel );
        if ( folder ? std::filesystem::is_directory( p, ec ) : std::filesystem::is_regular_file( p, ec ) )
            return utf8Of( p );
    }
    return {};
}

bool nearPresetPlayable( int index )
{
    const char *clip = nearPresetClip( index );
    if ( clip == nullptr ) return index >= 0 && index < NumNear;
    static std::mutex                  lock;   // the answers, once per clip (the draw asks on every preset)
    static std::map<std::string, bool> known;
    const std::lock_guard<std::mutex>  g( lock );
    const auto                         it = known.find( clip );
    if ( it != known.end() ) return it->second;
    const bool found = !resolveNearClip( clip ).empty();
    known.emplace( clip, found );
    return found;
}

const char *nearGroupPack( int group )
{
    return group >= 0 && group < NumPresetGroups ? NearGroupPacks[group] : nullptr;
}

int nearAutoPick( int presetIndex, float &rateFactor )
{
    rateFactor = 1.0f;
    if ( presetIndex < 0 || presetIndex >= numPresets() ) return -1;
    const additiv::Preset &sp = preset( presetIndex );
    const char            *packName = nearGroupPack( sp.m_group );
    if ( packName == nullptr ) return -1;
    const nearbank::NearAutoPack *pk = nullptr;
    for ( const nearbank::NearAutoPack &p : nearbank::NearAutoPacks )
        if ( std::strcmp( p.m_pack, packName ) == 0 ) pk = &p;
    if ( pk == nullptr || pk->m_count <= 0 ) return -1;
    // Noctuary's nearAutoPick, question for question: whether this one brings a foreground, which, how often.
    if ( hashUnit( sp.m_name, 1u ) >= static_cast<double>( pk->m_share ) ) return 0;
    const std::vector<int> &bankIndex = autoBankIndex();
    // An entry weighs its table weight -- nothing where the bank lacks the preset, or where it plays a recording that
    // is not installed here (a Clip entry would be a silent event).
    auto weight = [&bankIndex]( int entry )
    {
        const int b = bankIndex[static_cast<size_t>( entry )];
        return b < 0 || !nearPresetPlayable( b ) ? 0.0f : nearbank::NearAutoEntries[entry].m_weight;
    };
    double total = 0.0;
    int    last = -1;
    for ( int i = 0; i < pk->m_count; ++i )
    {
        const float w = weight( pk->m_first + i );
        total += w;
        if ( w > 0.0f ) last = pk->m_first + i;
    }
    if ( last < 0 ) return 0;
    double u = hashUnit( sp.m_name, 2u ) * total;
    int    pick = last;
    for ( int i = 0; i < pk->m_count; ++i )
    {
        const float w = weight( pk->m_first + i );
        if ( w > 0.0f && u < w )
        {
            pick = pk->m_first + i;
            break;
        }
        u -= w;
    }
    const nearbank::NearAutoEntry &e = nearbank::NearAutoEntries[pick];
    rateFactor = e.m_rateLo + ( e.m_rateHi - e.m_rateLo ) * static_cast<float>( hashUnit( sp.m_name, 3u ) );
    return bankIndex[static_cast<size_t>( pick )];
}

// ---------------------------------------------------------------- the layer

/** @brief Noctuary's objects: the scheduler, its parameters, the near voice's parameters and the voices. */
struct NearLayer::Impl
{
    ambient::NearEvents                m_near;                    ///< the scheduler
    ambient::NearParams                m_np;                      ///< its parameters this block
    ambient::VoiceParams               m_base;                    ///< Noctuary's Init voice
    ambient::VoiceParams               m_vp;                      ///< what a near voice renders with
    std::array<ambient::Voice, Voices> m_voices;                  ///< the voices
    std::uint64_t                      m_order = 0;               ///< allocation order
    double                             m_sr = DefaultSampleRate;            ///< Hz
    float                              m_nearGain = 1.0f;         ///< fore_gain as a factor
    bool                               m_nightOn = true;          ///< fore_night
    int                                m_guardEvent = -1;         ///< the event the guard below was decided for
    bool                               m_guardEvOn = false;       ///< that event's guard: on
    float                              m_guardEvFade = 0.0f;      ///< its fade-in, s
    float                              m_guardEvLevel = 1.0f;     ///< its level
    int                                m_notes = 0;               ///< notes begun
    std::vector<ambient::Texture>      m_pools[2];                ///< the recordings: the one played, the one loaded
    std::atomic<int>                   m_active{ -1 };            ///< which pool plays, -1 none
    std::atomic<int>                   m_reading{ -1 };           ///< the pool the audio thread holds this block
    int                                m_pick = 0;                ///< the recording the event plays (audio thread)
    std::uint32_t                      m_pickRng = 0x9E3779B9u;   ///< its own xorshift, never zero

    /**
     * @brief The pool the audio thread may read this block: taken as a hazard, so the message thread never writes it.
     * @return the pool, nullptr for none
     */
    const std::vector<ambient::Texture> *hold()
    {
        int a = -1;
        do
        {
            a = m_active.load( std::memory_order_acquire );
            m_reading.store( a, std::memory_order_seq_cst );
        } while ( a != m_active.load( std::memory_order_acquire ) );
        return a >= 0 && !m_pools[a].empty() ? &m_pools[a] : nullptr;
    }

    /**
     * @brief Noctuary's allocate for the near owner: the voice on that note, a free one, the quietest releasing one,
     *        else the oldest.
     * @param[in] note  MIDI note
     * @return the voice
     */
    ambient::Voice *allocate( int note )
    {
        for ( auto &v : m_voices )
            if ( v.isActive() && v.note() == note ) return &v;
        for ( auto &v : m_voices )
            if ( !v.isActive() ) return &v;
        ambient::Voice *best = nullptr;
        for ( auto &v : m_voices )
            if ( v.isReleasing() && ( best == nullptr || v.level() < best->level() ) ) best = &v;
        if ( best ) return best;
        for ( auto &v : m_voices )
            if ( best == nullptr || v.m_order < best->m_order ) best = &v;
        return best;
    }
};

NearLayer::NearLayer() : m_impl( std::make_unique<Impl>() ) {}

NearLayer::~NearLayer() = default;

void NearLayer::prepare( double sampleRate, std::uint64_t seed )
{
    m_impl->m_sr = sampleRate;
    for ( int k = 0; k < Voices; ++k )
        m_impl->m_voices[static_cast<size_t>( k )].prepare( sampleRate, voiceSeed( seed, k ) );
    reset( seed );
}

void NearLayer::reset( std::uint64_t seed )
{
    Impl &m = *m_impl;
    m.m_near.reset( 0x4E454152ull + seed + 1 );
    for ( auto &v : m.m_voices ) v.kill();
    m.m_order = 0;
    m.m_guardEvent = -1;
    m.m_notes = 0;
    m.m_pick = 0;
    m.m_pickRng = static_cast<std::uint32_t>( seed * 2654435761ull ) | 1u;
    m_soundingView.store( 0, std::memory_order_relaxed );
    m_notesView.store( 0, std::memory_order_relaxed );
}

void NearLayer::read( const float *cur, double rootHz )
{
    Impl &m = *m_impl;
    auto  g = [cur]( ParamIdE id ) { return cur[static_cast<size_t>( id )]; };
    auto  gi = [&g]( ParamIdE id, int lo, int hi )
    { return std::clamp( static_cast<int>( std::lround( g( id ) ) ), lo, hi ); };
    ambient::NearParams &np = m.m_np;
    np.m_level = g( ParamIdE::FORE_LEVEL );
    np.m_kind = gi( ParamIdE::FORE_KIND, 0, 2 );
    np.m_rate = g( ParamIdE::FORE_RATE );
    np.m_chance = g( ParamIdE::FORE_CHANCE );
    np.m_cluster = g( ParamIdE::FORE_CLUSTER );
    np.m_length = g( ParamIdE::FORE_LENGTH );
    np.m_pitch = gi( ParamIdE::FORE_PITCH, 0, 4 );
    np.m_spread = g( ParamIdE::FORE_SPREAD );
    np.m_approach = g( ParamIdE::FORE_APPROACH );
    np.m_distance = g( ParamIdE::FORE_DISTANCE );
    np.m_dry = g( ParamIdE::FORE_DRY );
    np.m_toDelay2 = g( ParamIdE::FORE_DELAY2 );
    np.m_toCosmos = g( ParamIdE::FORE_COSMOS );
    np.m_proximity = g( ParamIdE::FORE_PROXIMITY );
    {   // a recording at its own pitch -- a voice on the radio, wind -- has no melody to hold the harmony for (29.11.2026)
        const auto type = static_cast<ambient::SourceTypeE>( gi( ParamIdE::FORE_TYPE, 0, ambient::NumSourceTypes - 1 ) );
        const bool recording = type == ambient::SourceTypeE::CLIP || type == ambient::SourceTypeE::TEXTURE ||
                               type == ambient::SourceTypeE::STRETCH || type == ambient::SourceTypeE::SPECTRAL;
        np.m_hold = g( ParamIdE::FORE_HOLD ) >= 0.5f && !( recording && g( ParamIdE::FORE_FOLLOW ) < 0.5f );
    }
    np.m_glide = g( ParamIdE::FORE_GLIDE );
    np.m_steps = static_cast<int>( std::lround( g( ParamIdE::FORE_STEPS ) ) );
    np.m_stepSeconds = g( ParamIdE::FORE_STEP );
    np.m_stepSync = gi( ParamIdE::FORE_STEP_SYNC, 0, ambient::NumSyncDivs - 1 );
    np.m_mutation = g( ParamIdE::FORE_MUTATION );
    np.m_scatter = g( ParamIdE::FORE_SCATTER );
    np.m_bloom = g( ParamIdE::FORE_BLOOM );
    np.m_attack = g( ParamIdE::FORE_ATTACK );
    np.m_release = g( ParamIdE::FORE_RELEASE );
    m.m_nearGain = ambient::dbToGain( g( ParamIdE::FORE_GAIN ) );
    m.m_nightOn = g( ParamIdE::FORE_NIGHT ) >= 0.5f;
    // Noctuary's near voice: the (Init) voice with its four slots put out and the Near Source in the last one, its own
    // envelope, filter and strike; no z-plane, no air, no bloom, no breath (EngineControl.cpp, the near layer).
    using ambient::Slots;
    ambient::VoiceParams &vp = m.m_vp;
    vp = m.m_base;
    for ( int k = 0; k < Slots; ++k )
    {
        vp.m_slot[k].m_type = ambient::SourceTypeE::OFF;
        vp.m_slot[k].m_role = ambient::SlotRoleE::ALL;
    }
    ambient::SlotParams &s = vp.m_slot[Slots - 1];
    s = ambient::SlotParams{};
    s.m_type = static_cast<ambient::SourceTypeE>( gi( ParamIdE::FORE_TYPE, 0, ambient::NumSourceTypes - 1 ) );
    s.m_level = np.m_level;
    s.m_octave = static_cast<int>( std::lround( g( ParamIdE::FORE_OCTAVE ) ) );
    s.m_ratio = static_cast<int>( std::lround( g( ParamIdE::FORE_RATIO ) ) );
    s.m_position = g( ParamIdE::FORE_POSITION );
    s.m_positionDrift = g( ParamIdE::FORE_POS_DRIFT );
    s.m_density = g( ParamIdE::FORE_DENSITY );
    s.m_follow = g( ParamIdE::FORE_FOLLOW ) >= 0.5f;
    s.m_bright = g( ParamIdE::FORE_BRIGHT );
    s.m_bowForce = g( ParamIdE::FORE_FORCE );
    s.m_bowSpeed = g( ParamIdE::FORE_SPEED );
    s.m_noise = static_cast<ambient::NoiseKindE>( gi( ParamIdE::FORE_NOISE, 0, ambient::NumNoiseKinds - 1 ) );
    s.m_noiseQ = g( ParamIdE::FORE_NOISE_Q );
    s.m_fmRatio = g( ParamIdE::FORE_FM_RATIO );
    s.m_fmIndex = g( ParamIdE::FORE_FM_INDEX );
    s.m_partials = static_cast<int>( std::lround( g( ParamIdE::FORE_PARTIALS ) ) );
    s.m_tilt = g( ParamIdE::FORE_TILT );
    s.m_inharm = g( ParamIdE::FORE_INHARM );
    s.m_drift = g( ParamIdE::FORE_DRIFT );
    s.m_table = static_cast<int>( std::lround( g( ParamIdE::FORE_TABLE ) ) );
    vp.m_attack = np.m_attack;
    vp.m_decay = g( ParamIdE::FORE_DECAY );
    vp.m_sustain = g( ParamIdE::FORE_SUSTAIN );
    vp.m_release = np.m_release;
    vp.m_cutoff = g( ParamIdE::FORE_CUTOFF );
    vp.m_resonance = g( ParamIdE::FORE_RESONANCE );
    vp.m_filterModel = gi( ParamIdE::FORE_FILTER_MODEL, 0, ambient::NumFilterModels - 1 );
    vp.m_filterEnv = g( ParamIdE::FORE_FILTER_ENV );
    vp.m_filterOn = true;
    vp.m_filterParallel = false;
    vp.m_filterDrive = 0.0f;
    vp.m_filterMorph = 0.0f;
    vp.m_fold = 0.0f;
    vp.m_zMode = 0;
    vp.m_air = 0.0f;
    vp.m_strikeLevel = g( ParamIdE::FORE_STRIKE );
    vp.m_strikeType = static_cast<int>( std::lround( g( ParamIdE::FORE_STRIKE_TYPE ) ) );
    vp.m_strikeDecay = g( ParamIdE::FORE_STRIKE_DECAY );
    vp.m_strikeDamp = g( ParamIdE::FORE_STRIKE_DAMP );
    vp.m_strikeBrain = true;
    vp.m_velAttack = 0.0f;
    vp.m_bloom = 0.0f;
    vp.m_breath = 0.0f;
    vp.m_freeze = false;
    vp.m_sympathy = 0.0f;
    vp.m_fmAmount = 0.0f;
    vp.m_partialSpread = 0.0f;
    vp.m_lowCut = 0.0f;
    vp.m_rootHz = rootHz > 0.0 ? rootHz : 130.81;
    // the event's recording, from the pool the audio thread holds this block (Noctuary's m_texture[Slots - 1])
    if ( const std::vector<ambient::Texture> *pool = m.hold() )
        vp.m_texture[Slots - 1] =
            &( *pool )[static_cast<size_t>( std::clamp( m.m_pick, 0, static_cast<int>( pool->size() ) - 1 ) )];
}

void NearLayer::step( double dt, const NearLayerInputs &in, const NearHost &host )
{
    Impl &m = *m_impl;
    if ( m.m_np.m_level <= 0.0f && !m.m_near.active() && !m.m_near.holding() ) return;   // off and nothing pending
    ambient::NearInputs ni;
    ni.m_root = in.m_root;
    ni.m_count = std::clamp( in.m_count, 0, 12 );
    for ( int k = 0; k < ni.m_count; ++k ) ni.m_cluster[k] = in.m_cluster[k];
    ni.m_excitation = in.m_excitation;
    ni.m_silence = in.m_silence;
    ni.m_rootAge = in.m_rootAge;
    ni.m_bpm = in.m_bpm;
    ni.m_sinceOnset = in.m_sinceOnset;
    ni.m_releasing = in.m_releasing;
    ni.m_frameCentre = in.m_frameCentre;
    ni.m_frameChord = in.m_frameChord;
    {   // where the near source plays a note: its ratio and its octave
        const ambient::SlotParams &ns = m.m_vp.m_slot[ambient::Slots - 1];
        ni.m_sourceRatio = ambient::SlotRatios[std::clamp( ns.m_ratio, 0, ambient::NumSlotRatios - 1 )] *
                           std::pow( 2.0, static_cast<double>( std::clamp( ns.m_octave, -2, 2 ) ) );
    }
    auto freqOf = [&host]( int note ) { return host.nearFrequencyOf( note ); };
    auto emit = [this, &m, &host]( const ambient::NearNote &e )
    {
        switch ( e.m_type )
        {
        case ambient::NearNote::TypeE::ON:
        {
            if ( e.m_note < 0 || e.m_note > 127 ) break;
            // The night guard (Noctuary's plan C3): decided once, at an event's first note, then only carried out.
            if ( m.m_near.events() != m.m_guardEvent )
            {
                m.m_guardEvent = m.m_near.events();
                const float fade = m_guardFade.load( std::memory_order_relaxed ),
                            db = m_guardDb.load( std::memory_order_relaxed );
                m.m_guardEvOn = m.m_nightOn && ( fade > 0.0f || db < 0.0f );
                m.m_guardEvFade = std::max( 0.0f, fade );
                m.m_guardEvLevel = ambient::dbToGain( std::min( 0.0f, db ) );
            }
            // The event's recording: one of the pool, never the one just played where there is a choice.
            if ( const std::vector<ambient::Texture> *pool = m.hold() )
            {
                const int n = static_cast<int>( pool->size() );
                if ( n > 1 )
                {
                    m.m_pickRng ^= m.m_pickRng << 13;
                    m.m_pickRng ^= m.m_pickRng >> 17;
                    m.m_pickRng ^= m.m_pickRng << 5;
                    const int last = std::clamp( m.m_pick, 0, n - 1 );
                    int       pick = static_cast<int>( m.m_pickRng % static_cast<std::uint32_t>( n - 1 ) );
                    if ( pick >= last ) ++pick;
                    m.m_pick = pick;
                }
                m.m_vp.m_texture[ambient::Slots - 1] =
                    &( *pool )[static_cast<size_t>( std::clamp( m.m_pick, 0, n - 1 ) )];
            }
            ambient::Voice *v = m.allocate( e.m_note );
            v->m_order = ++m.m_order;
            v->setSound( 0 );
            v->setPlace( true, true );
            v->setNearShape( e.m_releaseMul, e.m_cutoffMul, 6.0f * std::clamp( m.m_np.m_proximity, 0.0f, 1.0f ),
                             e.m_pan, m.m_nearGain );
            v->setNearGuard( m.m_guardEvOn, m.m_near.elapsed(), m.m_guardEvFade, m.m_guardEvLevel, m.m_sr );
            v->noteOn( e.m_note, host.nearFrequencyOf( e.m_note ), e.m_velocity, OwnerNear, e.m_distance, m.m_vp,
                       m.m_vp.m_strikeLevel > 0.0f, 0.0f );
            m_notesView.store( ++m.m_notes, std::memory_order_relaxed );
            break;
        }
        case ambient::NearNote::TypeE::OFF:
            for ( auto &v : m.m_voices )
                if ( v.isActive() && v.note() == e.m_note ) v.noteOff();
            break;
        case ambient::NearNote::TypeE::GLIDE:
            for ( auto &v : m.m_voices )
                if ( v.isActive() && !v.isReleasing() )
                    v.glideTo( e.m_note,
                               host.nearFrequencyOf( e.m_note ) *
                                   std::pow( 2.0, static_cast<double>( e.m_detune ) / 12.0 ),
                               e.m_seconds, 0.5f );   // Noctuary's Gravity at its default
            break;
        case ambient::NearNote::TypeE::MOVE:
            for ( auto &v : m.m_voices )
                if ( v.isActive() ) v.moveTo( e.m_distance, e.m_seconds );
            break;
        }
    };
    m.m_near.update(
        dt, m.m_np, ni, freqOf, [&host]( double fa, double fb ) { return host.nearConsonance( fa, fb ); }, emit );
}

bool NearLayer::render( int n, float *nearL, float *nearR, float *farL, float *farR, float *dryL, float *dryR,
                        float *sendL, float *sendR, float *hallL, float *hallR, float gFrom, float gTo )
{
    Impl &m = *m_impl;
    using ambient::ControlBlock;
    const float dry = NearLevel * std::clamp( m.m_np.m_dry, 0.0f, 1.0f ),
                wet = NearLevel * ( 1.0f - std::clamp( m.m_np.m_dry, 0.0f, 1.0f ) );
    const float toD2 = NearLevel * std::max( 0.0f, m.m_np.m_toDelay2 ),
                toHall = NearLevel * std::max( 0.0f, m.m_np.m_toCosmos );
    bool        any = false;
    int         sounding = 0;
    for ( const auto &v : m.m_voices ) sounding += v.isActive() || v.isStriking() ? 1 : 0;
    m_soundingView.store( sounding, std::memory_order_relaxed );
    if ( sounding == 0 ) return false;
    for ( int p = 0; p < n; p += ControlBlock )
    {
        const int len = std::min( ControlBlock, n - p );
        for ( auto &v : m.m_voices )
        {
            if ( !( v.isActive() || v.isStriking() ) ) continue;
            any = true;
            // Rendered apart, as Noctuary's near voice with a Dry share or a send: the Dry share of both planes to
            // the dry bus, the rest where Distance put it, and the sends taken from the same rendering, added.
            float tnl[ControlBlock] = {}, tnr[ControlBlock] = {}, tfl[ControlBlock] = {}, tfr[ControlBlock] = {};
            v.render( tnl, tnr, tfl, tfr, len, m.m_vp, nullptr, nullptr );
            if ( gFrom != 1.0f || gTo != 1.0f )
                for ( int i = 0; i < len; ++i )
                {   // the layers' mixer (18.12.2026): this voice faded on the line across the whole block
                    const float g = gFrom + ( gTo - gFrom ) * static_cast<float>( p + i + 1 ) / static_cast<float>( n );
                    tnl[i] *= g;
                    tnr[i] *= g;
                    tfl[i] *= g;
                    tfr[i] *= g;
                }
            for ( int i = 0; i < len; ++i )
            {
                const size_t k = static_cast<size_t>( p + i );
                nearL[k] += tnl[i] * wet;
                nearR[k] += tnr[i] * wet;
                farL[k] += tfl[i] * wet;
                farR[k] += tfr[i] * wet;
                const float sL = tnl[i] + tfl[i], sR = tnr[i] + tfr[i];
                dryL[k] += sL * dry;
                dryR[k] += sR * dry;
                sendL[k] += sL * toD2;
                sendR[k] += sR * toD2;
                hallL[k] += sL * toHall;
                hallR[k] += sR * toHall;
            }
        }
    }
    return any;
}

namespace
{
/**
 * @brief A recording read and decoded (FLAC, as Noctuary's library is).
 * @param[in]  path  the file
 * @param[out] l     left (or the one channel)
 * @param[out] r     right, empty for a mono file
 * @param[out] rate  its rate, Hz
 * @return false when it cannot be read
 */
bool readFlac( const std::filesystem::path &path, std::vector<float> &l, std::vector<float> &r, double &rate )
{
    std::ifstream f( path, std::ios::binary );
    if ( !f ) return false;
    const std::vector<char> bytes( ( std::istreambuf_iterator<char>( f ) ), std::istreambuf_iterator<char>() );
    if ( bytes.size() < 4 || std::memcmp( bytes.data(), "fLaC", 4 ) != 0 ) return false;
    unsigned int  channels = 0, sampleRate = 0;
    drflac_uint64 frames = 0;
    float        *pcm = drflac_open_memory_and_read_pcm_frames_f32( bytes.data(), bytes.size(), &channels, &sampleRate,
                                                                    &frames, nullptr );
    if ( pcm == nullptr || channels == 0 || frames == 0 )
    {
        if ( pcm != nullptr ) drflac_free( pcm, nullptr );
        return false;
    }
    l.assign( static_cast<size_t>( frames ), 0.0f );
    r.clear();
    if ( channels >= 2 ) r.assign( static_cast<size_t>( frames ), 0.0f );
    for ( size_t i = 0; i < l.size(); ++i )
    {
        l[i] = pcm[i * channels];
        if ( channels >= 2 ) r[i] = pcm[i * channels + 1];
    }
    drflac_free( pcm, nullptr );
    rate = sampleRate;
    return true;
}

/**
 * @brief A channel's direct current taken out (Noctuary's removeOffset).
 * @param[in,out] p       the samples
 * @param[in]     count   how many frames
 * @param[in]     stride  the step between them
 */
void removeOffset( float *p, size_t count, size_t stride )
{
    if ( p == nullptr || count == 0 ) return;
    double sum = 0.0;
    for ( size_t i = 0; i < count; ++i ) sum += p[i * stride];
    const float mean = static_cast<float>( sum / static_cast<double>( count ) );
    if ( std::fabs( mean ) < 1.0e-6f ) return;
    for ( size_t i = 0; i < count; ++i ) p[i * stride] -= mean;
}

/**
 * @brief Noctuary's Engine::makeTexture: a clip of at most maxSeconds, folded to mono beside its stereo pair, its
 *        offset out, measured.
 * @param[in] l           left
 * @param[in] r           right, empty for mono
 * @param[in] rate        Hz
 * @param[in] baseHz      its pitch where its name says it, else 0 (a pool passes C4)
 * @param[in] seamless    whether its end runs into its start
 * @param[in] maxSeconds  how much of it is kept
 * @return the texture (empty for nothing)
 */
ambient::Texture makeTexture( const std::vector<float> &l, const std::vector<float> &r, double rate, double baseHz,
                              bool seamless, double maxSeconds )
{
    ambient::Texture t;
    if ( l.empty() ) return t;
    const double sr = rate > 0.0 ? rate : DefaultSampleRate;
    const size_t len = std::min( l.size(), static_cast<size_t>( std::max( 1.0, maxSeconds ) * sr ) );
    const bool   stereo = r.size() == l.size();
    t.m_mono.assign( len, 0.0f );
    for ( size_t i = 0; i < len; ++i ) t.m_mono[i] = stereo ? 0.5f * ( l[i] + r[i] ) : l[i];
    if ( stereo )
    {
        t.m_lr.assign( 2 * len, 0.0f );
        for ( size_t i = 0; i < len; ++i )
        {
            t.m_lr[2 * i] = l[i];
            t.m_lr[2 * i + 1] = r[i];
        }
    }
    removeOffset( t.m_mono.data(), t.m_mono.size(), 1 );
    if ( !t.m_lr.empty() )
    {
        removeOffset( t.m_lr.data(), t.m_lr.size() / 2, 2 );
        removeOffset( t.m_lr.data() + 1, t.m_lr.size() / 2, 2 );
    }
    t.m_sampleRate = sr;
    t.m_baseHz = baseHz > 0.0 ? baseHz : MiddleC;
    t.m_pitched = baseHz > 0.0;
    t.m_seamless = seamless;
    t.measure();
    return t;
}

constexpr int NearPoolMax = 48;   ///< recordings a pool holds at most (Noctuary's processor)
}   // namespace

int NearLayer::loadClips( const char *relative )
{
    Impl                         &m = *m_impl;
    std::vector<ambient::Texture> pool;
    const std::string             got = resolveNearClip( relative );
    if ( !got.empty() )
    {
        const std::filesystem::path p = pathOf( got );
        std::error_code             ec;
        if ( std::filesystem::is_directory( p, ec ) )
        {   // a folder: up to NearPoolMax of its recordings, sorted, every k-th of more; each its first 20 s
            std::vector<std::filesystem::path> all;
            for ( const auto &f : std::filesystem::directory_iterator( p, ec ) )
            {
                std::string ext = f.path().extension().string();
                std::transform( ext.begin(), ext.end(), ext.begin(),
                                []( unsigned char c ) { return std::tolower( c ); } );
                if ( f.is_regular_file( ec ) && ext == ".flac" ) all.push_back( f.path() );
            }
            std::sort( all.begin(), all.end() );
            std::vector<std::filesystem::path> files;
            if ( static_cast<int>( all.size() ) <= NearPoolMax )
                files = all;
            else
                for ( int i = 0; i < NearPoolMax; ++i )
                    files.push_back( all[static_cast<size_t>(
                        std::lround( i * ( static_cast<double>( all.size() ) - 1.0 ) / ( NearPoolMax - 1.0 ) ) )] );
            for ( const auto &f : files )
            {
                std::vector<float> l, r;
                double             rate = 0.0;
                if ( !readFlac( f, l, r, rate ) ) continue;
                const std::string name = utf8Of( f.filename() );
                const double      base = ambient::baseHzFromName( name.c_str() );
                ambient::Texture  t = makeTexture( l, r, rate, base > 0.0 ? base : MiddleC,
                                                   ambient::loopFromName( name.c_str() ), 20.0 );
                if ( !t.empty() ) pool.push_back( std::move( t ) );
            }
        }
        else
        {   // one file: its first two minutes
            std::vector<float> l, r;
            double             rate = 0.0;
            if ( readFlac( p, l, r, rate ) )
            {
                const std::string name = utf8Of( p.filename() );
                ambient::Texture  t = makeTexture( l, r, rate, ambient::baseHzFromName( name.c_str() ),
                                                   ambient::loopFromName( name.c_str() ), 120.0 );
                if ( !t.empty() ) pool.push_back( std::move( t ) );
            }
        }
    }
    // Into the pool that does not play, once the audio thread has let go of it (a block at most; when it is not
    // running, a fifth of a second and no longer -- nothing then reads either pool).
    const int active = m.m_active.load( std::memory_order_acquire );
    if ( pool.empty() )
    {
        m.m_active.store( -1, std::memory_order_release );
        m_clipsView.store( 0, std::memory_order_relaxed );
        return 0;
    }
    const int  target = active < 0 ? 0 : 1 - active;
    const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds( 200 );
    while ( m.m_reading.load( std::memory_order_seq_cst ) == target && std::chrono::steady_clock::now() < until )
        std::this_thread::sleep_for( std::chrono::milliseconds( 1 ) );
    const int n = static_cast<int>( pool.size() );
    m.m_pools[target] = std::move( pool );
    m.m_active.store( target, std::memory_order_release );
    m_clipsView.store( n, std::memory_order_relaxed );
    return n;
}

void NearLayer::setGuard( const NearGuardRowE &g )
{
    m_guardFade.store( g.m_fade, std::memory_order_relaxed );
    m_guardDb.store( g.m_gainDb, std::memory_order_relaxed );
}

bool NearLayer::active() const
{
    return m_impl->m_near.active();
}

bool NearLayer::holding() const
{
    return m_impl->m_near.holding();
}

bool NearLayer::sequenceRunning() const
{
    return m_impl->m_near.sequenceRunning();
}

int NearLayer::events() const
{
    return m_impl->m_near.events();
}

float NearLayer::progress() const
{
    return m_impl->m_near.progress();
}

}   // namespace additiv
