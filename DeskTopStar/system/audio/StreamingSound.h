#pragma once
//==============================================================================
// StreamingSound.h
//
//  ファイルを少しずつ読みながら鳴らす音（ストリーミング再生）。BGM のような長い音に使う。
//  ・Media Foundation で mp3 などを読み、16bit PCM に変換して XAudio2 のソースボイスへ送る
//  ・読み込みは専用のスレッドで行う（ウィンドウのドラッグ中などにゲームのループが止まっても、音が途切れない）
//  ・ループ再生のときは、最後まで行ったらファイルの頭に戻る
//  ・止めるときは、すぐ止める（Stop）か、だんだん小さくしてから止める（FadeOut）
//
//  使い方
//    StreamingSound bgm;
//    bgm.Play(L"assets/sound/BGM/xxx.mp3", true);   // ループ再生
//    bgm.FadeOut(0.5f);                              // 0.5 秒で小さくして止める
//  AudioEngine::Dispose より前に、Stop で止めておくこと。
//==============================================================================

#include <Windows.h>
#include <atomic>
#include <string>
#include <thread>

class StreamingSound
{
public:
    StreamingSound() = default;
    ~StreamingSound();

    StreamingSound(const StreamingSound&) = delete;
    StreamingSound& operator=(const StreamingSound&) = delete;

    /**
     * @brief 再生を始めます（鳴っていれば止めてから始める）。
     * @param path ファイルのパス（作業フォルダからの相対パスも使える）
     * @param loop true なら最後まで行ったら頭に戻る
     * @return 読み込み用のスレッドを起こせたら true（音を鳴らせないときは false）。
     *         ファイルが開けないなどの失敗は、Visual Studio の出力に出して鳴らないだけ
     */
    bool Play(const std::wstring& path, bool loop);

    /// すぐに止める（読み込み用のスレッドが終わるまで待つ）
    void Stop();
    /// seconds 秒かけて小さくしてから止める（待たない）。0 以下ならすぐに止める
    void FadeOut(float seconds);

    /// 音量（0〜1）
    void  SetVolume(float volume);
    float GetVolume() const { return m_Volume.load(); }

    /// 鳴っているか（フェードアウトの途中も含む）
    bool IsPlaying() const { return m_Thread.joinable() && !m_Finished.load(); }

private:
    /// 読み込み用のスレッドの中身
    void ThreadMain(std::wstring path, bool loop);
    /// ファイルを開いて、止めるまで（ループしないときは最後まで）鳴らす
    void Stream(const std::wstring& path, bool loop);

    std::thread        m_Thread;
    HANDLE             m_WakeEvent   = nullptr;   ///< バッファが鳴り終わった・止めてほしい、を知らせる
    std::atomic<bool>  m_StopRequest { false };
    std::atomic<bool>  m_Finished    { true };
    std::atomic<float> m_Volume      { 1.0f };
    std::atomic<float> m_FadeSeconds { -1.0f };   ///< 0 以上ならフェードアウトを頼まれている
};
