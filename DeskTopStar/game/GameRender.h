#pragma once
//==============================================================================
// GameRender.h
//
//  ゲームの画面で共通に使う描画の準備。
//  ・シェーダ（頂点ライティング・PBR）を、まだ登録されていなければ作って登録する
//    （登録名はモデル表示のシーンと同じなので、どちらが先に作っても共有される）
//  ・恒星の向きから平行光源を作って Renderer に設定する
//==============================================================================

class CShader;

namespace GameRender
{
    /// 頂点ライティングのシェーダ（頂点カラー × マテリアル × 平行光源）
    CShader* GetVertexLightingShader();
    /// PBR のシェーダ（gmdl の PBR マテリアルで描く）
    CShader* GetPbrShader();

    /**
     * @brief 恒星の向きから平行光源を作り、Renderer に設定します。
     * @param sunAzimuth   恒星の方位（ラジアン。0 で +Z 側、増えると +X 側へ回る）
     * @param sunElevation 恒星の高さ（ラジアン。0 で水平、+ で上から照らす）
     * @param intensity    光の強さ（白い光に掛ける）
     * @param ambient      環境光の明るさ（影の側の明るさ）
     */
    void ApplySunLight(float sunAzimuth, float sunElevation, float intensity, float ambient);
}
