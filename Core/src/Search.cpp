/**
 * @file Search.cpp
 * @brief The search in the bank (Search.h): the vocabulary, the sounding parts, the index.
 * @author Rene Weller
 */
#include "additiv/Search.h"

#include "additiv/NearLayer.h"
#include "additiv/Params.h"
#include "additiv/Presets.h"

#include <algorithm>
#include <cstdlib>
#include <iterator>
#include <string>

namespace additiv
{

namespace
{

constexpr size_t OpenLetters = 4;   ///< from so many letters on the beginning of a word will do

/** @brief The vocabulary: a class a line, the English and the German words for one thing, folded (PresetSearch::fold). */
const char *const Vocabulary[] = {
    "chime chimes windchimes windspiel windspiele klangspiel klangspiele",
    "bell bells glocke glocken gloeckchen glockenspiel",
    "bowl bowls klangschale klangschalen schale schalen",
    "gong gongs tamtam tam",
    "tube tubes tubular rohr roehre roehren",
    "glass glas glaeser glaesern",
    "bamboo bambus",
    "flute flutes floete floeten",
    "harp harps harfe harfen windharfe windharfen aeolsharfe",
    "string strings bowed streicher saite saiten geige cello violin",
    "guitar guitars gitarre gitarren",
    "organ organs orgel orgeln",
    "church cathedral chapel kirche kathedrale kapelle",
    "drum drums trommel trommeln marimba balafon percussion schlagwerk",
    "choir choirs chor choere",
    "voice voices vocal vocals stimme stimmen speech sprache whisper fluestern",
    "throat throats overtone kargyraa kehlkopf kehlkopfgesang oberton obertongesang",
    "monk monks chant moench moenche gesang singing",
    "radio shortwave funk kurzwelle morse transmission",
    "recording recordings aufnahme aufnahmen",
    "rain rains rainfall regen regnen",
    "shower showers schauer regenschauer",
    "drop drops drip raindrop raindrops tropfen regentropfen",
    "water wasser",
    "roof roofs dach daecher blechdach",
    "sea seas ocean oceans surf meer meere ozean see brandung",
    "wave waves welle wellen",
    "beach beaches shore shores coast coasts seashore seashores strand straende kueste kuesten ufer",
    "tide tides gezeiten ebbe flut",
    "lake lakes pond ponds see seen teich teiche",
    "underwater submarine sonar unterwasser",
    "thunder donner",
    "storm storms lightning gewitter sturm stuerme blitz blitze unwetter",
    "wind winds breeze boe boeen",
    "leaf leaves foliage laub blatt blaetter",
    "tree trees forest forests woods wald waelder baum baeume",
    "wood wooden timber holz hoelzern",
    "pine pines kiefer kiefern",
    "grass meadow meadows gras graeser wiese wiesen",
    "cricket crickets katydid katydids cicada cicadas insect insects grille grillen zikade zikaden insekt insekten",
    "frog frogs toad toads frosch froesche kroete kroeten",
    "bird birds owl vogel voegel eule kauz",
    "wolf wolves howl woelfe heulen",
    "ice icy frozen glacier eis eisig gefroren gletscher",
    "snow snowfall schnee schneefall",
    "stone stones rock rocks pebble pebbles stein steine fels felsen kies",
    "metal metals bronze iron metall eisen",
    "creak creaks knarren aechzen",
    "wreck wrecks hull hulls derelict wrack wracks rumpf",
    "ship ships foghorn schiff schiffe nebelhorn",
    "machine machines engine engines motor maschine maschinen",
    "heart heartbeat herz herzschlag",
    "star stars stern sterne",
    "sun suns sonne sonnen",
    "space nasa weltraum weltall",
    "planet planets saturn jupiter mars planeten",
    "pulsar pulsars",
    "meteor meteors meteore sternschnuppe sternschnuppen",
    "gravity gravitational gravitation gravitationswellen schwerkraft",
    "aurora auroras polarlicht polarlichter nordlicht",
    "whistler whistlers",
    "plasma magnetosphere magnetosphaere",
    "noise noises hiss rauschen",
    "breath breathing air atem atmen hauch luft",
    "swarm swarms schwarm schwaerme",
    "ghost ghosts phantom phantoms geist geister",
    "dream dreams traum traeume",
    "halo halos",
    "bass sub subbass tiefbass",
    "tape band bandschleife tonband",
    "reverse backwards rueckwaerts",
    "grain grains koerner",
    "synth synthesizer krell",
};

/** @brief A sounding part of the instrument: the level that switches it on, and what a search may call it. */
struct Part
{
    ParamIdE    m_level;    ///< above nought the part sounds
    ParamIdE    m_choice;   ///< what kind of it: this parameter, or the level again when the kind does not matter
    int         m_kind;     ///< and its value
    const char *m_note;     ///< what the player reads ("rain on a tin roof")
    const char *m_words;    ///< words of the vocabulary, one per class, or words of its own
};

/** @brief The sounding parts. Left out: what most of the bank has (the modal hall, the floor, the echo), effects a
 *         listener would not name, and the pictures. */
const Part Parts[] = {
    { ParamIdE::CHIMES, ParamIdE::CHIMES, 0, "chimes", "chime wind" },
    { ParamIdE::CHIMES, ParamIdE::CHIME_KIND, 0, "tubular chimes", "bell tube metal" },
    { ParamIdE::CHIMES, ParamIdE::CHIME_KIND, 1, "glass chimes", "glass bowl" },
    { ParamIdE::CHIMES, ParamIdE::CHIME_KIND, 2, "bamboo chimes", "bamboo wood" },
    { ParamIdE::CHIMES, ParamIdE::CHIME_KIND, 3, "small bells", "bell metal" },
    { ParamIdE::HARP, ParamIdE::HARP, 0, "aeolian harp", "harp string wind aeolian" },
    { ParamIdE::THUNDER, ParamIdE::THUNDER, 0, "thunder", "thunder storm" },
    { ParamIdE::RAIN, ParamIdE::RAIN, 0, "rain", "rain drop water shower" },
    { ParamIdE::RAIN, ParamIdE::RAIN_SURFACE, 0, "rain on water", "lake" },
    { ParamIdE::RAIN, ParamIdE::RAIN_SURFACE, 1, "rain on leaves", "leaf tree" },
    { ParamIdE::RAIN, ParamIdE::RAIN_SURFACE, 2, "rain on stone", "stone" },
    { ParamIdE::RAIN, ParamIdE::RAIN_SURFACE, 3, "rain on a tin roof", "roof metal" },
    { ParamIdE::LEAVES, ParamIdE::LEAVES, 0, "wind in leaves", "leaf tree wind" },
    { ParamIdE::LEAVES, ParamIdE::FOLIAGE, 1, "wind in pines", "pine" },
    { ParamIdE::LEAVES, ParamIdE::FOLIAGE, 2, "wind in grass", "grass" },
    { ParamIdE::SURF, ParamIdE::SURF, 0, "surf", "sea wave beach water" },
    { ParamIdE::SURF, ParamIdE::SHORE, 1, "surf on pebbles", "stone" },
    { ParamIdE::SURF, ParamIdE::SHORE, 2, "surf on rocks", "stone" },
    { ParamIdE::ICE, ParamIdE::ICE, 0, "singing ice", "ice lake" },
    { ParamIdE::CHORUS, ParamIdE::CHORUS, 0, "night chorus", "chorus" },
    { ParamIdE::CHORUS, ParamIdE::CHORUS_KIND, 0, "crickets", "cricket grass" },
    { ParamIdE::CHORUS, ParamIdE::CHORUS_KIND, 1, "katydids", "cricket tree" },
    { ParamIdE::CHORUS, ParamIdE::CHORUS_KIND, 2, "frogs", "frog lake" },
    { ParamIdE::CHORUS, ParamIdE::CHORUS_KIND, 3, "crickets and frogs", "cricket frog grass" },
    { ParamIdE::STAR, ParamIdE::STAR, 0, "a star's modes", "star" },
    { ParamIdE::STAR, ParamIdE::STAR_KIND, 0, "the sun's modes", "sun" },
    { ParamIdE::BLACK_HOLE, ParamIdE::BLACK_HOLE, 0, "black hole", "gravity hole" },
    { ParamIdE::MERGER, ParamIdE::MERGER, 0, "merger", "gravity merger" },
    { ParamIdE::PULSAR, ParamIdE::PULSAR, 0, "pulsar", "pulsar star" },
    { ParamIdE::METEORS, ParamIdE::METEORS, 0, "meteors", "meteor" },
    { ParamIdE::PRIMORDIAL, ParamIdE::PRIMORDIAL, 0, "primordial sound", "primordial urknall" },
    { ParamIdE::RINGS, ParamIdE::RINGS, 0, "ring particles", "planet ring" },
    { ParamIdE::WRECK, ParamIdE::WRECK, 0, "wreck", "wreck ship metal creak" },
    { ParamIdE::SOFAR, ParamIdE::SOFAR, 0, "deep channel", "underwater" },
    { ParamIdE::MAGNETO, ParamIdE::MAGNETO, 0, "magnetosphere", "plasma aurora whistler radio" },
    { ParamIdE::THROAT, ParamIdE::THROAT, 0, "throat singing", "throat monk voice choir" },
    { ParamIdE::PHANTOM, ParamIdE::PHANTOM, 0, "phantom melody", "ghost" },
    { ParamIdE::DREAM, ParamIdE::DREAM, 0, "dream", "dream" },
    { ParamIdE::SWARMAL, ParamIdE::SWARMAL, 0, "swarmalators", "swarm" },
    { ParamIdE::HALO, ParamIdE::HALO, 0, "halo", "halo" },
    { ParamIdE::BLOOM, ParamIdE::BLOOM, 0, "bronze plate", "gong metal" },
    { ParamIdE::OVERBLOW, ParamIdE::OVERBLOW, 0, "overblown", "flute overblown" },
    { ParamIdE::AIR, ParamIdE::AIR, 0, "air", "breath noise" },
    { ParamIdE::GRAIN, ParamIdE::GRAIN, 0, "grains", "grain" },
    { ParamIdE::FLOOR_SUB, ParamIdE::FLOOR_SUB, 0, "sub octave", "bass" },
    { ParamIdE::SUBHARMONICS, ParamIdE::SUBHARMONICS, 0, "subharmonics", "bass subharmonics" },
    { ParamIdE::LOOP_MIX, ParamIdE::LOOP_MIX, 0, "tape loop", "tape loop" },
    { ParamIdE::MIRROR, ParamIdE::MIRROR, 0, "time mirror", "reverse mirror" },
    { ParamIdE::RISSET, ParamIdE::RISSET, 0, "endless tempo", "risset accelerando ritardando" },
};
static_assert( std::size( Parts ) <= 64, "a sounding part is a bit of 64" );

/** @brief What a near preset is, where its name does not say it: by its source's type, or by its recordings' folder. */
struct Kind
{
    const char *m_of;      ///< the type as Noctuary names it, or a part of the folder's path
    const char *m_words;   ///< words of the vocabulary
};
/** @brief The kinds by type (every one that fits). */
const Kind Types[] = {
    { "Flute", "flute breath" }, { "Bowl", "bowl" },
    { "Chime", "chime bell" },   { "Bow", "string" },
    { "Tube", "tube" },          { "Krell", "synth" },
    { "Drops", "drop water" },   { "Beacon", "radio space" },
    { "Morse", "radio" },        { "Dial", "radio" },
    { "Noise", "noise breath" }, { "Whistler", "whistler radio" },
    { "Murmur", "voice" },       { "Ice", "creak" },
};
/** @brief And by folder. */
const Kind Folders[] = {
    { "Archive/", "recording" },     { "/Radio/", "voice radio" },    { "/LoC/", "voice" },
    { "/NASA/", "space" },           { "/Apollo-Mercury/", "voice" }, { "/Discovery/", "voice" },
    { "/Shuttle/", "voice" },        { "/Beeps/", "radio" },
};
/** @brief And by a word of the name that is not in the vocabulary (Noctuary's names). */
const Kind Named[] = {
    { "shakuhachi", "flute bamboo" }, { "koto", "string harp" }, { "gamelan", "gong metal" },
    { "ting", "bell metal" },         { "howl", "wolf" },        { "cave", "water" },
    { "cistern", "water" },           { "lap", "guitar string" },{ "strain", "wreck ship creak" },
    { "devil", "wind" },              { "marsquake", "planet" }, { "ganymede", "planet" },
    { "enceladus", "planet" },        { "kepler", "star" },
};
/** @brief The words of Noctuary's names that say how, not what: a search for "dark" means the preset. */
const char *const Manners =
    " a an at the to in on up off no we us and from first our slow long soft far rising low dark drift wide high close "
    "echo fading bright cosmic dense sparse quick deep line lines phrase pulse steady distant night quiet please rain ";

/**
 * @brief The words of a folded text.
 * @param[in] text  words between single spaces
 * @return the words
 */
std::vector<std::string> wordsOf( std::string_view text )
{
    std::vector<std::string> w;
    for ( size_t p = 0; p < text.size(); )
    {
        const size_t e = std::min( text.find( ' ', p ), text.size() );
        if ( e > p ) w.emplace_back( text.substr( p, e - p ) );
        p = e + 1;
    }
    return w;
}

/**
 * @brief Whether two sorted-or-not lists of classes share one.
 * @param[in] a  one list
 * @param[in] b  the other
 * @return true when they do
 */
bool share( const std::vector<int> &a, const std::vector<int> &b )
{
    return std::any_of( a.begin(), a.end(), [&b]( int c ) { return std::find( b.begin(), b.end(), c ) != b.end(); } );
}

}   // namespace

std::string PresetSearch::fold( std::string_view text )
{
    std::string s;
    s.reserve( text.size() );
    auto gap = [&s]
    {
        if ( !s.empty() && s.back() != ' ' ) s += ' ';
    };
    for ( size_t i = 0; i < text.size(); ++i )
    {
        const auto c = static_cast<unsigned char>( text[i] );
        if ( ( c >= 'a' && c <= 'z' ) || ( c >= '0' && c <= '9' ) )
            s += static_cast<char>( c );
        else if ( c >= 'A' && c <= 'Z' )
            s += static_cast<char>( c - 'A' + 'a' );
        else if ( c == '\'' )
            continue;   // "Ship's" is "ships"
        else if ( c == 0xC3 && i + 1 < text.size() )
        {   // the Latin letters with a mark, U+00C0 .. U+00FF; 0x20 lies between the capital and the small one
            const auto d = static_cast<unsigned char>( text[++i] );
            const int  l = d >= 0x80 && d <= 0x9E ? d + 0x20 : d;
            if ( d == 0x9F )
                s += "ss";
            else if ( l == 0xA4 || l == 0xA6 )
                s += "ae";
            else if ( l == 0xB6 || l == 0xB8 )
                s += "oe";
            else if ( l == 0xBC )
                s += "ue";
            else if ( l >= 0xA0 && l <= 0xA5 )
                s += 'a';
            else if ( l == 0xA7 )
                s += 'c';
            else if ( l >= 0xA8 && l <= 0xAB )
                s += 'e';
            else if ( l >= 0xAC && l <= 0xAF )
                s += 'i';
            else if ( l == 0xB1 )
                s += 'n';
            else if ( l >= 0xB2 && l <= 0xB5 )
                s += 'o';
            else if ( l >= 0xB9 && l <= 0xBB )
                s += 'u';
            else
                gap();
        }
        else if ( c < 0x80 )
            gap();
        // another alphabet's bytes are passed over: no name of the bank has any
    }
    while ( !s.empty() && s.back() == ' ' ) s.pop_back();
    return s;
}

std::uint64_t PresetSearch::partsOf( const float *values )
{
    std::uint64_t p = 0;
    for ( size_t i = 0; i < std::size( Parts ); ++i )
    {
        const Part &q = Parts[i];
        if ( values[static_cast<int>( q.m_level )] <= 0.0f ) continue;
        if ( q.m_choice != q.m_level &&
             static_cast<int>( values[static_cast<int>( q.m_choice )] + 0.5f ) != q.m_kind )
            continue;
        p |= std::uint64_t{ 1 } << i;
    }
    return p;
}

std::vector<int> PresetSearch::classesOf( const std::string &word, bool open ) const
{
    std::vector<int> whole, begun;
    for ( size_t c = 0; c < m_classes.size(); ++c )
        for ( const std::string &w : m_classes[c] )
        {
            if ( w == word )
            {
                whole.push_back( static_cast<int>( c ) );
                break;
            }
            if ( open && word.size() >= OpenLetters && w.compare( 0, word.size(), word ) == 0 &&
                 ( begun.empty() || begun.back() != static_cast<int>( c ) ) )
                begun.push_back( static_cast<int>( c ) );
        }
    return whole.empty() ? begun : whole;
}

std::vector<int> PresetSearch::classesOfText( const std::string &text ) const
{
    std::vector<int> in;
    for ( const std::string &w : wordsOf( text ) )
        for ( int c : classesOf( w, false ) ) in.push_back( c );
    return in;
}

PresetSearch::PresetSearch( const std::function<bool()> &stop )
{
    for ( const char *line : Vocabulary ) m_classes.push_back( wordsOf( line ) );
    // A thing's words: those of the vocabulary mean their classes, any other becomes a class of its own.
    auto mean = [this]( const char *text )
    {
        std::vector<int> in;
        for ( const std::string &w : wordsOf( text ) )
        {
            std::vector<int> c = classesOf( w, false );
            if ( c.empty() )
            {
                m_classes.push_back( { w } );
                c.push_back( static_cast<int>( m_classes.size() ) - 1 );
            }
            in.insert( in.end(), c.begin(), c.end() );
        }
        return in;
    };
    for ( const Part &p : Parts ) m_partIn.push_back( mean( p.m_words ) );
    m_nearIn.resize( static_cast<size_t>( numNearPresets() ) );
    std::vector<float> values( static_cast<size_t>( NumParams ) );
    for ( int n = 1; n < numNearPresets(); ++n )   // the first is Near Off
    {
        std::vector<int> &in = m_nearIn[static_cast<size_t>( n )];
        auto              add = [&in, &mean]( const char *words )
        {
            const std::vector<int> c = mean( words );
            in.insert( in.end(), c.begin(), c.end() );
        };
        for ( const std::string &w : wordsOf( fold( nearPresetName( n ) ) ) )
        {
            const bool rain = w == "rain";   // "Tuned Rain" is one: the only manner that is a thing as well
            if ( w.size() >= 3 && ( rain || std::string_view( Manners ).find( " " + w + " " ) == std::string::npos ) )
                add( w.c_str() );
            for ( const Kind &k : Named )
                if ( w == k.m_of ) add( k.m_words );
        }
        const char *clip = nearPresetClip( n );
        if ( clip != nullptr )
        {
            for ( const Kind &k : Folders )
                if ( std::string_view( clip ).find( k.m_of ) != std::string_view::npos ) add( k.m_words );
        }
        else if ( nearPresetValues( n, values.data() ) )
        {
            const std::string type = paramDesc( ParamIdE::FORE_TYPE )
                                         .m_choices[static_cast<int>( values[static_cast<size_t>( ParamIdE::FORE_TYPE )] )];
            for ( const Kind &k : Types )
                if ( type == k.m_of ) add( k.m_words );
        }
    }
    for ( const char *g : PresetGroupNames )
    {
        m_groups.push_back( fold( g ) );
        m_groupIn.push_back( classesOfText( m_groups.back() ) );
    }
    m_nameIn.resize( m_classes.size() );
    // Every preset: what it names of the parts' parameters (the rest stays at the defaults), and what it brings near.
    struct Key
    {
        std::string m_key;   ///< the parameter's name in a preset
        int         m_id;    ///< the parameter
    };
    std::vector<Key> keys;
    for ( const Part &p : Parts )
        for ( ParamIdE id : { p.m_level, p.m_choice } )
            if ( std::none_of( keys.begin(), keys.end(),
                               [id]( const Key &k ) { return k.m_id == static_cast<int>( id ); } ) )
                keys.push_back( { paramDesc( id ).m_key, static_cast<int>( id ) } );
    for ( int id = 0; id < NumParams; ++id )
        values[static_cast<size_t>( id )] = paramDesc( static_cast<ParamIdE>( id ) ).m_def;
    const std::vector<float> defaults = values;
    m_rows.reserve( static_cast<size_t>( numPresets() ) );
    for ( int i = 0; i < numPresets(); ++i )
    {
        if ( stop && i % 256 == 0 && stop() ) return;
        const Preset &p = preset( i );
        Row           r;
        r.m_name = fold( p.m_name );
        r.m_group = static_cast<std::int16_t>( p.m_group );
        for ( const Key &k : keys ) values[static_cast<size_t>( k.m_id )] = defaults[static_cast<size_t>( k.m_id )];
        const std::string_view all( p.m_params );
        for ( size_t at = 0; at < all.size(); )
        {
            const size_t           e = std::min( all.find( ' ', at ), all.size() );
            const std::string_view item = all.substr( at, e - at );
            const size_t           eq = item.find( '=' );
            if ( eq != std::string_view::npos )
                for ( const Key &k : keys )
                    if ( item.substr( 0, eq ) == k.m_key )
                    {
                        values[static_cast<size_t>( k.m_id )] =
                            std::strtof( std::string( item.substr( eq + 1 ) ).c_str(), nullptr );
                        break;
                    }
            at = e + 1;
        }
        r.m_parts = partsOf( values.data() );
        float     every = 1.0f;
        const int near = nearAutoPick( i, every );
        r.m_near = static_cast<std::int16_t>( near > 0 ? near : -1 );
        for ( int c : classesOfText( r.m_name ) ) m_nameIn[static_cast<size_t>( c )].push_back( i );
        m_rows.push_back( std::move( r ) );
    }
}

PresetSearch::Query PresetSearch::ask( std::string_view text ) const
{
    Query q;
    q.m_text = fold( text );
    for ( const std::string &w : wordsOf( q.m_text ) )
    {
        Word word;
        word.m_text = w;
        word.m_near.assign( m_nearIn.size(), 0 );
        word.m_said.assign( m_rows.size(), 0 );
        const std::vector<int> in = classesOf( w, true );
        if ( !in.empty() )
        {
            for ( size_t p = 0; p < m_partIn.size(); ++p )
                if ( share( m_partIn[p], in ) ) word.m_parts |= std::uint64_t{ 1 } << p;
            for ( size_t n = 0; n < m_nearIn.size(); ++n ) word.m_near[n] = share( m_nearIn[n], in ) ? 1 : 0;
            for ( int c : in )
                for ( int i : m_nameIn[static_cast<size_t>( c )] ) word.m_said[static_cast<size_t>( i )] = 1;
            std::vector<std::uint8_t> group( m_groupIn.size(), 0 );
            for ( size_t g = 0; g < m_groupIn.size(); ++g ) group[g] = share( m_groupIn[g], in ) ? 1 : 0;
            for ( size_t i = 0; i < m_rows.size(); ++i )
                word.m_said[i] |= group[static_cast<size_t>( m_rows[i].m_group )];
        }
        q.m_words.push_back( std::move( word ) );
    }
    return q;
}

namespace
{

/**
 * @brief Adds what a word found to the note, once.
 * @param[in,out] why   the note, may be null
 * @param[in]     what  what it found
 */
void because( std::string *why, const std::string &what )
{
    if ( why == nullptr || why->find( what ) != std::string::npos ) return;
    if ( !why->empty() ) *why += ", ";
    *why += what;
}

/**
 * @brief The part a word means, of those that sound: the first in the table.
 * @param[in] parts  the bits that are both
 * @return its note
 */
const char *partNote( std::uint64_t parts )
{
    for ( size_t i = 0; i < std::size( Parts ); ++i )
        if ( ( parts >> i & 1 ) != 0 ) return Parts[i].m_note;
    return "";
}

}   // namespace

FoundE PresetSearch::find( const Query &q, int preset, std::string *why ) const
{
    if ( why != nullptr ) why->clear();
    if ( preset < 0 || preset >= size() ) return FoundE::NOT;
    const Row &r = m_rows[static_cast<size_t>( preset )];
    if ( r.m_name.find( q.m_text ) != std::string::npos ) return FoundE::NAME;
    const std::string &group = m_groups[static_cast<size_t>( r.m_group )];
    if ( group.find( q.m_text ) != std::string::npos ) return FoundE::GROUP;
    FoundE found = FoundE::NAME;
    for ( const Word &w : q.m_words )
    {
        if ( r.m_name.find( w.m_text ) != std::string::npos ) continue;
        if ( group.find( w.m_text ) != std::string::npos || w.m_said[static_cast<size_t>( preset )] != 0 )
        {
            found = std::min( found, FoundE::GROUP );
            continue;
        }
        const std::uint64_t both = w.m_parts & r.m_parts;
        if ( both != 0 )
        {
            because( why, partNote( both ) );
            found = std::min( found, FoundE::SOUND );
        }
        else if ( r.m_near >= 0 && w.m_near[static_cast<size_t>( r.m_near )] != 0 )
        {
            because( why, std::string( "near: " ) + nearPresetName( r.m_near ) );
            found = FoundE::EVENT;
        }
        else
            return FoundE::NOT;
    }
    return found;
}

FoundE PresetSearch::findOther( const Query &q, const std::string &name, std::uint64_t parts, std::string *why ) const
{
    if ( why != nullptr ) why->clear();
    if ( name.find( q.m_text ) != std::string::npos ) return FoundE::NAME;
    FoundE found = FoundE::NAME;
    for ( const Word &w : q.m_words )
    {
        if ( name.find( w.m_text ) != std::string::npos ) continue;
        if ( ( w.m_parts & parts ) == 0 ) return FoundE::NOT;
        because( why, partNote( w.m_parts & parts ) );
        found = FoundE::SOUND;
    }
    return found;
}

}   // namespace additiv
