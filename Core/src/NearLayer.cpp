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
#include <condition_variable>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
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

constexpr int   NearSlot = ambient::Slots - 1;   ///< the voice's slot the Near Source sounds in (Noctuary's)
constexpr float HeldFadeSec = 3.0f;   ///< s: the shortest way out of a sounding event when the new preset has none
constexpr int   FirstNearId = static_cast<int>( ParamIdE::FORE_TYPE );                     ///< isNearParam's first
constexpr int   NumNearIds = static_cast<int>( ParamIdE::FORE_NIGHT ) - FirstNearId + 1;   ///< and how many

/** @brief Noctuary's objects: the scheduler, its parameters, the near voice's parameters and the voices. */
struct NearLayer::Impl
{
    static constexpr int Pools = 8;   ///< pools of recordings: the one that plays, those that still ring, the next
    /** @brief What one voice sounds with, beside the layer's parameters. */
    struct Sounding
    {
        int                     m_pool = -1;        ///< the pool its recording is in, -1 none
        const ambient::Texture *m_clip = nullptr;   ///< its recording
        int                     m_event = -1;       ///< the event it belongs to (NearEvents::events())
        bool                    m_held = false;     ///< it plays on with m_own and m_ownNp
    };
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
    std::array<Sounding, Voices>             m_sounding;                ///< what each voice sounds with
    std::array<ambient::VoiceParams, Voices> m_own;                     ///< a held voice's parameters
    std::array<ambient::NearParams, Voices>  m_ownNp;                   ///< and its Dry share and sends
    std::array<float, NumNearIds>            m_seen{};                  ///< the near values read last
    bool                                     m_seenAny = false;         ///< m_seen holds a block
    bool                                     m_eventHeld = false;   ///< the running event plays on with what follows
    ambient::NearParams                      m_heldNp;              ///< its scheduler's parameters
    ambient::VoiceParams                     m_heldVp;              ///< its voice's
    float                                    m_heldGain = 1.0f;     ///< its Near Gain, as a factor
    float                         m_heldFade = 1.0f;         ///< its level's share: down with a glide into Near Off
    int                           m_eventPool = -1;          ///< the running event's pool, -1 none
    std::vector<ambient::Texture> m_pools[Pools];            ///< the recordings
    std::string                   m_poolName[Pools];         ///< whose each pool's are (guarded by m_ask)
    std::atomic<int>              m_active{ -1 };            ///< the pool new events play from, -1 none
    std::atomic<std::uint32_t>    m_inUse{ 0 };              ///< bit k: the audio thread may read pool k
    int                           m_pick = 0;                ///< the recording played last (audio thread)
    std::uint32_t                 m_pickRng = 0x9E3779B9u;   ///< its own xorshift, never zero
    // The loader (25.12.2026): m_active and the pools are written under m_ask alone, by whoever loads.
    std::mutex                       m_ask;            ///< guards the request and the pools' hand-over
    std::condition_variable          m_asked;          ///< a request, or the end
    std::string                      m_want;           ///< the recordings asked for last ("" none)
    std::atomic<unsigned>            m_version{ 0 };   ///< bumped by every request
    bool                             m_quit = false;   ///< the layer goes
    std::thread                      m_loader;         ///< started by the first request
    std::function<void( int, bool )> m_told;           ///< the views: the recordings there now, whether more are read

    /**
     * @brief The pool new events play from, marked as read before it is used, so no loader writes it.
     * @return its index, -1 for none
     */
    int take()
    {
        for ( ;; )
        {
            const int a = m_active.load( std::memory_order_seq_cst );
            if ( a < 0 ) return -1;
            m_inUse.fetch_or( 1u << a, std::memory_order_seq_cst );   // too many marks are swept, a missing one is not
            if ( a == m_active.load( std::memory_order_seq_cst ) ) return m_pools[a].empty() ? -1 : a;
        }
    }
    /** @brief Marks as read what a voice or the running event still plays from, and nothing else. Audio thread. */
    void sweep()
    {
        std::uint32_t used = m_near.active() && m_eventPool >= 0 ? 1u << m_eventPool : 0u;
        for ( size_t k = 0; k < m_voices.size(); ++k )
            if ( m_sounding[k].m_pool >= 0 && ( m_voices[k].isActive() || m_voices[k].isStriking() ) )
                used |= 1u << m_sounding[k].m_pool;
        if ( used != m_inUse.load( std::memory_order_relaxed ) ) m_inUse.store( used, std::memory_order_seq_cst );
    }
    /** @brief Empties every pool that neither plays nor rings; m_ask is held. @return whether one still rings */
    bool freeRetired()
    {
        const int           active = m_active.load( std::memory_order_seq_cst );
        const std::uint32_t used = m_inUse.load( std::memory_order_seq_cst );
        bool                left = false;
        for ( int s = 0; s < Pools; ++s )
        {
            if ( s == active || m_pools[s].empty() ) continue;
            if ( ( used >> s ) & 1u )
                left = true;
            else
                std::vector<ambient::Texture>().swap( m_pools[s] );
        }
        return left;
    }
    /**
     * @brief Hands recordings to the audio thread, in a pool nothing reads; m_ask is held.
     * @param[in] pool  the recordings, may be none
     * @param[in] name  whose they are
     * @return how many play from now on
     */
    int publish( std::vector<ambient::Texture> &&pool, const std::string &name )
    {
        (void)freeRetired();
        int slot = -1;
        if ( !pool.empty() )
        {
            const int           active = m_active.load( std::memory_order_seq_cst );
            const std::uint32_t used = m_inUse.load( std::memory_order_seq_cst );
            for ( int s = 0; s < Pools && slot < 0; ++s )
                if ( s != active && ( ( used >> s ) & 1u ) == 0 ) slot = s;
        }
        const int n = slot < 0 ? 0 : static_cast<int>( pool.size() );
        if ( slot >= 0 )
        {
            m_pools[slot] = std::move( pool );
            m_poolName[slot] = name;
        }
        m_active.store( slot, std::memory_order_seq_cst );
        return n;
    }
    /**
     * @brief Sets the running event and every sounding voice aside with what they play, before the parameters become
     *        another near preset's. What was set aside earlier stays as it is.
     */
    void setAside()
    {
        for ( size_t k = 0; k < m_voices.size(); ++k )
            if ( ( m_voices[k].isActive() || m_voices[k].isStriking() ) && !m_sounding[k].m_held )
            {
                m_own[k] = m_vp;
                m_ownNp[k] = m_np;
                m_sounding[k].m_held = true;
            }
        if ( m_near.active() && !m_eventHeld )
        {
            m_eventHeld = true;
            m_heldNp = m_np;
            m_heldVp = m_vp;
            m_heldGain = m_nearGain;
            m_heldFade = 1.0f;
        }
    }
    void loaderLoop();

    /**
     * @brief Noctuary's allocate for the near owner: the voice on that note, a free one, the quietest releasing one,
     *        else the oldest. An earlier event's voice that a glide set aside rings on, on the same note too.
     * @param[in] note  MIDI note
     * @return the voice
     */
    ambient::Voice *allocate( int note )
    {
        for ( size_t k = 0; k < m_voices.size(); ++k )
            if ( m_voices[k].isActive() && m_voices[k].note() == note &&
                 !( m_sounding[k].m_held && m_sounding[k].m_event != m_near.events() ) )
                return &m_voices[k];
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

NearLayer::NearLayer() : m_impl( std::make_unique<Impl>() )
{
    m_impl->m_told = [this]( int clips, bool loading )
    {
        m_clipsView.store( clips, std::memory_order_relaxed );
        m_loadingView.store( loading, std::memory_order_release );
    };
}

NearLayer::~NearLayer()
{
    Impl &m = *m_impl;
    {
        const std::lock_guard<std::mutex> lock( m.m_ask );
        m.m_quit = true;
        m.m_version.fetch_add( 1 );   // the file being read is the last
    }
    m.m_asked.notify_all();
    if ( m.m_loader.joinable() ) m.m_loader.join();
}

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
    m.m_sounding.fill( {} );
    m.m_eventHeld = false;
    m.m_eventPool = -1;
    m.m_seenAny = false;
    m.m_inUse.store( 0, std::memory_order_seq_cst );
    m_sourceView.store( -1, std::memory_order_relaxed );
    m.m_notes = 0;
    m.m_pick = 0;
    m.m_pickRng = static_cast<std::uint32_t>( seed * 2654435761ull ) | 1u;
    m_soundingView.store( 0, std::memory_order_relaxed );
    m_notesView.store( 0, std::memory_order_relaxed );
}

void NearLayer::read( const float *cur, double rootHz, const NearListener &ear )
{
    Impl &m = *m_impl;
    {   // Another near preset's values under a glide: what sounds keeps its own (25.12.2026). Night and Auto are the
        // listener's, not a preset's.
        bool changed = false;
        for ( int k = 0; k < NumNearIds; ++k )
        {
            const float v = cur[FirstNearId + k];
            if ( v != m.m_seen[static_cast<size_t>( k )] && carried( static_cast<ParamIdE>( FirstNearId + k ) ) )
                changed = true;
            m.m_seen[static_cast<size_t>( k )] = v;
        }
        if ( changed && ear.m_gliding && m.m_seenAny ) m.setAside();
        m.m_seenAny = true;
    }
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
    // The Binaural mode is the listener's: the near voices stand in the same field as the cloud, and stay where they are
    // in the room while the head turns (25.12.2026; until then they stood on the stereo line and turned with it).
    const auto listen = [&]( ambient::VoiceParams &p )
    {
        p.m_binaural = g( ParamIdE::BINAURAL ) >= 0.5f;
        p.m_headYawDeg = p.m_binaural ? ear.m_yaw * ( 180.0f / Pi ) : 0.0f;
    };
    listen( vp );
    // The event set aside: its level goes down with a glide into a preset without a foreground, and stays otherwise.
    if ( m.m_eventHeld )
    {
        listen( m.m_heldVp );
        const float aim = np.m_level > 0.0f ? 1.0f : 1.0f - ear.m_glide, most = ear.m_dt / HeldFadeSec;
        m.m_heldFade = std::clamp( aim, m.m_heldFade - most, m.m_heldFade + most );
        m.m_heldVp.m_slot[NearSlot].m_level = m.m_heldNp.m_level * m.m_heldFade;
    }
    for ( size_t k = 0; k < m.m_voices.size(); ++k )
    {
        if ( !m.m_sounding[k].m_held ) continue;
        listen( m.m_own[k] );
        if ( m.m_eventHeld && m.m_sounding[k].m_event == m.m_near.events() )
            m.m_own[k].m_slot[NearSlot].m_level = m.m_heldVp.m_slot[NearSlot].m_level;
    }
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
    {   // an event that would play a recording waits until the recordings are read (25.12.2026)
        const auto type = m.m_vp.m_slot[NearSlot].m_type;
        ni.m_silence =
            in.m_silence || ( m_loadingView.load( std::memory_order_acquire ) &&
                              ( type == ambient::SourceTypeE::CLIP || type == ambient::SourceTypeE::TEXTURE ||
                                type == ambient::SourceTypeE::STRETCH || type == ambient::SourceTypeE::SPECTRAL ) );
    }
    ni.m_rootAge = in.m_rootAge;
    ni.m_bpm = in.m_bpm;
    ni.m_sinceOnset = in.m_sinceOnset;
    ni.m_releasing = in.m_releasing;
    ni.m_frameCentre = in.m_frameCentre;
    ni.m_frameChord = in.m_frameChord;
    ni.m_welcome = in.m_welcome;
    {   // where the near source plays a note: its ratio and its octave
        const ambient::SlotParams &ns = ( m.m_eventHeld ? m.m_heldVp : m.m_vp ).m_slot[NearSlot];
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
                m.m_eventPool = -1;
            }
            // The recordings are the event's own from its first note (a later one of a sequence finds them there), or
            // those a preset chosen by hand brought meanwhile.
            if ( const int now = m.m_eventHeld ? -1 : m.take(); now >= 0 ) m.m_eventPool = now;
            // One of the pool, never the one just played where there is a choice.
            const ambient::Texture *clip = nullptr;
            if ( m.m_eventPool >= 0 )
            {
                const std::vector<ambient::Texture> &pool = m.m_pools[m.m_eventPool];
                const int                            n = static_cast<int>( pool.size() );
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
                clip = &pool[static_cast<size_t>( std::clamp( m.m_pick, 0, n - 1 ) )];
            }
            ambient::VoiceParams      &vp = m.m_eventHeld ? m.m_heldVp : m.m_vp;
            const ambient::NearParams &np = m.m_eventHeld ? m.m_heldNp : m.m_np;
            vp.m_texture[NearSlot] = clip;
            ambient::Voice *v = m.allocate( e.m_note );
            const size_t    at = static_cast<size_t>( v - m.m_voices.data() );
            m.m_sounding[at] = { m.m_eventPool, clip, m.m_near.events(), m.m_eventHeld };
            if ( m.m_eventHeld )
            {
                m.m_own[at] = vp;
                m.m_ownNp[at] = np;
            }
            v->m_order = ++m.m_order;
            v->setSound( 0 );
            v->setPlace( true, true );
            v->setNearShape( e.m_releaseMul, e.m_cutoffMul, 6.0f * std::clamp( np.m_proximity, 0.0f, 1.0f ), e.m_pan,
                             m.m_eventHeld ? m.m_heldGain : m.m_nearGain );
            v->setNearGuard( m.m_guardEvOn, m.m_near.elapsed(), m.m_guardEvFade, m.m_guardEvLevel, m.m_sr );
            v->noteOn( e.m_note, host.nearFrequencyOf( e.m_note ), e.m_velocity, OwnerNear, e.m_distance, vp,
                       vp.m_strikeLevel > 0.0f, 0.0f );
            v->setKind( e.m_ghost ? 3 : m.m_near.kind() );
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
    ambient::NearParams np = m.m_np;
    if ( m.m_eventHeld )
    {   // the event that sounds goes on by its own settings; the wait after it is the new preset's
        np = m.m_heldNp;
        np.m_level *= m.m_heldFade;
        np.m_rate = m.m_np.m_rate;
    }
    m.m_near.update(
        dt, np, ni, freqOf, [&host]( double fa, double fb ) { return host.nearConsonance( fa, fb ); }, emit );
    if ( !m.m_near.active() ) m.m_eventHeld = false;
    m_sourceView.store(
        m.m_near.active() ? static_cast<int>( ( m.m_eventHeld ? m.m_heldVp : m.m_vp ).m_slot[NearSlot].m_type ) : -1,
        std::memory_order_relaxed );
}

int NearLayer::scoreNotes( ScoreNote *out, int most ) const
{
    static const char *const Words[] = { "bell", "lead", "seq", "bell" };   // by the event's kind, as in Noctuary
    int                      n = 0;
    for ( size_t at = 0; at < m_scoreView.size() && n < most; ++at )
    {
        const ScoreView &v = m_scoreView[at];
        const float      hz = v.m_hz.load( std::memory_order_relaxed );
        if ( hz <= 0.0f ) continue;
        out[n++] = { static_cast<std::uint32_t>( at ), v.m_born.load( std::memory_order_relaxed ),
                     static_cast<double>( hz ), v.m_gain.load( std::memory_order_relaxed ),
                     Words[std::clamp( v.m_kind.load( std::memory_order_relaxed ), 0, 3 )] };
    }
    return n;
}

bool NearLayer::render( int n, float *nearL, float *nearR, float *farL, float *farR, float *dryL, float *dryR,
                        float *sendL, float *sendR, float *hallL, float *hallR, float gFrom, float gTo )
{
    Impl &m = *m_impl;
    using ambient::ControlBlock;
    m.sweep();
    bool        any = false;
    int         sounding = 0;
    for ( const auto &v : m.m_voices ) sounding += v.isActive() || v.isStriking() ? 1 : 0;
    m_soundingView.store( sounding, std::memory_order_relaxed );
    for ( size_t at = 0; at < m.m_voices.size(); ++at )
    {   // for scoreNotes()
        const ambient::Voice      &v = m.m_voices[at];
        const ambient::SlotParams &s = ( m.m_sounding[at].m_held ? m.m_own[at] : m.m_vp ).m_slot[NearSlot];
        const bool                 on = v.isActive() && v.note() >= 0;
        ScoreView                 &view = m_scoreView[at];
        view.m_hz.store( on ? static_cast<float>( std::ldexp( v.frequency() * ambient::SlotRatios[std::clamp(
                                                                  s.m_ratio, 0, ambient::NumSlotRatios - 1 )],
                                                              std::clamp( s.m_octave, -2, 2 ) ) )
                            : 0.0f,
                         std::memory_order_relaxed );
        view.m_gain.store( on ? v.level() * v.placeGain() : 0.0f, std::memory_order_relaxed );
        view.m_born.store( v.born(), std::memory_order_relaxed );
        view.m_kind.store( v.kind(), std::memory_order_relaxed );
    }
    if ( sounding == 0 ) return false;
    for ( int p = 0; p < n; p += ControlBlock )
    {
        const int len = std::min( ControlBlock, n - p );
        for ( size_t at = 0; at < m.m_voices.size(); ++at )
        {
            ambient::Voice &v = m.m_voices[at];
            if ( !( v.isActive() || v.isStriking() ) ) continue;
            any = true;
            // With the layer's parameters, or its own when a glide set it aside; always with its own recording.
            const Impl::Sounding      &own = m.m_sounding[at];
            ambient::VoiceParams      &vp = own.m_held ? m.m_own[at] : m.m_vp;
            const ambient::NearParams &np = own.m_held ? m.m_ownNp[at] : m.m_np;
            vp.m_texture[NearSlot] = own.m_clip;
            const float dry = NearLevel * std::clamp( np.m_dry, 0.0f, 1.0f ),
                        wet = NearLevel * ( 1.0f - std::clamp( np.m_dry, 0.0f, 1.0f ) );
            const float toD2 = NearLevel * std::max( 0.0f, np.m_toDelay2 ),
                        toHall = NearLevel * std::max( 0.0f, np.m_toCosmos );
            // Rendered apart, as Noctuary's near voice with a Dry share or a send: the Dry share of both planes to
            // the dry bus, the rest where Distance put it, and the sends taken from the same rendering, added.
            float tnl[ControlBlock] = {}, tnr[ControlBlock] = {}, tfl[ControlBlock] = {}, tfr[ControlBlock] = {};
            v.render( tnl, tnr, tfl, tfr, len, vp, nullptr, nullptr );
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

/**
 * @brief Reads a near preset's recordings (NearLayer::loadClips says which).
 * @param[in] relative  the clip as the bank names it
 * @param[in] stop      asked before every file: true ends the reading
 * @return them; none when they are not here, or when it was stopped
 */
std::vector<ambient::Texture> readPool( const char *relative, const std::function<bool()> &stop )
{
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
                if ( stop() ) return {};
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
    return pool;
}
}   // namespace

/** @brief The loader's thread: reads what is asked for, newest first, and frees what has rung out. */
void NearLayer::Impl::loaderLoop()
{
    std::unique_lock<std::mutex> lock( m_ask );
    unsigned                     served = 0;
    while ( !m_quit )
    {
        const unsigned version = m_version.load();
        if ( version == served )
        {
            const auto woken = [&] { return m_quit || m_version.load() != served; };
            if ( freeRetired() )
                m_asked.wait_for( lock, std::chrono::seconds( 2 ), woken );
            else
                m_asked.wait( lock, woken );
            continue;
        }
        const std::string want = m_want;
        served = version;
        if ( want.empty() ) continue;   // cleared where it was asked
        lock.unlock();
        std::vector<ambient::Texture> pool = readPool( want.c_str(), [&] { return m_version.load() != version; } );
        lock.lock();
        if ( m_version.load() == version ) m_told( publish( std::move( pool ), want ), false );
    }
}

int NearLayer::loadClips( const char *relative )
{
    Impl             &m = *m_impl;
    const std::string want = relative != nullptr ? relative : "";
    {
        const std::lock_guard<std::mutex> lock( m.m_ask );
        m.m_want.clear();   // the loader has nothing to do with it
        m.m_version.fetch_add( 1 );
    }
    std::vector<ambient::Texture>     pool = readPool( want.c_str(), [] { return false; } );
    const std::lock_guard<std::mutex> lock( m.m_ask );
    const int                         n = m.publish( std::move( pool ), want );
    m.m_told( n, false );
    return n;
}

void NearLayer::requestClips( const char *relative )
{
    Impl             &m = *m_impl;
    const std::string want = relative != nullptr ? relative : "";
    {
        const std::lock_guard<std::mutex> lock( m.m_ask );
        const int                         active = m.m_active.load( std::memory_order_seq_cst );
        m.m_version.fetch_add( 1 );
        const bool there = active >= 0 && m.m_poolName[active] == want;
        m.m_want = there ? std::string() : want;
        if ( there )
            m.m_told( static_cast<int>( m.m_pools[active].size() ), false );   // the same folder again
        else if ( want.empty() )
            m.m_told( m.publish( {}, want ), false );
        else
            m.m_told( m_clipsView.load( std::memory_order_relaxed ), true );
        if ( !m.m_loader.joinable() && !want.empty() ) m.m_loader = std::thread( [&m] { m.loaderLoop(); } );
    }
    m.m_asked.notify_all();
}

void NearLayer::awaitClips() const
{
    while ( m_loadingView.load( std::memory_order_acquire ) )
        std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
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
