#include "PlayerIcon.hpp"
#include "ApplicationIcon.hpp"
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
        auto target = CCRenderTexture::create(128, 128);
        if (!icon || !target) return {};
        if (custom) {
            if (!more_icons::updateSimplePlayer(icon, custom)) return {};
        }
        else icon->updatePlayerFrame(id, type);
        icon->setColors(gm->colorForIdx(gm->getPlayerColor()), gm->colorForIdx(gm->getPlayerColor2()));
        if (gm->getPlayerGlow()) icon->setGlowOutline(gm->colorForIdx(gm->getPlayerGlowColor()));
        else icon->disableGlowOutline();
        icon->setPosition({64, 64});
        icon->setScale(type == IconType::Ship || type == IconType::Ufo ? 2.f : 2.6f);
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

    ByteVector encodeIcon(Snapshot frame) {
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

        return png;
    }

    std::string upload(Snapshot frame) {
        auto png = encodeIcon(std::move(frame));
        if (png.empty()) return {};
        web::MultipartForm form;
        form.param("expire", "3600").file("file", png, "icon.png", "image/png");
        auto response = web::WebRequest().timeout(asp::Duration::fromSecs(20))
            .bodyMultipart(form).postSync("https://tmpfiles.org/api/v1/upload");
        if (!response.ok()) {
            log::warn("Tmpfiles upload failed (HTTP {})", response.code());
            return {};
        }
        auto json = response.json().unwrapOr(matjson::Value());
        return json["data"]["url"].asString().unwrapOr("");
    }

#ifdef GEODE_IS_WINDOWS
    // Keep application changes independent of the temporary Rich Presence URL.
    void syncIcon(std::string const& key, GameManager* gm, IconType type, int id, IconInfo* custom) {
        static std::future<IconUpdate> work;
        static std::string candidate, pending, applied;
        static Clock::time_point stableAt;
        auto mod = Mod::get();
        auto now = std::time(nullptr);
        if (work.valid()) {
            if (work.wait_for(0s) != std::future_status::ready) return;
            auto result = work.get();
            mod->setSavedValue<int64_t>("icon-next-update", now + result.waitSeconds);
            if (result.status == 200) {
                applied = pending;
                log::info("Discord application icon updated");
            } else {
                log::warn("Discord app icon sync unavailable (status {}, retry in {} seconds)",
                    result.status, result.waitSeconds);
            }
        }
        if (!mod->getSettingValue<bool>("sync-call-icon")) {
            candidate.clear();
            return;
        }
        auto app = mod->getSettingValue<std::string>("application-id");
        if (app.empty() || app == "1178492879627366472") return;
        auto current = app + ":" + key;
        if (candidate != current) {
            candidate = current;
            stableAt = Clock::now() + 6s;
            return;
        }
        if (applied == current || Clock::now() < stableAt ||
            now < mod->getSavedValue<int64_t>("icon-next-update", 0)) return;

        auto frame = renderIcon(gm, type, id, custom);
        if (frame.pixels.empty()) return;
        pending = current;
        mod->setSavedValue<int64_t>("icon-next-update", now + 60);
        work = std::async(std::launch::async, [app, frame = std::move(frame)]() mutable {
            return updateApplicationIcon(app, encodeIcon(std::move(frame)));
        });
    }
#endif

    struct Badge {
        std::string page;
        std::string url;
        Clock::time_point expires;
        Clock::time_point refresh;
    };

    // The upload API returns an HTML page. Discord needs its signed PNG URL.
    std::string imageURL(std::string_view page, std::string_view html) {
        constexpr std::string_view host = "https://tmpfiles.org/";
        constexpr std::string_view prefix = "https://tmpfiles.org/dl/";
        if (!page.starts_with(host)) return {};
        auto start = html.find(prefix);
        if (start == html.npos) return {};
        auto end = html.find('"', start);
        if (end == html.npos || end - start > 240) return {};
        auto url = html.substr(start, end - start);
        auto path = url.substr(prefix.size());
        auto slash = path.find('/');
        if (slash == path.npos || !slash || path.substr(slash + 1) != page.substr(host.size())) return {};
        if (path.substr(0, slash).find_first_not_of("0123456789abcdef.") != path.npos) return {};
        return std::string(url);
    }

    bool validPage(std::string_view page) {
        constexpr std::string_view host = "https://tmpfiles.org/";
        constexpr std::string_view file = "/icon.png";
        if (!page.starts_with(host) || !page.ends_with(file) ||
            page.size() <= host.size() + file.size() || page.size() > 128) return false;
        auto id = page.substr(host.size(), page.size() - host.size() - file.size());
        return id.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") == id.npos;
    }

    Badge resolveBadge(Badge badge, Snapshot frame) {
        if (badge.page.empty()) {
            badge.expires = Clock::now() + 59min;
            badge.page = upload(std::move(frame));
        }
        if (!validPage(badge.page)) return {};
        auto response = web::WebRequest().timeout(asp::Duration::fromSecs(15))
            .followRedirects(false).getSync(badge.page);
        badge.url = imageURL(badge.page, response.string().unwrapOr(""));
        if (!response.ok() || badge.url.empty()) {
            log::warn("Tmpfiles image link unavailable (HTTP {})", response.code());
            badge.url.clear();
        }
        badge.refresh = Clock::now() + 4min;
        return badge;
    }

    std::unordered_map<std::string, Badge> cache;
    std::future<Badge> request;
    std::string pendingKey;
    Clock::time_point retryAfter;
}
std::string playerIconImage(PlayerObject* player) {
    const std::string fallback;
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

#ifdef GEODE_IS_WINDOWS
    syncIcon(key, gm, type, id, custom);
#endif
    auto now = Clock::now();
    if (request.valid() && request.wait_for(0s) == std::future_status::ready) {
        auto result = request.get();
        if (result.url.empty()) {
            log::warn("Player icon unavailable. Retrying in one minute.");
            retryAfter = now + 1min;
        } else {
            log::info("Player icon ready for Discord");
        }
        if (!result.page.empty() && now < result.expires) {
            if (cache.size() >= 128) cache.erase(cache.begin());
            cache[pendingKey] = std::move(result);
        }
    }

    Badge badge;
    if (auto it = cache.find(key); it != cache.end() && now < it->second.expires) {
        badge = it->second;
        if (!badge.url.empty() && now < badge.refresh) return badge.url;
    }
    if (request.valid() || now < retryAfter) return fallback;

    Snapshot frame;
    if (badge.page.empty()) {
        frame = renderIcon(gm, type, id, custom);
        if (frame.pixels.empty()) {
            retryAfter = now + 1min;
            return fallback;
        }
    }
    // A portal may change the form while the request is in flight.
    pendingKey = key;
    request = std::async(std::launch::async, resolveBadge, badge, std::move(frame));
    return badge.url.empty() ? fallback : badge.url;
}
