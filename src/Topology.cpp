#include <xxhash.h>

#include <Topology.hpp>
#include <stdexcept>
#include <unordered_set>

namespace dist::impl {
namespace {
// needs to be different from seed used in hashmaps in nodes for better
// performacne
constexpr uint64_t RoutingSeed = 0xC64A759D34A67B43ULL;

uint64_t mix64(uint64_t x) {
  x += 0x9E3779B97F4A7C15ULL;
  x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ULL;
  x = (x ^ (x >> 27)) * 0x94D049BB133111EBULL;
  return x ^ (x >> 31);
}

double score(uint32_t shardId, uint32_t slot, double weight) {
  uint64_t h = mix64(mix64(shardId) ^ slot);
  double u = (double(h >> 11) + 0.5) / 9007199254740992.0;  // (0,1)
  return -weight / std::log(u);
}
}  // namespace

Topology Topology::build(uint64_t version, std::vector<NodeInfo> nodes,
                         std::vector<ShardInfo> shards) {
  if (shards.empty()) {
    throw std::invalid_argument("no shards");
  }
  std::unordered_set<uint64_t> nodeIds;
  for (const auto& n : nodes) {
    if (!nodeIds.insert(n.id).second)
      throw std::invalid_argument("duplicate node id");
  }

  std::unordered_set<uint32_t> ShardIds;
  std::unordered_set<uint64_t> assigned;

  auto claim = [&](uint64_t id) {
    if (!nodeIds.count(id))
      throw std::invalid_argument("unknown node in shard");
    if (!assigned.insert(id).second)
      throw std::invalid_argument("node in two shards");
  };

  for (const auto& s : shards) {
    if (!ShardIds.insert(s.id).second)
      throw std::invalid_argument("duplicate shard id");
    if (!(s.weight > 0))
      throw std::invalid_argument("shard weight must be > 0");

    claim(s.primary);
    for (uint64_t r : s.replicas) {
      claim(r);
    }
  }

  std::vector<uint32_t> table(NumSlots);
  for (uint32_t slot = 0; slot < NumSlots; ++slot) {
    double best = -std::numeric_limits<double>::infinity();
    uint32_t bestid = 0;
    for (const auto& s : shards) {
      double sc = score(s.id, slot, s.weight);
      if (sc > best || (sc == best && s.id < bestid)) {
        best = sc;
        bestid = s.id;
      }
    }
    table[slot] = bestid;
  }
  return Topology(version, std::move(nodes), std::move(shards),
                  std::move(table));
}

Topology::Topology(uint64_t version, std::vector<NodeInfo> nodes,
                   std::vector<ShardInfo> shards,
                   std::vector<uint32_t> slotToShard)
    : _version(version),
      nodes(std::move(nodes)),
      shards(std::move(shards)),
      slotToShard(std::move(slotToShard)) {
  for (size_t i = 0; i < nodes.size(); ++i) nodeIndex[nodes[i].id] = i;
  for (size_t i = 0; i < shards.size(); ++i) shardIndex[shards[i].id] = i;
}

uint32_t Topology::slot_of(std::span<std::byte> key) {
  return uint32_t(XXH3_64bits_withSeed(key.data(), key.size(), RoutingSeed)) %
         NumSlots;
}

const ShardInfo& Topology::shard_for(std::span<std::byte> key) const {
  return shards[shardIndex.at(slotToShard[slot_of(key)])];
}

const NodeInfo* Topology::find_node(uint64_t id) const {
  auto it = nodeIndex.find(id);
  return it == nodeIndex.end() ? nullptr : &nodes[it->second];
}

const NodeInfo& Topology::primary_of(const ShardInfo& s) const {
  return nodes[nodeIndex.at(s.primary)];
}

Topology Topology::with_shard_added(ShardInfo s,
                                    std::vector<NodeInfo> new_nodes) const {
  auto _nodes = nodes;
  _nodes.insert(nodes.end(), new_nodes.begin(), new_nodes.end());
  auto _shards = shards;
  _shards.push_back(std::move(s));
  return build(_version + 1, std::move(_nodes), std::move(_shards));
}
}  // namespace dist::impl