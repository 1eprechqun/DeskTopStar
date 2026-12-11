#include "StreamingSound.h"

#include <xaudio2.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <vector>
#include "AudioEngine.h"

#pragma comment(lib, "mfreadwrite.lib")
#pragma comment(lib, "mfuuid.lib")

using Microsoft::WRL::ComPtr;

namespace
{
    constexpr std::size_t kBufferCount   = 3;       // 先に積んでおくバッファの数
    constexpr DWORD       kBufferDivisor = 4;       // 1 つのバッファの長さ（1 秒の 1/4）
    constexpr DWORD       kWaitMs        = 100;     // バッファが鳴り終わるのを待つ最長の時間
    constexpr DWORD       kFadeWaitMs    = 10;      // フェードアウト中に音量を変える間隔
    constexpr DWORD       kAudioStream   = static_cast<DWORD>(MF_SOURCE_READER_FIRST_AUDIO_STREAM);

    /// 失敗の理由を Visual Studio の出力に出す
    void LogFailure(const char* what, HRESULT hr)
    {
        char message[160];
        std::snprintf(message, sizeof(message), "[StreamingSound] %s failed (hr=0x%08lX)\n", what, static_cast<unsigned long>(hr));
        OutputDebugStringA(message);
    }

    /// バッファが 1 つ鳴り終わったら、読み込み用のスレッドを起こす
    class VoiceCallback : public IXAudio2VoiceCallback
    {
    public:
        explicit VoiceCallback(HANDLE wakeEvent) : m_WakeEvent(wakeEvent) {}

        void STDMETHODCALLTYPE OnBufferEnd(void* /*context*/) override { SetEvent(m_WakeEvent); }

        void STDMETHODCALLTYPE OnVoiceProcessingPassStart(UINT32 /*bytesRequired*/) override {}
        void STDMETHODCALLTYPE OnVoiceProcessingPassEnd() override {}
        void STDMETHODCALLTYPE OnStreamEnd() override {}
        void STDMETHODCALLTYPE OnBufferStart(void* /*context*/) override {}
        void STDMETHODCALLTYPE OnLoopEnd(void* /*context*/) override {}
        void STDMETHODCALLTYPE OnVoiceError(void* /*context*/, HRESULT /*error*/) override {}

    private:
        HANDLE m_WakeEvent;
    };

    /// 作業フォルダからの相対パスを、絶対パスにする（Media Foundation に渡すため）
    std::wstring ToFullPath(const std::wstring& path)
    {
        const DWORD length = GetFullPathNameW(path.c_str(), 0, nullptr, nullptr);
        if (length == 0)
        {
            return path;
        }
        std::wstring full(length, L'\0');
        const DWORD written = GetFullPathNameW(path.c_str(), length, full.data(), nullptr);
        if (written == 0 || written >= length)
        {
            return path;
        }
        full.resize(written);
        return full;
    }
}

StreamingSound::~StreamingSound()
{
    Stop();
}

bool StreamingSound::Play(const std::wstring& path, bool loop)
{
    Stop();

    if (!AudioEngine::IsAvailable())
    {
        return false;
    }

    m_WakeEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);   // 自動で戻るイベント
    if (m_WakeEvent == nullptr)
    {
        return false;
    }

    m_StopRequest = false;
    m_FadeSeconds = -1.0f;
    m_Finished    = false;
    m_Thread      = std::thread(&StreamingSound::ThreadMain, this, ToFullPath(path), loop);
    return true;
}

void StreamingSound::Stop()
{
    if (m_Thread.joinable())
    {
        m_StopRequest = true;
        if (m_WakeEvent != nullptr)
        {
            SetEvent(m_WakeEvent);
        }
        m_Thread.join();
    }
    if (m_WakeEvent != nullptr)
    {
        CloseHandle(m_WakeEvent);
        m_WakeEvent = nullptr;
    }
    m_Finished = true;
}

void StreamingSound::FadeOut(float seconds)
{
    if (!IsPlaying())
    {
        return;
    }
    if (seconds <= 0.0f)
    {
        Stop();
        return;
    }
    m_FadeSeconds = seconds;
    SetEvent(m_WakeEvent);
}

void StreamingSound::SetVolume(float volume)
{
    m_Volume = std::clamp(volume, 0.0f, 1.0f);
}

void StreamingSound::ThreadMain(std::wstring path, bool loop)
{
    // Media Foundation の読み込みは、このスレッドで使う（MTA で初期化する）
    const HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    Stream(path, loop);

    if (SUCCEEDED(com))
    {
        CoUninitialize();
    }
    m_Finished = true;
}

void StreamingSound::Stream(const std::wstring& path, bool loop)
{
    IXAudio2* xaudio = AudioEngine::GetXAudio2();
    if (xaudio == nullptr)
    {
        return;
    }

    // ---- ファイルを開き、16bit PCM で読み出すようにする ----
    ComPtr<IMFSourceReader> reader;
    HRESULT hr = MFCreateSourceReaderFromURL(path.c_str(), nullptr, reader.GetAddressOf());
    if (FAILED(hr))
    {
        LogFailure("MFCreateSourceReaderFromURL", hr);
        return;
    }
    reader->SetStreamSelection(static_cast<DWORD>(MF_SOURCE_READER_ALL_STREAMS), FALSE);
    reader->SetStreamSelection(kAudioStream, TRUE);

    ComPtr<IMFMediaType> request;
    MFCreateMediaType(request.GetAddressOf());
    request->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Audio);
    request->SetGUID(MF_MT_SUBTYPE, MFAudioFormat_PCM);
    request->SetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, 16);
    hr = reader->SetCurrentMediaType(kAudioStream, nullptr, request.Get());
    if (FAILED(hr))
    {
        LogFailure("SetCurrentMediaType", hr);
        return;
    }

    ComPtr<IMFMediaType> actual;
    hr = reader->GetCurrentMediaType(kAudioStream, actual.GetAddressOf());
    if (FAILED(hr))
    {
        LogFailure("GetCurrentMediaType", hr);
        return;
    }
    WAVEFORMATEX* format     = nullptr;
    UINT32        formatSize = 0;
    hr = MFCreateWaveFormatExFromMFMediaType(actual.Get(), &format, &formatSize);
    if (FAILED(hr) || format == nullptr)
    {
        LogFailure("MFCreateWaveFormatExFromMFMediaType", hr);
        return;
    }

    // 1 つのバッファの大きさ（1 秒の 1/4。サンプルの境目にそろえる）
    const DWORD blockAlign  = (std::max)(static_cast<DWORD>(format->nBlockAlign), 1ul);
    const DWORD bufferBytes = (std::max)(format->nAvgBytesPerSec / kBufferDivisor / blockAlign, 1ul) * blockAlign;

    // ---- ソースボイスを作る ----
    VoiceCallback        callback(m_WakeEvent);
    IXAudio2SourceVoice* voice = nullptr;
    hr = xaudio->CreateSourceVoice(&voice, format, 0, XAUDIO2_DEFAULT_FREQ_RATIO, &callback);
    CoTaskMemFree(format);
    if (FAILED(hr) || voice == nullptr)
    {
        LogFailure("CreateSourceVoice", hr);
        return;
    }
    voice->SetVolume(m_Volume.load());
    voice->Start(0);

    // ---- 止めるまで、バッファを読んでは積む ----
    std::array<std::vector<BYTE>, kBufferCount> buffers;
    std::size_t next       = 0;       // 次に使うバッファ（積んだ順に使い回す。積める数が空けば一番古いものは鳴り終わっている）
    bool        endOfData  = false;   // もう読むものがない（ループしないで最後まで読んだ・読み込みに失敗した）
    bool        fading     = false;
    float       fadeLength = 0.0f;
    auto        fadeStart  = std::chrono::steady_clock::now();

    while (!m_StopRequest.load())
    {
        // フェードアウト：頼まれた時刻からの経過で音量を下げ、0 になったら止める
        float gain = 1.0f;
        if (!fading && m_FadeSeconds.load() >= 0.0f)
        {
            fading     = true;
            fadeLength = m_FadeSeconds.load();
            fadeStart  = std::chrono::steady_clock::now();
        }
        if (fading)
        {
            const float elapsed = std::chrono::duration<float>(std::chrono::steady_clock::now() - fadeStart).count();
            if (fadeLength <= 0.0f || elapsed >= fadeLength)
            {
                break;
            }
            gain = 1.0f - elapsed / fadeLength;
        }
        voice->SetVolume(m_Volume.load() * gain);

        XAUDIO2_VOICE_STATE state{};
        voice->GetState(&state, XAUDIO2_VOICE_NOSAMPLESPLAYED);

        if (!endOfData && state.BuffersQueued < kBufferCount)
        {
            // 次のバッファを、1 つ分の大きさになるまで読む
            std::vector<BYTE>& buffer = buffers[next];
            buffer.clear();
            bool readSinceSeek = false;   // 頭に戻ってから読めたか（中身のないファイルで回り続けないように）
            bool seeked        = false;
            while (buffer.size() < bufferBytes)
            {
                DWORD           flags = 0;
                ComPtr<IMFSample> sample;
                hr = reader->ReadSample(kAudioStream, 0, nullptr, &flags, nullptr, sample.GetAddressOf());
                if (FAILED(hr))
                {
                    LogFailure("ReadSample", hr);
                    endOfData = true;
                    break;
                }
                if (flags & MF_SOURCE_READERF_ENDOFSTREAM)
                {
                    if (!loop || (seeked && !readSinceSeek))
                    {
                        endOfData = true;
                        break;
                    }
                    // 頭に戻る
                    PROPVARIANT position;
                    PropVariantInit(&position);
                    position.vt             = VT_I8;
                    position.hVal.QuadPart  = 0;
                    hr = reader->SetCurrentPosition(GUID_NULL, position);
                    PropVariantClear(&position);
                    if (FAILED(hr))
                    {
                        LogFailure("SetCurrentPosition", hr);
                        endOfData = true;
                        break;
                    }
                    seeked        = true;
                    readSinceSeek = false;
                    continue;
                }
                if (!sample)
                {
                    continue;
                }

                ComPtr<IMFMediaBuffer> media;
                if (FAILED(sample->ConvertToContiguousBuffer(media.GetAddressOf())))
                {
                    continue;
                }
                BYTE* data   = nullptr;
                DWORD length = 0;
                if (SUCCEEDED(media->Lock(&data, nullptr, &length)))
                {
                    buffer.insert(buffer.end(), data, data + length);
                    media->Unlock();
                    readSinceSeek = readSinceSeek || (length > 0);
                }
            }

            if (!buffer.empty())
            {
                XAUDIO2_BUFFER submit{};
                submit.AudioBytes = static_cast<UINT32>(buffer.size());
                submit.pAudioData = buffer.data();
                submit.Flags      = endOfData ? XAUDIO2_END_OF_STREAM : 0;
                if (FAILED(voice->SubmitSourceBuffer(&submit)))
                {
                    break;
                }
                next = (next + 1) % kBufferCount;
            }
            continue;   // まだ積めるなら続けて読む
        }

        // ループしないで最後まで鳴り終わった
        if (endOfData && state.BuffersQueued == 0)
        {
            break;
        }

        // バッファが鳴り終わる（または止めてほしいと言われる）まで待つ
        WaitForSingleObject(m_WakeEvent, fading ? kFadeWaitMs : kWaitMs);
    }

    // ---- 片付け（DestroyVoice は、ボイスがバッファを使い終わるまで待つ）----
    voice->Stop(0);
    voice->FlushSourceBuffers();
    voice->DestroyVoice();
}
