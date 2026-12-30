#include "RPCManager.hpp"
#include <discord-rpc.hpp>
#include <Geode/loader/Log.hpp>

using namespace geode::log;

namespace {
    constexpr auto defaultID = "1178492879627366472";
    bool customApp = false;

    // Asset names are scoped to one application. Keep the original badges
    // accessible by public CDN URL when using a personal application.
    std::string imageKey(std::string const& key) {
        if (!customApp || key.empty() || key.starts_with("https://")) return key;
        static const std::unordered_map<std::string, std::string> assets = {
            {"auto", "1178802712100478986"},
            {"easy", "1178803088551854212"},
            {"easy_demon", "1178805682359771207"},
            {"editor", "1208180703166992526"},
            {"extreme_demon", "1178809101199880274"},
            {"gd-large", "1489354517009924146"},
            {"hard", "1178803501241991198"},
            {"hard_demon", "1178807240250118194"},
            {"harder", "1178803686294700173"},
            {"insane", "1178804064738357398"},
            {"insane_demon", "1178807812944560351"},
            {"medium_demon", "1178806740502990982"},
            {"na", "1179810305862291488"},
            {"normal", "1178803321247649882"},
        };
        auto it = assets.find(key);
        if (it == assets.end()) return key;
        return fmt::format("https://cdn.discordapp.com/app-assets/{}/{}.png", defaultID, it->second);
    }
}

void RPCManager::initRPC() {
    if (hasInitializedRPC) return;
    auto id = geode::Mod::get()->getSettingValue<std::string>("application-id");
    customApp = !id.empty() && id != defaultID;
    discord::RPCManager::get()
        .setClientID(customApp ? id : std::string(defaultID))
        .onReady([this](discord::User const& user) {
            rpcConnected = true;
            geode::log::info("connected to user {}#{} (user id: {})", user.username, user.discriminator, user.id);
        })
        .onDisconnected([this](int errcode, std::string_view message) {
            rpcConnected = false;
            geode::log::error("disconnected with error code {} - message: {}", errcode, message);
        })
        .initialize();
}

void RPCManager::clearRPC() {
    discord::RPCManager::get().clearPresence();
}

void RPCManager::setRPC(RPCOptions options) {
    if (!rpcConnected) return;
    if (options == currentOptions) return;

    currentOptions = options;

    auto& presence = discord::Presence::get();
    presence.clear();

    presence
        .setState(options.state.empty() ? defaultState : options.state)
        .setDetails(options.details)
        .setLargeImageKey(
            imageKey(options.largeImage.empty() ? defaultLargeImage : options.largeImage)
        )
        .setLargeImageText(
            options.largeImage.empty() ? defaultLargeImageText : options.largeImageText
        )
        .setSmallImageKey(imageKey(options.smallImage))
        .setSmallImageText(options.smallImageText)
        .setStartTimestamp(options.startTimestamp != 0 ? options.startTimestamp : startTime)
        .setEndTimestamp(options.endTimestamp)
        .setPartyID(options.partyID)
        .setPartySize(options.partySize)
        .setPartyMax(options.maxPartySize)
        .setInstance(false);

    if (options.buttons.size() >= 1) {
        if (!options.buttons[0].title.empty()) {
            presence.setButton1(options.buttons[0].title, options.buttons[0].url);
        }
    }
    if (options.buttons.size() >= 2) {
        if (!options.buttons[1].title.empty()) {
            presence.setButton2(options.buttons[1].title, options.buttons[1].url);
        }
    }

    presence.refresh();
}

LevelDifficulty RPCManager::getDifficultyFromLevel(GJGameLevel* level) {
    if (level->m_autoLevel) {
        return Auto;
    }
    if (level->m_demon == 1) {
        switch (level->m_demonDifficulty) {
            case 3:
                return EasyDemon;
            case 4:
                return MediumDemon;
            case 0:
                return HardDemon;
            case 5:
                return InsaneDemon;
            case 6:
                return ExtremeDemon;
        }
    }
    #define DIFF_INT(diff) static_cast<int>(GJDifficulty::diff)
    auto diff = level->getAverageDifficulty();
    if (level->m_levelType == GJLevelType::Main) {
        diff = static_cast<int>(level->m_difficulty);
    }
    switch (diff) {
        case 0:
            return NA;
        case DIFF_INT(Easy):
            return Easy;
        case DIFF_INT(Normal):
            return Normal;
        case DIFF_INT(Hard):
            return Hard;
        case DIFF_INT(Harder):
            return Harder;
        case DIFF_INT(Insane):
            return Insane;
    }
    #undef DIFF_INT
    return NA;
}

std::string RPCManager::getAssetKey(LevelDifficulty difficulty) {
    switch (difficulty) {
        case NA:            return "na";
        case Auto:          return "auto";
        case Easy:          return "easy";
        case Normal:        return "normal";
        case Hard:          return "hard";
        case Harder:        return "harder";
        case Insane:        return "insane";
        case EasyDemon:     return "easy_demon";
        case MediumDemon:   return "medium_demon";
        case HardDemon:     return "hard_demon";
        case InsaneDemon:   return "insane_demon";
        case ExtremeDemon:  return "extreme_demon";
    }
}
