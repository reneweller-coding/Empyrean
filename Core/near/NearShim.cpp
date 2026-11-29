/**
 * @file NearShim.cpp
 * @brief What Noctuary's voice links against from Noctuary's Params.cpp, which Empyrean does not build (29.11.2026).
 *
 * Core/near is Noctuary's near layer, copied byte for byte (Tools/family/sync_near.py). Its voice and its modulators
 * reach into Noctuary's parameter table in three places: the unison stacks' ratios (Voice::control), and the
 * modulation matrix's parse and apply (Modulation.cpp), which a near voice never runs -- Empyrean hands it no matrix.
 * Noctuary's Params.cpp itself would bring its whole instrument with it (the scenes, the bodies, the conductor), so
 * these three stand here instead: the stacks' table as Noctuary has it (sync_near.py --check compares the rows), and
 * a table of 705 empty rows with a find that finds nothing.
 * @author Rene Weller
 */
#include "ambient/Params.h"
#include <array>

namespace ambient
{

/** Strand ratios, ordered so that fewer strands still make sense (2 = root + fifth, 3 = a triad...). */
const double StackRatios[NumStacks][6] = {
    { 1.0, 1.0, 1.0, 1.0, 1.0, 1.0 },                // Detune (classic unison)
    { 1.0, 2.0, 0.5, 4.0, 0.25, 1.0 },               // Octaves
    { 1.0, 1.5, 2.0, 3.0, 0.5, 2.25 },               // Fifths: 1 3/2 2 3 1/2 9/4
    { 1.0, 1.5, 1.25, 2.0, 2.5, 0.5 },               // Major: 1 3/2 5/4 2 5/2 1/2
    { 1.0, 1.5, 1.2, 2.0, 2.4, 0.5 },                // Minor: 1 3/2 6/5 2 12/5 1/2
    { 1.0, 1.5, 1.25, 1.75, 2.0, 0.5 },              // Seventh: 1 3/2 5/4 7/4 2 1/2
    { 1.0, 2.0, 3.0, 4.0, 5.0, 6.0 },                // Harmonics
    { 1.0, 0.5, 1.0 / 3.0, 0.25, 0.2, 1.0 / 6.0 },   // Subharmonics
};

const std::array<ParamDesc, NumParams> &paramTable()
{
    static const std::array<ParamDesc, NumParams> empty{};   // a near voice reads no parameter by its row
    return empty;
}

const ParamDesc *findParam( const char * )
{
    return nullptr;   // no matrix row names a parameter here, so none is found
}

}   // namespace ambient
