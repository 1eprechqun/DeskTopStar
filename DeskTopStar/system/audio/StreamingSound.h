#pragma once
//==============================================================================
// StreamingSound.h
//
//  BGM のような長い音のストリーミング再生（ファイルを少しずつ読みながら鳴らす）。
//  ・IMFSourceReader で 16bit PCM にデコードし、IXAudio2SourceVoice に渡す。
//  ・デコードは専用のスレッドで行う。ウィンドウをドラッグしている間は Windows がメインループを止めるが、
//    別スレッドなら音のデータが途切れない。
//  ・0.25 秒分のバッファを 3 つ使い回し、先にキューへ積んでおく。1 つ鳴り終わるたびに
//    OnBufferEnd でイベントが立つので、次のデータを読んで積む。
//  ・ループ再生のときは、ファイルの終わりまで来たら先頭へシークする。
//  ・Stop はスレッドが終わるまで待つ（join）。FadeOut は待たずに戻り、スレッドが音量を下げてから自分で終わる。
//
//  使い方
//    StreamingSound bgm;
//    bgm.Play(L"assets/sound/BGM/xxx.mp3", true);
//    bgm.FadeOut(0.5f);
//  IXAudio2 を解放した後にボイスが残らないよう、AudioEngine::Dispose より前に Stop すること。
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
     * @brief 再生を始めます（鳴っていれば Stop してから始める）。
     * @param path ファイルのパス。作業フォルダからの相対パスでよい（中で GetFullPathNameW で絶対パスにする）。
     * @param loop true なら、終わりまで来たら先頭に戻って繰り返す。
     * @return デコード用のスレッドを起動できたら true。AudioEngine が使えないときは false。
     * @note ファイルが開けない・デコードできないといった失敗はスレッドの中で分かるので、OutputDebugString に出して音を鳴らさずに終わる。
     */
    bool Play(const std::wstring& path, bool loop);

    /// すぐに止める。デコード用のスレッドが終わる（ボイスが破棄される）まで待つ。
    void Stop();
    /// seconds 秒かけて音量を 0 まで下げてから止める（呼んだ側は待たない）。0 以下なら Stop と同じ。
    void FadeOut(float seconds);

    /// 音量（0〜1）。デコード用のスレッドが次にループを回ったときに反映される。
    void  SetVolume(float volume);
    float GetVolume() const { return m_Volume.load(); }

    /// 再生中か（フェードアウト中を含む）。
    bool IsPlaying() const { return m_Thread.joinable() && !m_Finished.load(); }

private:
    /// スレッドで最初に呼ばれる関数。COM（MTA）を初期化して Stream を呼び、終わったら後始末をする。
    void ThreadMain(std::wstring path, bool loop);
    /// デコードしてバッファを積むループ。止める指示・フェードの終わり・（ループしないときの）再生の終わりで戻る。
    void Stream(const std::wstring& path, bool loop);

    std::thread        m_Thread;
    HANDLE             m_WakeEvent   = nullptr;   ///< 自動リセットのイベント。バッファが鳴り終わったときと、止める指示のときに立てる。
    std::atomic<bool>  m_StopRequest { false };
    std::atomic<bool>  m_Finished    { true };
    std::atomic<float> m_Volume      { 1.0f };
    std::atomic<float> m_FadeSeconds { -1.0f };   ///< 0 以上ならフェードアウトの指示あり（値はフェードの時間 [s]）。
};
