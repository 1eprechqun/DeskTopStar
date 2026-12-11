#pragma once
//==============================================================================
// AudioEngine.h
//
//  音を鳴らす仕組みの土台（全体で 1 つ）。
//  ・XAudio2 とマスターボイス（音の出口）を作る
//  ・Media Foundation を始める（mp3 などを読みながら PCM に変換するのに使う）
//  初期化に失敗したとき（音を出す機器がないなど）は、音が鳴らないだけでゲームは続ける。
//
//  使い方
//    gameinit    : AudioEngine::Init();
//    gamedispose : 音（StreamingSound など）をすべて止めてから AudioEngine::Dispose();
//==============================================================================

struct IXAudio2;

namespace AudioEngine
{
    /// 初期化する。成功したら true（失敗しても、音が鳴らないだけで続けてよい）
    bool Init();
    /// 終了する（音のボイスをすべて破棄してから呼ぶ）
    void Dispose();

    /// 音を鳴らせるか（初期化に成功しているか）
    bool IsAvailable();
    /// XAudio2（初期化に失敗していれば nullptr）
    IXAudio2* GetXAudio2();
}
