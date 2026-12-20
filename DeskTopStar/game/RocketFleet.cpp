#include "RocketFleet.h"

#include <algorithm>
#include <numeric>
#include <unordered_map>
#include "GameMaster.h"

namespace
{
    constexpr const char* kStateIdle      = "idle";
    constexpr const char* kStateTraveling = "traveling";
    constexpr const char* kStateArrived   = "arrived";

    const char* ToKey(RocketState state)
    {
        switch (state)
        {
        case RocketState::Traveling: return kStateTraveling;
        case RocketState::Arrived:   return kStateArrived;
        case RocketState::Idle:
        default:                     return kStateIdle;
        }
    }

    RocketState FromKey(const std::string& key)
    {
        if (key == kStateTraveling) { return RocketState::Traveling; }
        if (key == kStateArrived)   { return RocketState::Arrived; }
        return RocketState::Idle;
    }

    /// 星をマスターデータから探す（なければ nullptr）。
    const StarDef* FindStar(const std::string& starId)
    {
        for (const StarDef& star : GameMaster::Get().stars)
        {
            if (star.id == starId)
            {
                return &star;
            }
        }
        return nullptr;
    }

    /// 星の Tier の出やすさ（StarDef::tierWeights）で Tier を 1 つ選ぶ。出やすさが全部 0 ならコモン。
    MaterialTier PickTier(const StarDef& star, std::mt19937& random)
    {
        const float total = std::accumulate(star.tierWeights.begin(), star.tierWeights.end(), 0.0f);
        if (total <= 0.0f)
        {
            return MaterialTier::Common;
        }
        std::discrete_distribution<int> dist(star.tierWeights.begin(), star.tierWeights.end());
        return static_cast<MaterialTier>(dist(random));
    }

    /// 個数（minCount〜maxCount）を決めてから、1 個ずつ Tier を決めて、その Tier の素材（gear なら ギア）から 1 つ選ぶ。
    /// 選んだ素材の個数を counts に足す。
    void RollItems(const StarDef& star, bool gear, int minCount, int maxCount,
                   std::mt19937& random, std::unordered_map<std::string, int>& counts)
    {
        minCount = (std::max)(minCount, 0);
        maxCount = (std::max)(maxCount, minCount);
        const int count = std::uniform_int_distribution<int>(minCount, maxCount)(random);

        const std::vector<MaterialDef>& materials = GameMaster::Get().materials;
        std::vector<const MaterialDef*> candidates;
        for (int i = 0; i < count; ++i)
        {
            const MaterialTier tier = PickTier(star, random);
            candidates.clear();
            for (const MaterialDef& def : materials)
            {
                if (def.tier == tier && def.gear == gear)
                {
                    candidates.push_back(&def);   // 素材なら 4 種類、ギアなら 1 種類
                }
            }
            if (candidates.empty())
            {
                continue;   // その Tier の素材がマスターデータにない
            }
            const std::size_t pick = std::uniform_int_distribution<std::size_t>(0, candidates.size() - 1)(random);
            ++counts[candidates[pick]->id];
        }
    }
}

float Rocket::GetProgress() const
{
    if (state == RocketState::Arrived)
    {
        return 1.0f;
    }
    if (state != RocketState::Traveling || totalSeconds <= 0.0f)
    {
        return 0.0f;
    }
    return std::clamp(1.0f - remainingSeconds / totalSeconds, 0.0f, 1.0f);
}

RocketFleet& RocketFleet::Get()
{
    static RocketFleet s_fleet;
    return s_fleet;
}

int RocketFleet::CountIdle() const
{
    return static_cast<int>(std::count_if(m_Rockets.begin(), m_Rockets.end(),
                                          [](const Rocket& r) { return r.state == RocketState::Idle; }));
}

bool RocketFleet::Dispatch(const std::string& starId)
{
    const StarDef* star = FindStar(starId);
    if (star == nullptr || star->requiredRocketLevel > GetLevel())
    {
        return false;
    }
    const auto it = std::find_if(m_Rockets.begin(), m_Rockets.end(),
                                 [](const Rocket& r) { return r.state == RocketState::Idle; });
    if (it == m_Rockets.end())
    {
        return false;   // 待機中のロケットがない
    }
    it->state            = RocketState::Traveling;
    it->starId           = starId;
    it->totalSeconds     = (std::max)(star->dispatchMinutes * 60.0f, 1.0f);
    it->remainingSeconds = it->totalSeconds;
    return true;
}

bool RocketFleet::Collect(const std::string& starId, std::vector<ItemCount>* outItems)
{
    const auto it = std::find_if(m_Rockets.begin(), m_Rockets.end(),
                                 [&starId](const Rocket& r) { return r.state == RocketState::Arrived && r.starId == starId; });
    if (it == m_Rockets.end())
    {
        return false;
    }
    // 素材とギアを抽選する。
    std::unordered_map<std::string, int> counts;
    if (const StarDef* star = FindStar(starId))
    {
        RollItems(*star, false, star->materialMin, star->materialMax, m_Random, counts);
        RollItems(*star, true,  star->gearMin,     star->gearMax,     m_Random, counts);
    }

    // マスターデータの並び（Tier の低い順）で、素材 → ギアの順に一覧にする（表示のときに見やすいように）。
    std::vector<ItemCount> items;
    for (const bool gear : { false, true })
    {
        for (const MaterialDef& def : GameMaster::Get().materials)
        {
            if (def.gear != gear)
            {
                continue;
            }
            if (const auto found = counts.find(def.id); found != counts.end())
            {
                items.push_back({ def.id, found->second });
            }
        }
    }
    Inventory::Get().AddItems(items);
    if (outItems != nullptr)
    {
        *outItems = std::move(items);
    }

    *it = Rocket{};
    return true;
}

void RocketFleet::Advance(float seconds)
{
    for (Rocket& rocket : m_Rockets)
    {
        if (rocket.state != RocketState::Traveling)
        {
            continue;
        }
        rocket.remainingSeconds -= seconds;
        if (rocket.remainingSeconds <= 0.0f)
        {
            rocket.remainingSeconds = 0.0f;
            rocket.state            = RocketState::Arrived;   // 受け取りを待つ（自動では受け取らない）
        }
    }
}

bool RocketFleet::IsFinished() const
{
    return std::none_of(m_Rockets.begin(), m_Rockets.end(),
                        [](const Rocket& r) { return r.state == RocketState::Traveling; });
}

void RocketFleet::WriteSave(nlohmann::json& section) const
{
    nlohmann::json list = nlohmann::json::array();
    for (const Rocket& rocket : m_Rockets)
    {
        list.push_back({
            { "state", ToKey(rocket.state) }, { "star", rocket.starId },
            { "remaining", rocket.remainingSeconds }, { "total", rocket.totalSeconds } });
    }
    section["list"] = std::move(list);
}

void RocketFleet::ReadSave(const nlohmann::json& section)
{
    m_Rockets.clear();
    if (section.contains("list") && section["list"].is_array())
    {
        for (const nlohmann::json& item : section["list"])
        {
            if (!item.is_object())
            {
                continue;
            }
            Rocket rocket;
            if (item.contains("state") && item["state"].is_string())   { rocket.state = FromKey(item["state"].get<std::string>()); }
            if (item.contains("star") && item["star"].is_string())     { rocket.starId = item["star"].get<std::string>(); }
            if (item.contains("remaining") && item["remaining"].is_number()) { rocket.remainingSeconds = (std::max)(item["remaining"].get<float>(), 0.0f); }
            if (item.contains("total") && item["total"].is_number())   { rocket.totalSeconds = (std::max)(item["total"].get<float>(), 0.0f); }

            // 行き先の星がマスターデータにない（消した・名前を変えた）ロケットは、待機中に戻す。
            if (rocket.state != RocketState::Idle && FindStar(rocket.starId) == nullptr)
            {
                rocket = Rocket{};
            }
            m_Rockets.push_back(rocket);
        }
    }
    EnsureStartCount();
}

void RocketFleet::StartNew()
{
    m_Rockets.clear();
    EnsureStartCount();
}

void RocketFleet::EnsureStartCount()
{
    const int start = (std::max)(GameMaster::Get().rockets.startRockets, 1);
    while (static_cast<int>(m_Rockets.size()) < start)
    {
        m_Rockets.push_back(Rocket{});
    }
}
