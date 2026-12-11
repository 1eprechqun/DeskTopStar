#pragma once
//==============================================================================
// AudioEngine.h
//
//  音を鳴らすための初期化と、共通で使うオブジェクトの管理（ゲーム全体で 1 つ）。
//  ・IXAudio2 とマスタリングボイスを作る。
//  ・Media Foundation を開始する（StreamingSound で mp3 などをデコードするのに使う）。
//  音を出す機器がない PC などで初期化に失敗しても、エラーで止めずに音なしで動かす
//  （そのときは IsAvailable が false のまま）。
//
//  呼び出し順
//    gameinit    : AudioEngine::Init();
//    gamedispose : すべてのボイス（StreamingSound など）を停止してから AudioEngine::Dispose();
//==============================================================================

struct IXAudio2;

namespace AudioEngine
{
    /// 初期化する。失敗したら途中まで作ったものを解放して false を返す（そのまま音なしで続けてよい）。
    bool Init();
    /// 解放する。先にすべてのソースボイスを DestroyVoice しておくこと。
    void Dispose();

    /// 初期化に成功していて、音を鳴らせるか。
    bool IsAvailable();
    /// IXAudio2。音を鳴らせないときは nullptr。
    IXAudio2* GetXAudio2();
}
