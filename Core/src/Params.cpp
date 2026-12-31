/**
 * @file Params.cpp
 * @brief The parameter table and the choice names that have no home elsewhere.
 *
 * The defaults follow Noctuary where a parameter came from there (envelope, tuning, conductor,
 * far reverb, master), with two deliberate differences: the conductor starts in Chords (the user's
 * Autoplay, 12.10.2026) rather than Free, and the motion starts at Breathe so the cloud moves from
 * the first note.
 * @author Rene Weller
 */
#include "additiv/Params.h"

#include "additiv/Cloud.h"
#include "additiv/ClusterBrain.h"
#include "additiv/Landscape.h"
#include "additiv/Scene.h"
#include "additiv/Shapes.h"
#include "ambient/Clock.h"     // the near layer's choices (Core/near, Noctuary's): SyncDivNames,
#include "ambient/Filter.h"    // FilterModelNames,
#include "ambient/Sources.h"   // SourceTypeNames, SlotRatioNames, FollowNames, NoiseKindNames, TableNames

#include <algorithm>
#include <cmath>
#include <cstring>
#include <string>
#include <unordered_map>
#include <vector>

namespace additiv
{

const char *const ScaleNames[NumScaleChoices] = {
    "12-TET",         "JI Major (Ptolemy)", "JI Minor",          "JI 7-limit",   "Pythagorean",
    "JI Pentatonic",  "Harmonic 8-16",      "Subharmonic 16-8",  "Slendro (JI)", "Bohlen-Pierce (JI)",
    "Otonality 1-11", "User (Scala)",       "Timbre (Sethares)",
};

const char *const RootNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
const char *const KeyMapNames[2] = { "Snap to 12 keys", "Consecutive degrees" };
const char *const BrainModeNames[NumBrainModes] = { "Free", "Chords" };
const char *const MotionNames[NumMotions] = { "None", "Random", "Wave", "Pendulum", "Breathe", "Glissando", "Aurora" };
const char *const FilterModelNames[NumFilterModels] = { "Off",   "LP 6",  "LP 12", "LP 24",  "HP 12",
                                                        "BP 12", "Notch", "Peak",  "Formant" };
const char *const LifeModeNames[NumLifeModes] = { "Off",    "Lenia", "Turing",   "Kaleidoscope", "Tunnel",
                                                  "Spiral", "Flow",  "Feedback", "Rain",         "Starfield",
                                                  "Moire",  "Fluid", "Islands" };
const char *const PieceShapeNames[9] = { "Auto",  "Arch",   "Level",   "Growth", "Weathering",
                                         "Waves", "Valley", "Plateau", "Period" };
const char *const PieceHarmonyNames[6] = { "Free", "Deep", "Mystic", "Dark", "Light", "Auto" };
const char *const SyncModeNames[NumSyncModes] = { "Global", "Chimera", "Swarm" };
const char *const MpeTargetNames[NumMpeTargets] = { "Off",    "Level",   "Filter", "Brightness", "Width",
                                                    "Nearer", "Shimmer", "Motion", "Breath" };
const char *const TalbotModeNames[NumTalbotModes] = { "Revival", "Bloch" };
const char *const PhantomLineNames[NumPhantomLines] = { "Melody", "Echo", "Chord" };
const char *const ChimeKindNames[NumChimeKinds] = { "Tubes", "Glass", "Bamboo", "Bells" };
const char *const FieldModeNames[NumFieldModes] = { "Off", "Scale", "Swarm", "Scatter", "Flock", "Orbit", "Physarum" };
const char *const RainSurfaceNames[NumRainSurfaces] = { "Water", "Leaves", "Stone", "Tin Roof" };
const char *const FoliageNames[NumFoliages] = { "Broadleaf", "Pine", "Grass", "Dry Leaves" };
const char *const ShoreNames[NumShores] = { "Sand", "Pebbles", "Rocks" };
const char *const HaloTurnNames[NumHaloTurns] = { "Counter-clockwise", "Clockwise" };
const char *const StreamsNames[NumStreams] = { "Odd & Even", "By Three", "Registers", "Members" };
const char *const RissetWayNames[NumRissetWays] = { "Slowing", "Quickening" };
const char *const ChorusKindNames[NumChorusKinds] = { "Meadow", "Treetops", "Pond", "Summer Night" };
const char *const StarKindNames[NumStarKinds] = { "Sun", "Red Giant", "White Dwarf" };
const char *const WreckShapeNames[NumWreckShapes] = { "Hull", "Tank", "Truss", "Plate" };
const char *const NearKindNames[NumNearKinds] = { "Note", "Phrase", "Sequence" };   // 29.11.2026, Noctuary's
const char *const NearPitchNames[NumNearPitches] = { "Consonant", "Highest", "Lowest", "Root", "Cluster" };
const char *const NearStrikeTypeNames[NumNearStrikes] = { "String", "Wood", "Metal" };
const char *const FarModeNames[NumFarModes] = { "Classic", "Scattering", "Colourless", "Rotating" };
const char *const LfoShapeNames[NumLfoShapes] = { "Sine",   "Triangle", "Ramp Up", "Ramp Down",
                                                  "Square", "Random",   "Steps" };
const char *const EnvShapeNames[FACTORY_SHAPE_COUNT] = { "Swell",  "Pulse",   "Bloom",   "Flicker",
                                                         "Wobble", "Rise In", "Fall In", "Saw Up" };

namespace
{

using KT = ParamKindE;   ///< short for the rows below

/**
 * @brief A continuous parameter's row.
 * @param[in] id    the parameter
 * @param[in] key   the stable identifier
 * @param[in] name  the display name
 * @param[in] sec   the section
 * @param[in] mn    lowest value
 * @param[in] mx    highest value
 * @param[in] def   default
 * @param[in] skew  1 linear, < 1 more resolution low
 * @param[in] unit  unit shown after the value
 * @return the row
 */
constexpr ParamDesc F( ParamIdE id, const char *key, const char *name, const char *sec, float mn, float mx, float def,
                       float skew, const char *unit )
{
    return { id, key, name, sec, KT::FLOAT, mn, mx, def, skew, unit, nullptr, 0 };
}

/**
 * @brief An integer parameter's row.
 * @param[in] id    the parameter
 * @param[in] key   the stable identifier
 * @param[in] name  the display name
 * @param[in] sec   the section
 * @param[in] mn    lowest value
 * @param[in] mx    highest value
 * @param[in] def   default
 * @param[in] unit  unit shown after the value
 * @return the row
 */
constexpr ParamDesc I( ParamIdE id, const char *key, const char *name, const char *sec, float mn, float mx, float def,
                       const char *unit = "" )
{
    return { id, key, name, sec, KT::INT, mn, mx, def, 1.0f, unit, nullptr, 0 };
}

/**
 * @brief A switch's row.
 * @param[in] id    the parameter
 * @param[in] key   the stable identifier
 * @param[in] name  the display name
 * @param[in] sec   the section
 * @param[in] def   on or off
 * @return the row
 */
constexpr ParamDesc B( ParamIdE id, const char *key, const char *name, const char *sec, bool def )
{
    return { id, key, name, sec, KT::BOOL, 0.0f, 1.0f, def ? 1.0f : 0.0f, 1.0f, "", nullptr, 0 };
}

/**
 * @brief A choice's row.
 * @param[in] id       the parameter
 * @param[in] key      the stable identifier
 * @param[in] name     the display name
 * @param[in] sec      the section
 * @param[in] choices  the names
 * @param[in] n        how many
 * @param[in] def      the default index
 * @return the row
 */
constexpr ParamDesc C( ParamIdE id, const char *key, const char *name, const char *sec, const char *const *choices,
                       int n, int def )
{
    return { id,   key, name,    sec, KT::CHOICE, 0.0f, static_cast<float>( n - 1 ), static_cast<float>( def ),
             1.0f, "",  choices, n };
}

/** @brief The rows, in ParamId order (checked by the self test). */
const std::array<ParamDesc, NumParams> Table = { {
    F( ParamIdE::MASTER_GAIN, "master_gain", "Master", "Master", -40.f, 12.f, 0.f, 1.f, "dB" ),

    I( ParamIdE::PARTIALS, "partials", "Partials", "Cloud", 200.f, 20000.f, 20000.f ),
    F( ParamIdE::TILT, "tilt", "Spectral Tilt", "Cloud", 0.3f, 3.f, 1.2f, 1.f, "" ),
    F( ParamIdE::BRIGHTNESS, "brightness", "Brightness", "Cloud", 0.f, 1.f, 1.f, 1.f, "" ),
    F( ParamIdE::ODD_EVEN, "odd_even", "Odd / Even", "Cloud", -1.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::INHARMONIC, "inharmonic", "Inharmonic", "Cloud", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::CLOUD_WIDTH, "cloud_width", "Width", "Cloud", 0.f, 100.f, 25.f, 0.5f, "ct" ),
    F( ParamIdE::WIDTH_SLOPE, "width_slope", "Width Slope", "Cloud", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::DRIFT, "drift", "Drift", "Cloud", 0.f, 30.f, 3.f, 0.5f, "ct" ),
    F( ParamIdE::DRIFT_RATE, "drift_rate", "Drift Rate", "Cloud", 0.01f, 2.f, 0.1f, 0.3f, "Hz" ),
    F( ParamIdE::SHIMMER, "shimmer", "Shimmer", "Cloud", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( ParamIdE::SHIMMER_RATE, "shimmer_rate", "Shimmer Rate", "Cloud", 0.01f, 2.f, 0.15f, 0.3f, "Hz" ),
    F( ParamIdE::STEREO, "stereo", "Stereo", "Cloud", 0.f, 1.f, 1.f, 1.f, "" ),

    F( ParamIdE::AIR, "air", "Air", "Air", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::AIR_CENTER, "air_center", "Centre", "Air", 1.f, 12.f, 3.f, 0.5f, "x" ),
    F( ParamIdE::AIR_WIDTH, "air_width", "Width", "Air", 50.f, 2400.f, 600.f, 0.5f, "ct" ),
    F( ParamIdE::AIR_JITTER, "air_jitter", "Flicker", "Air", 0.5f, 40.f, 8.f, 0.5f, "Hz" ),

    C( ParamIdE::FILTER_MODEL, "filter_model", "Model", "Filter", FilterModelNames, NumFilterModels, 0 ),
    F( ParamIdE::CUTOFF, "cutoff", "Cutoff", "Filter", 40.f, 18000.f, 2500.f, 0.25f, "Hz" ),
    F( ParamIdE::RESONANCE, "resonance", "Resonance", "Filter", 0.f, 1.f, 0.15f, 1.f, "" ),
    F( ParamIdE::FILTER_ENV, "filter_env", "Env Amount", "Filter", -4.f, 4.f, 0.f, 1.f, "oct" ),
    F( ParamIdE::KEY_TRACK, "keytrack", "Key Track", "Filter", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::FILTER_DRIFT, "filter_drift", "Drift", "Filter", 0.f, 1.f, 0.3f, 1.f, "" ),

    C( ParamIdE::MOTION, "motion", "Motion", "Motion", MotionNames, NumMotions, 4 ),
    F( ParamIdE::MOTION_RATE, "motion_rate", "Rate", "Motion", 0.1f, 4.f, 1.f, 0.5f, "" ),
    F( ParamIdE::MOTION_DEPTH, "motion_depth", "Depth", "Motion", 0.f, 1.f, 1.f, 1.f, "" ),
    C( ParamIdE::LANDSCAPE, "landscape", "Landscape", "Motion", LandscapeChoiceNames, NumLandscapeChoices, 0 ),

    F( ParamIdE::ATTACK, "attack", "Attack", "Envelope", 0.01f, 60.f, 6.f, 0.3f, "s" ),
    F( ParamIdE::DECAY, "decay", "Decay", "Envelope", 0.01f, 60.f, 4.f, 0.3f, "s" ),
    F( ParamIdE::SUSTAIN, "sustain", "Sustain", "Envelope", 0.f, 1.f, 1.f, 1.f, "" ),
    F( ParamIdE::RELEASE, "release", "Release", "Envelope", 0.05f, 120.f, 12.f, 0.3f, "s" ),

    C( ParamIdE::SCALE, "scale", "Scale", "Tuning", ScaleNames, NumScaleChoices, 3 ),
    C( ParamIdE::ROOT_NOTE, "root", "Root", "Tuning", RootNames, 12, 2 ),
    C( ParamIdE::KEY_MAP, "keymap", "Keys", "Tuning", KeyMapNames, 2, 0 ),
    F( ParamIdE::REF_PITCH, "ref_pitch", "A4", "Tuning", 415.f, 466.f, static_cast<float>( ConcertA ), 1.f, "Hz" ),
    F( ParamIdE::PURITY, "purity", "Purity", "Tuning", 0.f, 1.f, 1.f, 1.f, "" ),
    F( ParamIdE::TIDE, "tide", "Tide", "Tuning", 0.f, 30.f, 0.f, 0.6f, "ct" ),
    F( ParamIdE::TIDE_PERIOD, "tide_period", "Tide Period", "Tuning", 1.f, 60.f, 12.f, 0.5f, "min" ),

    B( ParamIdE::BRAIN_ON, "brain_on", "Active", "Conductor", true ),
    C( ParamIdE::AUTO_MODE, "auto_mode", "Autoplay", "Conductor", BrainModeNames, NumBrainModes, 1 ),
    F( ParamIdE::BRAIN_RATE, "brain_rate", "Event Rate", "Conductor", 2.f, 300.f, 2.f, 0.4f, "s" ),
    F( ParamIdE::AUTO_RATE, "auto_rate", "Every", "Conductor", 2.f, 900.f, 2.f, 0.4f, "s" ),
    I( ParamIdE::BRAIN_DENSITY, "brain_density", "Density", "Conductor", 1.f, 10.f, 5.f ),
    F( ParamIdE::BRAIN_HOLD_MIN, "brain_hold_min", "Hold Min", "Conductor", 5.f, 600.f, 6.f, 0.4f, "s" ),
    F( ParamIdE::BRAIN_HOLD_MAX, "brain_hold_max", "Hold Max", "Conductor", 5.f, 600.f, 10.f, 0.4f, "s" ),
    I( ParamIdE::BRAIN_LOW, "brain_low", "Lowest", "Conductor", 24.f, 96.f, 36.f ),
    I( ParamIdE::BRAIN_HIGH, "brain_high", "Highest", "Conductor", 24.f, 108.f, 79.f ),
    F( ParamIdE::BRAIN_CONSONANCE, "brain_consonance", "Consonance", "Conductor", 0.f, 1.f, 0.7f, 1.f, "" ),
    F( ParamIdE::BRAIN_WANDER, "brain_wander", "Wander", "Conductor", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::AUTO_LEAD, "auto_lead", "Voice Lead", "Conductor", 1.f, 24.f, 7.f, 0.6f, "st" ),
    F( ParamIdE::AUTO_TENSION, "auto_tension", "Tension", "Conductor", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::AUTO_ROOT_MOVE, "auto_root_move", "Root Move", "Conductor", 0.f, 1.f, 0.2f, 1.f, "" ),
    F( ParamIdE::BRAIN_TIMBRE, "brain_timbre", "Timbre", "Conductor", 0.f, 1.f, 0.f, 1.f, "" ),
    B( ParamIdE::AUTO_STEP, "auto_step", "Step", "Conductor", false ),
    B( ParamIdE::BRAIN2_ON, "brain2_on", "Brain 2", "Conductor", false ),
    I( ParamIdE::BRAIN2_INTERVAL, "brain2_interval", "Interval", "Conductor", -24.f, 24.f, -12.f, "st" ),
    I( ParamIdE::BRAIN2_DENSITY, "brain2_density", "Density 2", "Conductor", 1.f, 6.f, 2.f ),
    F( ParamIdE::BRAIN2_RATE, "brain2_rate", "Rate 2", "Conductor", 2.f, 300.f, 15.f, 0.4f, "s" ),
    F( ParamIdE::BRAIN2_DEPTH, "brain2_depth", "Depth 2", "Conductor", 0.f, 1.f, 0.9f, 1.f, "" ),

    F( ParamIdE::DEPTH, "depth", "Depth", "Space", 0.f, 1.f, 0.6f, 1.f, "" ),
    F( ParamIdE::KEYS_DEPTH, "keys_depth", "Keys Depth", "Space", 0.f, 1.f, 0.2f, 1.f, "" ),
    F( ParamIdE::FAR_LEVEL, "far_level", "Far Level", "Space", 0.f, 1.f, 0.8f, 1.f, "" ),
    F( ParamIdE::FAR_SIZE, "far_size", "Far Size", "Space", 0.5f, 3.f, 2.f, 1.f, "" ),
    F( ParamIdE::FAR_DECAY, "far_decay", "Far Decay", "Space", 1.f, 90.f, 25.f, 0.3f, "s" ),
    F( ParamIdE::FAR_DAMP, "far_damp", "Far Damping", "Space", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::PRESENCE, "presence", "Presence", "Space", 0.f, 6.f, 0.f, 1.f, "dB" ),
    F( ParamIdE::PAD_LOW_CUT, "pad_low_cut", "Pad Low Cut", "Space", 0.f, 300.f, 0.f, 0.6f, "Hz" ),
    F( ParamIdE::BREATH, "breath", "Breath", "Space", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::BREATH_RATE, "breath_rate", "Breath Rate", "Space", 0.005f, 0.2f, 0.03f, 0.5f, "Hz" ),
    F( ParamIdE::DOPPLER, "doppler", "Doppler", "Space", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::BASS_MONO, "bass_mono", "Bass Mono", "Master", 40.f, 300.f, 150.f, 0.5f, "Hz" ),
    F( ParamIdE::STEREO_WIDTH, "stereo_width", "Width", "Master", 0.f, 2.f, 1.2f, 1.f, "" ),

    C( ParamIdE::LFO1_SHAPE, "lfo1_shape", "LFO 1", "Modulation", LfoShapeNames, NumLfoShapes, 0 ),
    F( ParamIdE::LFO1_RATE, "lfo1_rate", "LFO 1 Rate", "Modulation", 0.001f, 20.f, 0.05f, 0.2f, "Hz" ),
    C( ParamIdE::LFO2_SHAPE, "lfo2_shape", "LFO 2", "Modulation", LfoShapeNames, NumLfoShapes, 1 ),
    F( ParamIdE::LFO2_RATE, "lfo2_rate", "LFO 2 Rate", "Modulation", 0.001f, 20.f, 0.0809f, 0.2f, "Hz" ),
    C( ParamIdE::LFO3_SHAPE, "lfo3_shape", "LFO 3", "Modulation", LfoShapeNames, NumLfoShapes, 5 ),
    F( ParamIdE::LFO3_RATE, "lfo3_rate", "LFO 3 Rate", "Modulation", 0.001f, 20.f, 0.1309f, 0.2f, "Hz" ),
    C( ParamIdE::LFO4_SHAPE, "lfo4_shape", "LFO 4", "Modulation", LfoShapeNames, NumLfoShapes, 6 ),
    F( ParamIdE::LFO4_RATE, "lfo4_rate", "LFO 4 Rate", "Modulation", 0.001f, 20.f, 0.2118f, 0.2f, "Hz" ),
    C( ParamIdE::ENV1_SHAPE, "env1_shape", "Env 1", "Modulation", EnvShapeNames, FACTORY_SHAPE_COUNT, 2 ),
    F( ParamIdE::ENV1_RATE, "env1_rate", "Env 1 Rate", "Modulation", 0.02f, 8.f, 0.25f, 0.4f, "x" ),
    C( ParamIdE::ENV2_SHAPE, "env2_shape", "Env 2", "Modulation", EnvShapeNames, FACTORY_SHAPE_COUNT, 0 ),
    F( ParamIdE::ENV2_RATE, "env2_rate", "Env 2 Rate", "Modulation", 0.02f, 8.f, 0.1f, 0.4f, "x" ),
    F( ParamIdE::MACRO1, "macro1", "Macro 1", "Modulation", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::MACRO2, "macro2", "Macro 2", "Modulation", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::MACRO3, "macro3", "Macro 3", "Modulation", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::MACRO4, "macro4", "Macro 4", "Modulation", 0.f, 1.f, 0.f, 1.f, "" ),

    F( ParamIdE::DELAY_MIX, "delay_mix", "Echo", "Echo", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::DELAY_TIME_L, "delay_time_l", "Time L", "Echo", 0.02f, 4.f, 0.75f, 0.5f, "s" ),
    F( ParamIdE::DELAY_TIME_R, "delay_time_r", "Time R", "Echo", 0.02f, 4.f, 1.13f, 0.5f, "s" ),
    F( ParamIdE::DELAY_FEEDBACK, "delay_feedback", "Feedback", "Echo", 0.f, 0.95f, 0.45f, 1.f, "" ),
    F( ParamIdE::DELAY_CROSS, "delay_cross", "Cross", "Echo", 0.f, 1.f, 0.35f, 1.f, "" ),
    F( ParamIdE::DELAY_DAMP, "delay_damp", "Damping", "Echo", 0.f, 1.f, 0.45f, 1.f, "" ),
    F( ParamIdE::DELAY_ABSORB, "delay_absorb", "Absorb", "Echo", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::DELAY_DUCK, "delay_duck", "Duck", "Echo", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::DELAY_TO_FAR, "delay_to_far", "To Far", "Echo", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( ParamIdE::DELAY2_MIX, "delay2_mix", "Echo 2", "Echo", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::DELAY2_TIME_L, "delay2_time_l", "Time L 2", "Echo", 0.05f, 4.f, 2.4f, 0.5f, "s" ),
    F( ParamIdE::DELAY2_TIME_R, "delay2_time_r", "Time R 2", "Echo", 0.05f, 4.f, 3.1f, 0.5f, "s" ),
    F( ParamIdE::DELAY2_FEEDBACK, "delay2_feedback", "Feedback 2", "Echo", 0.f, 0.95f, 0.55f, 1.f, "" ),
    F( ParamIdE::DELAY2_DAMP, "delay2_damp", "Damping 2", "Echo", 0.f, 1.f, 0.6f, 1.f, "" ),
    F( ParamIdE::DELAY2_TO_FAR, "delay2_to_far", "To Far 2", "Echo", 0.f, 1.f, 0.6f, 1.f, "" ),

    F( ParamIdE::EARLY_LEVEL, "early_level", "Early", "Room", 0.f, 1.f, 0.2f, 1.f, "" ),
    F( ParamIdE::EARLY_SIZE, "early_size", "Room Size", "Room", 2.f, 40.f, 14.f, 0.5f, "m" ),
    F( ParamIdE::EARLY_ABSORB, "early_absorb", "Absorb", "Room", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( ParamIdE::NEAR_MIX, "near_mix", "Near Reverb", "Room", 0.f, 1.f, 0.1f, 1.f, "" ),
    F( ParamIdE::NEAR_DECAY, "near_decay", "Near Decay", "Room", 0.2f, 8.f, 1.8f, 0.5f, "s" ),
    F( ParamIdE::NEAR_DAMP, "near_damp", "Near Damping", "Room", 0.f, 1.f, 0.5f, 1.f, "" ),

    F( ParamIdE::FAR_DIFFUSE, "far_diffuse", "Diffusion", "Space", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::FAR_PRE_DELAY, "far_predelay", "Pre-Delay", "Space", 0.f, 500.f, 20.f, 0.5f, "ms" ),
    F( ParamIdE::FAR_UNMASK, "far_unmask", "Unmask", "Space", 0.f, 1.f, 0.3f, 1.f, "" ),
    C( ParamIdE::FAR_MODE, "far_mode", "Far Mode", "Space", FarModeNames, NumFarModes, 2 ),
    B( ParamIdE::FAR_FREEZE, "far_freeze", "Far Freeze", "Space", false ),

    F( ParamIdE::MODAL_LEVEL, "modal_level", "Modal Hall", "Modal", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::MODAL_DECAY, "modal_decay", "Decay", "Modal", 0.5f, 60.f, 8.f, 0.4f, "s" ),
    F( ParamIdE::MODAL_DAMP, "modal_damp", "Damping", "Modal", 0.f, 1.f, 0.35f, 1.f, "" ),
    F( ParamIdE::MODAL_TUNE, "modal_tune", "Tuned", "Modal", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::MODAL_SPREAD, "modal_spread", "Spread", "Modal", 0.f, 50.f, 6.f, 0.5f, "ct" ),
    F( ParamIdE::MODAL_DRIFT, "modal_drift", "Drift", "Modal", 0.f, 30.f, 4.f, 0.5f, "ct" ),
    F( ParamIdE::MODAL_WIDTH, "modal_width", "Width", "Modal", 0.f, 1.f, 1.f, 1.f, "" ),
    F( ParamIdE::MODAL_LOW, "modal_low", "Lowest", "Modal", 30.f, 400.f, 80.f, 0.5f, "Hz" ),
    B( ParamIdE::MODAL_FREEZE, "modal_freeze", "Freeze", "Modal", false ),
    F( ParamIdE::MODAL_BREATH, "modal_breath", "Breath", "Modal", 0.f, 1.f, 0.f, 1.f, "" ),

    C( ParamIdE::FIELD_MODE, "field_mode", "Field", "Field", FieldModeNames, NumFieldModes, 0 ),
    F( ParamIdE::FIELD_STRENGTH, "field_strength", "Pull", "Field", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::FIELD_RADIUS, "field_radius", "Radius", "Field", 5.f, 600.f, 60.f, 0.5f, "ct" ),
    F( ParamIdE::FIELD_SPRING, "field_spring", "Spring", "Field", 0.f, 1.f, 0.2f, 1.f, "" ),
    F( ParamIdE::FIELD_RATE, "field_rate", "Wander", "Field", 0.005f, 1.f, 0.05f, 0.4f, "" ),
    I( ParamIdE::FIELD_COUNT, "field_count", "Attractors", "Field", 1.f, 8.f, 4.f ),
    F( ParamIdE::DISPERSION, "dispersion", "Dispersion", "Motion", -1.5f, 1.5f, 0.f, 1.f, "s" ),

    B( ParamIdE::BINAURAL, "binaural", "Binaural", "Binaural", false ),
    F( ParamIdE::BINAURAL_SPAN, "binaural_span", "Surround", "Binaural", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::BINAURAL_HEIGHT, "binaural_height", "Height", "Binaural", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::BINAURAL_ORBIT, "binaural_orbit", "Orbit", "Binaural", -0.5f, 0.5f, 0.f, 1.f, "Hz" ),

    F( ParamIdE::MEMORY_LEVEL, "memory_level", "Memory", "Memory", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::MEMORY_TIME, "memory_time", "Memory Time", "Memory", 10.f, 300.f, 60.f, 0.5f, "s" ),
    F( ParamIdE::MEMORY_BLOOM, "memory_bloom", "Bloom", "Memory", 0.2f, 20.f, 4.f, 0.5f, "s" ),
    F( ParamIdE::MEMORY_BLUR, "memory_blur", "Blur", "Memory", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::MEMORY_SINK, "memory_sink", "Sink", "Memory", 0.f, 1.f, 0.6f, 1.f, "" ),

    F( ParamIdE::TUNE_GRAVITY, "tune_gravity", "Self-Tune", "Tuning", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::TUNE_REACH, "tune_reach", "Reach", "Tuning", 5.f, 60.f, 30.f, 1.f, "ct" ),
    F( ParamIdE::TUNE_ANCHOR, "tune_anchor", "Anchor", "Tuning", 0.f, 1.f, 0.2f, 1.f, "" ),

    F( ParamIdE::MODAL_PAINT, "modal_paint", "Paint", "Modal", 0.f, 1.f, 0.f, 1.f, "" ),

    F( ParamIdE::SPEC_MIX, "spec_mix", "Spectral Echo", "Spectral Echo", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::SPEC_TIME, "spec_time", "Time", "Spectral Echo", 0.05f, 4.f, 0.8f, 0.5f, "s" ),
    F( ParamIdE::SPEC_TILT, "spec_tilt", "Tilt", "Spectral Echo", -1.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::SPEC_SCATTER, "spec_scatter", "Scatter", "Spectral Echo", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::SPEC_FEEDBACK, "spec_feedback", "Feedback", "Spectral Echo", 0.f, 0.95f, 0.5f, 1.f, "" ),
    F( ParamIdE::SPEC_DAMP, "spec_damp", "Damping", "Spectral Echo", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( ParamIdE::SPEC_TO_FAR, "spec_to_far", "To Far", "Spectral Echo", 0.f, 1.f, 0.4f, 1.f, "" ),

    F( ParamIdE::COHERENCE, "coherence", "Coherence", "Modulation", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::COHERENCE_RATE, "coherence_rate", "Coherence Rate", "Modulation", 0.2f, 5.f, 1.f, 0.5f, "x" ),
    F( ParamIdE::LENIA_RATE, "lenia_rate", "Lenia Rate", "Modulation", 0.5f, 20.f, 4.f, 0.5f, "Hz" ),
    F( ParamIdE::LENIA_GROWTH, "lenia_growth", "Lenia Growth", "Modulation", 0.08f, 0.3f, 0.15f, 1.f, "" ),
    F( ParamIdE::CHAOS_PERIOD, "chaos_period", "Chaos Period", "Modulation", 10.f, 1800.f, 120.f, 0.4f, "s" ),
    F( ParamIdE::BRAIN_CASCADE, "brain_cascade", "Cascade", "Conductor", 0.f, 1.f, 0.f, 1.f, "" ),

    C( ParamIdE::LIFE_MODE, "life_mode", "Life", "Life", LifeModeNames, NumLifeModes, 0 ),
    F( ParamIdE::LIFE_DEPTH, "life_depth", "Life Depth", "Life", 0.f, 1.f, 0.6f, 1.f, "" ),
    F( ParamIdE::LIFE_RATE, "life_rate", "Life Rate", "Life", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::LIFE_CHARACTER, "life_character", "Character", "Life", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::LIFE_ZOOM, "life_zoom", "Zoom", "Life", 0.25f, 1.f, 1.f, 1.f, "" ),

    F( ParamIdE::SYNC_DEPTH, "sync_depth", "Sync", "Sync", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::SYNC_COUPLING, "sync_coupling", "Coupling", "Sync", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::SYNC_RATE, "sync_rate", "Sync Rate", "Sync", 0.05f, 6.f, 0.5f, 0.4f, "Hz" ),
    F( ParamIdE::SYNC_SPREAD, "sync_spread", "Spread", "Sync", 0.f, 1.f, 0.3f, 1.f, "" ),

    F( ParamIdE::RIPPLE_DEPTH, "ripple_depth", "Ripple", "Ripple", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::RIPPLE_SPEED, "ripple_speed", "Ripple Speed", "Ripple", 0.1f, 4.f, 0.8f, 0.5f, "oct/s" ),
    F( ParamIdE::RIPPLE_DECAY, "ripple_decay", "Ripple Decay", "Ripple", 0.5f, 30.f, 6.f, 0.5f, "s" ),

    F( ParamIdE::RESERVOIR_CHAOS, "reservoir_chaos", "Chaos", "Modulation", 0.5f, 1.5f, 0.95f, 1.f, "" ),
    F( ParamIdE::RESERVOIR_MEMORY, "reservoir_memory", "Memory", "Modulation", 0.3f, 30.f, 4.f, 0.4f, "s" ),
    F( ParamIdE::RESERVOIR_INPUT, "reservoir_input", "Input", "Modulation", 0.f, 2.f, 0.7f, 1.f, "" ),

    F( ParamIdE::MELT_MIX, "melt_mix", "Melt", "Melt", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::MELT_TIME, "melt_time", "Melt Time", "Melt", 0.5f, 60.f, 8.f, 0.4f, "s" ),
    F( ParamIdE::MELT_SPREAD, "melt_spread", "Spread", "Melt", 0.f, 2.f, 0.5f, 0.6f, "oct" ),
    F( ParamIdE::MELT_TO_FAR, "melt_to_far", "To Far", "Melt", 0.f, 1.f, 0.4f, 1.f, "" ),

    B( ParamIdE::MORPH_ACTIVE, "morph_active", "Morph", "Morph", false ),
    F( ParamIdE::MORPH_POS, "morph_pos", "A - B", "Morph", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::PRESET_GLIDE, "preset_glide", "Glide", "Morph", 0.f, 600.f, 0.f, 0.4f, "s" ),

    F( ParamIdE::STRETCH, "stretch", "Stretch", "Cloud", 1080.f, 1320.f, 1200.f, 1.f, "ct/oct" ),
    F( ParamIdE::SHIFT, "shift", "Shift", "Cloud", -200.f, 200.f, 0.f, 1.f, "Hz" ),
    I( ParamIdE::LIFE_SIDES, "life_sides", "Sides", "Life", 2.f, 12.f, 6.f ),
    F( ParamIdE::LIFE_TURN, "life_turn", "Turn", "Life", -4.f, 4.f, 0.5f, 1.f, "/min" ),
    F( ParamIdE::COMB_DEPTH, "comb_depth", "Comb", "Comb", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::COMB_DENSITY, "comb_density", "Density", "Comb", 0.25f, 12.f, 2.f, 0.5f, "/oct" ),
    F( ParamIdE::COMB_SWEEP, "comb_sweep", "Sweep", "Comb", -2.f, 2.f, 0.1f, 1.f, "/s" ),
    F( ParamIdE::COMB_STEREO, "comb_stereo", "Stereo", "Comb", 0.f, 1.f, 0.5f, 1.f, "" ),
    B( ParamIdE::MAP_ACTIVE, "map_active", "Map", "Map", false ),
    F( ParamIdE::MAP_X, "map_x", "Map X", "Map", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::MAP_Y, "map_y", "Map Y", "Map", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::MAP_RADIUS, "map_radius", "Radius", "Map", 0.1f, 4.f, 0.4f, 0.45f, "" ),
    F( ParamIdE::MAP_GLIDE, "map_glide", "Map Glide", "Map", 0.1f, 60.f, 3.f, 0.4f, "s" ),
    F( ParamIdE::ROUTE_SPEED, "route_speed", "Route Speed", "Map", 0.25f, 4.f, 1.f, 0.5f, "x" ),
    C( ParamIdE::SYNC_MODE, "sync_mode", "Sync Mode", "Sync", SyncModeNames, NumSyncModes, 0 ),
    F( ParamIdE::SYNC_SWARM, "sync_swarm", "Swarm", "Sync", -1.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::SYNC_REACH, "sync_reach", "Reach", "Sync", 0.f, 100.f, 20.f, 0.6f, "ct" ),
    F( ParamIdE::SYNC_LAG, "sync_lag", "Lag", "Sync", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::TURBULENCE, "turbulence", "Turbulence", "Turbulence", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::TURBULENCE_TIME, "turbulence_time", "Settle", "Turbulence", 0.5f, 60.f, 6.f, 0.4f, "s" ),
    B( ParamIdE::MPE_ON, "mpe", "MPE", "MPE", true ),
    I( ParamIdE::MPE_BEND, "mpe_bend", "Bend Range", "MPE", 1.f, 96.f, 48.f, "st" ),
    C( ParamIdE::MPE_PRESS, "mpe_press", "Press", "MPE", MpeTargetNames, NumMpeTargets, 1 ),
    F( ParamIdE::MPE_PRESS_DEPTH, "mpe_press_depth", "Press Depth", "MPE", 0.f, 1.f, 0.5f, 1.f, "" ),
    C( ParamIdE::MPE_SLIDE, "mpe_slide", "Slide", "MPE", MpeTargetNames, NumMpeTargets, 3 ),
    F( ParamIdE::MPE_SLIDE_DEPTH, "mpe_slide_depth", "Slide Depth", "MPE", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::HALL_GROW, "hall_grow", "Grow", "Hall", -1.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::HALL_MEMORY, "hall_memory", "Memory", "Hall", 60.f, 14400.f, 1200.f, 0.3f, "s" ),
    F( ParamIdE::TIME_BEND, "time_bend", "Time Bend", "Time", -1.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::RIPPLE_BEND, "ripple_bend", "Bend", "Ripple", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::BRAIN_LIGHT, "brain_light", "Follow Light", "Conductor", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::BRAIN_FOUNDATION, "brain_foundation", "Foundation", "Conductor", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::OVERBLOW, "overblow", "Overblow", "Overblow", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::OVERBLOW_TIME, "overblow_time", "Overblow Time", "Overblow", 0.1f, 10.f, 0.6f, 0.4f, "s" ),
    F( ParamIdE::SEASONS, "seasons", "Seasons", "Seasons", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::SEASON_TIME, "season_time", "Year", "Seasons", 20.f, 3600.f, 240.f, 0.3f, "s" ),
    F( ParamIdE::AVALANCHE, "avalanche", "Avalanche", "Avalanche", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::AVALANCHE_RATE, "avalanche_rate", "Grains Falling", "Avalanche", 0.03f, 5.f, 0.3f, 0.4f, "/s" ),
    F( ParamIdE::AVALANCHE_GLOW, "avalanche_glow", "Glow", "Avalanche", 0.1f, 5.f, 0.6f, 0.5f, "s" ),
    F( ParamIdE::SUBHARMONICS, "subharmonics", "Subharmonics", "Subharmonics", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::SUB_TIME, "sub_time", "Sub Time", "Subharmonics", 0.1f, 10.f, 1.f, 0.5f, "s" ),
    F( ParamIdE::HORIZON, "horizon", "Horizon", "Horizon", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::HORIZON_HEIGHT, "horizon_height", "Horizon Height", "Horizon", 1.f, 6.f, 3.f, 1.f, "oct" ),
    F( ParamIdE::GRAIN, "grain", "Grain", "Grain", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::GRAIN_LENGTH, "grain_length", "Grain Length", "Grain", 0.01f, 1.f, 0.08f, 0.4f, "s" ),
    F( ParamIdE::GRAIN_DENSITY, "grain_density", "Grain Density", "Grain", 0.01f, 1.f, 0.3f, 0.5f, "" ),
    F( ParamIdE::RIPPLE_BREATHERS, "ripple_breathers", "Breathers", "Ripple", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::TALBOT, "talbot", "Talbot", "Talbot", 0.f, 1.f, 0.f, 1.f, "" ),
    C( ParamIdE::TALBOT_MODE, "talbot_mode", "Talbot Mode", "Talbot", TalbotModeNames, NumTalbotModes, 0 ),
    F( ParamIdE::TALBOT_TIME, "talbot_time", "Talbot Period", "Talbot", 5.f, 600.f, 60.f, 0.4f, "s" ),
    F( ParamIdE::PHANTOM, "phantom", "Phantom", "Phantom", 0.f, 1.f, 0.f, 1.f, "" ),
    C( ParamIdE::PHANTOM_LINE, "phantom_line", "Phantom Line", "Phantom", PhantomLineNames, NumPhantomLines, 0 ),
    F( ParamIdE::PHANTOM_WIDTH, "phantom_width", "Phantom Width", "Phantom", 0.03f, 0.4f, 0.12f, 0.6f, "oct" ),
    F( ParamIdE::CHIMES, "chimes", "Chimes", "Chimes", 0.f, 1.f, 0.f, 1.f, "" ),
    C( ParamIdE::CHIME_KIND, "chime_kind", "Chime Kind", "Chimes", ChimeKindNames, NumChimeKinds, 0 ),
    F( ParamIdE::CHIME_PITCH, "chime_pitch", "Chime Pitch", "Chimes", -2.f, 2.f, 0.f, 1.f, "oct" ),
    F( ParamIdE::CHIME_DECAY, "chime_decay", "Chime Decay", "Chimes", 0.5f, 20.f, 4.f, 0.5f, "s" ),
    F( ParamIdE::WIND, "wind", "Wind", "Wind", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::GUSTS, "gusts", "Gusts", "Wind", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::DREAM, "dream", "Dream", "Dream", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::DREAM_FOCUS, "dream_focus", "Dream Focus", "Dream", 0.f, 1.f, 0.6f, 1.f, "" ),
    F( ParamIdE::DREAM_DRIFT, "dream_drift", "Dream Drift", "Dream", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( ParamIdE::DREAM_DEPTH, "dream_depth", "Dream Depth", "Dream", 0.f, 1.f, 0.8f, 1.f, "" ),
    F( ParamIdE::PREMONITION, "premonition", "Premonition", "Premonition", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::PREMONITION_TIME, "premonition_time", "Premonition Time", "Premonition", 1.f, 15.f, 5.f, 0.6f, "s" ),
    F( ParamIdE::RAIN, "rain", "Rain", "Rain", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::RAIN_RATE, "rain_rate", "Drops", "Rain", 20.f, 20000.f, 600.f, 0.25f, "/s" ),
    C( ParamIdE::RAIN_SURFACE, "rain_surface", "Falls On", "Rain", RainSurfaceNames, NumRainSurfaces, 0 ),
    F( ParamIdE::RAIN_SHOWERS, "rain_showers", "Showers", "Rain", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::RAIN_TUNE, "rain_tune", "Tuned Drops", "Rain", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::LEAVES, "leaves", "Leaves", "Leaves", 0.f, 1.f, 0.f, 1.f, "" ),
    C( ParamIdE::FOLIAGE, "foliage", "Foliage", "Leaves", FoliageNames, NumFoliages, 0 ),
    F( ParamIdE::SURF, "surf", "Surf", "Surf", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::SURF_SWELL, "surf_swell", "Swell", "Surf", 5.f, 20.f, 10.f, 1.f, "s" ),
    C( ParamIdE::SHORE, "shore", "Shore", "Surf", ShoreNames, NumShores, 0 ),
    F( ParamIdE::SURF_DISTANCE, "surf_distance", "Shore Distance", "Surf", 0.f, 1.f, 0.6f, 1.f, "" ),
    F( ParamIdE::BLOOM, "bloom", "Bloom", "Bloom", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::BLOOM_SIZE, "bloom_size", "Plate Size", "Bloom", 0.4f, 2.f, 1.2f, 1.f, "m" ),
    F( ParamIdE::BLOOM_DECAY, "bloom_decay", "Plate Decay", "Bloom", 1.f, 60.f, 8.f, 0.5f, "s" ),
    F( ParamIdE::BLOOM_DRIVE, "bloom_drive", "Bloom Drive", "Bloom", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::BLOOM_GLIDE, "bloom_glide", "Gong Glide", "Bloom", -1.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::SWARMAL, "swarmal", "Swarmalators", "Swarmalators", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::SWARMAL_GATHER, "swarmal_gather", "Like Gathers", "Swarmalators", -1.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::SWARMAL_SYNC, "swarmal_sync", "Fall In Step", "Swarmalators", -1.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::SWARMAL_RATE, "swarmal_rate", "Swarm Pulse", "Swarmalators", 0.02f, 4.f, 0.3f, 0.4f, "Hz" ),
    F( ParamIdE::SWARMAL_SPEED, "swarmal_speed", "Swarm Speed", "Swarmalators", 0.1f, 10.f, 1.f, 0.4f, "" ),
    F( ParamIdE::SWARMAL_SPREAD, "swarmal_spread", "Swarm Spread", "Swarmalators", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::PHYSARUM_SHARE, "physarum_share", "Crawlers", "Field", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::PHYSARUM_TRAIL, "physarum_trail", "Trail", "Field", 0.5f, 30.f, 5.f, 0.5f, "s" ),
    F( ParamIdE::WAVE_ROOM, "wave_room", "Wave Room", "Wave Room", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::ROOM_SIZE, "room_size", "Room Size", "Wave Room", 0.3f, 1.f, 0.7f, 1.f, "" ),
    F( ParamIdE::ROOM_ABSORB, "room_absorb", "Walls", "Wave Room", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::ROOM_WALK, "room_walk", "Listener", "Wave Room", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( ParamIdE::HALO, "halo", "Halo", "Halo", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::HALO_SPEED, "halo_speed", "Once Round", "Halo", 3.f, 60.f, 12.f, 0.5f, "s" ),
    F( ParamIdE::HALO_TOPOLOGY, "halo_topology", "Topology", "Halo", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::HALO_DISORDER, "halo_disorder", "Disorder", "Halo", 0.f, 1.f, 0.f, 1.f, "" ),
    C( ParamIdE::HALO_TURN, "halo_turn", "Way Round", "Halo", HaloTurnNames, NumHaloTurns, 0 ),
    F( ParamIdE::QUANTUM, "quantum", "Quantum Walk", "Quantum Walk", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::QUANTUM_TIME, "quantum_time", "Look Every", "Quantum Walk", 5.f, 600.f, 90.f, 0.5f, "s" ),
    F( ParamIdE::QUANTUM_SPREAD, "quantum_spread", "Spread", "Quantum Walk", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( ParamIdE::HARP, "harp", "Aeolian Harp", "Aeolian Harp", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::HARP_PITCH, "harp_pitch", "Harp Pitch", "Aeolian Harp", -2.f, 2.f, 0.f, 1.f, "oct" ),
    F( ParamIdE::HARP_GAUGE, "harp_gauge", "Gauge", "Aeolian Harp", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::THUNDER, "thunder", "Thunder", "Thunder", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::THUNDER_DISTANCE, "thunder_distance", "Storm Distance", "Thunder", 0.3f, 12.f, 3.f, 0.5f, "km" ),
    F( ParamIdE::THUNDER_RUMBLE, "thunder_rumble", "Rumble", "Thunder", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::ICE, "ice", "Singing Ice", "Singing Ice", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::ICE_THICKNESS, "ice_thickness", "Ice Thickness", "Singing Ice", 0.03f, 0.5f, 0.1f, 0.5f, "m" ),
    F( ParamIdE::ICE_COLD, "ice_cold", "Cold", "Singing Ice", 0.f, 1.f, 0.4f, 1.f, "" ),
    C( ParamIdE::STREAMS, "streams", "Streams", "Streams", StreamsNames, NumStreams, 0 ),
    F( ParamIdE::STREAM_DEPTH, "stream_depth", "Stream Motion", "Streams", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::STREAM_RATE, "stream_rate", "Stream Rate", "Streams", 0.1f, 10.f, 2.f, 0.4f, "Hz" ),
    F( ParamIdE::FUSION, "fusion", "Fusion", "Streams", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::RISSET, "risset", "Risset", "Risset", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::RISSET_RATE, "risset_rate", "Risset Pulse", "Risset", 0.25f, 8.f, 1.5f, 0.5f, "Hz" ),
    F( ParamIdE::RISSET_TIME, "risset_time", "Octave Every", "Risset", 5.f, 240.f, 40.f, 0.5f, "s" ),
    C( ParamIdE::RISSET_WAY, "risset_way", "Risset Way", "Risset", RissetWayNames, NumRissetWays, 0 ),
    F( ParamIdE::NIGHT_ARC, "night_arc", "Night Arc", "Night", 0.f, 1.f, 0.f, 1.f, "" ),
    B( ParamIdE::DREAM_JOURNAL, "dream_journal", "Dream Journal", "Dream", true ),
    F( ParamIdE::VR_HANDS, "vr_hands", "Hands", "Headset", 0.f, 1.f, 0.f, 1.f, "" ),
    B( ParamIdE::HEAD_TRACKING, "head_tracking", "Head Tracking", "Headset", true ),
    F( ParamIdE::CHORUS, "chorus", "Night Chorus", "Night Chorus", 0.f, 1.f, 0.f, 1.f, "" ),
    C( ParamIdE::CHORUS_KIND, "chorus_kind", "Who Calls", "Night Chorus", ChorusKindNames, NumChorusKinds, 3 ),
    F( ParamIdE::CHORUS_WARMTH, "chorus_warmth", "Warmth", "Night Chorus", 5.f, 30.f, 18.f, 1.f, "C" ),
    F( ParamIdE::CHORUS_SYNC, "chorus_sync", "Answering", "Night Chorus", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::CHORUS_TUNE, "chorus_tune", "Tuned Calls", "Night Chorus", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::MIRROR, "mirror", "Time Mirror", "Time Mirror", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::MIRROR_TIME, "mirror_time", "Mirror Window", "Time Mirror", 1.f, 6.f, 4.f, 1.f, "s" ),
    F( ParamIdE::FLOOR, "floor", "Floor", "Floor", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::PEDAL, "pedal", "Pedal", "Floor", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::PRESSURE, "pressure", "Pressure", "Floor", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::PRESSURE_RATE, "pressure_rate", "Pressure Rate", "Floor", 0.03f, 0.5f, 0.12f, 0.5f, "Hz" ),
    F( ParamIdE::FLOOR_SUB, "floor_sub", "Sub Octave", "Floor", 0.f, 1.f, 0.5f, 1.f,
       "" ),   // 11.11.2026 (0.12 before: Balance.h)
    F( ParamIdE::FLOOR_FIFTH, "floor_fifth", "Fifth", "Floor", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::FLOOR_BREATH, "floor_breath", "Breath", "Floor", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::STAR, "star", "Star", "Star", 0.f, 1.f, 0.f, 1.f, "" ),
    C( ParamIdE::STAR_KIND, "star_kind", "Star Kind", "Star", StarKindNames, NumStarKinds, 0 ),
    F( ParamIdE::STAR_AGE, "star_age", "Star Age", "Star", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( ParamIdE::STAR_SPIN, "star_spin", "Spin", "Star", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::STAR_PITCH, "star_pitch", "Star Pitch", "Star", -4.f, 1.f, -2.f, 1.f, "oct" ),
    F( ParamIdE::BLACK_HOLE, "black_hole", "Black Hole", "Black Hole", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::HOLE_FALL, "hole_fall", "Fall", "Black Hole", 5.f, 300.f, 40.f, 0.5f, "s" ),
    F( ParamIdE::HOLE_PLACE, "hole_place", "Hole Place", "Black Hole", -1.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::MERGER, "merger", "Merger", "Merger", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::MERGER_MASS, "merger_mass", "Ringdown", "Merger", 25.f, 250.f, 70.f, 0.5f, "Hz" ),
    F( ParamIdE::MERGER_RATIO, "merger_ratio", "Mass Ratio", "Merger", 1.f, 10.f, 1.5f, 0.5f, "" ),
    F( ParamIdE::MERGER_TIME, "merger_time", "Inspiral", "Merger", 20.f, 300.f, 90.f, 0.5f, "s" ),
    F( ParamIdE::REDSHIFT, "redshift", "Redshift", "Modal", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::REDSHIFT_TIME, "redshift_time", "Redshift Time", "Modal", 4.f, 120.f, 20.f, 0.5f, "s" ),
    F( ParamIdE::SCINTILLATION, "scintillation", "Scintillation", "Scintillation", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::SCINT_STRENGTH, "scint_strength", "Scattering", "Scintillation", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::SCINT_SPEED, "scint_speed", "Drift", "Scintillation", 0.05f, 4.f, 0.5f, 0.5f, "/s" ),
    F( ParamIdE::LINES, "lines", "Lines", "Spectral Lines", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::LINE_HEAT, "line_heat", "Heat", "Spectral Lines", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::ZEEMAN, "zeeman", "Zeeman", "Spectral Lines", 0.f, 3.f, 0.f, 0.5f, "Hz" ),
    F( ParamIdE::ABSORPTION, "absorption", "Absorption", "Spectral Lines", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::WRECK, "wreck", "Wreck", "Wreck", 0.f, 1.f, 0.f, 1.f, "" ),
    C( ParamIdE::WRECK_SHAPE, "wreck_shape", "Structure", "Wreck", WreckShapeNames, NumWreckShapes, 0 ),
    F( ParamIdE::WRECK_SIZE, "wreck_size", "Wreck Size", "Wreck", -3.f, 1.f, -1.f, 1.f, "oct" ),
    F( ParamIdE::WRECK_HITS, "wreck_hits", "Hits", "Wreck", 0.f, 60.f, 6.f, 0.5f, "/min" ),
    F( ParamIdE::WRECK_SNAP, "wreck_snap", "Snaps", "Wreck", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::WRECK_DECAY, "wreck_decay", "Ring", "Wreck", 1.f, 40.f, 8.f, 0.5f, "s" ),
    F( ParamIdE::SOFAR, "sofar", "Deep Channel", "Deep Channel", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::SOFAR_RANGE, "sofar_range", "Range", "Deep Channel", 100.f, 3000.f, 800.f, 0.5f, "km" ),
    F( ParamIdE::SOFAR_DEPTH, "sofar_depth", "Off Axis", "Deep Channel", 0.f, 1.f, 0.2f, 1.f, "" ),
    F( ParamIdE::MAGNETO, "magneto", "Magnetosphere", "Magnetosphere", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::WHISTLERS, "whistlers", "Whistlers", "Magnetosphere", 0.f, 30.f, 4.f, 0.5f, "/min" ),
    F( ParamIdE::WHISTLER_DISPERSION, "whistler_dispersion", "Dispersion", "Magnetosphere", 15.f, 120.f, 50.f, 0.5f,
       "s/Hz" ),
    F( ParamIdE::DAWN_CHORUS, "dawn_chorus", "Dawn Chorus", "Magnetosphere", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::GYRO, "gyro", "Gyrofrequency", "Magnetosphere", 1500.f, 9000.f, 4000.f, 0.5f, "Hz" ),
    F( ParamIdE::HISS, "hiss", "Hiss", "Magnetosphere", 0.f, 1.f, 0.2f, 1.f, "" ),
    F( ParamIdE::THROAT, "throat", "Throat", "Throat", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::THROAT_SIZE, "throat_size", "Tract", "Throat", 17.f, 45.f, 30.f, 1.f, "cm" ),
    F( ParamIdE::THROAT_SUB, "throat_sub", "Kargyraa", "Throat", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::THROAT_VOWEL, "throat_vowel", "Vowel", "Throat", 0.f, 1.f, 0.2f, 1.f, "" ),
    I( ParamIdE::THROAT_VOICES, "throat_voices", "Throats", "Throat", 1.f, 4.f, 2.f ),
    F( ParamIdE::CLARITY, "clarity", "Clarity", "Space", 0.f, 1.f, 0.f, 1.f, "" ),   // 20.10.2026 (Cloud.h)
    F( ParamIdE::FOCUS, "focus", "Focus", "Space", 0.f, 1.f, 0.5f, 1.f, "" ),        // 20.10.2026 (Cloud.h)
    F( ParamIdE::IMAGE, "image", "Image", "Space", 0.f, 1.f, 1.f, 1.f, "" ),         // 20.10.2026 (Image.h)
    F( ParamIdE::LOOP_MIX, "loop_mix", "Loop", "Loop", 0.f, 1.f, 0.f, 1.f, "" ),     // 20.10.2026 (LongLoop)
    F( ParamIdE::LOOP_TIME, "loop_time", "Loop Time", "Loop", 4.f, 16.f, 12.f, 1.f, "s" ),
    F( ParamIdE::LOOP_FEEDBACK, "loop_feedback", "Loop Feedback", "Loop", 0.f, 0.98f, 0.9f, 1.f, "" ),
    F( ParamIdE::LOOP_TONE, "loop_tone", "Loop Tone", "Loop", 300.f, 12000.f, 3500.f, 0.3f, "Hz" ),
    F( ParamIdE::LOOP_DRIVE, "loop_drive", "Loop Drive", "Loop", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::LOOP_TO_FAR, "loop_to_far", "Loop To Far", "Loop", 0.f, 1.f, 0.3f, 1.f, "" ),
    C( ParamIdE::SCENE, "scene", "Scene", "Space", SceneNames, NumScenes, 0 ),       // 20.10.2026 (Scene.h)
    F( ParamIdE::BALANCE, "balance", "Balance", "Space", 0.f, 1.f, 1.f, 1.f, "" ),   // 21.10.2026 (Balance.h)
    // The figures (11.11.2026, Engine.h): motifs on loops of unequal length
    // 11.11.2026: the far plane's lows stay out of the hall
    F( ParamIdE::FAR_LOWCUT, "far_lowcut", "Far Low Cut", "Space", 20.f, 500.f, 160.f, 0.5f, "Hz" ),
    F( ParamIdE::BRAIN_FRAME, "brain_frame", "Frame", "Conductor", 0.f, 1.f, 1.f, 1.f, "" ),   // 25.11.2026
    F( ParamIdE::TAME, "tame", "Tame Highs", "Space", 0.f, 1.f, 1.f, 1.f, "" ),                // 25.11.2026 (Tame.h)
    F( ParamIdE::KEY_DARK, "key_dark", "Key Dark", "Cloud", 0.f, 1.f, 1.f, 1.f, "" ),   // 25.11.2026 (Spectrum.h)
    // The cast (27.11.2026, plan M1 .. M3; Engine.h): guests lend their sound to some of the conductors' notes
    B( ParamIdE::CAST_ON, "cast_on", "Cast", "Cast", true ),
    B( ParamIdE::CAST_PIECES, "cast_pieces", "Cast Pieces", "Cast", true ),
    F( ParamIdE::CAST_SPLIT, "cast_split", "Registers", "Cast", 0.f, 1.f, 0.35f, 1.f, "" ),
    F( ParamIdE::CAST_LEVEL, "cast_level", "Guest Level", "Cast", -12.f, 6.f, 0.f, 1.f, "dB" ),
    F( ParamIdE::NOTE_VARY, "note_vary", "Vary", "Cast", 0.f, 1.f, 0.3f, 1.f, "" ),                  // plan M6
    F( ParamIdE::PIECE_FORM, "piece_form", "Form", "Conductor", 0.f, 1.f, 0.5f, 1.f, "" ),           // plan M4
    F( ParamIdE::BRAIN2_ANSWER, "brain2_answer", "Answer", "Conductor", 0.f, 1.f, 0.5f, 1.f, "" ),   // plan M7
    F( ParamIdE::BRAIN_PACE, "brain_pace", "Pace", "Conductor", 0.5f, 4.f, 1.f, 0.5f, "x" ),        // 27.11.2026
    F( ParamIdE::FLOOR_SPREAD, "floor_spread", "Spread", "Floor", 0.f, 1.f, 0.6f, 1.f, "" ),        // plan M15
    // The near layer (29.11.2026): Noctuary's, key for key, so its near presets read here as they read there
    // (Core/near/src/NearPresets.inc). The source: a slot's fields where the near models read them, its own envelope,
    // filter and strike.
    C( ParamIdE::FORE_TYPE, "fore_type", "Type", "Near Source", ambient::SourceTypeNames, ambient::NumSourceTypes, 10 ),
    I( ParamIdE::FORE_OCTAVE, "fore_octave", "Octave", "Near Source", -2.f, 2.f, 0.f ),
    C( ParamIdE::FORE_RATIO, "fore_ratio", "Ratio", "Near Source", ambient::SlotRatioNames, ambient::NumSlotRatios, 0 ),
    F( ParamIdE::FORE_POSITION, "fore_pos", "Position", "Near Source", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::FORE_POS_DRIFT, "fore_pos_drift", "Pos Drift", "Near Source", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::FORE_DENSITY, "fore_density", "Density", "Near Source", 0.05f, 200.f, 4.f, 0.4f, "/s" ),
    C( ParamIdE::FORE_FOLLOW, "fore_follow", "Pitch", "Near Source", ambient::FollowNames, 2, 1 ),
    F( ParamIdE::FORE_BRIGHT, "fore_bright", "Bright", "Near Source", 0.f, 1.f, 0.6f, 1.f, "" ),
    F( ParamIdE::FORE_FORCE, "fore_force", "Force", "Near Source", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::FORE_SPEED, "fore_speed", "Speed", "Near Source", 0.f, 1.f, 0.4f, 1.f, "" ),
    C( ParamIdE::FORE_NOISE, "fore_noise", "Noise", "Near Source", ambient::NoiseKindNames, ambient::NumNoiseKinds, 1 ),
    F( ParamIdE::FORE_NOISE_Q, "fore_noise_q", "Noise Q", "Near Source", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( ParamIdE::FORE_FM_RATIO, "fore_fm_ratio", "FM Ratio", "Near Source", 0.25f, 8.f, 2.f, 0.5f, "" ),
    F( ParamIdE::FORE_FM_INDEX, "fore_fm_index", "FM Index", "Near Source", 0.f, 8.f, 1.f, 0.6f, "" ),
    I( ParamIdE::FORE_PARTIALS, "fore_partials", "Partials", "Near Source", 1.f, 32.f, 12.f ),
    F( ParamIdE::FORE_TILT, "fore_tilt", "Tilt", "Near Source", 0.3f, 3.f, 1.2f, 1.f, "" ),
    F( ParamIdE::FORE_INHARM, "fore_inharmonic", "Inharmonic", "Near Source", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::FORE_DRIFT, "fore_drift", "Drift", "Near Source", 0.f, 30.f, 0.f, 0.6f, "ct" ),
    C( ParamIdE::FORE_TABLE, "fore_table", "Table", "Near Source", ambient::TableNames, ambient::NumTables, 0 ),
    F( ParamIdE::FORE_ATTACK, "fore_attack", "Attack", "Near Source", 0.001f, 10.f, 0.3f, 0.4f, "s" ),
    F( ParamIdE::FORE_DECAY, "fore_decay", "Decay", "Near Source", 0.01f, 30.f, 1.f, 0.4f, "s" ),
    F( ParamIdE::FORE_SUSTAIN, "fore_sustain", "Sustain", "Near Source", 0.f, 1.f, 1.f, 1.f, "" ),
    F( ParamIdE::FORE_RELEASE, "fore_release", "Release", "Near Source", 0.03f, 30.f, 2.f, 0.4f, "s" ),
    F( ParamIdE::FORE_CUTOFF, "fore_cutoff", "Cutoff", "Near Source", 40.f, 18000.f, 6000.f, 0.3f, "Hz" ),
    F( ParamIdE::FORE_RESONANCE, "fore_resonance", "Resonance", "Near Source", 0.f, 1.f, 0.15f, 1.f, "" ),
    C( ParamIdE::FORE_FILTER_MODEL, "fore_filter", "Filter", "Near Source", ambient::FilterModelNames,
       ambient::NumFilterModels, 1 ),
    F( ParamIdE::FORE_FILTER_ENV, "fore_filter_env", "Filter Env", "Near Source", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::FORE_STRIKE, "fore_strike", "Strike", "Near Source", 0.f, 1.f, 0.f, 1.f, "" ),
    C( ParamIdE::FORE_STRIKE_TYPE, "fore_strike_type", "Strike Type", "Near Source", NearStrikeTypeNames,
       NumNearStrikes, 0 ),
    F( ParamIdE::FORE_STRIKE_DECAY, "fore_strike_decay", "Strike Decay", "Near Source", 0.02f, 3.f, 0.4f, 0.5f, "s" ),
    F( ParamIdE::FORE_STRIKE_DAMP, "fore_strike_damp", "Strike Damp", "Near Source", 0.f, 1.f, 0.5f, 1.f, "" ),
    // The events: their clock, their pitch, their place, and the sequence.
    F( ParamIdE::FORE_LEVEL, "fore_level", "Level", "Near Events", 0.f, 1.f, 0.f, 1.f, "" ),
    C( ParamIdE::FORE_KIND, "fore_kind", "Kind", "Near Events", NearKindNames, NumNearKinds, 0 ),
    F( ParamIdE::FORE_RATE, "fore_rate", "Every", "Near Events", 10.f, 900.f, 120.f, 0.4f, "s" ),
    F( ParamIdE::FORE_CHANCE, "fore_chance", "Chance", "Near Events", 0.f, 1.f, 1.f, 1.f, "" ),
    F( ParamIdE::FORE_CLUSTER, "fore_cluster", "Cluster", "Near Events", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::FORE_LENGTH, "fore_length", "Length", "Near Events", 0.5f, 600.f, 6.f, 0.35f, "s" ),
    C( ParamIdE::FORE_PITCH, "fore_pitch", "Pitch", "Near Events", NearPitchNames, NumNearPitches, 0 ),
    F( ParamIdE::FORE_SPREAD, "fore_spread", "Spread", "Near Events", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::FORE_APPROACH, "fore_approach", "Approach", "Near Events", -1.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::FORE_PROXIMITY, "fore_proximity", "Proximity", "Near Events", 0.f, 1.f, 0.6f, 1.f, "" ),
    B( ParamIdE::FORE_HOLD, "fore_hold", "Hold Brain", "Near Events", true ),
    F( ParamIdE::FORE_GLIDE, "fore_glide", "Glide", "Near Events", 0.f, 30.f, 0.f, 0.5f, "s" ),
    I( ParamIdE::FORE_STEPS, "fore_steps", "Steps", "Near Events", 3.f, 16.f, 7.f ),
    F( ParamIdE::FORE_STEP, "fore_step", "Step", "Near Events", 0.1f, 4.f, 0.4f, 0.5f, "s" ),
    C( ParamIdE::FORE_STEP_SYNC, "fore_step_sync", "Step Sync", "Near Events", ambient::SyncDivNames,
       ambient::NumSyncDivs, 0 ),
    F( ParamIdE::FORE_MUTATION, "fore_mutation", "Mutation", "Near Events", 0.f, 1.f, 0.12f, 1.f, "" ),
    F( ParamIdE::FORE_SCATTER, "fore_scatter", "Scatter", "Near Events", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::FORE_BLOOM, "fore_bloom", "Bloom", "Near Events", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::FORE_DISTANCE, "fore_distance", "Distance", "Near Events", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::FORE_DRY, "fore_dry", "Dry", "Near Events", 0.f, 1.f, 0.f, 1.f, "" ),
    B( ParamIdE::FORE_AUTO, "fore_auto", "Auto", "Near Events", true ),
    F( ParamIdE::FORE_DELAY2, "fore_delay2", "To Delay 2", "Near Events", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::FORE_COSMOS, "fore_cosmos", "To Hall", "Near Events", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::FORE_GAIN, "fore_gain", "Gain", "Near Events", -24.f, 36.f, 0.f, 1.f, "dB" ),
    B( ParamIdE::FORE_NIGHT, "fore_night", "Night", "Near Events", true ),
    // Phase 38 (02.12.2026): four sounds of space
    F( ParamIdE::PULSAR, "pulsar", "Pulsar", "Pulsar", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::PULSAR_PERIOD, "pulsar_period", "Period", "Pulsar", 0.02f, 4.f, 0.5f, 0.3f, "s" ),
    F( ParamIdE::PULSAR_DM, "pulsar_dm", "Dispersion", "Pulsar", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::PULSAR_NULLING, "pulsar_nulling", "Nulling", "Pulsar", 0.f, 1.f, 0.2f, 1.f, "" ),
    B( ParamIdE::PULSAR_TUNE, "pulsar_tune", "Tuned", "Pulsar", true ),
    F( ParamIdE::METEORS, "meteors", "Meteors", "Meteors", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::METEOR_RATE, "meteor_rate", "Rate", "Meteors", 0.5f, 60.f, 6.f, 0.5f, "/min" ),
    F( ParamIdE::METEOR_TRAIL, "meteor_trail", "Trails", "Meteors", 0.f, 1.f, 0.4f, 1.f, "" ),
    F( ParamIdE::METEOR_PITCH, "meteor_pitch", "Register", "Meteors", -2.f, 1.f, 0.f, 1.f, "oct" ),
    F( ParamIdE::METEOR_SHOWER, "meteor_shower", "Shower", "Meteors", 0.f, 1.f, 0.3f, 1.f, "" ),
    F( ParamIdE::PRIMORDIAL, "primordial", "Primordial", "Primordial", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::PRIMORDIAL_FALL, "primordial_fall", "Expansion", "Primordial", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::PRIMORDIAL_TIME, "primordial_time", "Epoch", "Primordial", 20.f, 600.f, 120.f, 0.5f, "s" ),
    F( ParamIdE::PRIMORDIAL_PEAKS, "primordial_peaks", "Peaks", "Primordial", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::RINGS, "rings", "Ring Particles", "Ring Particles", 0.f, 1.f, 0.f, 1.f, "" ),
    F( ParamIdE::RING_DENSITY, "ring_density", "Collisions", "Ring Particles", 2.f, 400.f, 40.f, 0.4f, "/s" ),
    F( ParamIdE::RING_SIZE, "ring_size", "Grain Size", "Ring Particles", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::RING_SHEAR, "ring_shear", "Shear", "Ring Particles", 0.f, 1.f, 0.5f, 1.f, "" ),
    F( ParamIdE::RING_CLUMPS, "ring_clumps", "Clumps", "Ring Particles", 0.f, 1.f, 0.5f, 1.f, "" ),
    // A piece's plan (31.12.2026, Noctuary's docs/ARRANGEMENT.md)
    C( ParamIdE::PIECE_SHAPE, "piece_shape", "Shape", "Conductor", PieceShapeNames, 9, 0 ),
    F( ParamIdE::PIECE_RESTS, "piece_rests", "Rests", "Conductor", 0.f, 1.f, 0.5f, 1.f, "" ),
    C( ParamIdE::PIECE_HARMONY, "piece_harmony", "Harmony", "Conductor", PieceHarmonyNames, 6, 5 ),
} };

}   // namespace

const std::array<ParamDesc, NumParams> &paramTable()
{
    return Table;
}

float toNorm( const ParamDesc &d, float v )
{
    if ( d.m_max <= d.m_min ) return 0.0f;
    const float x = std::clamp( ( v - d.m_min ) / ( d.m_max - d.m_min ), 0.0f, 1.0f );
    return d.m_skew == 1.0f ? x : std::pow( x, d.m_skew );
}

float fromNorm( const ParamDesc &d, float n )
{
    const float x = std::clamp( n, 0.0f, 1.0f );
    return d.m_min + ( d.m_max - d.m_min ) * ( d.m_skew == 1.0f ? x : std::pow( x, 1.0f / d.m_skew ) );
}

const ParamDesc *findParam( const char *key )
{
    if ( !key ) return nullptr;
    for ( const ParamDesc &d : Table )
        if ( std::strcmp( d.m_key, key ) == 0 ) return &d;
    return nullptr;
}

namespace
{

/**
 * @brief A parameter's name with its section in front ("Cloud Width"), or the name alone when it already begins
 *        with the section ("Memory" of the Memory section), where the section would only say it twice.
 * @param[in] p  the row
 * @return the name for a host
 */
std::string withSection( const ParamDesc &p )
{
    const std::string sec = p.m_section != nullptr ? p.m_section : "";
    const std::string name = p.m_name;
    if ( sec.empty() ) return name;
    if ( name.compare( 0, sec.size(), sec ) == 0 && ( name.size() == sec.size() || name[sec.size()] == ' ' ) )
        return name;
    return sec + " " + name;
}

}   // namespace

const char *hostName( const ParamDesc &d )
{
    static const std::vector<std::string> names = []
    {
        std::vector<std::string>             out( Table.size() );
        std::unordered_map<std::string, int> uses;
        for ( const ParamDesc &p : Table ) ++uses[p.m_name];
        for ( size_t i = 0; i < Table.size(); ++i )
            out[i] = uses[Table[i].m_name] > 1 ? withSection( Table[i] ) : std::string( Table[i].m_name );
        const auto count = [&out]
        {
            std::unordered_map<std::string, int> shown;
            for ( const std::string &s : out ) ++shown[s];
            return shown;
        };
        // A name kept as it was can still meet one that got its section in front.
        auto shown = count();
        for ( size_t i = 0; i < Table.size(); ++i )
            if ( shown[out[i]] > 1 && out[i] == Table[i].m_name ) out[i] = withSection( Table[i] );
        shown = count();
        for ( size_t i = 0; i < Table.size(); ++i )
            if ( shown[out[i]] > 1 ) out[i] += std::string( " (" ) + Table[i].m_key + ")";
        return out;
    }();
    const size_t i = static_cast<size_t>( d.m_id );
    return i < names.size() ? names[i].c_str() : d.m_name;
}

}   // namespace additiv
