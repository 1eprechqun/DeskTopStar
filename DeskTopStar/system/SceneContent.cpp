#include "SceneContent.h"

#include <utility>
#include "IScene.h"
#include "SceneClassFactory.h"

SceneContent::SceneContent(std::string sceneName)
    : m_SceneName(std::move(sceneName))
{
}

SceneContent::~SceneContent()
{
    // 外さずに破棄されたときのため（通常は WindowManager が外してから破棄する）
    SceneContent::OnDetach();
}

void SceneContent::OnAttach(CWindow& /*window*/)
{
    // 二重に載せられたときは、前のシーンを片付けてから作り直す
    SceneContent::OnDetach();

    m_Scene = SceneClassFactory::getInstance().create(m_SceneName);
    if (m_Scene)
    {
        m_Scene->init();
    }
}

void SceneContent::OnDetach()
{
    if (m_Scene)
    {
        m_Scene->dispose();
        m_Scene.reset();
    }
}

void SceneContent::OnSuspend()
{
    if (m_Scene)
    {
        m_Scene->suspend();
    }
}

void SceneContent::OnResume()
{
    if (m_Scene)
    {
        m_Scene->resume();
    }
}

void SceneContent::Update(uint64_t deltaTime)
{
    if (m_Scene)
    {
        m_Scene->update(deltaTime);
    }
}

void SceneContent::Draw(uint64_t deltaTime)
{
    if (m_Scene)
    {
        m_Scene->draw(deltaTime);
    }
}

void SceneContent::DrawDebugUI()
{
    if (m_Scene)
    {
        m_Scene->debugui();
    }
}
