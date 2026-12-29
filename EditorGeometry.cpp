#include "EditorInternal.hpp"

namespace mcpdash {
    matjson::Value handleGeometryTools(std::string const& tool, matjson::Value const& args) {
        matjson::Value err;

        if (tool == "rotate_objects") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            auto targets = resolveTargets(ctx, args);
            if (targets->count() == 0) {
                return errResult(tool, "no_targets", "Select objects or provide uids to rotate.");
            }
            float angle = static_cast<float>(args["angle"].asDouble().unwrapOr(0.0));
            bool relative = args["relative"].asBool().unwrapOr(true);
            CCPoint pivot = getArrayCenter(targets);
            if (args.contains("pivotX") && args.contains("pivotY")) {
                pivot = ccp(
                    static_cast<float>(args["pivotX"].asDouble().unwrapOr(pivot.x)),
                    static_cast<float>(args["pivotY"].asDouble().unwrapOr(pivot.y))
                );
            }
            if (relative) {
                ctx.ui->rotateObjects(targets, angle, pivot, false);
            } else {
                for (auto obj : CCArrayExt<GameObject*>(targets)) {
                    obj->setRRotation(angle);
                    obj->updateStartValues();
                }
            }
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({
                { "affectedCount", static_cast<int>(targets->count()) },
                { "angle", angle },
                { "relative", relative },
                { "pivotX", pivot.x },
                { "pivotY", pivot.y },
            }));
        }

        if (tool == "scale_objects") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            auto targets = resolveTargets(ctx, args);
            if (targets->count() == 0) {
                return errResult(tool, "no_targets", "Select objects or provide uids to scale.");
            }
            float scaleX = static_cast<float>(args["scaleX"].asDouble().unwrapOr(1.0));
            float scaleY = static_cast<float>(args["scaleY"].asDouble().unwrapOr(scaleX));
            CCPoint pivot = getArrayCenter(targets);
            if (args.contains("pivotX") && args.contains("pivotY")) {
                pivot = ccp(
                    static_cast<float>(args["pivotX"].asDouble().unwrapOr(pivot.x)),
                    static_cast<float>(args["pivotY"].asDouble().unwrapOr(pivot.y))
                );
            }
            bool relative = args["relative"].asBool().unwrapOr(false);
            if (relative) {
                ctx.ui->scaleObjects(targets, scaleX, scaleY, pivot, ObjectScaleType::XY, false);
            } else {
                for (auto obj : CCArrayExt<GameObject*>(targets)) {
                    obj->setRScaleX(scaleX);
                    obj->setRScaleY(scaleY);
                    obj->updateStartValues();
                }
            }
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({
                { "affectedCount", static_cast<int>(targets->count()) },
                { "scaleX", scaleX },
                { "scaleY", scaleY },
                { "relative", relative },
            }));
        }

        if (tool == "flip_objects") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            auto targets = resolveTargets(ctx, args);
            if (targets->count() == 0) {
                return errResult(tool, "no_targets", "Select objects or provide uids to flip.");
            }
            bool flipX = args["flipX"].asBool().unwrapOr(false);
            bool flipY = args["flipY"].asBool().unwrapOr(false);
            if (!flipX && !flipY) {
                return errResult(tool, "missing_axis", "Set flipX and/or flipY to true.");
            }
            if (flipX) ctx.ui->flipObjectsX(targets);
            if (flipY) ctx.ui->flipObjectsY(targets);
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({
                { "affectedCount", static_cast<int>(targets->count()) },
                { "flipX", flipX },
                { "flipY", flipY },
            }));
        }

        if (tool == "set_slope") {
            auto ctx = getContext(tool, err);
            if (!ctx.editor) return err;
            std::string action = args["action"].asString().unwrapOr("inspect");

            if (action == "create") {
                int objectId = static_cast<int>(args["objectId"].asInt().unwrapOr(289));
                float x = static_cast<float>(args["x"].asDouble().unwrapOr(0.0));
                float y = static_cast<float>(args["y"].asDouble().unwrapOr(0.0));
                auto obj = ctx.editor->createObject(objectId, ccp(x, y), false);
                if (!obj) {
                    return errResult(tool, "create_failed", fmt::format("Failed to create slope objectId {}.", objectId));
                }
                auto applied = matjson::Value::array();
                auto unsupported = matjson::Value::array();
                auto props = args;
                props.erase("action");
                props.erase("objectId");
                props.erase("x");
                props.erase("y");
                applyObjectProperties(ctx, obj, props, applied, unsupported);
                auto out = serializeObject(obj, true);
                out["isSlope"] = obj->m_objectType == GameObjectType::Slope;
                return okResult(tool, out);
            }

            auto targets = resolveTargets(ctx, args);
            if (targets->count() == 0) {
                return errResult(tool, "no_targets", "Select slope object(s) or provide uids.");
            }

            if (action == "inspect") {
                auto items = matjson::Value::array();
                for (auto obj : CCArrayExt<GameObject*>(targets)) {
                    auto info = serializeObject(obj, false);
                    info["isSlope"] = obj->m_objectType == GameObjectType::Slope;
                    info["gripSlope"] = obj->m_isGripSlope;
                    items.push(info);
                }
                return okResult(tool, matjson::makeObject({
                    { "count", static_cast<int>(targets->count()) },
                    { "objects", items },
                }));
            }

            if (action == "replace" && args.contains("objectId")) {
                int newId = static_cast<int>(args["objectId"].asInt().unwrapOr(0));
                if (newId < 1 || newId > 10000) {
                    return errResult(tool, "invalid_object_id", "objectId must be between 1 and 10000.");
                }
                auto replaced = matjson::Value::array();
                for (auto oldObj : CCArrayExt<GameObject*>(targets)) {
                    auto pos = oldObj->getPosition();
                    auto snap = serializeObject(oldObj, true);
                    auto newObj = ctx.editor->createObject(newId, pos, false);
                    if (!newObj) continue;
                    auto applied = matjson::Value::array();
                    auto unsupported = matjson::Value::array();
                    auto patch = matjson::makeObject({
                        { "rotation", snap["rotation"] },
                        { "scaleX", snap["scaleX"] },
                        { "scaleY", snap["scaleY"] },
                        { "flipX", snap["flipX"] },
                        { "flipY", snap["flipY"] },
                        { "editorLayer", snap["editorLayer"] },
                        { "editorLayer2", snap["editorLayer2"] },
                        { "zLayer", snap["zLayer"] },
                        { "zOrder", snap["zOrder"] },
                        { "groups", snap["groups"] },
                        { "flags", snap["flags"] },
                    });
                    if (snap["baseColor"].isObject()) patch["baseColorId"] = snap["baseColor"]["colorId"];
                    if (snap["detailColor"].isObject()) patch["detailColorId"] = snap["detailColor"]["colorId"];
                    applyObjectProperties(ctx, newObj, patch, applied, unsupported);
                    ctx.editor->removeObject(oldObj, false);
                    auto info = serializeObject(newObj, false);
                    info["isSlope"] = newObj->m_objectType == GameObjectType::Slope;
                    replaced.push(info);
                }
                ctx.ui->updateObjectInfoLabel();
                return okResult(tool, matjson::makeObject({
                    { "replacedCount", static_cast<int>(replaced.size()) },
                    { "objects", replaced },
                }));
            }

            // Modify existing slope orientation / properties
            auto appliedAny = matjson::Value::array();
            auto unsupportedAny = matjson::Value::array();
            auto outObjs = matjson::Value::array();
            for (auto obj : CCArrayExt<GameObject*>(targets)) {
                auto applied = matjson::Value::array();
                auto unsupported = matjson::Value::array();
                applyObjectProperties(ctx, obj, args, applied, unsupported);
                appliedAny = applied;
                unsupportedAny = unsupported;
                auto info = serializeObject(obj, false);
                info["isSlope"] = obj->m_objectType == GameObjectType::Slope;
                outObjs.push(info);
            }
            ctx.ui->updateObjectInfoLabel();
            return okResult(tool, matjson::makeObject({
                { "affectedCount", static_cast<int>(targets->count()) },
                { "appliedFields", appliedAny },
                { "objects", outObjs },
            }));
        }

        if (tool == "set_snap") {
            auto ctx = getContext(tool, err, true);
            if (!ctx.editor) return err;
            if (args.contains("toggleSnap") && args["toggleSnap"].asBool().unwrapOr(false)) {
                ctx.ui->toggleSnap(nullptr);
            }
            if (args.contains("freeMove")) {
                bool want = args["freeMove"].asBool().unwrapOr(ctx.ui->m_freeMoveEnabled);
                if (want != ctx.ui->m_freeMoveEnabled) {
                    ctx.ui->toggleFreeMove(nullptr);
                }
            }
            if (args.contains("customGridEnabled")) {
                ctx.ui->setCustomGridEnabled(args["customGridEnabled"].asBool().unwrapOr(ctx.ui->m_customGridEnabled));
            }
            if (args.contains("customGridSize")) {
                float sz = std::clamp(static_cast<float>(args["customGridSize"].asDouble().unwrapOr(ctx.ui->m_customGridSize)), 1.f, 120.f);
                ctx.ui->setCustomGridNodeSize(sz);
                ctx.ui->updateGridNodeSize();
            }
            return okResult(tool, matjson::makeObject({
                { "freeMoveEnabled", ctx.ui->m_freeMoveEnabled },
                { "continuousSnap", ctx.ui->m_continuousSnap },
                { "findSnap", ctx.ui->m_findSnap },
                { "gridSize", ctx.ui->m_gridSize },
                { "customGridEnabled", ctx.ui->m_customGridEnabled },
                { "customGridSize", ctx.ui->m_customGridSize },
            }));
        }

        return matjson::Value();
    }
}
