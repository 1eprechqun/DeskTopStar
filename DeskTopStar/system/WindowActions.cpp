#include "WindowActions.h"

#include "CWindow.h"
#include "WindowSizeConfig.h"
#include "UserSettings.h"

void WindowActions::SetPinned(WindowId id, bool pinned)
{
    if (CWindow* window = WindowManager::GetWindowById(id); window && window->IsAlive())
    {
        window->SetPinned(pinned);
    }
}

void WindowActions::SetPositionLocked(WindowId id, bool locked)
{
    if (CWindow* window = WindowManager::GetWindowById(id); window && window->IsAlive())
    {
        window->SetPositionLocked(locked);
    }
}

void WindowActions::SetTopmostMode(bool topmost)
{
    // 全ウィンドウへの適用と、ユーザー用の設定への保存は WindowManager が行う
    WindowManager::SetDisplayMode(topmost ? DisplayMode::Topmost : DisplayMode::Windowed);
}

void WindowActions::SetSizePercent(WindowId id, float percent)
{
    const CWindow* window = WindowManager::GetWindowById(id);
    if (window == nullptr || !window->IsAlive())
    {
        return;
    }
    // 大きさの設定は種類ごとなので、同じ種類の全ウィンドウに適用する
    WindowSizeConfig::SetPercent(window->GetTypeName(), percent);
    WindowManager::ApplySizeToType(window->GetTypeName());
    UserSettings::SaveIfChanged();
}

void WindowActions::SetRestoreOpenWindows(bool restore)
{
    UserSettings::SetRestoreOpenWindows(restore);
    UserSettings::SaveIfChanged();
}
