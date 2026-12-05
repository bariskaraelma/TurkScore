/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Makam: analysis of a Bona recording (note entry by voice). The syllables of the recording are
 * found (onset, end), their names recognized (do re mi fa sol la si, from the user's own taught
 * examples) and put on the grid of the score.
 *
 * Syllables: voiced and loud enough; inside a run of voice a syllable starts at a dip of the
 * loudness (the consonant) with a change of the sound colour (MFCC novelty), so that do-re-mi
 * said without a pause is three syllables.
 * Names: the vowel (o, e, i, a) is the nearest taught example by sound colour; s and f are known
 * by the hiss before the voice (sol, si, fa against do, mi, la).
 * Solfège: the pitch of each syllable (autocorrelation, the median of its vowel). When the
 * pitches follow the names, the reading was sung: the octave and the accidentals come from the
 * voice (readSolfege).
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License version 3 as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once

#include <string>
#include <vector>

namespace mu::notation::bona {
constexpr int MFCC_COUNT = 12;   // c1..c12 (c0, the loudness, is left out)

struct Syllable {
    double onset = 0.0;          // seconds from the first sample: the voice (the vowel) starts
    double end = 0.0;            // the voice stops, or the next syllable starts
    float peakDb = 0.f;          // loudest frame
    std::vector<float> vowel;    // mean MFCC of the middle half (the vowel)
    int fricationFrames = 0;     // 10 ms frames of hiss (s, f) just before the voice
    float pitch = 0.f;           // MIDI note (fractional) of the vowel, 0 if not voiced enough
    float pitchSpread = 0.f;     // semitones between the 20% and 80% pitch of the vowel (sung: small)
    float onsetDipDb = 99.f;     // how far the loudness fell just before it (99: after a silence); a
                                 // consonant falls, a pitch that glides on does not
};

struct AnalysisInfo {
    float noiseDb = 0.f;      // level of the silence
    float peakDb = 0.f;       // level of the loudest syllables
    float thresholdDb = 0.f;  // a frame louder than this (and voiced) is sound
};

//! minSpacingSecs: two syllables of one run of voice are at least this far apart (from the grid).
//! wantedCount > 0 (the number of names the speech recognition heard): weaker consonants are
//! taken, or the weakest left out, to come near that many syllables. fine: the pieces for the
//! alignment by pitch, a dip with a change of colour kept even near a deeper one (a 32nd).
std::vector<Syllable> findSyllables(const std::vector<float>& samples, int sampleRate, AnalysisInfo* info = nullptr,
                                    double minSpacingSecs = 0.12, int wantedCount = 0, bool fine = false);

// Names of the syllables

const std::vector<std::string>& syllableNames();   // do re mi fa sol la si: the order of teaching
int syllableDegree(const std::string& name);       // do 0 … si 6, -1 if unknown
bool isFricativeSyllable(const std::string& name); // sol, si, fa: a hiss before the vowel

//! "es" (also "sus"): said in the rhythm of the names, a rest as long as the note would be
constexpr const char* REST_NAME = "es";
bool isRestName(const std::string& name);
//! "ki" (iki), "üç", "dört", "beş": counted in the rhythm, the note before goes on
constexpr const char* HOLD_NAME = "+";
bool isHoldName(const std::string& name);

struct SyllableTemplate {
    std::string name;
    std::vector<float> vowel;
};

struct SyllableModel {
    std::vector<SyllableTemplate> templates;
    int fricationThreshold = 6;   // this many frames of hiss: s or f
    bool empty() const { return templates.empty(); }
};

//! the syllables of a teaching recording: do re mi fa sol la si, once or more times
bool trainModel(const std::vector<Syllable>& syllables, SyllableModel& model, std::string& message);
std::string recognize(const Syllable& syllable, const SyllableModel& model);   // "" without a model
std::string serializeModel(const SyllableModel& model);
bool parseModel(const std::string& text, SyllableModel& model);

// Names from the speech recognition (Whisper)

//! the syllable names in a text: "To do re, mi fa." -> do do re mi fa ("to" is do, "dore" is
//! do re; "es", "sus" a rest; "ki", "üç" … the note goes on); words that are not names are left out
std::vector<std::string> namesFromText(const std::string& text);
std::string namesToText(const std::vector<std::string>& names);   // "do re mi"

//! as many syllables as names: the closest syllables are joined, the longest split in two
void fitSyllables(std::vector<Syllable>& syllables, size_t count);

// Rhythm

struct TimedSpan {
    double onset = 0.0;   // in ticks from the start of the written passage (may be negative)
    double end = 0.0;
};

struct QuantizedNote {
    int tick = 0;         // from the start of the written passage
    int duration = 0;     // in ticks
    int index = 0;        // the span (syllable) of the note
};

//! the steady lateness (> 0) or earliness (< 0) of the onsets against the grid, in ticks; 0 if
//! they do not agree (strength, 0..1, says how much they agree)
double alignmentOffset(const std::vector<TimedSpan>& spans, int gridTicks, double* strength = nullptr);

std::vector<QuantizedNote> quantize(const std::vector<TimedSpan>& spans, int gridTicks);

//! A recording without a click (a sound file): the time of the smallest note (the unit) from the
//! onsets alone, 0 if there are too few
double estimateUnitSecs(const std::vector<Syllable>& syllables);

//! the note value of the unit (2, 4, 8, 16) that makes the tempo of a quarter most usual
int unitNoteValue(double unitSecs);

//! the note value of the unit (8, 16, 32) that makes a count ("ki", "üç") an eighth, as the user
//! counts; 0 with fewer than two counts
int countNoteValue(const std::vector<Syllable>& syllables, const std::vector<std::string>& names, double unitSecs);

//! the notes of a recording without a click: whole units from each onset to the next, the unit
//! following a singer who slowly speeds up or slows down
std::vector<QuantizedNote> quantizeFree(const std::vector<Syllable>& syllables, double unitSecs, int unitTicks);

//! the notes of a recording without a click, in a meter: the place of each onset in the measure
//! and a slowly moving tempo chosen together for the whole recording, the onsets mostly on the
//! beats and on the first beat of the measure; a rest after a long silence if silenceRests; the
//! names (if heard): a counted
//! syllable ("re ki üç") is one beat and a silence after it a breath, "es" a rest of its whole time
struct Meter {
    int measureUnits = 0;   // a measure, in units
    int unitsPerBeat = 0;   // a beat (the note of the time signature), in units
    int startPlace = 0;     // the first onset, in units from the start of its measure
    int restUnits = 1;      // the shortest rest a silence is written as (an eighth), in units
    bool fine = false;      // units are 32nds: the values of 16ths, and a dotted 16th with its 32nd
};

std::vector<QuantizedNote> quantizeInMeasure(const std::vector<Syllable>& syllables, double unitSecs, int unitTicks,
                                             const Meter& meter, bool silenceRests, const std::vector<std::string>& names = {});

//! the syllables counted in beats: a count word ("ki", "üç") and the note it holds ("re ki üç")
std::vector<bool> countedSyllables(const std::vector<std::string>& names);

//! the counts ("ki", "üç": HOLD_NAME) joined to the note before them
std::vector<QuantizedNote> joinHolds(const std::vector<QuantizedNote>& notes, const std::vector<std::string>& names);

// Solfège (sung on the pitches)

struct SungPitch {
    int step = -1;          // diatonic step: octave * 7 + degree (C4 = 35); -1: no pitch
    int koma = 0;           // AEU koma shift of the perde (0, ±1, ±4, ±5, ±8)
    double offSemis = 0.0;  // sung against written (after the tuning), for checking
};

struct SolfegeReading {
    bool sung = false;          // the pitches follow the names: solfège, not bona
    double tuningSemis = 0.0;   // sung − written (ahenk, tuning, octave)
    double fit = 0.0;           // share of the named notes near their written pitch
    std::vector<int> komas;     // the perde of each name as sung (koma shift of do … si): the donanım,
                                // or another where the voice sings it so
    std::vector<std::string> names;   // the names of the syllables (from syllablesOfNames: heard names
                                      // not in the singing left out)
    std::vector<SungPitch> pitches;   // one per syllable
};

//! keyKomas: the donanım, koma shift of do … si; middleStep: the middle line of the staff (the
//! octave of the tuning puts the melody around it). Without names: sung if the syllables hold
//! steady pitches, each the nearest perde of the donanım.
SolfegeReading readSolfege(const std::vector<Syllable>& syllables, const std::vector<std::string>& names,
                           const std::vector<int>& keyKomas, int middleStep);

//! the names put on the pieces (a finer segmentation, at least as many) by their pitches: each
//! name takes one or a few pieces in order, a name heard but not sung none; empty if it cannot.
//! keptNames: the names sung, one per syllable returned
std::vector<Syllable> alignByPitch(const std::vector<Syllable>& pieces, const std::vector<std::string>& names,
                                   const std::vector<int>& keyKomas, double tuningSemis,
                                   std::vector<std::string>* keptNames = nullptr);

//! the syllables of a recording for the names heard (as many); when it was sung (the pitches
//! follow the names) the names are aligned again by their pitches. reading: the solfège reading
std::vector<Syllable> syllablesOfNames(const std::vector<float>& samples, int sampleRate, AnalysisInfo* info, double minSpacingSecs,
                                       const std::vector<std::string>& names, const std::vector<int>& keyKomas, int middleStep,
                                       SolfegeReading* reading);

//! 16-bit mono WAV, for checking a recording afterwards
bool writeWav(const std::string& path, const std::vector<float>& samples, int sampleRate);
}
