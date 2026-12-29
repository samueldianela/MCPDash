#include "EditorInternal.hpp"

namespace mcpdash {
    namespace {
        int s_copiedSourceUid = -1;
        matjson::Value s_copiedSnapshot = matjson::Value::object();
        matjson::Value s_copiedColors = matjson::Value::object();
    }

    matjson::Value handleConfigTools(std::string const& tool, matjson::Value const& args) {
        matjson::Value err;

        if (tool == "edit_groups") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            auto targets = resolveTargets(ctx, args);
            if (targets->count() == 0) {
                return errResult(tool, "no_targets", "Select objects or provide uids.");
            }
            std::string action = args["action"].asString().unwrapOr("inspect");
            auto updated = matjson::Value::array();

            if (action == "inspect") {
                for (auto obj : CCArrayExt<GameObject*>(targets)) {
                    updated.push(matjson::makeObject({
                        { "uid", obj->m_uniqueID },
                        { "groups", groupsToJson(obj) },
                        { "groupParent", obj->m_hasGroupParent },
                        { "linkedGroup", obj->m_linkedGroup },
                    }));
                }
                return okResult(tool, matjson::makeObject({
                    { "action", action },
                    { "count", static_cast<int>(targets->count()) },
                    { "objects", updated },
                }));
            }

            if (action != "add" && action != "remove" && action != "replace" && action != "clear") {
                return errResult(tool, "invalid_action", "action must be inspect, add, remove, replace, or clear.");
            }

            std::vector<int> groupIds;
            if (args.contains("groupIds") && args["groupIds"].isArray()) {
                for (auto const& v : args["groupIds"].asArray().unwrap()) {
                    int gid = static_cast<int>(v.asInt().unwrapOr(0));
                    if (gid > 0 && gid <= 9999) groupIds.push_back(gid);
                }
            }

            for (auto obj : CCArrayExt<GameObject*>(targets)) {
                if (action == "clear" || action == "replace") {
                    for (int g : getGroupIds(obj)) ctx.editor->removeFromGroup(obj, g);
                }
                if (action == "add" || action == "replace") {
                    for (int g : groupIds) ctx.editor->addObjectToGroup(obj, g);
                }
                if (action == "remove") {
                    for (int g : groupIds) ctx.editor->removeFromGroup(obj, g);
                }
                if (args.contains("groupParent")) {
                    obj->m_hasGroupParent = args["groupParent"].asBool().unwrapOr(obj->m_hasGroupParent);
                }
                if (args.contains("linkedGroup")) {
                    obj->m_linkedGroup = static_cast<int>(args["linkedGroup"].asInt().unwrapOr(obj->m_linkedGroup));
                }
                updated.push(matjson::makeObject({
                    { "uid", obj->m_uniqueID },
                    { "groups", groupsToJson(obj) },
                    { "groupParent", obj->m_hasGroupParent },
                    { "linkedGroup", obj->m_linkedGroup },
                }));
            }
            return okResult(tool, matjson::makeObject({
                { "action", action },
                { "affectedCount", static_cast<int>(targets->count()) },
                { "objects", updated },
            }));
        }

        if (tool == "inspect_object_values" || tool == "copy_values") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor) return err;
            GameObject* src = nullptr;
            if (args.contains("uid")) {
                src = findSingleObject(ctx, static_cast<int>(args["uid"].asInt().unwrapOr(-1)));
            } else if (auto sel = ctx.ui->getSelectedObjects(); sel && sel->count() > 0) {
                src = static_cast<GameObject*>(sel->objectAtIndex(0));
            }
            if (!src) {
                return errResult(tool, "source_not_found", "Provide a valid uid or select a source object.");
            }
            auto snap = serializeObject(src, true);
            if (tool == "copy_values") {
                s_copiedSourceUid = src->m_uniqueID;
                s_copiedSnapshot = snap;
                auto prev = ctx.ui->getSelectedObjects();
                bool restore = !(prev && prev->count() == 1 && prev->objectAtIndex(0) == src);
                if (restore) {
                    auto saved = CCArray::create();
                    if (prev) for (auto o : CCArrayExt<GameObject*>(prev)) saved->addObject(o);
                    ctx.ui->deselectAll();
                    ctx.ui->selectObject(src, false);
                    ctx.ui->onCopyState(nullptr);
                    ctx.ui->deselectAll();
                    if (saved->count() > 0) ctx.ui->selectObjects(saved, false);
                } else {
                    ctx.ui->onCopyState(nullptr);
                }
            }
            return okResult(tool, matjson::makeObject({
                { "sourceUid", src->m_uniqueID },
                { "stored", tool == "copy_values" },
                { "values", snap },
            }));
        }

        if (tool == "paste_state") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            matjson::Value srcSnap = s_copiedSnapshot;
            if (args.contains("sourceUid")) {
                auto src = findSingleObject(ctx, static_cast<int>(args["sourceUid"].asInt().unwrapOr(-1)));
                if (!src) return errResult(tool, "source_not_found", "sourceUid not found in current level.");
                srcSnap = serializeObject(src, true);
            }
            if (!srcSnap.isObject() || !srcSnap.contains("uid")) {
                return errResult(tool, "no_copied_state", "Call copy_values first or provide sourceUid.");
            }
            auto targets = resolveTargets(ctx, args);
            if (targets->count() == 0) {
                return errResult(tool, "no_targets", "Select target objects or provide target uids.");
            }

            std::vector<std::string> scopes;
            if (args.contains("scope") && args["scope"].isArray()) {
                for (auto const& v : args["scope"].asArray().unwrap()) {
                    scopes.push_back(v.asString().unwrapOr(""));
                }
            } else {
                scopes = { "layers", "flags", "groups", "colors" };
            }
            auto hasScope = [&](char const* s) {
                return std::find(scopes.begin(), scopes.end(), "all") != scopes.end() ||
                       std::find(scopes.begin(), scopes.end(), s) != scopes.end();
            };

            auto patch = matjson::Value::object();
            if (hasScope("transform")) {
                patch["rotation"] = srcSnap["rotation"];
                patch["scaleX"] = srcSnap["scaleX"];
                patch["scaleY"] = srcSnap["scaleY"];
                patch["flipX"] = srcSnap["flipX"];
                patch["flipY"] = srcSnap["flipY"];
            }
            if (hasScope("layers")) {
                patch["editorLayer"] = srcSnap["editorLayer"];
                patch["editorLayer2"] = srcSnap["editorLayer2"];
                patch["zLayer"] = srcSnap["zLayer"];
                patch["zOrder"] = srcSnap["zOrder"];
            }
            if (hasScope("flags")) {
                patch["flags"] = srcSnap["flags"];
            }
            if (hasScope("groups")) {
                patch["groups"] = srcSnap["groups"];
            }
            if (hasScope("colors")) {
                if (srcSnap["baseColor"].isObject()) patch["baseColorId"] = srcSnap["baseColor"]["colorId"];
                if (srcSnap["detailColor"].isObject()) patch["detailColorId"] = srcSnap["detailColor"]["colorId"];
            }

            auto appliedAny = matjson::Value::array();
            auto unsupportedAny = matjson::Value::array();
            bool recorded = false;
            for (auto obj : CCArrayExt<GameObject*>(targets)) {
                auto applied = matjson::Value::array();
                auto unsupported = matjson::Value::array();
                applyObjectProperties(ctx, obj, patch, applied, unsupported);
                if (!recorded) {
                    appliedAny = applied;
                    unsupportedAny = unsupported;
                    recorded = true;
                }
            }
            return okResult(tool, matjson::makeObject({
                { "sourceUid", srcSnap["uid"] },
                { "affectedCount", static_cast<int>(targets->count()) },
                { "appliedFields", appliedAny },
                { "unsupportedFields", unsupportedAny },
            }));
        }

        if (tool == "inspect_colors") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor) return err;
            auto out = matjson::Value::object();
            if (args.contains("channelId")) {
                int ch = static_cast<int>(args["channelId"].asInt().unwrapOr(0));
                if (ctx.editor->m_effectManager) {
                    auto action = ctx.editor->m_effectManager->getColorAction(ch);
                    out["channel"] = serializeColorAction(action);
                    out["channelId"] = ch;
                } else {
                    return errResult(tool, "effect_manager_unavailable", "Color manager unavailable.");
                }
            }
            auto targets = resolveTargets(ctx, args);
            if (targets->count() > 0) {
                auto objs = matjson::Value::array();
                for (auto obj : CCArrayExt<GameObject*>(targets)) {
                    objs.push(matjson::makeObject({
                        { "uid", obj->m_uniqueID },
                        { "baseColor", serializeColorSlot(obj->m_baseColor) },
                        { "detailColor", serializeColorSlot(obj->m_detailColor) },
                    }));
                }
                out["objects"] = objs;
            }
            return okResult(tool, out);
        }

        if (tool == "copy_color") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor) return err;
            GameObject* src = nullptr;
            if (args.contains("uid")) {
                src = findSingleObject(ctx, static_cast<int>(args["uid"].asInt().unwrapOr(-1)));
            } else if (auto sel = ctx.ui->getSelectedObjects(); sel && sel->count() > 0) {
                src = static_cast<GameObject*>(sel->objectAtIndex(0));
            }
            if (!src) {
                return errResult(tool, "source_not_found", "Provide a valid uid or select a source object.");
            }
            s_copiedColors = matjson::makeObject({
                { "sourceUid", src->m_uniqueID },
                { "baseColor", serializeColorSlot(src->m_baseColor) },
                { "detailColor", serializeColorSlot(src->m_detailColor) },
            });
            return okResult(tool, s_copiedColors);
        }

        if (tool == "paste_color") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            auto targets = resolveTargets(ctx, args);
            if (targets->count() == 0) {
                return errResult(tool, "no_targets", "Select target objects or provide target uids.");
            }

            bool hasExplicit = args.contains("baseColorId") || args.contains("detailColorId") ||
                               args.contains("baseOpacity") || args.contains("detailOpacity");
            if (!hasExplicit && args.contains("sourceUid")) {
                auto src = findSingleObject(ctx, static_cast<int>(args["sourceUid"].asInt().unwrapOr(-1)));
                if (!src) return errResult(tool, "source_not_found", "sourceUid not found.");
                ctx.editor->pasteColorState(src, targets);
                ctx.editor->updateObjectColors(targets);
                return okResult(tool, matjson::makeObject({
                    { "mode", "native_paste_color_state" },
                    { "sourceUid", src->m_uniqueID },
                    { "affectedCount", static_cast<int>(targets->count()) },
                }));
            }

            auto baseId = args.contains("baseColorId") ? args["baseColorId"] : s_copiedColors["baseColor"]["colorId"];
            auto detailId = args.contains("detailColorId") ? args["detailColorId"] : s_copiedColors["detailColor"]["colorId"];
            auto baseOp = args.contains("baseOpacity") ? args["baseOpacity"] : s_copiedColors["baseColor"]["opacity"];
            auto detailOp = args.contains("detailOpacity") ? args["detailOpacity"] : s_copiedColors["detailColor"]["opacity"];

            if (!baseId.isNumber() && !detailId.isNumber() && !baseOp.isNumber() && !detailOp.isNumber()) {
                return errResult(tool, "no_color_data", "Call copy_color first or pass baseColorId/detailColorId/sourceUid.");
            }
            for (auto obj : CCArrayExt<GameObject*>(targets)) {
                if (obj->m_baseColor) {
                    if (baseId.isNumber()) obj->m_baseColor->m_colorID = static_cast<int>(baseId.asInt().unwrapOr(obj->m_baseColor->m_colorID));
                    if (baseOp.isNumber()) obj->m_baseColor->m_opacity = static_cast<float>(baseOp.asDouble().unwrapOr(obj->m_baseColor->m_opacity));
                }
                if (obj->m_detailColor) {
                    if (detailId.isNumber()) obj->m_detailColor->m_colorID = static_cast<int>(detailId.asInt().unwrapOr(obj->m_detailColor->m_colorID));
                    if (detailOp.isNumber()) obj->m_detailColor->m_opacity = static_cast<float>(detailOp.asDouble().unwrapOr(obj->m_detailColor->m_opacity));
                }
                ctx.editor->manualUpdateObjectColors(obj);
            }
            return okResult(tool, matjson::makeObject({
                { "mode", "explicit_or_clipboard" },
                { "affectedCount", static_cast<int>(targets->count()) },
            }));
        }

        if (tool == "edit_color_channel") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor || !ctx.editor->m_effectManager) return err;
            int channelId = static_cast<int>(args["channelId"].asInt().unwrapOr(0));
            if (channelId <= 0 || channelId > 1012) {
                return errResult(tool, "invalid_channel_id", "channelId must be between 1 and 1012.");
            }
            auto action = ctx.editor->m_effectManager->getColorAction(channelId);
            if (!action) {
                return errResult(tool, "channel_not_found", fmt::format("Color channel {} not found.", channelId));
            }
            if (args.contains("r") || args.contains("g") || args.contains("b")) {
                auto r = static_cast<GLubyte>(std::clamp<int>(static_cast<int>(args["r"].asInt().unwrapOr(action->m_color.r)), 0, 255));
                auto g = static_cast<GLubyte>(std::clamp<int>(static_cast<int>(args["g"].asInt().unwrapOr(action->m_color.g)), 0, 255));
                auto b = static_cast<GLubyte>(std::clamp<int>(static_cast<int>(args["b"].asInt().unwrapOr(action->m_color.b)), 0, 255));
                action->m_fromColor = { r, g, b };
                action->m_toColor = { r, g, b };
                action->m_color = { r, g, b };
            }
            if (args.contains("opacity")) {
                float op = std::clamp(static_cast<float>(args["opacity"].asDouble().unwrapOr(action->m_currentOpacity)), 0.f, 1.f);
                action->m_fromOpacity = op;
                action->m_toOpacity = op;
                action->m_currentOpacity = op;
            }
            if (args.contains("blending")) {
                action->m_blending = args["blending"].asBool().unwrapOr(action->m_blending);
            }
            if (args.contains("copyId")) {
                action->m_copyID = static_cast<int>(args["copyId"].asInt().unwrapOr(action->m_copyID));
            }
            if (args.contains("copyOpacity")) {
                action->m_copyOpacity = args["copyOpacity"].asBool().unwrapOr(action->m_copyOpacity);
            }
            ctx.editor->m_effectManager->updateColorAction(action);
            if (ctx.editor->m_objects) ctx.editor->updateObjectColors(ctx.editor->m_objects);
            return okResult(tool, matjson::makeObject({
                { "channelId", channelId },
                { "channel", serializeColorAction(action) },
            }));
        }

        return matjson::Value();
    }
}
