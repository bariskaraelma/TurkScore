/*
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * Makam: microphone input of the Bona window, see bonarecorder.h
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
#include "bonarecorder.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <mutex>
#include <thread>

#ifndef NOMINMAX
#define NOMINMAX   // windows.h, included by miniaudio, must not define min/max
#endif

// The capture device and the decoding of sound files (wav, mp3, flac): no encoding, mixing or
// sound engine
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#ifdef _WIN32
// m4a, aac, wma: Windows Media Foundation
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#endif

using namespace mu::notation::bona;

struct MicRecorder::Impl {
    ma_device device;
    bool opened = false;
    std::string name;

    std::atomic<uint64_t> frames { 0 };     // all frames received since open
    std::atomic<float> level { 0.f };
    std::atomic<bool> recording { false };

    std::mutex mutex;                       // guards the fields below
    bool started = false;                   // the first recorded block has come
    uint64_t startFrame = 0;
    std::vector<float> samples;

    void onData(const float* input, ma_uint32 count)
    {
        float peak = 0.f;
        if (input) {
            for (ma_uint32 i = 0; i < count; ++i) {
                peak = std::max(peak, std::fabs(input[i]));
            }
        }
        level.store(peak);

        const uint64_t before = frames.load();
        if (recording.load()) {
            std::lock_guard<std::mutex> lock(mutex);
            if (!started) {
                started = true;
                startFrame = before;
            }
            if (input) {
                samples.insert(samples.end(), input, input + count);
            } else {
                samples.insert(samples.end(), count, 0.f);
            }
        }
        frames.store(before + count);
    }
};

static void dataCallback(ma_device* device, void* /*output*/, const void* input, ma_uint32 frameCount)
{
    static_cast<MicRecorder::Impl*>(device->pUserData)->onData(static_cast<const float*>(input), frameCount);
}

MicRecorder::MicRecorder()
    : m(std::make_unique<Impl>())
{
}

MicRecorder::~MicRecorder()
{
    close();
}

// miniaudio initializes COM on the thread that opens and closes the device, and on some paths
// uninitializes it unconditionally; the main thread's COM (Qt: drag and drop, file dialogs) must
// stay as it is, so the device is opened and closed on a thread of its own.
template<typename Func>
static void onOwnThread(Func f)
{
    std::thread thread(f);
    thread.join();
}

bool MicRecorder::open(std::string& error)
{
    if (m->opened) {
        return true;
    }

    ma_device_config config = ma_device_config_init(ma_device_type_capture);
    config.capture.format = ma_format_f32;
    config.capture.channels = 1;
    config.sampleRate = SAMPLE_RATE;
    config.periodSizeInMilliseconds = 10;
    config.dataCallback = dataCallback;
    config.pUserData = m.get();

    m->frames.store(0);
    onOwnThread([this, &config, &error]() {
        if (ma_device_init(nullptr, &config, &m->device) != MA_SUCCESS) {
            error = "Mikrofon açılamadı. Bilgisayarda bir mikrofon takılı mı, Windows'un gizlilik ayarlarında "
                    "masaüstü uygulamalarının mikrofona erişimi açık mı?";
            return;
        }

        char name[256] = {};
        if (ma_device_get_name(&m->device, ma_device_type_capture, name, sizeof(name), nullptr) == MA_SUCCESS) {
            m->name = name;
        }

        if (ma_device_start(&m->device) != MA_SUCCESS) {
            ma_device_uninit(&m->device);
            error = "Mikrofon başlatılamadı.";
            return;
        }

        m->opened = true;
    });
    return m->opened;
}

void MicRecorder::close()
{
    if (!m->opened) {
        return;
    }
    m->recording.store(false);
    onOwnThread([this]() { ma_device_uninit(&m->device); });
    m->opened = false;
    m->level.store(0.f);
}

bool MicRecorder::isOpen() const
{
    return m->opened;
}

std::string MicRecorder::deviceName() const
{
    return m->name;
}

float MicRecorder::level() const
{
    return m->level.load();
}

double MicRecorder::nowSecs() const
{
    return static_cast<double>(m->frames.load()) / SAMPLE_RATE;
}

void MicRecorder::beginRecording()
{
    {
        std::lock_guard<std::mutex> lock(m->mutex);
        m->samples.clear();
        m->samples.reserve(SAMPLE_RATE * 120);
        m->started = false;
        m->startFrame = m->frames.load();
    }
    m->recording.store(true);
}

std::vector<float> MicRecorder::endRecording()
{
    m->recording.store(false);
    std::lock_guard<std::mutex> lock(m->mutex);
    std::vector<float> result;
    result.swap(m->samples);
    return result;
}

bool MicRecorder::isRecording() const
{
    return m->recording.load();
}

double MicRecorder::recordingStartSecs() const
{
    std::lock_guard<std::mutex> lock(m->mutex);
    return static_cast<double>(m->startFrame) / SAMPLE_RATE;
}

// A sound file

namespace {
//! mono samples at one rate to another (miniaudio's resampler, with its low-pass filter)
std::vector<float> resampled(const std::vector<float>& samples, int rateIn, int rateOut)
{
    if (rateIn == rateOut || samples.empty()) {
        return samples;
    }
    ma_resampler_config config = ma_resampler_config_init(ma_format_f32, 1, static_cast<ma_uint32>(rateIn),
                                                          static_cast<ma_uint32>(rateOut), ma_resample_algorithm_linear);
    config.linear.lpfOrder = 8;
    ma_resampler resampler;
    if (ma_resampler_init(&config, nullptr, &resampler) != MA_SUCCESS) {
        return {};
    }
    ma_uint64 expected = 0;
    ma_resampler_get_expected_output_frame_count(&resampler, samples.size(), &expected);
    std::vector<float> out(static_cast<size_t>(expected) + 64);
    ma_uint64 framesIn = samples.size();
    ma_uint64 framesOut = out.size();
    ma_resampler_process_pcm_frames(&resampler, samples.data(), &framesIn, out.data(), &framesOut);
    out.resize(static_cast<size_t>(framesOut));
    ma_resampler_uninit(&resampler, nullptr);
    return out;
}

#ifdef _WIN32
std::wstring widePath(const std::string& utf8)
{
    const int length = MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, nullptr, 0);
    std::wstring wide(length > 0 ? length - 1 : 0, L'\0');
    if (length > 1) {
        MultiByteToWideChar(CP_UTF8, 0, utf8.c_str(), -1, wide.data(), length);
    }
    return wide;
}

template<typename T>
void release(T*& p)
{
    if (p) {
        p->Release();
        p = nullptr;
    }
}

//! m4a, aac, wma …: Windows Media Foundation, as mono float at the rate of the file
bool decodeWithMediaFoundation(const std::wstring& path, std::vector<float>& mono, int& rate)
{
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);   // already initialized (STA) is fine
    if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE))) {
        if (SUCCEEDED(com)) {
            CoUninitialize();
        }
        return false;
    }

    bool ok = false;
    IMFSourceReader* reader = nullptr;
    IMFMediaType* wanted = nullptr;
    IMFMediaType* actual = nullptr;
    const DWORD audio = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);
    if (SUCCEEDED(MFCreateSourceReaderFromURL(path.c_str(), nullptr, &reader))
        && SUCCEEDED(reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE))
        && SUCCEEDED(reader->SetStreamSelection(audio, TRUE))
        && SUCCEEDED(MFCreateMediaType(&wanted))
        && SUCCEEDED(wanted->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio))
        && SUCCEEDED(wanted->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_Float))
        && SUCCEEDED(reader->SetCurrentMediaType(audio, nullptr, wanted))
        && SUCCEEDED(reader->GetCurrentMediaType(audio, &actual))) {
        const UINT32 channels = MFGetAttributeUINT32(actual, MF_MT_AUDIO_NUM_CHANNELS, 0);
        rate = static_cast<int>(MFGetAttributeUINT32(actual, MF_MT_AUDIO_SAMPLES_PER_SECOND, 0));
        ok = channels > 0 && rate > 0;
        while (ok) {
            DWORD flags = 0;
            IMFSample* sample = nullptr;
            if (FAILED(reader->ReadSample(audio, 0, nullptr, &flags, nullptr, &sample))) {
                ok = false;
                break;
            }
            if (sample) {
                IMFMediaBuffer* buffer = nullptr;
                if (SUCCEEDED(sample->ConvertToContiguousBuffer(&buffer))) {
                    BYTE* data = nullptr;
                    DWORD length = 0;
                    if (SUCCEEDED(buffer->Lock(&data, nullptr, &length))) {
                        const float* frames = reinterpret_cast<const float*>(data);
                        const size_t count = length / sizeof(float) / channels;
                        for (size_t i = 0; i < count; ++i) {
                            float sum = 0.f;
                            for (UINT32 c = 0; c < channels; ++c) {
                                sum += frames[i * channels + c];
                            }
                            mono.push_back(sum / static_cast<float>(channels));
                        }
                        buffer->Unlock();
                    }
                    release(buffer);
                }
                release(sample);
            }
            if (flags & (MF_SOURCE_READERF_ENDOFSTREAM | MF_SOURCE_READERF_ERROR)) {
                break;
            }
        }
    }
    release(actual);
    release(wanted);
    release(reader);
    MFShutdown();
    if (SUCCEEDED(com)) {
        CoUninitialize();
    }
    return ok && !mono.empty();
}
#endif
}

bool mu::notation::bona::decodeAudioFile(const std::string& path, int sampleRate, std::vector<float>& samples, std::string& error)
{
    samples.clear();

    // wav, mp3, flac: miniaudio, straight to mono at the rate
    ma_decoder_config config = ma_decoder_config_init(ma_format_f32, 1, static_cast<ma_uint32>(sampleRate));
    ma_decoder decoder;
#ifdef _WIN32
    const ma_result opened = ma_decoder_init_file_w(widePath(path).c_str(), &config, &decoder);
#else
    const ma_result opened = ma_decoder_init_file(path.c_str(), &config, &decoder);
#endif
    if (opened == MA_SUCCESS) {
        std::vector<float> block(16384);
        for (;;) {
            ma_uint64 read = 0;
            const ma_result result = ma_decoder_read_pcm_frames(&decoder, block.data(), block.size(), &read);
            samples.insert(samples.end(), block.begin(), block.begin() + static_cast<size_t>(read));
            if (result != MA_SUCCESS || read < block.size()) {
                break;
            }
        }
        ma_decoder_uninit(&decoder);
        if (!samples.empty()) {
            return true;
        }
    }

#ifdef _WIN32
    std::vector<float> mono;
    int rate = 0;
    if (decodeWithMediaFoundation(widePath(path), mono, rate)) {
        samples = resampled(mono, rate, sampleRate);
        if (!samples.empty()) {
            return true;
        }
    }
#endif

    error = "Ses dosyası açılamadı. WAV, MP3, FLAC ya da M4A dosyası seçin.";
    return false;
}
