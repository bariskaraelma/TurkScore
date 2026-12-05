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
#include <climits>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <cstdlib>

using namespace mu::notation::bona;

namespace {
constexpr double PI = 3.14159265358979323846;

constexpr double FRAME_HOP_SECS = 0.010;      // one frame every 10 ms
constexpr int FRAME_WINDOW_HOPS = 3;          // each frame looks at 30 ms
constexpr double MIN_F0 = 70.0;               // voice range for the voicing test
constexpr double MAX_F0 = 800.0;
constexpr float VOICED_CORRELATION = 0.5f;    // periodicity of a voiced frame
constexpr int BRIDGE_FRAMES = 5;              // a gap of up to 50 ms does not split a syllable (s, f are longer)
constexpr int MIN_SYLLABLE_FRAMES = 6;        // a syllable is at least 60 ms long

// Syllables inside a run of voice (legato: do-re-mi): a dip of the loudness at the consonant
constexpr float DIP_DB = 6.f;                 // a deep dip is a consonant by itself
constexpr float SOFT_DIP_DB = 1.5f;           // a shallow one (d, r, m) with a change of colour
constexpr float NOVELTY = 20.f;               // MFCC distance of the 40 ms before and after
constexpr int NOVELTY_FRAMES = 4;
constexpr int NOVELTY_REACH_FRAMES = 5;       // the change of colour is this near the dip
constexpr int DIP_REACH_FRAMES = 15;          // the loudness on both sides, within 150 ms
constexpr int DIP_EDGE_FRAMES = 5;
constexpr int DIP_LOWEST_FRAMES = 12;         // a dip is the lowest point within 120 ms (one consonant, one dip)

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

//! the highest normalized autocorrelation in the voice range, 0..1
float periodicity(const float* x, int n, int minLag, int maxLag)
{
    std::vector<double> prefix(n + 1, 0.0);   // running sum of squares
    for (int i = 0; i < n; ++i) {
        prefix[i + 1] = prefix[i] + double(x[i]) * x[i];
    }

    float best = 0.f;
    for (int lag = minLag; lag <= maxLag && lag < n - 1; ++lag) {
        double sum = 0.0;
        for (int i = 0; i + lag < n; ++i) {
            sum += double(x[i]) * x[i + lag];
        }
        const double e1 = prefix[n - lag];
        const double e2 = prefix[n] - prefix[lag];
        if (e1 <= 0.0 || e2 <= 0.0) {
            continue;
        }
        best = std::max(best, static_cast<float>(sum / std::sqrt(e1 * e2)));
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
                                                        double minSpacingSecs)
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
        sound[f] = periodicity(frame.data(), window, minLag, maxLag) >= VOICED_CORRELATION;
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

    // Runs of sound, each split at its consonants (legato syllables)
    for (int f = 0; f < frameCount;) {
        if (!sound[f]) {
            ++f;
            continue;
        }
        const int start = f;
        while (f < frameCount && sound[f]) {
            ++f;
        }
        const int end = f;   // one past the last sound frame
        if (end - start < MIN_SYLLABLE_FRAMES) {
            continue;
        }

        struct Dip {
            int frame = 0;
            float depth = 0.f;
        };
        std::vector<Dip> dips;
        for (int i = start + DIP_EDGE_FRAMES; i < end - DIP_EDGE_FRAMES; ++i) {
            bool lowest = true;
            for (int j = std::max(start, i - DIP_LOWEST_FRAMES); j <= std::min(end - 1, i + DIP_LOWEST_FRAMES); ++j) {
                lowest = lowest && (smooth[j] > smooth[i] || (smooth[j] == smooth[i] && j >= i));
            }
            if (!lowest) {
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
            if (depth >= DIP_DB || (depth >= SOFT_DIP_DB && change >= NOVELTY)) {
                dips.push_back({ i, depth });
            }
        }

        // The deepest dips first; each at least minSpacing from the others and near enough
        // to the ends of the run
        std::sort(dips.begin(), dips.end(), [](const Dip& a, const Dip& b) { return a.depth > b.depth; });
        std::vector<int> onsets { start };
        const int edge = minSpacing * 7 / 10;
        for (const Dip& dip : dips) {
            if (dip.frame - start < edge || end - dip.frame < edge) {
                continue;
            }
            bool apart = true;
            for (size_t k = 1; k < onsets.size(); ++k) {
                apart = apart && std::abs(dip.frame - onsets[k]) >= minSpacing;
            }
            if (apart) {
                onsets.push_back(dip.frame);
            }
        }
        std::sort(onsets.begin(), onsets.end());

        for (size_t k = 0; k < onsets.size(); ++k) {
            const int a = onsets[k];
            const int b = k + 1 < onsets.size() ? onsets[k + 1] : end;
            Syllable s;
            s.onset = frameTime(a);
            s.end = k + 1 < onsets.size() ? frameTime(b) : frameTime(end - 1);
            s.peakDb = *std::max_element(db.begin() + a, db.begin() + b);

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

            // a hiss just before the voice (only before a run: inside it the voice goes on)
            if (k == 0) {
                for (int i = std::max(0, a - HISS_REACH_FRAMES); i < a; ++i) {
                    s.fricationFrames += hiss[i];
                }
            }
            result.push_back(s);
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
