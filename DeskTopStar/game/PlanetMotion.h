#pragma once
//==============================================================================
// PlanetMotion.h
//
//  自分の星の自転と公転（恒星の回り方）を、全体で 1 つだけ持つ。
//  ・ステーションの画面（背景の星）と自分の星の画面で同じ値を使うので、画面を切り替えても
//    星の昼の側・夜の側がずれない。
//  ・角度は game.cpp の gameupdate から毎フレーム 1 回だけ進める（どの画面を出していても進む）。
//
//  考え方（公転の座標）
//    星の中心を原点にし、公転の面を XZ 平面（公転の軸は +Y）とする座標を決めて、その中で
//      ・恒星のある向き：(sin φ, 0, cos φ)          φ = 公転の角度
//      ・星の向き      ：Ry(自転の角度) × Rz(軸の傾き)
//    とする。各画面は「公転の座標 → その画面」の回転を 1 つだけ持ち、星の行列と恒星の向きの
//    両方に同じ回転を掛ける。星と恒星を一緒に回すので、星から見た恒星の向きはどの画面でも同じになる。
//
//  使い方
//    PlanetMotion::Update(deltaTime);                                       // game.cpp で毎フレーム 1 回
//    world = S × PlanetMotion::GetBodyRotation() × orbitToWorld × T;       // 星の行列
//    toSun = Vector3::TransformNormal(PlanetMotion::GetToSun(), orbitToWorld); // 恒星の向き
//==============================================================================

#include <cstdint>
#include "../system/commontypes.h"

/// 自転と公転の値。Debug の ImGui パネル「Planet Motion」で変える（保存はしない）。
struct PlanetMotionSettings
{
    float spinSpeed  = -7.0f;    ///< 自転の速さ [deg/s]。
    float orbitSpeed = 7.0f;     ///< 公転の速さ [deg/s]（恒星が回って見える速さ）。
    float axisTilt   = -23.0f;   ///< 自転の軸の傾き [deg]（公転の軸 +Y から、Z 軸まわりに傾ける）。
};

namespace PlanetMotion
{
    /// 共有している自転と公転の値。
    PlanetMotionSettings& GetSettings();

    /// 自転と公転の角度を進める。deltaTime は [us]（1 フレームが長くかかったときに飛ばないよう、0.1 秒までに抑える）。
    void Update(uint64_t deltaTime);
    /// 自転と公転の角度を seconds 秒ぶん進める（閉じていた間の進み・Debug 用。上限なし）。
    void Advance(float seconds);

    /// 自転の角度 [deg]（0〜360）。
    float GetSpinAngle();
    /// 公転の角度 [deg]（0〜360）。
    float GetOrbitAngle();
    /// 角度を変える（セーブから読んだとき用。0〜360 に収める）。
    void SetSpinAngle(float degrees);
    void SetOrbitAngle(float degrees);
    /// 角度を初めの値に戻す（新しい星にするとき用。速さ・傾きは変えない）。
    void ResetAngles();

    /// 星の向き（半径 1 の星のメッシュ → 公転の座標）の回転。自転してから軸を傾ける。
    Matrix4x4 GetBodyRotation();
    /// 公転の座標での、星から見た恒星の向き（長さ 1）。
    Vector3 GetToSun();

    /// Debug の ImGui パネル「Planet Motion」。
    void DrawDebugUI();
}
