#pragma once
#include "project.hpp"
#include <string_view>

namespace dkr::cmc_lab {
// The block definitions come exclusively from the shipped catalogue, never
// from a .cmclab file. The SDK still performs full semantic validation.
inline const Json& definition(const Json& catalog, const std::string& type) {
    const auto it =
        std::find_if(catalog.begin(), catalog.end(), [&](const auto& spec) { return spec.at("id") == type; });
    require(it != catalog.end(), "This block needs a different creator version.");
    return *it;
}
inline const Json& block(const Json& graph, const std::string& key) {
    const auto& nodes = graph.at("nodes");
    auto it = std::find_if(nodes.begin(), nodes.end(), [&](const auto& n) { return n.at("id") == key; });
    require(it != nodes.end(), "Choose a block first.");
    return *it;
}
inline std::string insert_block(Json& graph, const Json& spec) {
    auto& blocks = graph.at("nodes");
    require(blocks.size() < 500, "Split this graph before adding more blocks.");
    std::set<std::string> names;
    for (const auto& item : blocks)
        names.insert(item.at("id").get<std::string>());
    auto type = spec.at("id").get<std::string>();
    auto id = type;
    for (int i = 2; names.contains(id); ++i)
        id = type + "_" + std::to_string(i);
    require(simple_name(id), "Choose a supported block name.");
    Json params = Json::object();
    for (const auto& [name, field] : spec.at("params").items())
        if (field.contains("default"))
            params[name] = field.at("default");
    blocks.push_back({{"id", id},
                      {"type", type},
                      {"version", 1},
                      {"x", 48 + (blocks.size() % 4) * 260},
                      {"y", 48 + (blocks.size() / 4) * 174},
                      {"params", std::move(params)},
                      {"literals", Json::object()}});
    return id;
}

inline void remove_block(Json& graph, const std::string& key) {
    // key may refer to an ID in the node array about to be erased.
    auto id = key;
    auto& edges = graph.at("edges").get_ref<Json::array_t&>();
    std::erase_if(edges, [&](const Json& wire) { return wire.at("from") == id || wire.at("to") == id; });
    auto& nodes = graph.at("nodes").get_ref<Json::array_t&>();
    std::erase_if(nodes, [&](const Json& node) { return node.at("id") == id; });
}

inline void connect(Json& graph, const Json& catalog, const std::string& source, const std::string& output,
                    const std::string& target, const std::string& input) {
    require(source != target, "Choose a second block to receive this wire.");
    auto sockets = [&](const std::string& id, const char* side, const std::string& port) {
        const auto& def = definition(catalog, block(graph, id).at("type").get<std::string>());
        const auto& ports = def.at(side);
        require(ports.contains(port), "That socket is not available on this block.");
        return ports.at(port).get<std::string>();
    };
    auto type = sockets(source, "outputs", output);
    require(type == sockets(target, "inputs", input), "Connect sockets with matching types.");
    auto& edges = graph.at("edges");
    for (const auto& e : edges) {
        require(e.at("to") != target || e.at("in") != input, "Disconnect the existing input first.");
        if (type == "exec")
            require(e.at("from") != source || e.at("out") != output, "Use a Branch for two execution paths.");
    }
    require(edges.size() < 2000, "Split the graph before adding more wires.");
    edges.push_back({{"from", source}, {"out", output}, {"to", target}, {"in", input}});
}
} // namespace dkr::cmc_lab
