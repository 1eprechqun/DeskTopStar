#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include "IWindowContent.h"

class IScene;

/**
 * @brief シーン（IScene）を IWindowContent としてウィンドウに載せるクラスです。
 * @details SceneClassFactory に登録した名前でシーンを作り、init・update・draw・dispose を呼ぶ。
 *          シーンは載せたときに作り、外したときに破棄する。隠れている間はシーンを持ったまま止める。
 */
class SceneContent : public IWindowContent
{
public:
    /// @param sceneName SceneClassFactory に登録したシーンの名前（REGISTER_CLASS に書いたクラス名）
    explicit SceneContent(std::string sceneName);
    ~SceneContent() override;

    SceneContent(const SceneContent&) = delete;
    SceneContent& operator=(const SceneContent&) = delete;

    void OnAttach(CWindow& window) override;
    void OnDetach() override;
    void OnSuspend() override;
    void OnResume() override;
    void Update(uint64_t deltaTime) override;
    void Draw(uint64_t deltaTime) override;
    void DrawDebugUI() override;
    const char* GetContentName() const override { return m_SceneName.c_str(); }

    /// 載せているシーン（載せる前・外した後は nullptr）
    IScene* GetScene() const { return m_Scene.get(); }

private:
    std::string             m_SceneName;   // SceneClassFactory に登録した名前
    std::unique_ptr<IScene> m_Scene;       // 載せている間だけ持つ
};
