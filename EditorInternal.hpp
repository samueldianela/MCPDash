#pragma once
#include <Geode/Geode.hpp>
#include <string>
#include <vector>
#include <unordered_set>

namespace mcpdash {
    using namespace geode::prelude;

    struct EditorContext {
        LevelEditorLayer* editor = nullptr;
        EditorUI* ui = nullptr;
    };

    inline bool isPlaytesting(LevelEditorLayer* editor) {
        return editor && editor->m_playbackMode != PlaybackMode::Not;
    }

    inline EditorPauseLayer* findPauseLayer() {
        auto scene = CCDirector::get()->getRunningScene();
        if (!scene || !scene->getChildren()) return nullptr;
        for (auto child : CCArrayExt<CCNode*>(scene->getChildren())) {
            if (auto pause = typeinfo_cast<EditorPauseLayer*>(child)) {
                return pause;
            }
        }
        return nullptr;
    }

    inline matjson::Value okResult(std::string const& tool, matjson::Value fields = matjson::Value::object()) {
        fields["ok"] = true;
        fields["tool"] = tool;
        return fields;
    }

    inline matjson::Value errResult(
        std::string const& tool,
        std::string const& code,
        std::string const& message,
        matjson::Value extra = matjson::Value::object()
    ) {
        extra["ok"] = false;
        extra["tool"] = tool;
        extra["error"] = code;
        extra["message"] = message;
        return extra;
    }

    inline EditorContext getContext(
        std::string const& tool,
        matjson::Value& errOut,
        bool allowDuringPlaytest = false
    ) {
        EditorContext ctx;
        ctx.editor = LevelEditorLayer::get();
        if (!ctx.editor || !ctx.editor->m_editorUI) {
            errOut = errResult(tool, "not_in_editor", "Open a level in the Geometry Dash editor first.");
            return {};
        }
        ctx.ui = ctx.editor->m_editorUI;
        if (!allowDuringPlaytest && isPlaytesting(ctx.editor)) {
            errOut = errResult(
                tool,
                "playtest_active",
                "Stop editor playtesting before modifying objects or editor state."
            );
            return {};
        }
        return ctx;
    }

    inline std::vector<int> getGroupIds(GameObject* obj) {
        std::vector<int> groups;
        if (!obj || !obj->m_groups || obj->m_groupCount <= 0) return groups;
        int limit = std::min<int>(obj->m_groupCount, 10);
        for (int i = 0; i < limit; ++i) {
            int id = (*obj->m_groups)[i];
            if (id > 0) groups.push_back(id);
        }
        return groups;
    }

    inline matjson::Value groupsToJson(GameObject* obj) {
        auto arr = matjson::Value::array();
        for (int id : getGroupIds(obj)) arr.push(id);
        return arr;
    }

    inline matjson::Value serializeColorSlot(GJSpriteColor* slot) {
        if (!slot) return matjson::Value();
        return matjson::makeObject({
            { "colorId", slot->m_colorID },
            { "defaultColorId", slot->m_defaultColorID },
            { "opacity", slot->m_opacity },
            { "baseOpacity", slot->m_baseOpacity },
            { "usesHsv", slot->m_usesHSV },
            { "h", slot->m_hsv.h },
            { "s", slot->m_hsv.s },
            { "v", slot->m_hsv.v },
            { "usesCustomBlend", slot->m_usesCustomBlend },
        });
    }

    inline matjson::Value serializeColorAction(ColorAction* action) {
        if (!action) return matjson::Value();
        return matjson::makeObject({
            { "colorId", action->m_colorID },
            { "r", action->m_color.r },
            { "g", action->m_color.g },
            { "b", action->m_color.b },
            { "fromR", action->m_fromColor.r },
            { "fromG", action->m_fromColor.g },
            { "fromB", action->m_fromColor.b },
            { "toR", action->m_toColor.r },
            { "toG", action->m_toColor.g },
            { "toB", action->m_toColor.b },
            { "currentOpacity", action->m_currentOpacity },
            { "fromOpacity", action->m_fromOpacity },
            { "toOpacity", action->m_toOpacity },
            { "blending", action->m_blending },
            { "duration", action->m_duration },
            { "copyId", action->m_copyID },
            { "copyOpacity", action->m_copyOpacity },
        });
    }

    inline matjson::Value serializeObject(GameObject* obj, bool detailed = false) {
        if (!obj) return matjson::Value();
        auto out = matjson::makeObject({
            { "uid", obj->m_uniqueID },
            { "objectId", obj->m_objectID },
            { "objectType", static_cast<int>(obj->m_objectType) },
            { "x", obj->getPositionX() },
            { "y", obj->getPositionY() },
            { "rotation", obj->getRotation() },
            { "scaleX", obj->getRScaleX() },
            { "scaleY", obj->getRScaleY() },
            { "flipX", obj->m_isFlipX },
            { "flipY", obj->m_isFlipY },
            { "editorLayer", static_cast<int>(obj->m_editorLayer) },
            { "editorLayer2", static_cast<int>(obj->m_editorLayer2) },
            { "zLayer", static_cast<int>(obj->m_zLayer) },
            { "zOrder", obj->m_zOrder },
            { "groups", groupsToJson(obj) },
        });
        if (detailed) {
            out["baseColor"] = serializeColorSlot(obj->m_baseColor);
            out["detailColor"] = serializeColorSlot(obj->m_detailColor);
            out["flags"] = matjson::makeObject({
                { "dontFade", obj->m_isDontFade },
                { "dontEnter", obj->m_isDontEnter },
                { "hide", obj->m_isHide },
                { "noTouch", obj->m_isNoTouch },
                { "highDetail", obj->m_isHighDetail },
                { "passable", obj->m_isPassable },
                { "nonStickX", obj->m_isNonStickX },
                { "nonStickY", obj->m_isNonStickY },
                { "iceBlock", obj->m_isIceBlock },
                { "gripSlope", obj->m_isGripSlope },
                { "scaleStick", obj->m_isScaleStick },
                { "noEffects", obj->m_hasNoEffects },
                { "groupParent", obj->m_hasGroupParent },
                { "linkedGroup", obj->m_linkedGroup },
            });
        }
        return out;
    }

    inline CCArray* findObjectsByUids(LevelEditorLayer* editor, matjson::Value const& uidsVal) {
        auto result = CCArray::create();
        auto arrRes = uidsVal.asArray();
        if (arrRes.isErr() || !editor || !editor->m_objects) return result;
        std::unordered_set<int> wanted;
        for (auto const& v : arrRes.unwrap()) {
            if (auto id = v.asInt()) wanted.insert(static_cast<int>(id.unwrap()));
        }
        if (wanted.empty()) return result;
        for (auto obj : CCArrayExt<GameObject*>(editor->m_objects)) {
            if (wanted.contains(obj->m_uniqueID)) result->addObject(obj);
        }
        return result;
    }

    inline CCArray* resolveTargets(EditorContext const& ctx, matjson::Value const& args) {
        if (args.contains("uids") && args["uids"].isArray()) {
            return findObjectsByUids(ctx.editor, args["uids"]);
        }
        auto sel = ctx.ui->getSelectedObjects();
        auto out = CCArray::create();
        if (sel) {
            for (auto obj : CCArrayExt<GameObject*>(sel)) out->addObject(obj);
        }
        return out;
    }

    inline GameObject* findSingleObject(EditorContext const& ctx, int uid) {
        if (!ctx.editor || !ctx.editor->m_objects) return nullptr;
        for (auto obj : CCArrayExt<GameObject*>(ctx.editor->m_objects)) {
            if (obj->m_uniqueID == uid) return obj;
        }
        return nullptr;
    }

    inline CCPoint getArrayCenter(CCArray* objs) {
        if (!objs || objs->count() == 0) return ccp(0.f, 0.f);
        float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
        for (auto obj : CCArrayExt<GameObject*>(objs)) {
            auto p = obj->getPosition();
            minX = std::min(minX, p.x);
            maxX = std::max(maxX, p.x);
            minY = std::min(minY, p.y);
            maxY = std::max(maxY, p.y);
        }
        return ccp((minX + maxX) * 0.5f, (minY + maxY) * 0.5f);
    }

    inline void applyObjectProperties(
        EditorContext const& ctx,
        GameObject* obj,
        matjson::Value const& props,
        matjson::Value& appliedFields,
        matjson::Value& unsupportedFields
    ) {
        if (!obj || !props.isObject()) return;
        bool moved = false;
        if (props.contains("x") || props.contains("y")) {
            float x = props.contains("x") ? static_cast<float>(props["x"].asDouble().unwrapOr(obj->getPositionX())) : obj->getPositionX();
            float y = props.contains("y") ? static_cast<float>(props["y"].asDouble().unwrapOr(obj->getPositionY())) : obj->getPositionY();
            ctx.ui->moveObject(obj, ccp(x - obj->getPositionX(), y - obj->getPositionY()));
            moved = true;
            if (props.contains("x")) appliedFields.push("x");
            if (props.contains("y")) appliedFields.push("y");
        }
        if (props.contains("dx") || props.contains("dy")) {
            float dx = static_cast<float>(props["dx"].asDouble().unwrapOr(0.0));
            float dy = static_cast<float>(props["dy"].asDouble().unwrapOr(0.0));
            ctx.ui->moveObject(obj, ccp(dx, dy));
            moved = true;
            if (props.contains("dx")) appliedFields.push("dx");
            if (props.contains("dy")) appliedFields.push("dy");
        }
        if (props.contains("rotation")) {
            obj->setRRotation(static_cast<float>(props["rotation"].asDouble().unwrapOr(obj->getRotation())));
            appliedFields.push("rotation");
        }
        if (props.contains("scaleX")) {
            obj->setRScaleX(static_cast<float>(props["scaleX"].asDouble().unwrapOr(obj->getRScaleX())));
            appliedFields.push("scaleX");
        }
        if (props.contains("scaleY")) {
            obj->setRScaleY(static_cast<float>(props["scaleY"].asDouble().unwrapOr(obj->getRScaleY())));
            appliedFields.push("scaleY");
        }
        if (props.contains("flipX")) {
            obj->m_isFlipX = props["flipX"].asBool().unwrapOr(obj->m_isFlipX);
            obj->setFlipX(obj->m_isFlipX);
            appliedFields.push("flipX");
        }
        if (props.contains("flipY")) {
            obj->m_isFlipY = props["flipY"].asBool().unwrapOr(obj->m_isFlipY);
            obj->setFlipY(obj->m_isFlipY);
            appliedFields.push("flipY");
        }
        if (props.contains("editorLayer")) {
            obj->m_editorLayer = static_cast<short>(props["editorLayer"].asInt().unwrapOr(obj->m_editorLayer));
            appliedFields.push("editorLayer");
        }
        if (props.contains("editorLayer2")) {
            obj->m_editorLayer2 = static_cast<short>(props["editorLayer2"].asInt().unwrapOr(obj->m_editorLayer2));
            appliedFields.push("editorLayer2");
        }
        if (props.contains("zLayer")) {
            obj->m_zLayer = static_cast<ZLayer>(props["zLayer"].asInt().unwrapOr(static_cast<int>(obj->m_zLayer)));
            appliedFields.push("zLayer");
        }
        if (props.contains("zOrder")) {
            obj->m_zOrder = static_cast<int>(props["zOrder"].asInt().unwrapOr(obj->m_zOrder));
            appliedFields.push("zOrder");
        }
        if (props.contains("baseColorId") && obj->m_baseColor) {
            obj->m_baseColor->m_colorID = static_cast<int>(props["baseColorId"].asInt().unwrapOr(obj->m_baseColor->m_colorID));
            ctx.editor->manualUpdateObjectColors(obj);
            appliedFields.push("baseColorId");
        }
        if (props.contains("detailColorId") && obj->m_detailColor) {
            obj->m_detailColor->m_colorID = static_cast<int>(props["detailColorId"].asInt().unwrapOr(obj->m_detailColor->m_colorID));
            ctx.editor->manualUpdateObjectColors(obj);
            appliedFields.push("detailColorId");
        }
        if (props.contains("groups") && props["groups"].isArray()) {
            for (int g : getGroupIds(obj)) ctx.editor->removeFromGroup(obj, g);
            for (auto const& v : props["groups"].asArray().unwrap()) {
                int gid = static_cast<int>(v.asInt().unwrapOr(0));
                if (gid > 0 && gid <= 9999) ctx.editor->addObjectToGroup(obj, gid);
            }
            appliedFields.push("groups");
        }
        if (props.contains("flags") && props["flags"].isObject()) {
            auto const& f = props["flags"];
            auto setBool = [&](char const* key, bool& field) {
                if (f.contains(key)) { field = f[key].asBool().unwrapOr(field); appliedFields.push(fmt::format("flags.{}", key)); }
            };
            setBool("dontFade", obj->m_isDontFade);
            setBool("dontEnter", obj->m_isDontEnter);
            setBool("hide", obj->m_isHide);
            setBool("noTouch", obj->m_isNoTouch);
            setBool("highDetail", obj->m_isHighDetail);
            setBool("passable", obj->m_isPassable);
            setBool("nonStickX", obj->m_isNonStickX);
            setBool("nonStickY", obj->m_isNonStickY);
            setBool("iceBlock", obj->m_isIceBlock);
            setBool("gripSlope", obj->m_isGripSlope);
            setBool("scaleStick", obj->m_isScaleStick);
            setBool("noEffects", obj->m_hasNoEffects);
            setBool("groupParent", obj->m_hasGroupParent);
            if (f.contains("linkedGroup")) {
                obj->m_linkedGroup = static_cast<int>(f["linkedGroup"].asInt().unwrapOr(obj->m_linkedGroup));
                appliedFields.push("flags.linkedGroup");
            }
        }
        if (props.contains("objectId")) {
            unsupportedFields.push("objectId");
        }
        if (moved || props.contains("rotation") || props.contains("scaleX") || props.contains("scaleY")) {
            obj->updateStartValues();
        }
    }

    // Module dispatch functions
    matjson::Value handleObjectTools(std::string const& tool, matjson::Value const& args);
    matjson::Value handleConfigTools(std::string const& tool, matjson::Value const& args);
    matjson::Value handleGeometryTools(std::string const& tool, matjson::Value const& args);
    matjson::Value handleControlTools(std::string const& tool, matjson::Value const& args);
}
