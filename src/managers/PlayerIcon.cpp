#include "PlayerIcon.hpp"
#include "RPCManager.hpp"
#include <Geode/Geode.hpp>
#include <future>
#include <lodepng.h>
#include <Geode/utils/web.hpp>
#include <Geode/loader/Dispatch.hpp>

class IconInfo;

// Bind only the More Icons 3.x events we use. Expanding the entire event
// header triggers MSVC C1001 on Visual Studio 2022 (14.44).
namespace more_icons {
    IconInfo* activeIcon(IconType type) {
        using Fn = IconInfo* (*)(IconType, bool);
        static auto call = geode::geode_internal::callEventExportListener<Fn>(
            std::string("hiimjustin000.more_icons/activeIcon"));
        return call ? call(type, false) : nullptr;
    }

    bool updateSimplePlayer(SimplePlayer* player, IconInfo* info) {
        using Fn = void (*)(SimplePlayer*, IconInfo*);
        static auto call = geode::geode_internal::callEventExportListener<Fn>(
            std::string("hiimjustin000.more_icons/updateSimplePlayer"));
        if (!call) return false;
        call(player, info);
        return true;
    }
}

using namespace geode::prelude;
using namespace std::chrono_literals;

namespace {
    using Clock = std::chrono::steady_clock;

    IconType currentForm(PlayerObject* p) {
        if (!p) return IconType::Cube;
        if (p->m_isShip) return p->m_isPlatformer ? IconType::Jetpack : IconType::Ship;
        if (p->m_isBird) return IconType::Ufo;
        if (p->m_isBall) return IconType::Ball;
        if (p->m_isDart) return IconType::Wave;
        if (p->m_isRobot) return IconType::Robot;
        if (p->m_isSpider) return IconType::Spider;
        if (p->m_isSwing) return IconType::Swing;
        return IconType::Cube;
    }

    struct Snapshot {
        ByteVector pixels;
        unsigned width = 0;
        unsigned height = 0;
    };

    // Render only an isolated icon. Never read pixels from the game window.
    Snapshot renderIcon(GameManager* gm, IconType type, int id, IconInfo* custom) {
        auto icon = SimplePlayer::create(1);
        auto target = CCRenderTexture::create(64, 64);
        if (!icon || !target) return {};
        if (custom) {
            if (!more_icons::updateSimplePlayer(icon, custom)) return {};
        }
        else icon->updatePlayerFrame(id, type);
        icon->setColors(gm->colorForIdx(gm->getPlayerColor()), gm->colorForIdx(gm->getPlayerColor2()));
        if (gm->getPlayerGlow()) icon->setGlowOutline(gm->colorForIdx(gm->getPlayerGlowColor()));
        else icon->disableGlowOutline();
        icon->setPosition({32, 32});
        icon->setScale(type == IconType::Ship || type == IconType::Ufo ? 1.f : 1.3f);
        target->beginWithClear(0, 0, 0, 0);
        icon->visit();
        target->end();

        auto image = target->newCCImage();
        if (!image) return {};
        Snapshot frame;
        if (auto pixels = image->getData()) {
            frame.width = image->getWidth();
            frame.height = image->getHeight();
            frame.pixels.assign(pixels, pixels + frame.width * frame.height * 4);
        }
        image->release();
        return frame;
    }

    web::WebResponse upload(Snapshot frame) {
        // Cocos uses premultiplied alpha, PNG stores straight RGBA.
        auto& pixels = frame.pixels;
        for (size_t i = 0; i < pixels.size(); i += 4) {
            int alpha = pixels[i + 3];
            if (!alpha || alpha == 255) continue;
            for (int j = 0; j < 3; ++j)
                pixels[i + j] = std::min(255, pixels[i + j] * 255 / alpha);
        }
        ByteVector png;
        if (lodepng::encode(png, pixels, frame.width, frame.height)) return {};

        constexpr auto boundary = "----GDIconUpload8911a5bd";
        auto prefix = fmt::format(
            "--{0}\r\nContent-Disposition: form-data; name=\"reqtype\"\r\n\r\nfileupload\r\n"
            "--{0}\r\nContent-Disposition: form-data; name=\"time\"\r\n\r\n24h\r\n"
            "--{0}\r\nContent-Disposition: form-data; name=\"fileToUpload\"; filename=\"icon.png\"\r\n"
            "Content-Type: image/png\r\n\r\n", boundary);
        auto suffix = fmt::format("\r\n--{}--\r\n", boundary);
        ByteVector body(prefix.begin(), prefix.end());
        body.insert(body.end(), png.begin(), png.end());
        body.insert(body.end(), suffix.begin(), suffix.end());
        return web::WebRequest()
            .header("Content-Type", fmt::format("multipart/form-data; boundary={}", boundary))
            .timeout(asp::Duration::fromSecs(20))
            .body(std::move(body))
            .postSync("https://litterbox.catbox.moe/resources/internals/api.php");
    }

    struct Badge {
        std::string url;
        Clock::time_point expires;
    };
    std::unordered_map<std::string, Badge> cache;
    std::future<web::WebResponse> request;
    std::string pendingKey;
    Clock::time_point pendingExpiry;
    Clock::time_point retryAfter;

    bool validURL(std::string_view url) {
        constexpr std::string_view host = "https://litter.catbox.moe/";
        if (!url.starts_with(host) || !url.ends_with(".png") || url.size() > 100) return false;
        url.remove_prefix(host.size());
        url.remove_suffix(4);
        return !url.empty() && url.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789") == url.npos;
    }
}

std::string levelBadge(GJGameLevel* level, PlayerObject* player) {
    auto fallback = RPCManager::getAssetKey(level);
    if (!Mod::get()->getSettingValue<bool>("player-icon") || !RPCManager::get().isRPCConnected())
        return fallback;

    auto type = currentForm(player);
    auto gm = GameManager::get();
    auto id = gm->activeIconForType(type);
    auto custom = Loader::get()->isModLoaded("hiimjustin000.more_icons")
        ? more_icons::activeIcon(type) : nullptr;
    auto key = fmt::format("{}:{}:{}:{}:{}:{}:{}", static_cast<int>(type), id,
        gm->getPlayerColor(), gm->getPlayerColor2(), gm->getPlayerGlow(),
        gm->getPlayerGlowColor(), fmt::ptr(custom));

    auto now = Clock::now();
    if (auto it = cache.find(key); it != cache.end() && now < it->second.expires)
        return it->second.url;
    if (request.valid()) {
        if (request.wait_for(0s) != std::future_status::ready) return fallback;
        auto response = request.get();
        auto url = response.string().unwrapOr("");
        while (!url.empty() && (url.back() == '\r' || url.back() == '\n')) url.pop_back();
        if (!response.ok() || !validURL(url)) {
            log::warn("Player icon upload failed. Retrying in one minute.");
            retryAfter = Clock::now() + 1min;
            return fallback;
        }
        if (cache.size() >= 128) cache.erase(cache.begin());
        if (now < pendingExpiry) {
            cache[pendingKey] = {std::move(url), pendingExpiry};
            if (key == pendingKey) return cache.at(key).url;
        }
    }
    if (now < retryAfter) return fallback;

    auto frame = renderIcon(gm, type, id, custom);
    if (frame.pixels.empty()) {
        retryAfter = now + 1min;
        return fallback;
    }
    // A portal may change the form while uploading. Only cache this result
    // under the original key and let the next presence tick select the badge.
    pendingKey = key;
    pendingExpiry = now + 23h;
    request = std::async(std::launch::async, upload, std::move(frame));
    return fallback;
}
