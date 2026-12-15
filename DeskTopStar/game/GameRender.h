#pragma once
//==============================================================================
// GameRender.h
//
//  ゲームの画面で共通に使う描画の関数。
//  ・シェーダは初めて使うときに作って ShaderManager に登録する。登録名は MymodelScene と同じなので、
//    どちらが先に作っても同じシェーダを使う。
//  ・恒星の向き（方位・仰角）から平行光源を作り、Renderer に設定する（定数バッファ b4）。
//==============================================================================

#include "../system/commontypes.h"

class CShader;

namespace GameRender
{
    /// 頂点ライティングのシェーダ（頂点カラー × MATERIAL × LIGHT）。まだなければ作って登録する。
    CShader* GetVertexLightingShader();
    /// PBR のシェーダ（CGmdlMeshRenderer::DrawPbr で使う）。まだなければ作って登録する。
    CShader* GetPbrShader();
    /// ライティングなしのシェーダ（頂点カラー × MATERIAL の Diffuse をそのまま出す）。まだなければ作って登録する。
    CShader* GetUnlitShader();

    /**
     * @brief 恒星の向きから平行光源を作り、Renderer::SetLight で設定します。
     * @param sunAzimuth   恒星の方位 [rad]。0 で +Z 方向、増やすと +X 方向へ回る。
     * @param sunElevation 恒星の仰角 [rad]。プラスなら上から照らす。
     * @param intensity    光の強さ（光の色に掛ける）。
     * @param ambient      環境光の強さ（環境光は色を付けない）。
     * @param color        光の色（初期値は白）。
     * @note LIGHT::Direction は「光が進む向き」なので、恒星のある方向を反対向きにして入れる。
     */
    void ApplySunLight(float sunAzimuth, float sunElevation, float intensity, float ambient,
                       const Color& color = Color(1.0f, 1.0f, 1.0f, 1.0f));

    /**
     * @brief 恒星のある向き（ベクトル）から平行光源を作り、Renderer::SetLight で設定します。
     * @param toSun     恒星のある向き（長さは 1 でなくてよい。中で正規化する）。
     * @param intensity 光の強さ（光の色に掛ける）。
     * @param ambient   環境光の強さ（環境光は色を付けない）。
     * @param color     光の色（初期値は白）。
     */
    void ApplySunLightDirection(const Vector3& toSun, float intensity, float ambient,
                                const Color& color = Color(1.0f, 1.0f, 1.0f, 1.0f));
}
