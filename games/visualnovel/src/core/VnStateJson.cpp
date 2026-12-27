#include "VnStateJson.h"

namespace vn {

    vnjson::Value colorToJson(const Color4& c) {
        auto j = vnjson::Value::ofObject();
        j.set("r", vnjson::Value::ofNum(c.r));
        j.set("g", vnjson::Value::ofNum(c.g));
        j.set("b", vnjson::Value::ofNum(c.b));
        j.set("a", vnjson::Value::ofNum(c.a));
        return j;
    }

    Color4 colorFromJson(const vnjson::Value& v, const Color4& def) {
        Color4 c = def;
        if (!v.isObject()) return c;
        c.r = static_cast<float>(v.get("r").asNumber(def.r));
        c.g = static_cast<float>(v.get("g").asNumber(def.g));
        c.b = static_cast<float>(v.get("b").asNumber(def.b));
        c.a = static_cast<float>(v.get("a").asNumber(def.a));
        return c;
    }

    vnjson::Value rectToJson(const RectF& r) {
        auto j = vnjson::Value::ofObject();
        j.set("x", vnjson::Value::ofNum(r.x));
        j.set("y", vnjson::Value::ofNum(r.y));
        j.set("w", vnjson::Value::ofNum(r.w));
        j.set("h", vnjson::Value::ofNum(r.h));
        return j;
    }

    RectF rectFromJson(const vnjson::Value& v, const RectF& def) {
        RectF r = def;
        if (!v.isObject()) return r;
        r.x = static_cast<float>(v.get("x").asNumber(def.x));
        r.y = static_cast<float>(v.get("y").asNumber(def.y));
        r.w = static_cast<float>(v.get("w").asNumber(def.w));
        r.h = static_cast<float>(v.get("h").asNumber(def.h));
        return r;
    }

    vnjson::Value transformToJson(const TransformData& t) {
        auto j = vnjson::Value::ofObject();
        j.set("dstrect", rectToJson(t.dst));
        if (t.srcExplicit) j.set("srcrect", rectToJson(t.src));
        j.set("r", vnjson::Value::ofNum(t.r));
        auto c = vnjson::Value::ofObject();
        c.set("x", vnjson::Value::ofNum(t.center.x));
        c.set("y", vnjson::Value::ofNum(t.center.y));
        j.set("center", std::move(c));
        j.set("flip", vnjson::Value::ofBool(t.flip));
        return j;
    }

    TransformData transformFromJson(const vnjson::Value& v) {
        TransformData t{};
        if (!v.isObject()) return t;
        t.dst = rectFromJson(v.get("dstrect"), t.dst);
        if (v.contains("srcrect")) {
            t.srcExplicit = true;
            t.src = rectFromJson(v.get("srcrect"), t.src);
        }
        t.r = static_cast<float>(v.get("r").asNumber(0.0));
        const auto& c = v.get("center");
        if (c.isObject()) {
            t.center.x = static_cast<float>(c.get("x").asNumber(0.0));
            t.center.y = static_cast<float>(c.get("y").asNumber(0.0));
        }
        t.flip = v.get("flip").asBool(false);
        return t;
    }

    vnjson::Value drawInfoToJson(const DrawInfoData& d) {
        auto j = vnjson::Value::ofObject();
        j.set("id", vnjson::Value::ofStr(d.id));
        j.set("layer", vnjson::Value::ofInt(d.layer));
        j.set("order", vnjson::Value::ofInt(d.order));
        j.set("textureId", vnjson::Value::ofStr(d.textureId));
        j.set("transform", transformToJson(d.transform));
        j.set("color", colorToJson(d.color));
        j.set("enabled", vnjson::Value::ofBool(d.enabled));
        return j;
    }

    DrawInfoData drawInfoFromJson(const vnjson::Value& v) {
        DrawInfoData d{};
        if (!v.isObject()) return d;
        d.id = v.get("id").asString();
        d.layer = v.get("layer").asInt(layer::background);
        d.order = v.get("order").asInt(0);
        d.textureId = v.get("textureId").asString();
        d.transform = transformFromJson(v.get("transform"));
        d.color = colorFromJson(v.get("color"));
        d.enabled = v.get("enabled").asBool(true);
        return d;
    }

    vnjson::Value dialogueToJson(const DialogueData& d) {
        auto j = vnjson::Value::ofObject();
        j.set("type", vnjson::Value::ofStr(d.type));
        j.set("char", vnjson::Value::ofStr(d.charName));
        j.set("word", vnjson::Value::ofStr(d.word));
        j.set("text", vnjson::Value::ofStr(d.text));
        auto opts = vnjson::Value::ofArray();
        for (const auto& o : d.options) {
            auto oj = vnjson::Value::ofObject();
            oj.set("text", vnjson::Value::ofStr(o.text));
            oj.set("nextScript", vnjson::Value::ofStr(o.nextScript));
            opts.push(std::move(oj));
        }
        j.set("options", std::move(opts));
        auto cfg = vnjson::Value::ofObject();
        cfg.set("startY", vnjson::Value::ofNum(d.menuStartY));
        cfg.set("spacing", vnjson::Value::ofNum(d.menuSpacing));
        cfg.set("width", vnjson::Value::ofNum(d.menuWidth));
        cfg.set("height", vnjson::Value::ofNum(d.menuHeight));
        j.set("config", std::move(cfg));
        j.set("optionTextHover", colorToJson(d.optionTextHover));
        j.set("optionTextLeave", colorToJson(d.optionTextLeave));
        j.set("optionBoxHover", colorToJson(d.optionBoxHover));
        j.set("optionBoxLeave", colorToJson(d.optionBoxLeave));
        j.set("nvlWrapWidth", vnjson::Value::ofNum(d.nvlWrapWidth));
        j.set("nvlYOffset", vnjson::Value::ofNum(d.nvlYOffset));
        j.set("nvlTextColor", colorToJson(d.nvlTextColor));
        j.set("nvlBgColor", colorToJson(d.nvlBgColor));
        return j;
    }

    DialogueData dialogueFromJson(const vnjson::Value& v) {
        DialogueData d{};
        if (!v.isObject()) return d;
        d.type = v.get("type").asString("none");
        d.charName = v.get("char").asString();
        d.word = v.get("word").asString();
        d.text = v.get("text").asString();
        for (const auto& oj : v.get("options").arr) {
            MenuOptionData o;
            o.text = oj.get("text").asString();
            o.nextScript = oj.get("nextScript").asString();
            d.options.push_back(std::move(o));
        }
        const auto& cfg = v.get("config");
        if (cfg.isObject()) {
            d.menuStartY = static_cast<float>(cfg.get("startY").asNumber(d.menuStartY));
            d.menuSpacing = static_cast<float>(cfg.get("spacing").asNumber(d.menuSpacing));
            d.menuWidth = static_cast<float>(cfg.get("width").asNumber(d.menuWidth));
            d.menuHeight = static_cast<float>(cfg.get("height").asNumber(d.menuHeight));
        }
        d.optionTextHover = colorFromJson(v.get("optionTextHover"), d.optionTextHover);
        d.optionTextLeave = colorFromJson(v.get("optionTextLeave"), d.optionTextLeave);
        d.optionBoxHover = colorFromJson(v.get("optionBoxHover"), d.optionBoxHover);
        d.optionBoxLeave = colorFromJson(v.get("optionBoxLeave"), d.optionBoxLeave);
        d.nvlWrapWidth = static_cast<float>(v.get("nvlWrapWidth").asNumber(d.nvlWrapWidth));
        d.nvlYOffset = static_cast<float>(v.get("nvlYOffset").asNumber(d.nvlYOffset));
        d.nvlTextColor = colorFromJson(v.get("nvlTextColor"), d.nvlTextColor);
        d.nvlBgColor = colorFromJson(v.get("nvlBgColor"), d.nvlBgColor);
        return d;
    }

    vnjson::Value stateToJson(const VnState& s) {
        auto j = vnjson::Value::ofObject();
        j.set("script_table", vnjson::Value::ofStr(s.scriptTable));
        j.set("next_script_index", vnjson::Value::ofInt(s.nextScriptIndex));
        auto res = vnjson::Value::ofArray();
        for (const auto& r : s.resourceDeclarations) {
            auto rj = vnjson::Value::ofObject();
            rj.set("type", vnjson::Value::ofStr(r.type));
            rj.set("id", vnjson::Value::ofStr(r.id));
            rj.set("path", vnjson::Value::ofStr(r.path));
            rj.set("size", vnjson::Value::ofNum(r.size));
            rj.set("fontId", vnjson::Value::ofStr(r.fontId));
            rj.set("text", vnjson::Value::ofStr(r.text));
            rj.set("wrapH", vnjson::Value::ofInt(r.wrapWidth));
            res.push(std::move(rj));
        }
        j.set("resources", std::move(res));
        auto draws = vnjson::Value::ofArray();
        for (const auto& d : s.drawInfos) draws.push(drawInfoToJson(d));
        j.set("drawInfos", std::move(draws));
        j.set("dialogue", dialogueToJson(s.dialogue));
        auto anims = vnjson::Value::ofArray();
        for (const auto& a : s.animations) {
            auto aj = vnjson::Value::ofObject();
            aj.set("id", vnjson::Value::ofStr(a.id));
            aj.set("drawInfoId", vnjson::Value::ofStr(a.drawInfoId));
            aj.set("objectPath", vnjson::Value::ofStr(a.objectPath));
            aj.set("remainingTime", vnjson::Value::ofNum(a.remainingTime));
            aj.set("duration", vnjson::Value::ofNum(a.duration));
            aj.set("calculatorType", vnjson::Value::ofStr(a.calculatorType));
            aj.set("loop", vnjson::Value::ofBool(a.loop));
            auto args = vnjson::Value::ofArray();
            for (double arg : a.calculatorArgs) args.push(vnjson::Value::ofNum(arg));
            aj.set("calculatorArgs", std::move(args));
            anims.push(std::move(aj));
        }
        j.set("animations", std::move(anims));
        return j;
    }

    VnState stateFromJson(const vnjson::Value& v) {
        VnState s{};
        if (!v.isObject()) return s;
        s.scriptTable = v.get("script_table").asString();
        s.nextScriptIndex = v.get("next_script_index").asInt(1);
        for (const auto& rj : v.get("resources").arr) {
            ResourceDecl r;
            r.type = rj.get("type").asString();
            r.id = rj.get("id").asString();
            r.path = rj.get("path").asString();
            r.size = static_cast<float>(rj.get("size").asNumber(0.0));
            r.fontId = rj.get("fontId").asString();
            r.text = rj.get("text").asString();
            r.wrapWidth = rj.get("wrapH").asInt(0);
            s.resourceDeclarations.push_back(std::move(r));
        }
        for (const auto& dj : v.get("drawInfos").arr) s.drawInfos.push_back(drawInfoFromJson(dj));
        s.dialogue = dialogueFromJson(v.get("dialogue"));
        for (const auto& aj : v.get("animations").arr) {
            AnimData a;
            a.id = aj.get("id").asString();
            a.drawInfoId = aj.get("drawInfoId").asString();
            a.objectPath = aj.get("objectPath").asString();
            a.remainingTime = aj.get("remainingTime").asNumber(0.0);
            a.duration = aj.get("duration").asNumber(1.0);
            a.calculatorType = aj.get("calculatorType").asString("linear");
            a.loop = aj.get("loop").asBool(false);
            for (const auto& arg : aj.get("calculatorArgs").arr) a.calculatorArgs.push_back(arg.asNumber(0.0));
            s.animations.push_back(std::move(a));
        }
        return s;
    }

    vnjson::Value saveFileToJson(const VnState& currentState, const std::vector<VnState>& history) {
        auto root = vnjson::Value::ofObject();
        root.set("version", vnjson::Value::ofInt(1));
        root.set("state", stateToJson(currentState));
        auto hj = vnjson::Value::ofArray();
        // 存档最多保留最近 500 条历史供回滚（内存中仍按 historyLength 上限保留）
        constexpr size_t kMaxSavedHistory = 500;
        const size_t start = history.size() > kMaxSavedHistory ? history.size() - kMaxSavedHistory : 0;
        for (size_t i = start; i < history.size(); ++i) hj.push(stateToJson(history[i]));
        root.set("history", std::move(hj));
        return root;
    }

    bool saveFileFromJson(const vnjson::Value& root, VnState& outState,
                          std::vector<VnState>& outHistory, std::string* error) {
        if (!root.isObject() || !root.get("state").isObject()) {
            if (error) *error = "存档 JSON 缺少有效的 state 对象";
            return false;
        }
        outState = stateFromJson(root.get("state"));
        outHistory.clear();
        for (const auto& hj : root.get("history").arr) outHistory.push_back(stateFromJson(hj));
        return true;
    }

} // namespace vn
