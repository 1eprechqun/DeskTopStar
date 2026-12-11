#include "AudioEngine.h"

#include <Windows.h>
#include <xaudio2.h>
#include <mfapi.h>
#include <wrl/client.h>
#include <cstdio>

#pragma comment(lib, "xaudio2.lib")
#pragma comment(lib, "mfplat.lib")

namespace
{
    Microsoft::WRL::ComPtr<IXAudio2> g_xaudio;
    IXAudio2MasteringVoice*          g_master    = nullptr;
    bool                             g_mfStarted = false;

    /// 失敗の理由を Visual Studio の出力に出す
    void LogFailure(const char* what, HRESULT hr)
    {
        char message[160];
        std::snprintf(message, sizeof(message), "[AudioEngine] %s failed (hr=0x%08lX)\n", what, static_cast<unsigned long>(hr));
        OutputDebugStringA(message);
    }
}

bool AudioEngine::Init()
{
    if (g_xaudio)
    {
        return true;   // 初期化済み
    }

    // Media Foundation（ファイルの読み込みと変換）
    HRESULT hr = MFStartup(MF_VERSION, MFSTARTUP_FULL);
    if (FAILED(hr))
    {
        LogFailure("MFStartup", hr);
        Dispose();
        return false;
    }
    g_mfStarted = true;

    // XAudio2 とマスターボイス（音を出す機器がないと、ここで失敗する）
    hr = XAudio2Create(g_xaudio.GetAddressOf(), 0, XAUDIO2_DEFAULT_PROCESSOR);
    if (FAILED(hr))
    {
        LogFailure("XAudio2Create", hr);
        Dispose();
        return false;
    }
    hr = g_xaudio->CreateMasteringVoice(&g_master);
    if (FAILED(hr))
    {
        LogFailure("CreateMasteringVoice", hr);
        Dispose();
        return false;
    }
    return true;
}

void AudioEngine::Dispose()
{
    if (g_master != nullptr)
    {
        g_master->DestroyVoice();
        g_master = nullptr;
    }
    g_xaudio.Reset();

    if (g_mfStarted)
    {
        MFShutdown();
        g_mfStarted = false;
    }
}

bool AudioEngine::IsAvailable()
{
    return g_xaudio && g_master != nullptr;
}

IXAudio2* AudioEngine::GetXAudio2()
{
    return IsAvailable() ? g_xaudio.Get() : nullptr;
}
