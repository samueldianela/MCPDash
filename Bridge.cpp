// Polls the relay while the editor is open and runs one command at a time.
#include "GameState.hpp"
#include <Geode/modify/CCScheduler.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/utils/web.hpp>

using namespace geode::prelude;

namespace {
    async::TaskHolder<web::WebResponse> s_task;
    bool s_busy = false;
    bool s_connected = false;
    float s_wait = 0.f;
    matjson::Value s_report = matjson::Value::object(); // kept until delivered

    void status(bool ok, std::string const& text) {
        if (ok == s_connected) return;
        s_connected = ok;
        Notification::create(text, ok ? NotificationIcon::Success : NotificationIcon::Error)->show();
    }

    void poll() {
        auto url = Mod::get()->getSettingValue<std::string>("relay-url");
        auto key = Mod::get()->getSettingValue<std::string>("key");
        while (url.ends_with('/')) url.pop_back();
        if (!url.starts_with("https://") || key.size() < 16) { s_wait = 3.f; return; }

        auto req = web::WebRequest();
        req.header("Authorization", "Bearer " + key);
        req.bodyJSON(s_report);
        req.timeout(asp::Duration::fromSecs(10));
        s_busy = true;
        s_task.spawn(req.post(url + "/game"), [](web::WebResponse res) {
            s_busy = false;
            auto body = res.json();
            if (!res.ok() || body.isErr()) {
                status(false, fmt::format("MCPDash: relay error {}", res.code()));
                s_wait = 5.f;
                return;
            }
            status(true, "MCPDash: connected");
            s_report = matjson::Value::object();
            auto json = body.unwrap();
            auto const& command = json["command"];
            if (!command.isObject()) { s_wait = 1.5f; return; }

            auto tool = command["tool"].asString().unwrapOr("");
            log::info("Running AI command: {}", tool);
            s_report = matjson::makeObject({
                { "id", command["id"].asString().unwrapOr("") },
                { "result", state::execute(tool, command["args"]) },
            });
            s_wait = 0.f;
        });
    }
}

class $modify(BridgeScheduler, CCScheduler) {
    void update(float dt) {
        CCScheduler::update(dt);
        if (s_busy || (s_wait -= dt) > 0.f) return;
        if (!LevelEditorLayer::get() || !Mod::get()->getSettingValue<bool>("enabled")) return;
        poll();
    }
};
