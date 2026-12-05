/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Makam: analysis of a Bona recording, see bonaanalysis.h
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
#include "bonaanalysis.h"

#include <algorithm>
#include <cctype>
#include <climits>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <utility>

using namespace mu::notation::bona;

namespace {
constexpr double PI = 3.14159265358979323846;

constexpr double FRAME_HOP_SECS = 0.010;      // one frame every 10 ms
constexpr int FRAME_WINDOW_HOPS = 3;          // each frame looks at 30 ms
constexpr double MIN_F0 = 70.0;               // voice range for the voicing test
constexpr double MAX_F0 = 800.0;
constexpr float VOICED_CORRELATION = 0.5f;    // periodicity of a voiced frame
constexpr float PITCH_PEAK_SHARE = 0.85f;     // the period: the first peak this near the best one
constexpr double TWELFTH_SEMIS = 19.02;       // the third harmonic: an octave and a fifth
constexpr double TWELFTH_TOLERANCE_SEMIS = 1.0;
constexpr int MIN_PITCH_FRAMES = 3;           // a syllable's pitch from at least this many frames
constexpr double PITCH_STEP_SEMIS = 0.8;      // legato: a step of the pitch between steady stretches
constexpr double STEADY_SEMIS = 0.7;          // a steady stretch stays within this
constexpr int PITCH_STEP_FRAMES = 6;          // the stretches on both sides, 60 ms
constexpr int BRIDGE_FRAMES = 5;              // a gap of up to 50 ms does not split a syllable (s, f are longer)
constexpr int MIN_SYLLABLE_FRAMES = 6;        // a syllable is at least 60 ms long
constexpr float TAIL_BELOW_PEAK_DB = 14.f;    // a piece this much below the loudest syllables is a tail

// Syllables inside a run of voice (legato: do-re-mi): a dip of the loudness at the consonant
constexpr float DIP_DB = 5.f;                 // a deep dip is a consonant by itself (l: 5.9 dB)
constexpr float SOFT_DIP_DB = 1.5f;           // a shallow one (d, r, m) with a change of colour
constexpr float WEAK_DIP_DB = 0.8f;           // the weakest dip taken to reach the number of names heard
constexpr float NOVELTY = 20.f;               // MFCC distance of the 40 ms before and after
constexpr int NOVELTY_FRAMES = 4;
constexpr int NOVELTY_REACH_FRAMES = 5;       // the change of colour is this near the dip
constexpr int DIP_REACH_FRAMES = 15;          // the loudness on both sides, within 150 ms
constexpr int DIP_EDGE_FRAMES = 5;
constexpr int DIP_LOWEST_FRAMES = 12;         // a dip is the lowest point within 120 ms (one consonant, one dip)
constexpr int NOTE_LOWEST_FRAMES = 8;         // … for the alignment pieces, farther than 80 ms only among
                                              // the frames of its own pitch (Kayıt (6): the dip before a
                                              // 32nd, mi' 0.12 s, was hidden by the r of the re after it)
constexpr double LEGATO_ONSET_SECS = 0.04;    // the vowel (the beat) is heard this long after the dip of its consonant

// MFCC
constexpr double MFCC_WINDOW_SECS = 0.025;
constexpr int MEL_BANDS = 26;
constexpr double MEL_LOW_HZ = 100.0;
constexpr double MEL_HIGH_HZ = 7000.0;
constexpr double PRE_EMPHASIS = 0.97;

// Hiss (s, f): unvoiced, much of its sound above 3 kHz, many sign changes
constexpr double HISS_LOW_HZ = 3000.0;
constexpr float HISS_RATIO_DB = -12.f;
constexpr float HISS_ZERO_CROSSINGS = 0.12f;
constexpr float HISS_ABOVE_NOISE_DB = 8.f;
constexpr int HISS_REACH_FRAMES = 20;         // looked for in the 200 ms before the voice

constexpr double TEACH_JOIN_SECS = 0.15;      // teaching: pieces this near are one syllable

float percentile(std::vector<float> values, double p)
{
    if (values.empty()) {
        return 0.f;
    }
    const size_t k = std::min(values.size() - 1, static_cast<size_t>(p * (values.size() - 1)));
    std::nth_element(values.begin(), values.begin() + k, values.end());
    return values[k];
}

//! the highest normalized autocorrelation in the voice range, 0..1; pitchLag: the period in
//! samples (the shortest lag nearly as periodic as the best, so that not an octave too low), 0 if none
float periodicity(const float* x, int n, int minLag, int maxLag, double* pitchLag = nullptr)
{
    std::vector<double> prefix(n + 1, 0.0);   // running sum of squares
    for (int i = 0; i < n; ++i) {
        prefix[i + 1] = prefix[i] + double(x[i]) * x[i];
    }

    const int last = std::min(maxLag, n - 2);
    std::vector<float> r(std::max(0, last + 2), 0.f);
    float best = 0.f;
    for (int lag = minLag; lag <= last; ++lag) {
        double sum = 0.0;
        for (int i = 0; i + lag < n; ++i) {
            sum += double(x[i]) * x[i + lag];
        }
        const double e1 = prefix[n - lag];
        const double e2 = prefix[n] - prefix[lag];
        if (e1 <= 0.0 || e2 <= 0.0) {
            continue;
        }
        r[lag] = static_cast<float>(sum / std::sqrt(e1 * e2));
        best = std::max(best, r[lag]);
    }

    if (pitchLag) {
        *pitchLag = 0.0;
        for (int lag = minLag + 1; lag < last && best >= VOICED_CORRELATION; ++lag) {
            if (r[lag] >= PITCH_PEAK_SHARE * best && r[lag] >= r[lag - 1] && r[lag] >= r[lag + 1]) {
                // the peak between the lags (parabola)
                const double a = r[lag - 1];
                const double b = r[lag];
                const double c = r[lag + 1];
                const double d = a - 2.0 * b + c;
                *pitchLag = lag + (d < 0.0 ? 0.5 * (a - c) / d : 0.0);
                break;
            }
        }
    }
    return best;
}

//! in-place radix-2 FFT, size a power of two
void fft(std::vector<std::complex<double> >& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(a[i], a[j]);
        }
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        const double angle = -2.0 * PI / static_cast<double>(len);
        const std::complex<double> wlen(std::cos(angle), std::sin(angle));
        for (size_t i = 0; i < n; i += len) {
            std::complex<double> w(1.0, 0.0);
            for (size_t j = 0; j < len / 2; ++j) {
                const std::complex<double> u = a[i + j];
                const std::complex<double> v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
}

//! sound colour and hiss of every frame
struct FrameFeatures {
    std::vector<std::vector<float> > mfcc;   // c1..c12
    std::vector<float> hissRatioDb;          // sound above 3 kHz against all, in dB
    std::vector<float> zeroCrossings;        // share of the samples where the sign changes
};

FrameFeatures frameFeatures(const std::vector<float>& samples, int sampleRate, int hop, int frameCount)
{
    FrameFeatures features;
    const int window = static_cast<int>(sampleRate * MFCC_WINDOW_SECS);
    int nfft = 1;
    while (nfft < window) {
        nfft <<= 1;
    }
    const int bins = nfft / 2 + 1;

    // Hamming window, mel filters (triangles), DCT
    std::vector<double> hamming(window);
    for (int i = 0; i < window; ++i) {
        hamming[i] = 0.54 - 0.46 * std::cos(2.0 * PI * i / (window - 1));
    }
    auto toMel = [](double hz) { return 2595.0 * std::log10(1.0 + hz / 700.0); };
    auto fromMel = [](double mel) { return 700.0 * (std::pow(10.0, mel / 2595.0) - 1.0); };
    const double highHz = std::min(MEL_HIGH_HZ, sampleRate / 2.0 - 100.0);
    std::vector<int> edges(MEL_BANDS + 2);
    for (int i = 0; i < MEL_BANDS + 2; ++i) {
        const double mel = toMel(MEL_LOW_HZ) + (toMel(highHz) - toMel(MEL_LOW_HZ)) * i / (MEL_BANDS + 1);
        edges[i] = static_cast<int>(std::floor((nfft + 1) * fromMel(mel) / sampleRate));
    }
    std::vector<std::vector<double> > filters(MEL_BANDS, std::vector<double>(bins, 0.0));
    for (int b = 0; b < MEL_BANDS; ++b) {
        const int lo = edges[b], mid = edges[b + 1], hi = edges[b + 2];
        for (int k = lo; k < mid && k < bins; ++k) {
            filters[b][k] = double(k - lo) / std::max(1, mid - lo);
        }
        for (int k = mid; k < hi && k < bins; ++k) {
            filters[b][k] = double(hi - k) / std::max(1, hi - mid);
        }
    }
    const int hissBin = static_cast<int>(std::ceil(HISS_LOW_HZ * nfft / sampleRate));

    features.mfcc.assign(frameCount, std::vector<float>(MFCC_COUNT, 0.f));
    features.hissRatioDb.assign(frameCount, -100.f);
    features.zeroCrossings.assign(frameCount, 0.f);

    std::vector<double> frame(window);
    std::vector<std::complex<double> > plain(nfft), emphasized(nfft);
    std::vector<double> logMel(MEL_BANDS);
    for (int f = 0; f < frameCount; ++f) {
        const size_t at = static_cast<size_t>(f) * hop;
        if (at + window > samples.size()) {
            break;
        }
        double mean = 0.0;
        for (int i = 0; i < window; ++i) {
            mean += samples[at + i];
        }
        mean /= window;
        for (int i = 0; i < window; ++i) {
            frame[i] = samples[at + i] - mean;
        }

        int crossings = 0;
        for (int i = 1; i < window; ++i) {
            crossings += (frame[i] >= 0.0) != (frame[i - 1] >= 0.0);
        }
        features.zeroCrossings[f] = static_cast<float>(crossings) / window;

        std::fill(plain.begin(), plain.end(), std::complex<double>());
        std::fill(emphasized.begin(), emphasized.end(), std::complex<double>());
        for (int i = 0; i < window; ++i) {
            plain[i] = frame[i] * hamming[i];
            emphasized[i] = (i == 0 ? frame[0] : frame[i] - PRE_EMPHASIS * frame[i - 1]) * hamming[i];
        }
        fft(plain);
        fft(emphasized);

        double total = 0.0, high = 0.0;
        for (int k = 0; k < bins; ++k) {
            const double p = std::norm(plain[k]);
            total += p;
            if (k >= hissBin) {
                high += p;
            }
        }
        features.hissRatioDb[f] = static_cast<float>(10.0 * std::log10((high + 1e-12) / (total + 1e-12)));

        for (int b = 0; b < MEL_BANDS; ++b) {
            double sum = 0.0;
            for (int k = 0; k < bins; ++k) {
                if (filters[b][k] > 0.0) {
                    sum += filters[b][k] * std::norm(emphasized[k]);
                }
            }
            logMel[b] = std::log(sum + 1e-10);
        }
        for (int c = 1; c <= MFCC_COUNT; ++c) {
            double sum = 0.0;
            for (int b = 0; b < MEL_BANDS; ++b) {
                sum += logMel[b] * std::cos(PI / MEL_BANDS * c * (b + 0.5));
            }
            features.mfcc[f][c - 1] = static_cast<float>(sum);
        }
    }
    return features;
}

float distance(const std::vector<float>& a, const std::vector<float>& b)
{
    double sum = 0.0;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        const double d = double(a[i]) - b[i];
        sum += d * d;
    }
    return static_cast<float>(std::sqrt(sum));
}
}

std::vector<Syllable> mu::notation::bona::findSyllables(const std::vector<float>& samples, int sampleRate, AnalysisInfo* info,
                                                        double minSpacingSecs, int wantedCount, bool fine)
{
    std::vector<Syllable> result;

    const int hop = static_cast<int>(sampleRate * FRAME_HOP_SECS);
    const int window = hop * FRAME_WINDOW_HOPS;
    if (hop <= 0 || static_cast<int>(samples.size()) < window * 2) {
        return result;
    }
    const int frameCount = (static_cast<int>(samples.size()) - window) / hop + 1;

    // Loudness of each frame (DC removed), in dB
    std::vector<float> db(frameCount);
    std::vector<float> frame(window);
    for (int f = 0; f < frameCount; ++f) {
        const float* x = samples.data() + static_cast<size_t>(f) * hop;
        double mean = 0.0;
        for (int i = 0; i < window; ++i) {
            mean += x[i];
        }
        mean /= window;
        double energy = 0.0;
        for (int i = 0; i < window; ++i) {
            const double v = x[i] - mean;
            energy += v * v;
        }
        db[f] = static_cast<float>(10.0 * std::log10(energy / window + 1e-12));
    }

    // Smoothed over three frames
    std::vector<float> smooth(frameCount);
    for (int f = 0; f < frameCount; ++f) {
        const int a = std::max(0, f - 1);
        const int b = std::min(frameCount - 1, f + 1);
        float sum = 0.f;
        for (int i = a; i <= b; ++i) {
            sum += db[i];
        }
        smooth[f] = sum / float(b - a + 1);
    }

    const float noiseDb = percentile(db, 0.10);
    const float peakDb = percentile(db, 0.99);
    const float thresholdDb = std::max(noiseDb + 12.f, peakDb - 30.f);
    if (info) {
        info->noiseDb = noiseDb;
        info->peakDb = peakDb;
        info->thresholdDb = thresholdDb;
    }
    if (peakDb - noiseDb < 15.f) {
        return result;   // only silence (or only noise)
    }

    // Sound: loud enough and voiced (a click or a hiss is not)
    const int minLag = std::max(2, static_cast<int>(sampleRate / MAX_F0));
    const int maxLag = static_cast<int>(sampleRate / MIN_F0);
    std::vector<char> sound(frameCount, 0);
    std::vector<float> pitch(frameCount, 0.f);   // MIDI note of each voiced frame
    for (int f = 0; f < frameCount; ++f) {
        if (smooth[f] < thresholdDb) {
            continue;
        }
        const float* x = samples.data() + static_cast<size_t>(f) * hop;
        double mean = 0.0;
        for (int i = 0; i < window; ++i) {
            mean += x[i];
        }
        mean /= window;
        for (int i = 0; i < window; ++i) {
            frame[i] = static_cast<float>(x[i] - mean);
        }
        double lag = 0.0;
        sound[f] = periodicity(frame.data(), window, minLag, maxLag, &lag) >= VOICED_CORRELATION;
        if (sound[f] && lag > 0.0) {
            pitch[f] = static_cast<float>(69.0 + 12.0 * std::log2(sampleRate / lag / 440.0));
        }
    }

    // Short gaps do not split a syllable
    for (int f = 0; f < frameCount;) {
        if (sound[f]) {
            ++f;
            continue;
        }
        int g = f;
        while (g < frameCount && !sound[g]) {
            ++g;
        }
        if (f > 0 && g < frameCount && g - f <= BRIDGE_FRAMES) {
            std::fill(sound.begin() + f, sound.begin() + g, 1);
        }
        f = g;
    }

    const FrameFeatures features = frameFeatures(samples, sampleRate, hop, frameCount);

    // Change of sound colour: the MFCC of the 40 ms before against the 40 ms after
    std::vector<float> novelty(frameCount, 0.f);
    for (int f = NOVELTY_FRAMES; f + NOVELTY_FRAMES < frameCount; ++f) {
        std::vector<float> before(MFCC_COUNT, 0.f), after(MFCC_COUNT, 0.f);
        for (int k = 1; k <= NOVELTY_FRAMES; ++k) {
            for (int c = 0; c < MFCC_COUNT; ++c) {
                before[c] += features.mfcc[f - k][c] / NOVELTY_FRAMES;
                after[c] += features.mfcc[f + k][c] / NOVELTY_FRAMES;
            }
        }
        novelty[f] = distance(before, after);
    }

    // Hiss: not voiced, above the silence, high and noisy
    std::vector<char> hiss(frameCount, 0);
    for (int f = 0; f < frameCount; ++f) {
        hiss[f] = !sound[f] && db[f] > noiseDb + HISS_ABOVE_NOISE_DB && features.hissRatioDb[f] > HISS_RATIO_DB
                  && features.zeroCrossings[f] >= HISS_ZERO_CROSSINGS;
    }

    auto frameTime = [&](int f) {
        return (static_cast<double>(f) * hop + window / 2.0) / sampleRate;
    };
    const int minSpacing = std::max(MIN_SYLLABLE_FRAMES, static_cast<int>(std::lround(minSpacingSecs / FRAME_HOP_SECS)));

    // Runs of sound, and in each the dips of the loudness that may be consonants (legato syllables)
    struct Dip {
        int frame = 0;
        float score = 0.f;     // the depth, more with a change of colour
        bool strong = false;   // deep enough (or with a change of colour) to be a consonant by itself
    };
    struct Run {
        int start = 0;
        int end = 0;              // one past the last sound frame
        std::vector<Dip> dips;    // the candidates, the strongest first
        std::vector<int> onsets;  // the start and the dips taken, in order
    };
    std::vector<Run> runs;
    for (int f = 0; f < frameCount;) {
        if (!sound[f]) {
            ++f;
            continue;
        }
        Run run;
        run.start = f;
        while (f < frameCount && sound[f]) {
            ++f;
        }
        run.end = f;
        if (run.end - run.start < MIN_SYLLABLE_FRAMES) {
            continue;
        }
#ifdef BONA_DEBUG
        std::printf("  run %.2f - %.2f\n", frameTime(run.start), frameTime(run.end - 1));
#endif
        const int start = run.start;
        const int end = run.end;
        for (int i = start + DIP_EDGE_FRAMES; i < end - DIP_EDGE_FRAMES; ++i) {
            auto lowestWithin = [&](int reach, bool ownNote) {
                for (int j = std::max(start, i - reach); j <= std::min(end - 1, i + reach); ++j) {
                    if (!(smooth[j] > smooth[i] || (smooth[j] == smooth[i] && j >= i))
                        && !(ownNote && std::abs(j - i) > NOTE_LOWEST_FRAMES
                             && (pitch[j] <= 0.f || std::abs(pitch[j] - pitch[i]) >= PITCH_STEP_SEMIS))) {
                        return false;
                    }
                }
                return true;
            };
            if (!lowestWithin(DIP_LOWEST_FRAMES, fine && pitch[i] > 0.f)) {
                continue;   // not the lowest point of its consonant
            }
            float leftMax = smooth[i];
            for (int j = std::max(start, i - DIP_REACH_FRAMES); j < i; ++j) {
                leftMax = std::max(leftMax, smooth[j]);
            }
            float rightMax = smooth[i];
            for (int j = i + 1; j <= std::min(end - 1, i + DIP_REACH_FRAMES); ++j) {
                rightMax = std::max(rightMax, smooth[j]);
            }
            const float depth = std::min(leftMax, rightMax) - smooth[i];
            float change = 0.f;
            for (int j = std::max(0, i - NOVELTY_REACH_FRAMES); j <= std::min(frameCount - 1, i + NOVELTY_REACH_FRAMES); ++j) {
                change = std::max(change, novelty[j]);
            }
#ifdef BONA_DEBUG
            if (depth >= 1.f) {
                std::printf("    dip %.2f depth %.1f change %.1f\n", frameTime(i), depth, change);
            }
#endif
            if (depth >= WEAK_DIP_DB) {
                const bool coloured = change >= NOVELTY;
                run.dips.push_back({ i, depth + (coloured ? DIP_DB : 0.f), depth >= DIP_DB || (depth >= SOFT_DIP_DB && coloured) });
            }
        }

        // Sung legato: a step of the pitch between two steady stretches
        std::vector<double> step(frameCount, 0.0);
        auto stretch = [&](int a, int b, double& median) {
            std::vector<float> values;
            for (int j = a; j < b; ++j) {
                if (pitch[j] > 0.f) {
                    values.push_back(pitch[j]);
                }
            }
            if (static_cast<int>(values.size()) < (b - a) * 2 / 3) {
                return false;
            }
            median = percentile(values, 0.5);
            return percentile(values, 0.8) - percentile(values, 0.2) <= STEADY_SEMIS;
        };
        for (int i = start + PITCH_STEP_FRAMES; i + PITCH_STEP_FRAMES < end; ++i) {
            double before = 0.0;
            double after = 0.0;
            if (stretch(i - PITCH_STEP_FRAMES, i, before) && stretch(i + 1, i + 1 + PITCH_STEP_FRAMES, after)) {
                step[i] = std::abs(after - before);
            }
        }
        for (int i = start + PITCH_STEP_FRAMES; i + PITCH_STEP_FRAMES < end; ++i) {
            bool highest = step[i] >= PITCH_STEP_SEMIS;
            for (int j = std::max(start, i - DIP_EDGE_FRAMES); highest && j <= std::min(end - 1, i + DIP_EDGE_FRAMES); ++j) {
                highest = step[j] < step[i] || (step[j] == step[i] && j >= i);
            }
            if (highest) {
#ifdef BONA_DEBUG
                std::printf("    pitch step %.2f %.1f semitones\n", frameTime(i), step[i]);
#endif
                // never strong by itself: speech glides too; taken toward the number of names (and in the finer
                // segmentation of a sung recording)
                run.dips.push_back({ i, static_cast<float>(2.0 * step[i]), false });
            }
        }

        std::sort(run.dips.begin(), run.dips.end(), [](const Dip& a, const Dip& b) { return a.score > b.score; });
        run.onsets.push_back(start);
        runs.push_back(run);
    }

    // A dip can be taken at least spacing from the others and near enough to the ends of the run
    auto canTake = [](const Run& run, int frame, int spacing) {
        const int edge = spacing * 7 / 10;
        if (frame - run.start < edge || run.end - frame < edge) {
            return false;
        }
        for (size_t k = 1; k < run.onsets.size(); ++k) {
            if (std::abs(frame - run.onsets[k]) < spacing) {
                return false;
            }
        }
        return true;
    };
    auto take = [](Run& run, int frame) {
        run.onsets.insert(std::upper_bound(run.onsets.begin() + 1, run.onsets.end(), frame), frame);
    };

    // The strong dips, the deepest first
    for (Run& run : runs) {
        for (const Dip& dip : run.dips) {
            if (dip.strong && canTake(run, dip.frame, minSpacing)) {
                take(run, dip.frame);
            }
        }
    }

    // The syllables of the runs
    auto build = [&]() {
        std::vector<Syllable> syllables;
        for (const Run& run : runs) {
            const std::vector<int>& onsets = run.onsets;
            for (size_t k = 0; k < onsets.size(); ++k) {
                const int a = onsets[k];
                const int b = k + 1 < onsets.size() ? onsets[k + 1] : run.end;
                Syllable s;
                s.onset = frameTime(a) + (k > 0 ? LEGATO_ONSET_SECS : 0.0);
                s.end = k + 1 < onsets.size() ? frameTime(b) + LEGATO_ONSET_SECS : frameTime(run.end - 1);
                s.peakDb = *std::max_element(db.begin() + a, db.begin() + b);
                if (k > 0) {
                    // the lowest point near the onset against the loudness on both sides
                    int low = a;
                    for (int j = std::max(run.start, a - DIP_EDGE_FRAMES); j <= std::min(run.end - 1, a + DIP_EDGE_FRAMES); ++j) {
                        low = smooth[j] < smooth[low] ? j : low;
                    }
                    float leftMax = smooth[low];
                    for (int j = std::max(run.start, low - DIP_REACH_FRAMES); j < low; ++j) {
                        leftMax = std::max(leftMax, smooth[j]);
                    }
                    float rightMax = smooth[low];
                    for (int j = low + 1; j <= std::min(run.end - 1, low + DIP_REACH_FRAMES); ++j) {
                        rightMax = std::max(rightMax, smooth[j]);
                    }
                    s.onsetDipDb = std::min(leftMax, rightMax) - smooth[low];
                }

                // the vowel: the middle half
                const int quarter = (b - a) / 4;
                const int va = b - a >= 4 ? a + quarter : a;
                const int vb = b - a >= 4 ? b - quarter : b;
                s.vowel.assign(MFCC_COUNT, 0.f);
                for (int i = va; i < vb; ++i) {
                    for (int c = 0; c < MFCC_COUNT; ++c) {
                        s.vowel[c] += features.mfcc[i][c] / float(vb - va);
                    }
                }

                // the pitch of the vowel
                std::vector<float> pitches;
                for (int i = va; i < vb; ++i) {
                    if (pitch[i] > 0.f) {
                        pitches.push_back(pitch[i]);
                    }
                }
                if (static_cast<int>(pitches.size()) >= MIN_PITCH_FRAMES) {
                    s.pitch = percentile(pitches, 0.5);
                    s.pitchSpread = percentile(pitches, 0.8) - percentile(pitches, 0.2);
                }

                // a hiss just before the voice (only before a run: inside it the voice goes on)
                if (k == 0) {
                    for (int i = std::max(0, a - HISS_REACH_FRAMES); i < a; ++i) {
                        s.fricationFrames += hiss[i];
                    }
                }

                // much softer than the syllables: the fading tail of the syllable before
                // (for the alignment not after a silence: a count said softly, Kayıt (6) "la ki üç")
                if (s.peakDb < peakDb - TAIL_BELOW_PEAK_DB && !(fine && k == 0 && !syllables.empty())) {
                    if (!syllables.empty()) {
                        syllables.back().end = s.end;
                    }
                    continue;
                }
                syllables.push_back(s);
            }
        }
        return syllables;
    };
    result = build();

    // Toward the number of names heard: one dip more (a weaker one, a little closer) or one less
    // (the weakest taken) at a time
    const int closeSpacing = std::max(MIN_SYLLABLE_FRAMES, minSpacing * 6 / 10);
    for (int step = 0; wantedCount > 0 && step < 500 && static_cast<int>(result.size()) != wantedCount; ++step) {
        Run* bestRun = nullptr;
        const Dip* best = nullptr;
        if (static_cast<int>(result.size()) < wantedCount) {
            for (Run& run : runs) {
                for (const Dip& dip : run.dips) {
                    const bool taken = std::find(run.onsets.begin(), run.onsets.end(), dip.frame) != run.onsets.end();
                    if (!taken && canTake(run, dip.frame, closeSpacing) && (!best || dip.score > best->score)) {
                        best = &dip;
                        bestRun = &run;
                    }
                }
            }
            if (!best) {
                break;
            }
            take(*bestRun, best->frame);
        } else {
            for (Run& run : runs) {
                for (const Dip& dip : run.dips) {
                    const bool taken = std::find(run.onsets.begin() + 1, run.onsets.end(), dip.frame) != run.onsets.end();
                    if (taken && (!best || dip.score < best->score)) {
                        best = &dip;
                        bestRun = &run;
                    }
                }
            }
            if (!best) {
                break;
            }
            bestRun->onsets.erase(std::find(bestRun->onsets.begin() + 1, bestRun->onsets.end(), best->frame));
        }
        result = build();
    }

    // A syllable read an octave and a fifth above the one next to it: the third harmonic, strong
    // in the "o" of do (Kayıt (6): do read 70.9 between pieces of 52); an octave may be sung
    for (size_t k = 0; k < result.size(); ++k) {
        for (size_t other : { k - 1, k + 1 }) {
            if (other < result.size() && result[k].pitch > 0.f && result[other].pitch > 0.f
                && std::abs(result[k].pitch - result[other].pitch - TWELFTH_SEMIS) <= TWELFTH_TOLERANCE_SEMIS) {
                result[k].pitch -= static_cast<float>(TWELFTH_SEMIS);
                break;
            }
        }
    }

    return result;
}

const std::vector<std::string>& mu::notation::bona::syllableNames()
{
    static const std::vector<std::string> names { "do", "re", "mi", "fa", "sol", "la", "si" };
    return names;
}

int mu::notation::bona::syllableDegree(const std::string& name)
{
    const std::vector<std::string>& names = syllableNames();
    const auto it = std::find(names.begin(), names.end(), name);
    return it == names.end() ? -1 : static_cast<int>(it - names.begin());
}

bool mu::notation::bona::isFricativeSyllable(const std::string& name)
{
    return name == "sol" || name == "si" || name == "fa";
}

bool mu::notation::bona::isRestName(const std::string& name)
{
    return name == REST_NAME;
}

bool mu::notation::bona::isHoldName(const std::string& name)
{
    return name == HOLD_NAME;
}

bool mu::notation::bona::trainModel(const std::vector<Syllable>& syllables, SyllableModel& model, std::string& message)
{
    const std::vector<std::string>& names = syllableNames();
    const size_t count = names.size();

    // Said one by one: pieces of one syllable (a short break in its voice) are joined, the
    // nearest first, down to a whole number of rounds
    std::vector<Syllable> joined = syllables;
    while (joined.size() > count && joined.size() % count != 0) {
        size_t nearest = 0;
        for (size_t i = 1; i + 1 < joined.size(); ++i) {
            if (joined[i + 1].onset - joined[i].end < joined[nearest + 1].onset - joined[nearest].end) {
                nearest = i;
            }
        }
        if (joined[nearest + 1].onset - joined[nearest].end > TEACH_JOIN_SECS) {
            break;
        }
        const double firstLength = joined[nearest].end - joined[nearest].onset;
        const double secondLength = joined[nearest + 1].end - joined[nearest + 1].onset;
        if (secondLength > firstLength) {
            joined[nearest].vowel = joined[nearest + 1].vowel;   // the vowel is in the longer piece
        }
        joined[nearest].end = joined[nearest + 1].end;
        joined[nearest].peakDb = std::max(joined[nearest].peakDb, joined[nearest + 1].peakDb);
        joined.erase(joined.begin() + nearest + 1);
    }
    const std::vector<Syllable>& taught = joined;

    if (taught.empty() || taught.size() % count != 0) {
        message = "Kayıtta " + std::to_string(taught.size()) + " hece bulundu, " + std::to_string(count)
                  + " (ya da katları) bekleniyordu. Heceleri ayrı ayrı, aralarında kısa bir sessizlikle söyleyip yeniden deneyin.";
        return false;
    }

    SyllableModel trained;
    int fricativeMin = INT_MAX;
    int otherMax = 0;
    for (size_t i = 0; i < taught.size(); ++i) {
        const std::string& name = names[i % count];
        trained.templates.push_back({ name, taught[i].vowel });
        if (isFricativeSyllable(name)) {
            fricativeMin = std::min(fricativeMin, taught[i].fricationFrames);
        } else {
            otherMax = std::max(otherMax, taught[i].fricationFrames);
        }
    }

    message = std::to_string(taught.size()) + " hece öğrenildi.";
    if (fricativeMin > otherMax) {
        trained.fricationThreshold = otherMax + std::max(1, (fricativeMin - otherMax + 1) / 2);
    } else {
        trained.fricationThreshold = SyllableModel().fricationThreshold;
        message += " Sol, si, fa'daki s ile f ayrı duyulmadı; onları daha belirgin söyleyip yeniden öğretebilirsiniz.";
    }
    model = trained;
    return true;
}

std::string mu::notation::bona::recognize(const Syllable& syllable, const SyllableModel& model)
{
    if (model.empty() || syllable.vowel.empty()) {
        return {};
    }
    const bool fricative = syllable.fricationFrames >= model.fricationThreshold;
    const SyllableTemplate* best = nullptr;
    float bestDistance = 0.f;
    for (int pass = 0; pass < 2 && !best; ++pass) {
        for (const SyllableTemplate& t : model.templates) {
            if (pass == 0 && isFricativeSyllable(t.name) != fricative) {
                continue;   // the hiss decides between do/sol, mi/si, la/fa
            }
            const float d = distance(syllable.vowel, t.vowel);
            if (!best || d < bestDistance) {
                best = &t;
                bestDistance = d;
            }
        }
    }
    return best ? best->name : std::string();
}

// "1;<threshold>;do:<v1>,<v2>,…;re:…", the values in thousandths (independent of the locale)
std::string mu::notation::bona::serializeModel(const SyllableModel& model)
{
    std::string text = "1;" + std::to_string(model.fricationThreshold);
    for (const SyllableTemplate& t : model.templates) {
        text += ";" + t.name + ":";
        for (size_t i = 0; i < t.vowel.size(); ++i) {
            text += (i ? "," : "") + std::to_string(std::lround(t.vowel[i] * 1000.0));
        }
    }
    return text;
}

bool mu::notation::bona::parseModel(const std::string& text, SyllableModel& model)
{
    std::vector<std::string> parts;
    size_t from = 0;
    while (from <= text.size()) {
        const size_t to = std::min(text.find(';', from), text.size());
        parts.push_back(text.substr(from, to - from));
        from = to + 1;
    }
    if (parts.size() < 3 || parts[0] != "1") {
        return false;
    }

    SyllableModel parsed;
    parsed.fricationThreshold = std::atoi(parts[1].c_str());
    for (size_t p = 2; p < parts.size(); ++p) {
        const size_t colon = parts[p].find(':');
        if (colon == std::string::npos) {
            return false;
        }
        SyllableTemplate t;
        t.name = parts[p].substr(0, colon);
        if (syllableDegree(t.name) < 0) {
            return false;
        }
        size_t at = colon + 1;
        while (at < parts[p].size()) {
            const size_t comma = std::min(parts[p].find(',', at), parts[p].size());
            t.vowel.push_back(static_cast<float>(std::atol(parts[p].substr(at, comma - at).c_str()) / 1000.0));
            at = comma + 1;
        }
        if (t.vowel.size() != MFCC_COUNT) {
            return false;
        }
        parsed.templates.push_back(t);
    }
    model = parsed;
    return true;
}

double mu::notation::bona::alignmentOffset(const std::vector<TimedSpan>& spans, int gridTicks, double* strength)
{
    if (strength) {
        *strength = 0.0;
    }
    if (gridTicks <= 0) {
        return 0.0;
    }
    // The onsets as angles on the circle of one grid unit: their mean is the steady offset
    double sumCos = 0.0, sumSin = 0.0;
    int count = 0;
    for (const TimedSpan& span : spans) {
        if (span.onset < -gridTicks / 2.0) {
            continue;   // during the count-in
        }
        const double angle = 2.0 * PI * span.onset / gridTicks;
        sumCos += std::cos(angle);
        sumSin += std::sin(angle);
        ++count;
    }
    if (count < 3) {
        return 0.0;
    }
    const double agreement = std::sqrt(sumCos * sumCos + sumSin * sumSin) / count;
    if (strength) {
        *strength = agreement;
    }
    if (agreement < 0.5) {
        return 0.0;   // scattered: no steady offset
    }
    const double offset = std::atan2(sumSin, sumCos) / (2.0 * PI) * gridTicks;
    return std::clamp(offset, -0.4 * gridTicks, 0.4 * gridTicks);
}

std::vector<QuantizedNote> mu::notation::bona::quantize(const std::vector<TimedSpan>& spans, int gridTicks)
{
    std::vector<QuantizedNote> notes;
    if (gridTicks <= 0) {
        return notes;
    }

    std::vector<int> ends;
    for (size_t index = 0; index < spans.size(); ++index) {
        const TimedSpan& span = spans[index];
        const int tick = static_cast<int>(std::lround(span.onset / gridTicks)) * gridTicks;
        if (tick < 0) {
            continue;   // sung before the passage (during the count-in)
        }
        // the end leans to the longer value: a held syllable often fades a little early
        int end = static_cast<int>(std::lround(span.end / gridTicks + 0.25)) * gridTicks;
        end = std::max(end, tick + gridTicks);

        if (!notes.empty() && tick <= notes.back().tick) {
            ends.back() = std::max(ends.back(), end);   // on the same grid point: one note
            continue;
        }
        notes.push_back({ tick, 0, static_cast<int>(index) });
        ends.push_back(end);
    }

    for (size_t i = 0; i < notes.size(); ++i) {
        int end = ends[i];
        if (i + 1 < notes.size()) {
            const int next = notes[i + 1].tick;
            if (next - end < gridTicks) {
                end = next;   // legato up to the next note; a shorter gap is no rest
            }
        }
        notes[i].duration = end - notes[i].tick;
    }

    return notes;
}

namespace {
//! a word in plain lower-case letters: Turkish and accented letters as their base letter
std::string plainWord(const std::string& word)
{
    std::string out;
    for (size_t i = 0; i < word.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(word[i]);
        if (c < 0x80) {
            out += static_cast<char>(std::tolower(c));
            continue;
        }
        const unsigned char d = i + 1 < word.size() ? static_cast<unsigned char>(word[i + 1]) : 0;
        char base = 0;
        if (c == 0xC4 && (d == 0xB0 || d == 0xB1)) {
            base = 'i';                                     // İ ı
        } else if (c == 0xC4 && (d == 0x9E || d == 0x9F)) {
            base = 'g';                                     // Ğ ğ
        } else if (c == 0xC5 && (d == 0x9E || d == 0x9F)) {
            base = 's';                                     // Ş ş
        } else if (c == 0xC3) {
            if (d == 0x96 || d == 0xB6 || (d >= 0xB2 && d <= 0xB5) || (d >= 0x92 && d <= 0x95)) {
                base = 'o';                                 // Ö ö ò ó ô õ
            } else if ((d >= 0x88 && d <= 0x8B) || (d >= 0xA8 && d <= 0xAB)) {
                base = 'e';                                 // È É Ê Ë è é ê ë
            } else if ((d >= 0x80 && d <= 0x85) || (d >= 0xA0 && d <= 0xA5)) {
                base = 'a';                                 // À … å
            } else if ((d >= 0x8C && d <= 0x8F) || (d >= 0xAC && d <= 0xAF)) {
                base = 'i';                                 // Ì … ï
            } else if (d == 0x9C || d == 0xBC || (d >= 0x99 && d <= 0x9B) || (d >= 0xB9 && d <= 0xBB)) {
                base = 'u';                                 // Ü ü ù ú û
            } else if (d == 0x87 || d == 0xA7) {
                base = 'c';                                 // Ç ç
            }
        }
        if (base) {
            out += base;
        }
        // the rest of a multi-byte letter
        while (i + 1 < word.size() && (static_cast<unsigned char>(word[i + 1]) & 0xC0) == 0x80) {
            ++i;
        }
    }
    return out;
}

//! words the speech recognition writes for a name
const std::vector<std::pair<std::string, std::string> >& nameSpellings()
{
    static const std::vector<std::pair<std::string, std::string> > spellings {
        { "to", "do" }, { "tu", "do" }, { "doh", "do" }, { "du", "do" },
        { "ray", "re" }, { "rey", "re" }, { "rei", "re" },
        { "me", "mi" }, { "mii", "mi" },
        { "fah", "fa" },
        { "so", "sol" }, { "sole", "sol" }, { "soul", "sol" }, { "sool", "sol" },
        { "lah", "la" }, { "da", "la" },   // Kayıt (4): "do si da do" for "do si la do"
        { "ti", "si" }, { "sii", "si" },
        { "es", REST_NAME }, { "ez", REST_NAME }, { "sus", REST_NAME }, { "s", REST_NAME },   // "fa ki s sol"
        { "ki", HOLD_NAME }, { "iki", HOLD_NAME }, { "uc", HOLD_NAME }, { "us", HOLD_NAME }, { "dort", HOLD_NAME },
        { "bes", HOLD_NAME }, { "alti", HOLD_NAME }, { "yedi", HOLD_NAME }, { "+", HOLD_NAME },
    };
    return spellings;
}

//! a word as names: a name, a spelling of one, or names written together ("dore", "todo")
bool wordAsNames(const std::string& word, std::vector<std::string>& names)
{
    if (syllableDegree(word) >= 0) {
        names.push_back(word);
        return true;
    }
    for (const auto& spelling : nameSpellings()) {
        if (word == spelling.first) {
            names.push_back(spelling.second);
            return true;
        }
    }

    // written together: the whole word in names (sol before so, si)
    static const std::vector<std::pair<std::string, std::string> > pieces {
        { "sol", "sol" }, { "do", "do" }, { "re", "re" }, { "mi", "mi" }, { "fa", "fa" }, { "la", "la" }, { "si", "si" },
        { "to", "do" },
    };
    std::vector<std::string> found;
    size_t at = 0;
    while (at < word.size()) {
        bool matched = false;
        for (const auto& piece : pieces) {
            if (word.compare(at, piece.first.size(), piece.first) == 0) {
                found.push_back(piece.second);
                at += piece.first.size();
                matched = true;
                break;
            }
        }
        if (!matched) {
            return false;
        }
    }
    if (found.size() < 2) {
        return false;
    }
    names.insert(names.end(), found.begin(), found.end());
    return true;
}
}

std::vector<std::string> mu::notation::bona::namesFromText(const std::string& text)
{
    std::vector<std::string> names;
    std::string word;
    auto flush = [&]() {
        if (!word.empty()) {
            wordAsNames(plainWord(word), names);
            word.clear();
        }
    };
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if (c >= 0x80 || std::isalpha(c)) {
            word += text[i];
        } else if (c >= '2' && c <= '7' && word.empty() && (i + 1 >= text.size() || !std::isdigit(static_cast<unsigned char>(text[i + 1])))
                   && (i == 0 || !std::isdigit(static_cast<unsigned char>(text[i - 1])))) {
            // a count written as a number: "la ki 3 4" is la ki üç dört
            names.push_back(HOLD_NAME);
        } else {
            flush();
        }
    }
    flush();
    return names;
}

std::string mu::notation::bona::namesToText(const std::vector<std::string>& names)
{
    static const std::vector<std::string> counts { "ki", "üç", "dört", "beş", "altı", "yedi" };
    std::string text;
    size_t held = 0;
    for (const std::string& name : names) {
        if (!text.empty()) {
            text += ' ';
        }
        if (isHoldName(name)) {
            text += counts[std::min(held, counts.size() - 1)];   // re ki üç
            ++held;
        } else {
            text += name;
            held = 0;
        }
    }
    return text;
}

void mu::notation::bona::fitSyllables(std::vector<Syllable>& syllables, size_t count)
{
    // too many: the syllable nearest to the one before joins it
    while (syllables.size() > count && syllables.size() > 1) {
        size_t nearest = 1;
        for (size_t i = 2; i < syllables.size(); ++i) {
            if (syllables[i].onset - syllables[i - 1].onset < syllables[nearest].onset - syllables[nearest - 1].onset) {
                nearest = i;
            }
        }
        Syllable& before = syllables[nearest - 1];
        before.end = syllables[nearest].end;
        before.peakDb = std::max(before.peakDb, syllables[nearest].peakDb);
        syllables.erase(syllables.begin() + nearest);
    }

    // too few: the longest is split in two
    while (!syllables.empty() && syllables.size() < count) {
        size_t longest = 0;
        for (size_t i = 1; i < syllables.size(); ++i) {
            if (syllables[i].end - syllables[i].onset > syllables[longest].end - syllables[longest].onset) {
                longest = i;
            }
        }
        Syllable second = syllables[longest];
        const double middle = (second.onset + second.end) / 2.0;
        second.onset = middle;
        second.fricationFrames = 0;
        syllables[longest].end = middle;
        syllables.insert(syllables.begin() + longest + 1, second);
    }
}

namespace {
constexpr double MIN_UNIT_SECS = 0.15;
constexpr double MAX_UNIT_SECS = 1.6;
constexpr double UNIT_FOLLOW = 0.25;          // how fast the unit follows the singer
constexpr double UNIT_PER_EXTRA = 0.08;       // the cost of each unit more than one between two onsets
constexpr double USUAL_QUARTER_BPM = 80.0;
constexpr double REST_UNITS = 1.75;           // a silence this long (in units) is a rest

//! the onsets in whole units from a first unit, the unit following the singer; the rms error, in
//! units (extra: the mean of the units more than one between two onsets)
//! the usual note lengths in units (1 2 3 4 6 8 12 16: no 5, 7 …) nearest to a length
int usualUnits(double units)
{
    static const int USUAL[] = { 1, 2, 3, 4, 6, 8, 12, 16 };
    int best = 1;
    for (int n : USUAL) {
        if (std::abs(units - n) < std::abs(units - best)) {
            best = n;
        }
    }
    return units > 16.0 ? static_cast<int>(std::lround(units)) : best;
}

double followUnits(const std::vector<double>& intervals, double unitSecs, std::vector<int>* units, double* extra = nullptr)
{
    double unit = unitSecs;
    double sum = 0.0;
    int extraUnits = 0;
    for (double interval : intervals) {
        const int n = usualUnits(interval / unit);
        const double error = interval / unit - n;
        sum += error * error;
        extraUnits += n - 1;
        unit = (1.0 - UNIT_FOLLOW) * unit + UNIT_FOLLOW * interval / n;
        if (units) {
            units->push_back(n);
        }
    }
    if (extra) {
        *extra = intervals.empty() ? 0.0 : double(extraUnits) / intervals.size();
    }
    return intervals.empty() ? 0.0 : std::sqrt(sum / intervals.size());
}
}

double mu::notation::bona::estimateUnitSecs(const std::vector<Syllable>& syllables)
{
    std::vector<double> intervals;
    for (size_t i = 1; i < syllables.size(); ++i) {
        intervals.push_back(syllables[i].onset - syllables[i - 1].onset);
    }
    if (intervals.size() < 2) {
        return intervals.empty() ? 0.0 : std::clamp(intervals.front(), MIN_UNIT_SECS, MAX_UNIT_SECS);
    }

    // The unit that puts the onsets nearest to whole units; a shorter one fits more easily (half
    // of it, a quarter …), so each unit more between two onsets costs a little
    double best = 0.0;
    double bestCost = 1e9;
    for (double unit = MAX_UNIT_SECS; unit >= MIN_UNIT_SECS; unit *= 0.99) {
        double extra = 0.0;
        const double cost = followUnits(intervals, unit, nullptr, &extra) + UNIT_PER_EXTRA * extra;
        if (cost < bestCost) {
            bestCost = cost;
            best = unit;
        }
    }
    return best;
}

namespace {
constexpr double COUNT_BREATH_SECS = 0.1;   // counts followed by a breath: their sound and this much
}

int mu::notation::bona::unitNoteValue(double unitSecs)
{
    int bestValue = 8;
    double bestDistance = 1e9;
    for (int value : { 2, 4, 8, 16 }) {
        const double quarterSecs = unitSecs * value / 4.0;
        const double distance = std::abs(std::log(60.0 / quarterSecs / USUAL_QUARTER_BPM));
        if (distance < bestDistance) {
            bestDistance = distance;
            bestValue = value;
        }
    }
    return bestValue;
}

int mu::notation::bona::countNoteValue(const std::vector<Syllable>& syllables, const std::vector<std::string>& names,
                                       double unitSecs)
{
    // a note and its counts ("sol ki üç": three eighths) from its onset to the next note, not over
    // a breath after them; one count alone is not steady (a quick "ki")
    std::vector<double> counts;
    const size_t M = std::min(syllables.size(), names.size());
    for (size_t i = 0; i + 1 < M; ++i) {
        if (isHoldName(names[i]) || isRestName(names[i]) || !isHoldName(names[i + 1])) {
            continue;
        }
        size_t last = i + 1;
        while (last + 1 < M && isHoldName(names[last + 1])) {
            ++last;
        }
        if (last + 1 >= M) {
            break;   // the end of the recording: how long it was held is not known
        }
        const double total = std::min(syllables[last + 1].onset - syllables[i].onset,
                                      syllables[last].end - syllables[i].onset + COUNT_BREATH_SECS);
        counts.push_back(total / double(last - i + 1));
        i = last;
    }
    if (counts.size() < 2 || unitSecs <= 0.0) {
        return 0;
    }
    std::sort(counts.begin(), counts.end());
    const double eighth = counts[counts.size() / 2];
    const int doublings = static_cast<int>(std::lround(std::log2(eighth / unitSecs)));
    return std::clamp(8 << std::clamp(doublings, 0, 2), 8, 32);
}

std::vector<QuantizedNote> mu::notation::bona::quantizeFree(const std::vector<Syllable>& syllables, double unitSecs, int unitTicks)
{
    std::vector<QuantizedNote> notes;
    if (syllables.empty() || unitSecs <= 0.0 || unitTicks <= 0) {
        return notes;
    }

    std::vector<double> intervals;
    for (size_t i = 1; i < syllables.size(); ++i) {
        intervals.push_back(syllables[i].onset - syllables[i - 1].onset);
    }
    std::vector<int> units;
    followUnits(intervals, unitSecs, &units);

    // the unit at each note, as it followed the singer
    double unit = unitSecs;
    int tick = 0;
    for (size_t i = 0; i < syllables.size(); ++i) {
        const Syllable& s = syllables[i];
        int noteUnits;
        if (i < units.size()) {
            const int n = units[i];
            noteUnits = n;
            // a long silence before the next one: a rest (a reader often lets a note go a little
            // early, so the note leans to the longer value)
            const double silence = syllables[i + 1].onset - s.end;
            if (n >= 2 && silence >= REST_UNITS * unit) {
                noteUnits = std::clamp(n - static_cast<int>(std::lround(silence / unit - 0.25)), 1, n - 1);
            }
            notes.push_back({ tick, noteUnits * unitTicks, static_cast<int>(i) });
            tick += n * unitTicks;
            unit = (1.0 - UNIT_FOLLOW) * unit + UNIT_FOLLOW * intervals[i] / n;
        } else {
            noteUnits = std::max(1, static_cast<int>(std::lround((s.end - s.onset) / unit + 0.25)));
            notes.push_back({ tick, noteUnits * unitTicks, static_cast<int>(i) });
        }
    }
    return notes;
}

// Rhythm in the measure

namespace {
constexpr double METER_TEMPO_LOW = 0.65;     // the unit may go from 65% …
constexpr double METER_TEMPO_HIGH = 1.5;     // … to 150% of the estimated one
constexpr double METER_TEMPO_STEP = 1.03;    // tempo steps of 3%
constexpr int METER_TEMPO_MOVE = 2;          // at most this many steps from one note to the next
constexpr double METER_TIMING_SECS = 0.05;   // a sung length is this near its written one (an onset is
constexpr double METER_TIMING_SHARE = 0.12;  // found a little early or late) and this share of it
constexpr double METER_TEMPO_SIGMA = 0.04;   // the tempo moves this little from one note to the next (log)
constexpr double METER_BREATH_SECS = 0.7;    // a breath before an onset may take this much of the note before
constexpr double METER_START_SIGMA = 0.15;   // the tempo at the start, against the estimated unit (log)
constexpr double METER_ON_BEAT = 0.3;        // an onset on a beat (not the first of the measure)
constexpr double METER_HALF_BEAT = 0.9;      // between the beats
constexpr double METER_OFF_BEAT = 1.4;       // finer
constexpr double METER_FINE_COST = 1.0;      // a dotted 16th and a 32nd (fa16. mi32), not common, and only
constexpr double FINE_SHORT_UNITS = 1.6;      // if the 32nd was sung shorter than this many 32nds and
constexpr double FINE_DOTTED_LOW = 2.3;       // the dotted 16th between these (Kayıt (5): a mi of 0.36 s
constexpr double FINE_DOTTED_HIGH = 3.7;      // taken for a 32nd moved four measures)
constexpr double METER_COUNT_COST = 3.0;     // a counted syllable ("re ki üç") not an eighth long
constexpr double COUNT_REST_SECS = 0.25;      // a breath this long after the last count may be a rest
constexpr double COUNT_REST_COST = 0.5;       // (Kayıt (4) "la ki" and 0.3 s: la4 and an eighth rest, as
                                              // written; Kayıt (3)'s breaths of 0.15 s after "üç" are not)

//! the cost of an onset at a place of the measure: the first beat cheapest, then the beats
double placeCost(int place, int unitsPerBeat)
{
    if (place == 0) {
        return 0.0;
    }
    if (unitsPerBeat <= 0 || place % unitsPerBeat == 0) {
        return METER_ON_BEAT;
    }
    if (unitsPerBeat % 2 == 0 && place % (unitsPerBeat / 2) == 0) {
        return METER_HALF_BEAT;
    }
    return METER_OFF_BEAT;
}
}

std::vector<QuantizedNote> mu::notation::bona::quantizeInMeasure(const std::vector<Syllable>& syllables, double unitSecs, int unitTicks,
                                                                 const Meter& meter, bool silenceRests, const std::vector<std::string>& names)
{
    const int measureUnits = meter.measureUnits;
    const int unitsPerBeat = meter.unitsPerBeat;
    const int startPlace = meter.startPlace;
    const std::vector<bool> counted = countedSyllables(names);
    auto isRest = [&](size_t i) { return i < names.size() && isRestName(names[i]); };
    const size_t M = syllables.size();
    if (M == 0 || unitSecs <= 0.0 || unitTicks <= 0 || measureUnits <= 0) {
        return quantizeFree(syllables, unitSecs, unitTicks);
    }

    std::vector<double> tempos;   // the unit, in seconds
    for (double f = METER_TEMPO_LOW; f <= METER_TEMPO_HIGH; f *= METER_TEMPO_STEP) {
        tempos.push_back(unitSecs * f);
    }
    const int K = static_cast<int>(tempos.size());
    const int L = measureUnits;
    static const int USUAL[] = { 1, 2, 3, 4, 6, 8, 12, 16 };
    // on 32nds: the values of 16ths, and 3 + 1 (a dotted 16th from a 16th, then its 32nd: from the
    // middle of a 16th only a 32nd goes on, so a 32nd is never alone; Kayıt (6): fa16. mi32, si16. do32)
    static const int USUAL_FINE[] = { 1, 2, 3, 4, 6, 8, 12, 16, 24, 32 };
    const bool fine = meter.fine;
    const double INF = 1e18;
    std::vector<int> units(M, 0);   // units from each onset to the next
    std::vector<double> unitAt(M, unitSecs);

    // The rhythm: the places and a slowly moving tempo, the cheapest for all the notes. With 32nds,
    // first on the values of 16ths alone, then with the dotted 16th and its 32nd: taken only if a
    // 32nd changes its own measure, not those before (Kayıt (5): a 32nd in measure 7 moved 3–6)
    auto solve = [&](bool allowFine) {
    std::vector<int> values;
    for (int n : fine ? std::vector<int>(std::begin(USUAL_FINE), std::end(USUAL_FINE))
                      : std::vector<int>(std::begin(USUAL), std::end(USUAL))) {
        if (!fine || allowFine || n % 2 == 0) {
            values.push_back(n);
        }
    }

    // cost[i][place][tempo]; back: the place, the tempo and the units before
    auto index = [&](int place, int k) { return place * K + k; };
    std::vector<std::vector<double> > cost(M, std::vector<double>(L * K, INF));
    std::vector<std::vector<int> > backPlace(M, std::vector<int>(L * K, -1));
    std::vector<std::vector<int> > backTempo(M, std::vector<int>(L * K, -1));
    std::vector<std::vector<int> > backUnits(M, std::vector<int>(L * K, 0));

    // the first note where the writing starts (mostly the first beat of a measure)
    const int first = ((startPlace % L) + L) % L;
    for (int k = 0; k < K; ++k) {
        const double d = std::log(tempos[k] / unitSecs);
        cost[0][index(first, k)] = d * d / (2.0 * METER_START_SIGMA * METER_START_SIGMA);
    }

    for (size_t i = 0; i + 1 < M; ++i) {
        const double interval = syllables[i + 1].onset - syllables[i].onset;
        if (interval <= 0.0) {
            continue;
        }
        // A breath after a count ("re ki üç", its length known): the next onset may be a little late,
        // so the count may be shorter than the time to the next onset
        const double silence = std::max(0.0, syllables[i + 1].onset - syllables[i].end);
        const bool breath = i < counted.size() && counted[i] && !isRest(i + 1);
        const bool countRest = silenceRests && i < names.size() && isHoldName(names[i]) && !isRest(i + 1)
                               && (i + 1 >= names.size() || !isHoldName(names[i + 1])) && silence >= COUNT_REST_SECS;
        const double shortest = breath ? interval - std::min(silence, METER_BREATH_SECS) : interval;
        for (int place = 0; place < L; ++place) {
            for (int k = 0; k < K; ++k) {
                const double here = cost[i][index(place, k)];
                if (here >= INF) {
                    continue;
                }
                for (int k2 = std::max(0, k - METER_TEMPO_MOVE); k2 <= std::min(K - 1, k + METER_TEMPO_MOVE); ++k2) {
                    const double move = std::log(tempos[k2] / tempos[k]);
                    const double tempoCost = move * move / (2.0 * METER_TEMPO_SIGMA * METER_TEMPO_SIGMA);
                    for (int n : values) {
                        if (fine && (place % 2 == 1 ? n != 1 : n == 1)) {
                            continue;
                        }
                        if (fine && ((n == 1 && interval > FINE_SHORT_UNITS * tempos[k2])
                                     || (n == 3 && (interval < FINE_DOTTED_LOW * tempos[k2] || interval > FINE_DOTTED_HIGH * tempos[k2])))) {
                            continue;   // not sung as a 32nd figure
                        }
                        const double written = n * tempos[k2];
                        const double sung = std::clamp(written, shortest, interval);   // the nearest sung length
                        if (std::abs(std::log(sung / written)) > 1.0) {
                            continue;   // far off: not this length
                        }
                        const double timing = (sung - written) / (METER_TIMING_SECS + METER_TIMING_SHARE * written);
                        if (place + n > L) {
                            continue;   // no note over the bar line (no ties)
                        }
                        const int next = (place + n) % L;
                        if (next == 0 && i + 1 < names.size() && isHoldName(names[i + 1])) {
                            continue;   // a count goes on with the note before: not over the bar line either
                        }
                        // a count is an eighth, as the user counts (in 5/8 the beat; in 4/4 half of it:
                        // Kayıt (4) "la ki" = la4)
                        const int eighth = std::max(1, meter.restUnits);
                        const double countCost = !(i < counted.size() && counted[i]) || n == eighth ? 0.0
                                                 : countRest && n > eighth ? COUNT_REST_COST : METER_COUNT_COST;
                        const double total = here + tempoCost + timing * timing / 2.0
                                             + placeCost(next, unitsPerBeat) + countCost + (fine && n == 3 ? METER_FINE_COST : 0.0);
                        const int to = index(next, k2);
                        if (total < cost[i + 1][to]) {
                            cost[i + 1][to] = total;
                            backPlace[i + 1][to] = place;
                            backTempo[i + 1][to] = k;
                            backUnits[i + 1][to] = n;
                        }
                    }
                }
            }
        }
    }

    // The cheapest end, back to the start
    int bestState = -1;
    for (int s = 0; s < L * K; ++s) {
        if (cost[M - 1][s] < INF && (bestState < 0 || cost[M - 1][s] < cost[M - 1][bestState])) {
            bestState = s;
        }
    }
    if (bestState < 0) {
        return false;
    }
    int place = bestState / K;
    int k = bestState % K;
    for (size_t i = M - 1; i > 0; --i) {
        const int s = index(place, k);
        if (backPlace[i][s] < 0) {
            return false;
        }
        units[i - 1] = backUnits[i][s];
        unitAt[i] = tempos[k];
        const int p = backPlace[i][s];
        k = backTempo[i][s];
        place = p;
    }
    unitAt[0] = tempos[k];
    return true;
    };
    if (!solve(false)) {
        return quantizeFree(syllables, unitSecs, unitTicks);
    }
    if (fine) {
        const std::vector<int> evenUnits = units;
        const std::vector<double> evenUnitAt = unitAt;
        bool keep = solve(true);
        if (keep) {
            // taken if it changes nothing before the measure of its first 32nd
            const int startAt = ((startPlace % L) + L) % L;
            int place = startAt;
            int firstChange = -1;
            int firstFigure = -1;
            int evenPlace = startAt;
            for (size_t i = 0; i + 1 < M; ++i) {
                if (firstChange < 0 && (units[i] != evenUnits[i] || place != evenPlace)) {
                    firstChange = place / L;
                }
                if (firstFigure < 0 && units[i] == 3) {
                    firstFigure = place / L;
                }
                place += units[i];
                evenPlace += evenUnits[i];
            }
            keep = firstChange < 0 || (firstFigure >= 0 && firstChange >= firstFigure);
        }
        if (!keep) {
            units = evenUnits;
            unitAt = evenUnitAt;
        }
    }

    // The notes: each to the next onset (a rest only after a long silence, if wanted)
    std::vector<QuantizedNote> notes;
    int tick = 0;
    for (size_t i = 0; i < M; ++i) {
        const Syllable& s = syllables[i];
        int noteUnits;
        if (i + 1 < M) {
            const int n = units[i];
            noteUnits = n;
            const double silence = syllables[i + 1].onset - s.end;
            const bool countedHere = i < counted.size() && counted[i];
            const int restUnits = std::max(1, meter.restUnits);
            const bool lastCount = i < names.size() && isHoldName(names[i]) && !isRest(i + 1)
                                   && (i + 1 >= names.size() || !isHoldName(names[i + 1]));
            if (silenceRests && lastCount && n > restUnits && silence >= COUNT_REST_SECS) {
                noteUnits = restUnits;   // the count an eighth, the breath after it a rest
            }
            if (silenceRests && !countedHere && !isRest(i) && !isRest(i + 1) && n > restUnits
                && silence >= REST_UNITS * restUnits * unitAt[i]) {
                // the rest in whole shortest rests, the note leaning to the longer value
                const int rests = static_cast<int>(std::lround(silence / (restUnits * unitAt[i]) - 0.25));
                noteUnits = std::max(1, n - std::max(1, rests) * restUnits);
            }
            notes.push_back({ tick, noteUnits * unitTicks, static_cast<int>(i) });
            tick += n * unitTicks;
        } else {
            noteUnits = std::max(1, usualUnits((s.end - s.onset) / unitAt[i] + 0.25));
            if (fine && noteUnits % 2 == 1) {
                noteUnits += 1;   // a 32nd only in its figure
            }
            if (i < names.size() && isHoldName(names[i])) {
                noteUnits = std::max(1, meter.restUnits);   // the last count, an eighth like the others (no tie)
            }
            const int left = L - (tick / unitTicks + ((startPlace % L) + L) % L) % L;   // to the bar line
            while (noteUnits > left && noteUnits > 1) {
                noteUnits = usualUnits(noteUnits - 1.0) < noteUnits ? usualUnits(noteUnits - 1.0) : noteUnits - 1;
            }
            // the measure is not left with a short rest: the last note goes on to the bar line
            if (noteUnits < left && left <= noteUnits + std::max(1, unitsPerBeat) && usualUnits(left) == left) {
                noteUnits = left;
            }
            notes.push_back({ tick, noteUnits * unitTicks, static_cast<int>(i) });
        }
    }
    return notes;
}


std::vector<bool> mu::notation::bona::countedSyllables(const std::vector<std::string>& names)
{
    std::vector<bool> counted(names.size(), false);
    for (size_t i = 0; i < names.size(); ++i) {
        if (isHoldName(names[i])) {
            counted[i] = true;
            if (i > 0 && !isRestName(names[i - 1])) {
                counted[i - 1] = true;   // the note held
            }
        }
    }
    return counted;
}


// Holds and solfège

std::vector<QuantizedNote> mu::notation::bona::joinHolds(const std::vector<QuantizedNote>& notes,
                                                         const std::vector<std::string>& names)
{
    std::vector<QuantizedNote> joined;
    for (const QuantizedNote& n : notes) {
        const bool hold = n.index >= 0 && static_cast<size_t>(n.index) < names.size() && isHoldName(names[n.index]);
        if (hold && !joined.empty()) {
            QuantizedNote& before = joined.back();
            before.duration = std::max(before.duration, n.tick + n.duration - before.tick);   // the note goes on
            continue;
        }
        joined.push_back(n);   // a count at the start: written as it is (a rest, see the writer)
    }
    return joined;
}

namespace {
constexpr int DEGREE_KOMAS[7] = { 0, 9, 18, 22, 31, 40, 49 };   // do re mi fa sol la si in AEU komas
constexpr double SEMIS_PER_KOMA = 12.0 / 53.0;
constexpr double NEAR_SEMIS = 0.75;        // a note this near its written pitch fits
constexpr double OTHER_PERDE_SEMIS = 0.3;  // a perde other than the donanım's: as if this much farther
constexpr double SUNG_FIT = 0.6;           // this share of the named notes fit: sung (solfège)
constexpr int SUNG_MIN_NOTES = 4;
constexpr double SUNG_STEADY = 0.5;        // and this share hold a steady pitch
constexpr double ALTER_SEMIS = 0.7;        // this far from the donanım (after the local tuning): an accidental
constexpr double REACH_SEMIS = 0.05;        // an accidental: sung at the other perde, this near or beyond
                                            // (Kayıt (5): a do diyez sung 0.77 low, 4 komas being 0.91,
                                            // written natural; the user: "çok sade düşün")
                                           // (0.6: a flat la of Kayıt (3) got a bakiye bemol)
constexpr double MAX_ALTER_KOMAS = 6.5;    // farther: a wrong pitch or name, the donanım stays
constexpr double SHORT_ALTER_SECS = 0.3;   // a shorter note (a fast run overshoots) …
constexpr double SHORT_ALTER_SEMIS = 1.0;  // … needs this far for an accidental
constexpr double ALTER_SPREAD = 0.75;      // an unsteady pitch gets no accidental
constexpr double NEIGHBOUR_SEMIS = 0.35;   // an accidental this near the perde of the next name: that name
constexpr int DRIFT_REACH = 3;             // the tuning of the singer, from the notes this near
constexpr double STEADY_SPREAD = 0.6;      // the pitch of a sung syllable stays within this (semitones)
constexpr int AEU_KOMAS[] = { -8, -5, -4, -1, 0, 1, 4, 5, 8 };

double wrap12(double semis)
{
    double w = std::fmod(semis, 12.0);
    if (w > 6.0) {
        w -= 12.0;
    } else if (w < -6.0) {
        w += 12.0;
    }
    return w;
}

//! the pitch (MIDI, fractional) of a step with a koma shift
double stepPitch(int step, int koma)
{
    const int octave = static_cast<int>(std::floor(step / 7.0));
    const int degree = step - octave * 7;
    return 12.0 * octave + (DEGREE_KOMAS[degree] + koma) * SEMIS_PER_KOMA;
}

double medianOf(std::vector<double> values)
{
    if (values.empty()) {
        return 0.0;
    }
    const size_t k = values.size() / 2;
    std::nth_element(values.begin(), values.begin() + k, values.end());
    return values[k];
}

//! a perde Bona may write: a koma (±1) only if the donanım has it (segâh in Rast); a voice a koma
//! off is singing the donanım's perde or the natural, not a koma diyez (the user: "1 koma diyez
//! istemiyorum", a fa between natural and diyez in Hicaz)
bool writableKoma(int koma, int keyKoma)
{
    return koma == keyKoma || std::abs(koma) != 1;
}

//! the AEU koma shift nearest to wanted, other than the donanım's; the natural is the most likely,
//! a büyük mücennep (±8) needs the clearest pitch
int nearestAlteration(double wantedKomas, int keyKoma)
{
    int best = keyKoma;
    double bestDistance = 1e9;
    for (int koma : AEU_KOMAS) {
        if (!writableKoma(koma, keyKoma)) {
            continue;
        }
        const double likely = koma == 0 ? 0.0 : std::abs(koma) == 8 ? 1.5 : 0.5;
        const double distance = std::abs(koma - wantedKomas) + likely;
        if (koma != keyKoma && distance < bestDistance) {
            bestDistance = distance;
            best = koma;
        }
    }
    return best;
}
}

SolfegeReading mu::notation::bona::readSolfege(const std::vector<Syllable>& syllables, const std::vector<std::string>& names,
                                               const std::vector<int>& keyKomas, int middleStep)
{
    SolfegeReading reading;
    reading.pitches.assign(syllables.size(), SungPitch());
    if (keyKomas.size() < 7) {
        return reading;
    }

    // The notes with a name and a pitch
    std::vector<size_t> named;
    for (size_t i = 0; i < syllables.size(); ++i) {
        if (syllables[i].pitch > 0.f && i < names.size() && syllableDegree(names[i]) >= 0) {
            named.push_back(i);
        }
    }

    std::vector<int> degrees(syllables.size(), -1);
    for (size_t i : named) {
        degrees[i] = syllableDegree(names[i]);
    }

    // The perde of each name as sung (the makam of the voice): the donanım of the staff, or another
    // AEU perde if the voice sings it so (a Hicaz sung on a staff without its donanım)
    std::vector<int> komas = keyKomas;

    if (named.size() >= SUNG_MIN_NOTES) {
        // With names: the tuning (ahenk) that brings most notes near a perde of their name, the
        // donanım's cheapest
        auto distance = [&](size_t i, int koma, double offset) {
            return std::abs(wrap12(syllables[i].pitch - (DEGREE_KOMAS[degrees[i]] + koma) * SEMIS_PER_KOMA - offset));
        };
        double bestOffset = 0.0;
        double bestCost = 1e18;
        for (double offset = 0.0; offset < 12.0; offset += 0.02) {
            double cost = 0.0;
            for (size_t i : named) {
                double best = distance(i, keyKomas[degrees[i]], offset);
                for (int koma : AEU_KOMAS) {
                    best = std::min(best, distance(i, koma, offset) + OTHER_PERDE_SEMIS);
                }
                cost += std::min(best, 1.5);
            }
            if (cost < bestCost) {
                bestCost = cost;
                bestOffset = offset;
            }
        }
        // each name: the perde nearest the median of its notes
        for (int d = 0; d < 7; ++d) {
            std::vector<double> sung;
            for (size_t i : named) {
                if (degrees[i] == d) {
                    sung.push_back(wrap12(syllables[i].pitch - DEGREE_KOMAS[d] * SEMIS_PER_KOMA - bestOffset));
                }
            }
            if (sung.empty()) {
                continue;
            }
            const double median = medianOf(sung);
            double best = std::abs(median - keyKomas[d] * SEMIS_PER_KOMA);
            for (int koma : AEU_KOMAS) {
                const double other = std::abs(median - koma * SEMIS_PER_KOMA) + OTHER_PERDE_SEMIS;
                if (other < best) {
                    best = other;
                    komas[d] = koma;
                }
            }
        }
        int near = 0;
        int steady = 0;
        for (size_t i : named) {
            const double expected = (DEGREE_KOMAS[degrees[i]] + komas[degrees[i]]) * SEMIS_PER_KOMA;
            near += std::abs(wrap12(syllables[i].pitch - expected - bestOffset)) < NEAR_SEMIS;
            steady += syllables[i].pitchSpread <= STEADY_SPREAD;
        }
        reading.fit = double(near) / named.size();
        // sung: the pitches follow the names, and the syllables hold their pitch (sung 83%, said
        // at most 41% in the recordings tried)
        reading.sung = reading.fit >= SUNG_FIT && steady >= SUNG_STEADY * named.size();
        reading.tuningSemis = bestOffset;
        reading.komas = komas;
    } else {
        // Without names: sung if the syllables hold steady pitches; the pitch is the written one
        // (but for the octave), the nearest perde of the donanım
        std::vector<size_t> pitched;
        int steady = 0;
        for (size_t i = 0; i < syllables.size(); ++i) {
            if (syllables[i].pitch > 0.f && !(i < names.size() && (isRestName(names[i]) || isHoldName(names[i])))) {
                pitched.push_back(i);
                steady += syllables[i].pitchSpread <= STEADY_SPREAD;
            }
        }
        if (pitched.size() < SUNG_MIN_NOTES || steady < SUNG_FIT * pitched.size()) {
            return reading;
        }
        double bestOffset = 0.0;
        double bestCost = 1e18;
        for (double offset = -0.5; offset <= 0.5; offset += 0.02) {
            double cost = 0.0;
            for (size_t i : pitched) {
                double nearest = 1e9;
                for (int d = 0; d < 7; ++d) {
                    const double expected = (DEGREE_KOMAS[d] + keyKomas[d]) * SEMIS_PER_KOMA;
                    nearest = std::min(nearest, std::abs(wrap12(syllables[i].pitch - expected - offset)));
                }
                cost += nearest;
            }
            if (cost < bestCost) {
                bestCost = cost;
                bestOffset = offset;
            }
        }
        for (size_t i : pitched) {
            int bestDegree = 0;
            double nearest = 1e9;
            for (int d = 0; d < 7; ++d) {
                const double expected = (DEGREE_KOMAS[d] + keyKomas[d]) * SEMIS_PER_KOMA;
                const double distance = std::abs(wrap12(syllables[i].pitch - expected - bestOffset));
                if (distance < nearest) {
                    nearest = distance;
                    bestDegree = d;
                }
            }
            degrees[i] = bestDegree;
            named.push_back(i);
        }
        std::sort(named.begin(), named.end());
        reading.sung = true;
        reading.fit = 1.0;
        reading.tuningSemis = bestOffset;
    }

    if (!reading.sung) {
        return reading;
    }

    // The octave of the tuning: the melody around the middle line of the staff (a man sings an
    // octave lower than written, the notes stay on the staff)
    const double middlePitch = stepPitch(middleStep, 0);
    std::vector<double> sungMinusTuning;
    for (size_t i : named) {
        sungMinusTuning.push_back(syllables[i].pitch - reading.tuningSemis);
    }
    const double octaves = std::round((medianOf(sungMinusTuning) - middlePitch) / 12.0);
    reading.tuningSemis += 12.0 * octaves;

    // Written: each name on its perde of the donanım, the user's choice; another perde only for a
    // note that reached it (below). The perde each name was sung on (komas) found the tuning and
    // the alignment, but one note sung low no longer makes all of its name another perde (Kayıt (6):
    // one re sung low, re written bakiye bemol; the user: "çok sade düşün")
    const std::vector<int>& writtenKomas = keyKomas;

    // Each note: its octave, and its distance from the written pitch
    std::vector<double> residual(syllables.size(), 0.0);
    for (size_t i : named) {
        const int degree = degrees[i];
        const double written = syllables[i].pitch - reading.tuningSemis;
        const double pitchClass = (DEGREE_KOMAS[degree] + writtenKomas[degree]) * SEMIS_PER_KOMA;
        const int octave = static_cast<int>(std::lround((written - pitchClass) / 12.0));
        reading.pitches[i].step = octave * 7 + degree;
        reading.pitches[i].koma = writtenKomas[degree];
        residual[i] = written - (12.0 * octave + pitchClass);
    }

    // Accidentals: far from the donanım against the tuning of the notes around (a singer drifts)
    for (size_t k = 0; k < named.size(); ++k) {
        const size_t i = named[k];
        std::vector<double> around;
        for (size_t j = (k >= DRIFT_REACH ? k - DRIFT_REACH : 0); j < std::min(named.size(), k + DRIFT_REACH + 1); ++j) {
            around.push_back(residual[named[j]]);
        }
        const double off = residual[i] - medianOf(around);
        const double offKomas = off / SEMIS_PER_KOMA;
        reading.pitches[i].offSemis = off;
        const bool shortNote = syllables[i].end - syllables[i].onset < SHORT_ALTER_SECS;
        const bool clear = std::abs(off) >= (shortNote ? SHORT_ALTER_SEMIS : ALTER_SEMIS)
                           && std::abs(offKomas) <= MAX_ALTER_KOMAS && syllables[i].pitchSpread <= ALTER_SPREAD;
        if (clear) {
            const int degree = degrees[i];
            // right on the perde of the next name up or down: that name was sung, the speech
            // recognition misheard it (Kayıt (4): a "la" heard as "si", written si with a büyük
            // mücennep bemol)
            bool renamed = false;
            for (int dir : { -1, 1 }) {
                const int other = (degree + dir + 7) % 7;
                const double wrapSemis = degree + dir > 6 ? 12.0 : (degree + dir < 0 ? -12.0 : 0.0);
                const double gap = (DEGREE_KOMAS[other] + writtenKomas[other] - DEGREE_KOMAS[degree] - writtenKomas[degree]) * SEMIS_PER_KOMA
                                   + wrapSemis;
                if (std::abs(off - gap) <= NEIGHBOUR_SEMIS) {
                    reading.pitches[i].step += dir;
                    reading.pitches[i].koma = writtenKomas[other];
                    reading.pitches[i].offSemis = off - gap;
                    renamed = true;
                    break;
                }
            }
            if (!renamed) {
                // the other perde, written only if the voice reached it
                const int other = nearestAlteration(writtenKomas[degree] + offKomas, writtenKomas[degree]);
                const double toOther = (other - writtenKomas[degree]) * SEMIS_PER_KOMA;
                if (off * toOther > 0.0 && std::abs(off) >= std::abs(toOther) - REACH_SEMIS) {
                    reading.pitches[i].koma = other;
                }
            }
        }
    }
    return reading;
}


// Names on the syllables

namespace {
constexpr double SEARCH_TUNING_STEP = 0.5;  // not sung at first: the tunings tried for the alignment
constexpr size_t SEARCH_KEPT_TENTHS = 9;     // … and of the names at least this many tenths kept
constexpr int SEARCH_MAX_KOMAS = 8;          // … and every perde nearer the donanım than this
constexpr int ALIGN_KOMA_DRIFT = 1;         // a perde sung this many komas off the donanım is still its perde
constexpr double OVER_SEGMENT = 1.3;       // the finer segmentation for the alignment: this many syllables per name
constexpr int MAX_GROUP = 6;               // a name takes at most this many pieces
constexpr double PIECE_COST = 0.4;         // each piece more in a name, after a gap
constexpr double JOINED_PIECE_COST = 0.15; // … right after the one before (a long note cut at its vibrato)
constexpr double JOINED_GAP_SECS = 0.03;
constexpr double SILENT_PIECE_COST = 0.8;  // … after a silence (a breath is not inside a syllable)
constexpr double SILENT_GAP_SECS = 0.1;
constexpr double HOLD_COST = 0.5;          // a count: sung on any pitch (it often glides down)
constexpr double SKIP_NAME_COST = 1.5;     // a name heard that is not in the singing (the speech
                                           // recognition repeated "la ki üç")
constexpr double GLIDE_SEMIS = 0.7;        // a piece whose pitch moves this much glides (into a note);
constexpr double GLIDE_DIP_DB = 5.0;       // the piece after it, the loudness falling less than this,
constexpr double GLIDE_ONSET_COST = 2.0;   // goes on with it: the same name does not start again there
constexpr double SAME_NAME_COST = 0.5;     // the same name again where the loudness does not fall
                                           // (Kayıt (3) 16. ölçü: "do do", the second at the dip)
                                           // (Kayıt (3) 13. ölçü: "re re re re", one re put on the scoop
                                           // of another and the first one on the count before)
constexpr double VIBRATO_SEMIS = 0.6;      // pieces of a name this near its pitch are the same note
constexpr double SHORT_NAME_SECS = 0.16;   // a sung name is hardly shorter
constexpr double SHORT_NAME_COST = 15.0;   // per second shorter
constexpr double DISCORD_SECS = 0.25;      // a piece of another pitch this long costs fully (a short scoop less)
constexpr double EDGE_SKIP_COST = 1.2;     // a piece before the first name or after the last (a breath, a noise)
constexpr double UNKNOWN_PITCH_COST = 1.0;
constexpr double REST_COST = 0.6;
constexpr double REST_GAP_SECS = 0.25;     // a spoken "es" / "sus" has no voice: it may be a silence this long
constexpr double REST_GAP_COST = 0.3;      // between two pieces (Kayıt (5): "sol ki üç sus mi")
constexpr int REST_IN_GAP = 1000;
constexpr double REST_SPOKEN_SECS = 0.35;  // a spoken rest is short: a longer piece is a note sung
constexpr double REST_LONG_COST = 2.0;     // per second longer (Kayıt (5): "sus" on the do after it)          // in the back steps: a rest put on the silence before a piece
constexpr double MAX_PITCH_COST = 3.0;
constexpr double NATURAL_COST = 0.5;       // a name sung natural against the donanım
constexpr double ACCIDENTAL_COST = 0.8;    // with another accidental

//! the pitch of a group of pieces: that of its longest piece with a pitch
int mainPiece(const std::vector<Syllable>& pieces, size_t first, size_t count)
{
    int best = -1;
    for (size_t k = first; k < first + count; ++k) {
        if (pieces[k].pitch > 0.f && (best < 0 || pieces[k].end - pieces[k].onset > pieces[best].end - pieces[best].onset)) {
            best = static_cast<int>(k);
        }
    }
    return best;
}

//! the pitch of a group of pieces: the median of its pieces, by their lengths (a long note cut at
//! its vibrato); 0 if none has a pitch
double groupPitch(const std::vector<Syllable>& pieces, size_t first, size_t count)
{
    std::vector<std::pair<double, double> > pitches;   // pitch, length
    double total = 0.0;
    for (size_t k = first; k < first + count; ++k) {
        if (pieces[k].pitch > 0.f) {
            pitches.push_back({ pieces[k].pitch, pieces[k].end - pieces[k].onset });
            total += pieces[k].end - pieces[k].onset;
        }
    }
    std::sort(pitches.begin(), pitches.end());
    double sum = 0.0;
    for (const auto& p : pitches) {
        sum += p.second;
        if (sum >= total / 2.0) {
            return p.first;
        }
    }
    return pitches.empty() ? 0.0 : pitches.back().first;
}
}

std::vector<Syllable> mu::notation::bona::alignByPitch(const std::vector<Syllable>& pieces, const std::vector<std::string>& names,
                                                       const std::vector<int>& keyKomas, double tuningSemis,
                                                       std::vector<std::string>* keptNames)
{
    const size_t S = pieces.size();
    const size_t N = names.size();
    if (N == 0 || S < N || keyKomas.size() < 7) {
        return {};
    }

    auto groupCost = [&](size_t first, size_t count, size_t name) {
        const double pitch = groupPitch(pieces, first, count);
        const std::string& n = names[name];
        const bool hold = isHoldName(n);
        double cost = 0.0;
        for (size_t k = first + 1; k < first + count; ++k) {
            const double gap = pieces[k].onset - pieces[k - 1].end;
            cost += gap <= JOINED_GAP_SECS ? JOINED_PIECE_COST : (gap >= SILENT_GAP_SECS ? SILENT_PIECE_COST : PIECE_COST);
        }
        if (name > 0 && first > 0 && !hold && names[name - 1] == n && pieces[first].onsetDipDb < GLIDE_DIP_DB
            && pieces[first].onset - pieces[first - 1].end <= JOINED_GAP_SECS) {
            // the same name again with no consonant: rather where the loudness falls; inside a glide
            // hardly at all (one note)
            cost += pieces[first - 1].pitchSpread >= GLIDE_SEMIS ? GLIDE_ONSET_COST : SAME_NAME_COST;
        }
        const double length = pieces[first + count - 1].end - pieces[first].onset;
        if (length < SHORT_NAME_SECS) {
            cost += SHORT_NAME_COST * (SHORT_NAME_SECS - length);   // names crowded in a short time
        }
        for (size_t k = first; k < first + count && !hold; ++k) {
            if (pieces[k].pitch > 0.f && pitch > 0.0) {
                // pieces of other pitches (not a held count: it may glide)
                cost += 0.5 * std::clamp(std::abs(wrap12(pieces[k].pitch - pitch)) - VIBRATO_SEMIS, 0.0, 2.0)
                        * std::min(1.0, (pieces[k].end - pieces[k].onset) / DISCORD_SECS);
            }
        }
        const int degree = syllableDegree(n);
        if (degree >= 0) {
            // the perde of the donanım, or another (an accidental: fa natural in Hicaz) at a small cost
            double best = UNKNOWN_PITCH_COST;
            if (pitch > 0.0) {
                best = MAX_PITCH_COST;
                for (int koma : AEU_KOMAS) {
                    if (koma != keyKomas[degree] && (std::abs(koma) == 1 || std::abs(koma) == 8)) {
                        continue;   // a koma or a büyük mücennep off the donanım: rather another name (Kayıt (5): mi on a re)
                    }
                    const double expected = tuningSemis + (DEGREE_KOMAS[degree] + koma) * SEMIS_PER_KOMA;
                    const double other = koma == keyKomas[degree] ? 0.0 : (koma == 0 ? NATURAL_COST : ACCIDENTAL_COST);
                    best = std::min(best, std::abs(wrap12(pitch - expected)) + other);
                }
            }
            cost += best;
        } else if (hold) {
            // the note goes on: cheaper at the pitch of the note held, but a count often glides
            int held = -1;
            for (size_t b = name; b-- > 0 && held < 0;) {
                held = isHoldName(names[b]) ? -1 : syllableDegree(names[b]);
                if (held < 0 && !isHoldName(names[b])) {
                    break;
                }
            }
            double best = HOLD_COST;
            if (held >= 0) {
                const double expected = tuningSemis + (DEGREE_KOMAS[held] + keyKomas[held]) * SEMIS_PER_KOMA;
                for (size_t k = first; k < first + count; ++k) {
                    if (pieces[k].pitch > 0.f) {
                        best = std::min(best, 0.25 * std::abs(wrap12(pieces[k].pitch - expected)));
                    }
                }
            }
            cost += best;
        } else if (isRestName(n)) {
            cost += REST_COST + REST_LONG_COST * std::max(0.0, length - REST_SPOKEN_SECS);
        } else {
            cost += UNKNOWN_PITCH_COST;
        }
        return cost;
    };

    // dp[i][j]: the first i pieces on the first j names
    const double INF = 1e18;
    std::vector<std::vector<double> > dp(S + 1, std::vector<double>(N + 1, INF));
    std::vector<std::vector<int> > from(S + 1, std::vector<int>(N + 1, 0));   // pieces of the last step; 0: a skipped piece
    dp[0][0] = 0.0;
    for (size_t i = 0; i <= S; ++i) {
        for (size_t j = 0; j <= N; ++j) {
            if (dp[i][j] >= INF) {
                continue;
            }
            if (i < S && (j == 0 || j == N) && dp[i][j] + EDGE_SKIP_COST < dp[i + 1][j]) {
                dp[i + 1][j] = dp[i][j] + EDGE_SKIP_COST;
                from[i + 1][j] = 0;
            }
            if (j == N) {
                continue;
            }
            // a name not sung, with its counts ("la ki üç" heard twice)
            size_t unit = 1;
            while (j + unit < N && isHoldName(names[j + unit]) && !isHoldName(names[j])) {
                ++unit;
            }
            if (dp[i][j] + SKIP_NAME_COST < dp[i][j + unit]) {
                dp[i][j + unit] = dp[i][j] + SKIP_NAME_COST;
                from[i][j + unit] = -static_cast<int>(unit);
            }
            // a rest spoken, its voice too weak to be a piece: the silence before the next piece
            if (isRestName(names[j]) && i > 0 && i < S && pieces[i].onset - pieces[i - 1].end >= REST_GAP_SECS
                && dp[i][j] + REST_GAP_COST < dp[i][j + 1]) {
                dp[i][j + 1] = dp[i][j] + REST_GAP_COST;
                from[i][j + 1] = REST_IN_GAP;
            }
            for (size_t g = 1; g <= static_cast<size_t>(MAX_GROUP) && i + g <= S; ++g) {
                const double cost = dp[i][j] + groupCost(i, g, j);
                if (cost < dp[i + g][j + 1]) {
                    dp[i + g][j + 1] = cost;
                    from[i + g][j + 1] = static_cast<int>(g);
                }
            }
        }
    }
    if (dp[S][N] >= INF) {
        return {};
    }

    // Back: the groups of pieces, one syllable per name sung
    std::vector<Syllable> result(N);
    std::vector<bool> sung(N, true);
    size_t i = S;
    size_t j = N;
    while (i > 0 || j > 0) {
        const int g = from[i][j];
        if (g < 0) {
            for (int k = 0; k < -g; ++k) {
                sung[j - 1] = false;
                --j;
            }
            continue;
        }
        if (g == 0) {
            if (i == 0) {
                break;
            }
            --i;
            continue;
        }
        if (g == REST_IN_GAP) {
            Syllable rest;
            rest.onset = pieces[i - 1].end;
            rest.end = pieces[i].onset;
            rest.peakDb = -99.f;
            result[j - 1] = rest;
            --j;
            continue;
        }
        const size_t first = i - g;
        Syllable s = pieces[first];
        s.end = pieces[i - 1].end;
        const int main = mainPiece(pieces, first, g);
        if (main >= 0) {
            s.pitch = static_cast<float>(groupPitch(pieces, first, g));
            s.pitchSpread = pieces[main].pitchSpread;
            s.vowel = pieces[main].vowel;
        }
        for (size_t k = first; k < i; ++k) {
            s.peakDb = std::max(s.peakDb, pieces[k].peakDb);
        }
        result[j - 1] = s;
        i = first;
        --j;
    }
    std::vector<Syllable> kept;
    if (keptNames) {
        keptNames->clear();
    }
    for (size_t n = 0; n < N; ++n) {
        if (sung[n]) {
            kept.push_back(result[n]);
            if (keptNames) {
                keptNames->push_back(names[n]);
            }
        }
    }
    return kept;
}

std::vector<Syllable> mu::notation::bona::syllablesOfNames(const std::vector<float>& samples, int sampleRate, AnalysisInfo* info,
                                                           double minSpacingSecs, const std::vector<std::string>& names,
                                                           const std::vector<int>& keyKomas, int middleStep, SolfegeReading* reading)
{
    std::vector<Syllable> syllables = findSyllables(samples, sampleRate, info, minSpacingSecs, static_cast<int>(names.size()));
    if (!names.empty()) {
        fitSyllables(syllables, names.size());
    }
    SolfegeReading first = readSolfege(syllables, names, keyKomas, middleStep);

    // A finer segmentation, the names put on it by their pitches: sung with names, or perhaps sung
    // but the names fell on the wrong syllables (Kayıt (4): one "ki" too early, every name after it
    // one off, fit 0.40; then the tuning is not known either, each is tried)
    if (!names.empty()) {
        std::vector<Syllable> pieces = findSyllables(samples, sampleRate, nullptr, minSpacingSecs,
                                                     static_cast<int>(std::ceil(names.size() * OVER_SEGMENT)), true);
        if (pieces.size() < names.size()) {
            fitSyllables(pieces, names.size());
        }
#ifdef BONA_DEBUG
        for (const auto& p : pieces) {
            std::printf("  piece %.3f - %.3f p%.2f sp%.2f dip%.1f db%.1f hiss %d\n", p.onset, p.end, p.pitch, p.pitchSpread,
                        p.onsetDipDb, p.peakDb, p.fricationFrames);
        }
#endif
        std::vector<double> tunings;
        if (first.sung) {
            tunings.push_back(first.tuningSemis);
        } else {
            for (double t = 0.0; t < 12.0; t += SEARCH_TUNING_STEP) {
                tunings.push_back(first.tuningSemis + t);
            }
        }
        // the perdes the names are looked for on: the donanım, or a koma off it as the first pass
        // heard it sung (Kayıt (5): fa a koma high all along); farther is the first pass gone wrong
        // (Kayıt (6): mi with a büyük mücennep bemol, re bakiye bemol, the names one off)
        std::vector<int> alignKomas = keyKomas;
        for (size_t d = 0; d < alignKomas.size() && d < first.komas.size(); ++d) {
            if (std::abs(first.komas[d] - keyKomas[d]) <= ALIGN_KOMA_DRIFT) {
                alignKomas[d] = first.komas[d];
            }
        }
        SolfegeReading best;
        std::vector<Syllable> bestAligned;
        std::vector<std::string> bestKept;
        for (double tuning : tunings) {
            std::vector<std::string> kept;
            std::vector<Syllable> aligned = alignByPitch(pieces, names, alignKomas, tuning, &kept);
            if (aligned.empty() || aligned.size() != kept.size()) {
                continue;
            }
            SolfegeReading second = readSolfege(aligned, kept, keyKomas, middleStep);
            if (!first.sung) {
                // a free search fits speech too (Kayıt (2), spoken: 10 of 29 names left out, Re +8
                // Sol −8 komas): nearly all names kept, no perde a mücennep off the donanım
                bool plausible = kept.size() * 10 >= names.size() * SEARCH_KEPT_TENTHS;
                for (size_t d = 0; plausible && d < second.komas.size() && d < keyKomas.size(); ++d) {
                    plausible = std::abs(second.komas[d] - keyKomas[d]) < SEARCH_MAX_KOMAS;
                }
                if (!plausible) {
                    continue;
                }
            }
            if (second.sung && second.fit >= first.fit && (bestAligned.empty() || second.fit > best.fit)) {
                best = second;
                bestAligned = aligned;
                bestKept = kept;
            }
        }
        if (!bestAligned.empty()) {
            syllables = bestAligned;
            first = best;
            first.names = bestKept;
        }
    }
    if (first.names.empty()) {
        first.names = names;
    }
    if (reading) {
        *reading = first;
    }
    return syllables;
}

bool mu::notation::bona::writeWav(const std::string& path, const std::vector<float>& samples, int sampleRate)
{
    FILE* file = std::fopen(path.c_str(), "wb");
    if (!file) {
        return false;
    }

    auto put32 = [file](uint32_t v) { std::fwrite(&v, 4, 1, file); };
    auto put16 = [file](uint16_t v) { std::fwrite(&v, 2, 1, file); };

    const uint32_t dataBytes = static_cast<uint32_t>(samples.size() * 2);
    std::fwrite("RIFF", 1, 4, file);
    put32(36 + dataBytes);
    std::fwrite("WAVEfmt ", 1, 8, file);
    put32(16);
    put16(1);                       // PCM
    put16(1);                       // mono
    put32(static_cast<uint32_t>(sampleRate));
    put32(static_cast<uint32_t>(sampleRate * 2));
    put16(2);
    put16(16);
    std::fwrite("data", 1, 4, file);
    put32(dataBytes);

    std::vector<int16_t> pcm(samples.size());
    for (size_t i = 0; i < samples.size(); ++i) {
        pcm[i] = static_cast<int16_t>(std::clamp(samples[i], -1.f, 1.f) * 32767.f);
    }
    std::fwrite(pcm.data(), 2, pcm.size(), file);

    const bool ok = std::ferror(file) == 0;
    std::fclose(file);
    return ok;
}
