#pragma once
//==============================================================================
// GameAssets.h
//
//  ゲームで使うアセットのパス。
//  同じパスを複数の .cpp に直接書かないよう、ここにまとめる。
//==============================================================================

namespace GameModels
{
    /// 宇宙ステーション（ISS）。テクスチャは 1024 版を参照する mtl から変換したもの。
    inline constexpr const char* kStation = "assets/model/ISS_lowpory/ISS_low2_1024PBR.gmdl";
    /// 自分の星に生える木（Maya で変換を固めた lowpolytree02 を変換したもの。根元が y = 0）。
    inline constexpr const char* kTree    = "assets/model/tree/lowpolytree02PBR.gmdl";
}

namespace GameTextures
{
    /// ステーションと自分の星の画面の後ろに敷く星空（端どうしがつながるように作った 512×512 の画像）。
    inline constexpr const char* kSpaceBackground = "assets/texture/BackGround.png";
}
