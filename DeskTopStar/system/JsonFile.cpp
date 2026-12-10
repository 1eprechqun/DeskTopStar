#include "JsonFile.h"
#include <fstream>
#include <iterator>
#include <system_error>

namespace
{
    void SetError(std::string* error, const std::string& message)
    {
        if (error != nullptr)
        {
            *error = message;
        }
    }
}

bool JsonFile::Read(const std::filesystem::path& path, nlohmann::json& out, std::string* error)
{
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs)
    {
        SetError(error, "file not found");
        return false;
    }

    std::string text((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());

    // UTF-8 の BOM が付いていたら外す
    if (text.size() >= 3 && text.compare(0, 3, "\xEF\xBB\xBF") == 0)
    {
        text.erase(0, 3);
    }

    // 例外を出さずに読む（壊れていたら is_discarded になる）。コメントは無視する
    nlohmann::json json = nlohmann::json::parse(text, nullptr, false, true);
    if (json.is_discarded())
    {
        SetError(error, "parse error");
        return false;
    }

    out = std::move(json);
    return true;
}

bool JsonFile::Write(const std::filesystem::path& path, const nlohmann::json& json, std::string* error)
{
    std::error_code ec;

    // 保存先のフォルダがなければ作る
    if (path.has_parent_path())
    {
        std::filesystem::create_directories(path.parent_path(), ec);
        if (ec)
        {
            SetError(error, "cannot create folder");
            return false;
        }
    }

    // いったん一時ファイルへ書く
    std::filesystem::path tempPath = path;
    tempPath += ".tmp";
    {
        std::ofstream ofs(tempPath, std::ios::binary | std::ios::trunc);
        if (!ofs)
        {
            SetError(error, "cannot open file for writing");
            return false;
        }
        // UTF-8 として正しくない文字は 置き換え文字 U+FFFD（�）にする（そのままだと例外が出るため）
        const std::string text = json.dump(2, ' ', false, nlohmann::json::error_handler_t::replace) + "\n";
        ofs.write(text.data(), static_cast<std::streamsize>(text.size()));
        if (!ofs)
        {
            SetError(error, "write failed");
            ofs.close();
            std::filesystem::remove(tempPath, ec);
            return false;
        }
    }

    // 書き終わってから置き換える（元のファイルがあっても置き換わる）
    std::filesystem::rename(tempPath, path, ec);
    if (ec)
    {
        SetError(error, "cannot replace file");
        std::error_code ignore;
        std::filesystem::remove(tempPath, ignore);
        return false;
    }
    return true;
}
