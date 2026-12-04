#pragma once
//==============================================================================
// JsonFile.h
//
//  JSON ファイルの読み書き（nlohmann/json v3.11.3。system/external/nlohmann/json.hpp）。
//  ・読み込み：先頭の BOM と、// や /* */ のコメントは無視する。壊れていたら失敗にする
//  ・書き込み：いったん「ファイル名.tmp」へ書いてから置き換える（途中で失敗しても元のファイルを壊さない）
//==============================================================================

#include <filesystem>
#include <string>
#include "external/nlohmann/json.hpp"

namespace JsonFile
{
    /// JSON ファイルを読む。失敗したら false（error に理由を入れる）
    bool Read(const std::filesystem::path& path, nlohmann::json& out, std::string* error = nullptr);
    /// JSON ファイルを書く（字下げ 2 文字・UTF-8）。フォルダがなければ作る。失敗したら false
    bool Write(const std::filesystem::path& path, const nlohmann::json& json, std::string* error = nullptr);
}
