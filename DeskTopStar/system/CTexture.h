#pragma once

#include	<d3d11.h>
#include	<string>
#include	<wrl/client.h>							// ComPtrの定義を含むヘッダファイル
#include	<filesystem>
#include	"NonCopyable.h"

using Microsoft::WRL::ComPtr;

// テクスチャを扱うクラス
class CTexture : NonCopyable
{
	std::string m_texname{};						// ファイル名
	ComPtr<ID3D11ShaderResourceView> m_srv{};		// シェーダーリソースビュー

	int m_width{};									// 幅
	int m_height{};									// 高さ
	int m_bpp{};									// BPP
public:
	// generateMips : true でミップマップを作る（UI のアイコンなど、縮小して表示する画像向け）。
	//   GPU で作るため、メインスレッドから読むときだけ true にすること（モデルのテクスチャは別スレッドで読まれる）。
	//   DDS はファイルに入っているミップマップをそのまま使うので、この指定は使わない。
	bool Load(const std::string& filename, bool generateMips = false);
	bool LoadFromFemory(const unsigned char* data,int len);

	bool Load(const std::u8string& filename, bool generateMips = false);		// 20250711

	void SetGPU();
	void SetGPU(int slot);							// 任意のスロットへセット（法線マップ t4 など）

	int GetWidth() { return m_width; }				// 20260414
	int GetHeight() { return m_height; }			// 20260414

	// 読み込み済みテクスチャ（SRV）のキャッシュを全て破棄する
	// （デバイスを解放する前に呼んでおくと行儀がよい）
	static void ClearCache();						// 20261016 高速化

};