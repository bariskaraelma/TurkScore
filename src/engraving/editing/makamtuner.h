/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Makam: tuning engine. Gives every note the microtonal tuning of its makam, as the Makam plugin
 * (Makam.qml v0.23.2) did, but inside the editing command: the note-entry preview already plays
 * the tuned note, and Ctrl+Z undoes the note and its tuning in one step.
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

#include <map>
#include <optional>
#include <string>
#include <vector>

#include <QString>

namespace mu::engraving {
enum class AccidentalType : unsigned char;
class EngravingItem;
class KeySigEvent;
class MasterScore;
class Note;
class Score;
}

namespace mu::engraving::makam {
// Tunes all pitched notes of the score (Note::tuning, undoable). Call inside a command, before
// it ends (Score::endCmd). Only notes whose tuning changes are written.
void tuneScore(MasterScore* score);

//---------------------------------------------------------
//   Makam: duyum marks. A fingering on a note whose text is a signed number ("+5", "−2",
//   "-3", "±0") makes the note sound that many mandal (1200/72 cents) from the natural of its
//   written note (Segah −2: 2 mandal below Si natural), in place of its makam tuning, as the
//   Makam window counts. It is a hearing edit only: tuneScore keeps the mark invisible (grey on
//   screen, never printed or exported) and one mark per note (the last one put on it).
//   A glide mark "0~−4" (from~to): the note holds its first value for the first third of its
//   length, then glides to the second (Karcığar, Hüzzam: Mi natural down to 4 mandal below).
//   Its tuning is the first value; playback bends the pitch (NoteRenderer, Fluid sounds).
//   A mark ending in ¢ counts in cents instead ("+50¢", "0~−67¢", "±0¢"); each mark keeps its own
//   unit, the Mandal | Sent switch (duyumInCents) only says which unit new marks and the values
//   on screen take (the user, 2026-12-09).
//---------------------------------------------------------

inline constexpr double MANDAL_CENTS = 1200.0 / 72.0;
inline constexpr int DUYUM_MAX = 12;          // mandal
inline constexpr int DUYUM_MAX_CENTS = 200;   // the same range in cents
inline constexpr char16_t CENT_SIGN = 0x00A2; // ¢
inline constexpr double GLIDE_HOLD = 1.0 / 3.0;   // the part of the note held before the glide

struct DuyumMark {
    int from = 0;                // from the natural, in the mark's unit
    std::optional<int> to;       // a glide mark: where it glides to
    bool cents = false;          // the values are cents ("+50¢"), else mandal

    int maxValue() const { return cents ? DUYUM_MAX_CENTS : DUYUM_MAX; }
    double unitCents() const { return cents ? 1.0 : MANDAL_CENTS; }
    double fromCents() const { return from * unitCents(); }
    double toCents() const { return to ? *to * unitCents() : fromCents(); }
};

// The duyum mark an item is, nullopt if it is not one
std::optional<DuyumMark> duyumMark(const EngravingItem* item);
// The mark on a note (the last one), nullopt if it has none
std::optional<DuyumMark> noteDuyumMark(const Note* note);
// The value a duyum mark starts at, in cents from the natural; nullopt if the item is not one
std::optional<double> duyumCents(const EngravingItem* item);
// "+5", "−2", "±0", "0~−4"; in cents "+50¢", "±0¢", "0~−67¢"
QString duyumText(const DuyumMark& mark);
// The mark in the other unit: mandal to cents is exact to a cent (4 → 67¢), cents to mandal the
// nearest mandal (50¢ → 3)
DuyumMark convertDuyum(const DuyumMark& mark, bool toCents);
// Writes a duyum mark's value(s) into the item (a duyum mark), each kept in ±maxValue of its unit.
// Undoable; the caller opens and closes the command.
void setDuyumMark(EngravingItem* item, const DuyumMark& mark);

// What a note sounds now, in mandal from the natural of its written note (Segah of Uşşak −3,
// Eviç +5): from its tuning and accidental, as tuneScore left them
double soundingMandal(const Note* note);

// Makam: the makam values are drawn over the notes on screen (setting makam/showTuning; the
// notation view draws them, never printed)
bool showTuningValues();
void setShowTuningValues(bool show);

// Makam: the Mandal | Sent switch of the Duyum column, shared with the Makam window (setting
// makam/unit: "mandal" or "cent"): the unit of new duyum marks, of the Duyum palette shown and of
// the values on screen
bool duyumInCents();
void setDuyumInCents(bool cents);

//---------------------------------------------------------
//   calibration (Makam window). Values are cents from the written equal-tempered note; the
//   user's values are kept in the app settings and override the defaults.
//---------------------------------------------------------

struct MakamName {
    std::string id;
    QString name;
};

struct PerdeValues {
    std::string perde;   // letter + koma shift, e.g. "B-1" = Si koma bemol (Segah)
    double up = 0.0;     // çıkış
    double down = 0.0;   // iniş
    double stop = 0.0;   // durak
};

struct ScoreMakam {
    std::string id;
    QString name;
    int measureNo = 1;
    QString source;      // başlık, dizek metni, ezgiden tahmin…
};

std::vector<MakamName> allMakams();

// Name, karar and donanım of a makam (for the dizi score, makamdizi.h)
struct MakamBasics {
    std::string id;
    QString name;
    std::string karar;                  // final perde, e.g. "A0", "B-1" (Segah), "F4" (Irak)
    std::vector<std::string> donanim;   // perdes of the donanım it is written with, e.g. { "B-1", "F4" }
};

// false for an unknown makam id
bool makamBasics(const std::string& makamId, MakamBasics& result);
std::vector<PerdeValues> calibration(const std::string& makamId, bool defaults = false);
void setCalibration(const std::string& makamId, const PerdeValues& values);
void resetCalibration(const std::string& makamId);   // empty id: all makams

// Segah while La♯ (yeden) is active, cents from Si
double yedenSegah();
void setYedenSegah(double cents);
double defaultYedenSegah();

QString perdeLabel(const std::string& perde);   // "Si koma bemol"
int perdeAlter(const std::string& perde);       // the ♯ (1) / ♭ (-1) contained in the written note

// The makams of a score, in order, with where each was found
std::vector<ScoreMakam> scoreMakams(MasterScore* score);

// Türk arıza ↑/↓: moves the selected notes one step in the AEU accidental ladder (inside a
// command). Returns false when no pitched note is selected (MuseScore's own pitch-up/down then).
bool turkishStep(Score* score, int direction);
//---------------------------------------------------------
//   Turkish reading of the written notes (used by the SymbTr import, makamsymbtr.h)
//---------------------------------------------------------

// Koma shift of an accidental in AEU (or THM) terms; false for an accidental with no Turkish reading
bool accidentalKomaShift(AccidentalType type, int& koma);
// The AEU accidental of a koma shift (0 natural, ±1 koma, 4 bakiye ♯, -4 bakiye ♭, ±5, ±8); NONE for others
AccidentalType accidentalOfKoma(int koma);
// Koma shift per letter (index "CDEFGAB") of a key signature
std::vector<int> keySigKomas(const KeySigEvent& ke);
// The koma shift the tuner reads for every pitched note: its accidental, a tie, an accidental
// earlier in the measure and voice, the ♯/♭ of its pitch, the donanım
std::map<const Note*, int> readKomas(MasterScore* score);
}
