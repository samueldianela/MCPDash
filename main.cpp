#include "GameState.hpp"
#include <Geode/modify/EditorPauseLayer.hpp>

using namespace geode::prelude;

class $modify(InspectorPauseLayer, EditorPauseLayer) {
    void customSetup() {
        EditorPauseLayer::customSetup();

        auto menu = CCMenu::create();
        menu->setID("inspector-menu"_spr);
        auto win = CCDirector::get()->getWinSize();
        menu->setPosition({ win.width / 2, 22.f });

        auto inspect = ButtonSprite::create("Inspect");
        inspect->setScale(.6f);
        auto inspectBtn = CCMenuItemExt::createSpriteExtra(inspect, [](auto) {
            auto json = state::editorSnapshot().dump(2);
            log::info("{}", json);
            FLAlertLayer::create("Editor state", json, "OK")->show();
        });
        inspectBtn->setPositionX(-45.f);
        menu->addChild(inspectBtn);

        auto nudge = ButtonSprite::create("Nudge >");
        nudge->setScale(.6f);
        auto nudgeBtn = CCMenuItemExt::createSpriteExtra(nudge, [](auto) {
            int n = state::nudgeSelectionRight();
            Notification::create(
                n ? fmt::format("Moved {} object(s)", n) : std::string("Nothing selected"),
                n ? NotificationIcon::Success : NotificationIcon::Warning
            )->show();
        });
        nudgeBtn->setPositionX(45.f);
        menu->addChild(nudgeBtn);

        this->addChild(menu, 100);
    }
};
