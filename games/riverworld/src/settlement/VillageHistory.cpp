#include "VillageHistory.h"

#include <filesystem>
#include <fstream>
#include <stdexcept>

namespace riverworld::village {
namespace {
    using gamejson::Value;

    Value num(double v) { return Value::ofNum(v); }
    Value str(const std::string& v) { return Value::ofStr(v); }
    Value vec2(float x, float z) {
        Value v = Value::ofObject();
        v.set("x", num(x)); v.set("z", num(z));
        return v;
    }
    const Value& required(const Value& v, const char* key) {
        if (!v.contains(key)) throw std::runtime_error(std::string("历史场景缺少字段：") + key);
        return v.get(key);
    }
    float number(const Value& v, const char* key) { return static_cast<float>(required(v, key).asNumber()); }
    int integer(const Value& v, const char* key) { return required(v, key).asInt(); }
    std::string text(const Value& v, const char* key) { return required(v, key).asString(); }

    void saveJson(const std::filesystem::path& path, const Value& value) {
        std::filesystem::create_directories(path.parent_path());
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) throw std::runtime_error("无法写入历史场景：" + path.string());
        const std::string data = value.dump(2);
        out.write(data.data(), static_cast<std::streamsize>(data.size()));
        out << '\n';
        if (!out) throw std::runtime_error("历史场景写入失败：" + path.string());
    }

    Value naturalToJson(const terrain::TerrainMap& map) {
        const auto& p = map.params;
        Value root = Value::ofObject();
        root.set("format", str("GameEngineQ.SettlementStage/v1"));
        root.set("stage", Value::ofInt(0));
        root.set("stageName", str("自然山河"));
        root.set("generator", str("terrain_v1"));
        root.set("seed", Value::ofInt(p.seed));
        root.set("worldSize", num(p.worldSize));
        root.set("cellSize", num(p.cellSize));
        root.set("waterLevel", num(p.waterLevel));
        root.set("mainRiverHalfWidth", num(p.mainRiverHalfWidth));
        root.set("mainBankWidth", num(p.mainBankWidth));
        root.set("riverBedDepth", num(p.riverBedDepth));
        root.set("valleyPlainHalfWidth", num(p.valleyPlainHalfWidth));
        root.set("mountainBandWidth", num(p.mountainBandWidth));
        root.set("mountainMaxHeight", num(p.mountainMaxHeight));
        Value main = Value::ofArray(), trib = Value::ofArray();
        for (const auto& v : p.mainRiverControlPoints) main.push(vec2(v.x, v.z));
        for (const auto& v : p.tributaryControlPoints) trib.push(vec2(v.x, v.z));
        root.set("mainRiverControlPoints", main);
        root.set("tributaryControlPoints", trib);
        Value site = Value::ofObject();
        site.set("centerX", num(map.recommendedSite.centerX));
        site.set("centerZ", num(map.recommendedSite.centerZ));
        site.set("halfSize", num(map.recommendedSite.halfSize));
        site.set("meanBuildability", num(map.recommendedSite.meanBuildability));
        root.set("recommendedSite", site);
        root.set("historyEvents", Value::ofArray());
        return root;
    }
} // namespace

gamejson::Value villagePlanToJson(const VillagePlan& plan) {
    Value root = Value::ofObject();
    root.set("format", str("GameEngineQ.SettlementStage/v1"));
    root.set("stage", Value::ofInt(plan.stage));
    root.set("stageName", str(plan.stageName));
    root.set("center", vec2(plan.centerX, plan.centerZ));
    Value bridge = Value::ofObject();
    bridge.set("x", num(plan.bridgeX)); bridge.set("z", num(plan.bridgeZ));
    bridge.set("halfLength", num(plan.bridgeHalfLength)); bridge.set("width", num(plan.bridgeWidth));
    bridge.set("deckY", num(plan.bridgeDeckY));
    bridge.set("kind", Value::ofInt(static_cast<int>(plan.bridgeKind)));
    bridge.set("id", str(plan.bridgeId));
    root.set("bridge", bridge);
    Value extraBridges = Value::ofArray();
    for (const auto& b : plan.additionalBridges) {
        Value v = Value::ofObject();
        v.set("id", str(b.id)); v.set("x", num(b.x)); v.set("z", num(b.z));
        v.set("halfLength", num(b.halfLength)); v.set("width", num(b.width));
        v.set("deckY", num(b.deckY)); v.set("archRise", num(b.archRise));
        v.set("kind", Value::ofInt(static_cast<int>(b.kind)));
        extraBridges.push(v);
    }
    root.set("additionalBridges", extraBridges);

    Value roads = Value::ofArray();
    for (const auto& r : plan.roads) {
        Value v = Value::ofObject();
        v.set("id", str(r.id)); v.set("a", vec2(r.x0, r.z0)); v.set("b", vec2(r.x1, r.z1));
        v.set("width", num(r.width)); v.set("bank", Value::ofInt(r.bank));
        v.set("surface", Value::ofInt(static_cast<int>(r.surface)));
        roads.push(v);
    }
    root.set("roads", roads);

    Value houses = Value::ofArray();
    for (const auto& h : plan.houses) {
        Value v = Value::ofObject();
        v.set("id", str(h.id)); v.set("position", vec2(h.x, h.z)); v.set("y", num(h.y));
        v.set("road", vec2(h.roadX, h.roadZ)); v.set("yawDeg", num(h.yawDeg));
        v.set("scale", num(h.scale)); v.set("variant", Value::ofInt(h.variant));
        v.set("bank", Value::ofInt(h.bank)); v.set("usage", str(h.usage));
        v.set("builtStage", Value::ofInt(h.builtStage));
        houses.push(v);
    }
    root.set("houses", houses);

    Value fields = Value::ofArray();
    for (const auto& f : plan.fields) {
        Value v = Value::ofObject();
        v.set("id", str(f.id)); v.set("center", vec2(f.x, f.z));
        v.set("halfWidth", num(f.halfWidth)); v.set("halfLength", num(f.halfLength));
        fields.push(v);
    }
    root.set("fields", fields);
    Value stalls = Value::ofArray();
    for (const auto& s : plan.marketStalls) {
        Value v = Value::ofObject();
        v.set("id", str(s.id)); v.set("position", vec2(s.x, s.z));
        v.set("goods", str(s.goods));
        stalls.push(v);
    }
    root.set("marketStalls", stalls);
    Value clearanceZones = Value::ofArray();
    for (const auto& zone : plan.clearanceZones) {
        Value v = Value::ofObject();
        v.set("id", str(zone.id));
        v.set("minX", num(zone.minX)); v.set("maxX", num(zone.maxX));
        v.set("minZ", num(zone.minZ)); v.set("maxZ", num(zone.maxZ));
        clearanceZones.push(v);
    }
    root.set("clearanceZones", clearanceZones);
    Value events = Value::ofArray();
    for (const auto& e : plan.historyEvents) events.push(str(e));
    root.set("historyEvents", events);
    return root;
}

VillagePlan villagePlanFromJson(const gamejson::Value& root) {
    if (!root.isObject() || text(root, "format") != "GameEngineQ.SettlementStage/v1") {
        throw std::runtime_error("不是受支持的 GameEngineQ 历史场景");
    }
    VillagePlan p;
    p.stage = integer(root, "stage");
    p.stageName = text(root, "stageName");
    p.centerX = number(required(root, "center"), "x");
    p.centerZ = number(required(root, "center"), "z");
    const Value& b = required(root, "bridge");
    p.bridgeX = number(b, "x"); p.bridgeZ = number(b, "z");
    p.bridgeHalfLength = number(b, "halfLength"); p.bridgeWidth = number(b, "width");
    p.bridgeDeckY = number(b, "deckY");
    if (b.contains("kind")) {
        const int kind = integer(b, "kind");
        if (kind < static_cast<int>(BridgeKind::Wood) || kind > static_cast<int>(BridgeKind::Stone)) {
            throw std::runtime_error("历史场景桥梁类型无效");
        }
        p.bridgeKind = static_cast<BridgeKind>(kind);
    }
    if (b.contains("id")) p.bridgeId = text(b, "id");
    if (root.contains("additionalBridges")) {
        for (const auto& v : required(root, "additionalBridges").arr) {
            BridgeLot extra;
            extra.id = text(v, "id");
            extra.x = number(v, "x"); extra.z = number(v, "z");
            extra.halfLength = number(v, "halfLength"); extra.width = number(v, "width");
            extra.deckY = number(v, "deckY"); extra.archRise = number(v, "archRise");
            const int kind = integer(v, "kind");
            if (kind < static_cast<int>(BridgeKind::Wood) || kind > static_cast<int>(BridgeKind::Stone)) {
                throw std::runtime_error("历史场景新增桥梁类型无效");
            }
            extra.kind = static_cast<BridgeKind>(kind);
            p.additionalBridges.push_back(extra);
        }
    }

    for (const auto& v : required(root, "roads").arr) {
        RoadSegment r;
        r.id = text(v, "id");
        r.x0 = number(required(v, "a"), "x"); r.z0 = number(required(v, "a"), "z");
        r.x1 = number(required(v, "b"), "x"); r.z1 = number(required(v, "b"), "z");
        r.width = number(v, "width"); r.bank = integer(v, "bank");
        r.surface = static_cast<RoadSurface>(integer(v, "surface"));
        p.roads.push_back(r);
    }
    for (const auto& v : required(root, "houses").arr) {
        HouseLot h;
        h.id = text(v, "id"); h.usage = text(v, "usage");
        h.x = number(required(v, "position"), "x"); h.z = number(required(v, "position"), "z");
        h.y = number(v, "y"); h.roadX = number(required(v, "road"), "x");
        h.roadZ = number(required(v, "road"), "z"); h.yawDeg = number(v, "yawDeg");
        h.scale = number(v, "scale"); h.variant = integer(v, "variant"); h.bank = integer(v, "bank");
        h.builtStage = integer(v, "builtStage");
        p.houses.push_back(h);
    }
    for (const auto& v : required(root, "fields").arr) {
        FieldLot f;
        f.id = text(v, "id"); f.x = number(required(v, "center"), "x");
        f.z = number(required(v, "center"), "z");
        f.halfWidth = number(v, "halfWidth"); f.halfLength = number(v, "halfLength");
        p.fields.push_back(f);
    }
    if (root.contains("marketStalls")) {
        for (const auto& v : required(root, "marketStalls").arr) {
            MarketStall s;
            s.id = text(v, "id"); s.goods = text(v, "goods");
            s.x = number(required(v, "position"), "x");
            s.z = number(required(v, "position"), "z");
            p.marketStalls.push_back(s);
        }
    }
    if (root.contains("clearanceZones")) {
        for (const auto& v : required(root, "clearanceZones").arr) {
            ClearZone zone;
            zone.id = text(v, "id");
            zone.minX = number(v, "minX"); zone.maxX = number(v, "maxX");
            zone.minZ = number(v, "minZ"); zone.maxZ = number(v, "maxZ");
            if (zone.minX > zone.maxX || zone.minZ > zone.maxZ) {
                throw std::runtime_error("历史场景清林区边界无效：" + zone.id);
            }
            p.clearanceZones.push_back(zone);
        }
    }
    for (const auto& e : required(root, "historyEvents").arr) p.historyEvents.push_back(e.asString());
    return p;
}

void exportSettlementHistory(const std::string& outputDir, const terrain::TerrainMap& map,
                             const VillagePlan& village, const VillagePlan& town, const VillagePlan& city) {
    const std::filesystem::path dir(outputDir);
    saveJson(dir / "stage_0_natural.json", naturalToJson(map));
    saveJson(dir / "stage_1_village.json", villagePlanToJson(village));
    saveJson(dir / "stage_2_market_town.json", villagePlanToJson(town));
    saveJson(dir / "stage_3_river_city.json", villagePlanToJson(city));
}

VillagePlan loadVillagePlanJson(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("历史场景不存在：" + path);
    const std::string data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    Value root;
    std::string error;
    if (!gamejson::Value::parse(data, root, &error)) throw std::runtime_error("历史场景 JSON 解析失败：" + error);
    return villagePlanFromJson(root);
}

} // namespace riverworld::village
