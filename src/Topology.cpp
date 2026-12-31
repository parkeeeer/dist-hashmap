#include <xxhash.h>

#include <Topology.hpp>
#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <unordered_set>

#include "Reader.hpp"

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

namespace {
void put_node(std::vector<std::byte>& out, size_t& ind, const NodeInfo& node) {
  size_t n = node.host.size();
  memcpy(out.data() + ind, &node.id, sizeof(node.id));
  ind += sizeof(node.id);
  memcpy(out.data() + ind, node.host.c_str(), n + 1);
  ind += n + 1;
  memcpy(out.data() + ind, &node.port, sizeof(node.port));
  ind += sizeof(node.port);
}
void put_shard(std::vector<std::byte>& out, size_t& ind,
               const ShardInfo& shard) {
  size_t n = shard.replicas.size();
  memcpy(out.data() + ind, &shard.id, sizeof(shard.id));
  ind += sizeof(shard.id);
  memcpy(out.data() + ind, &shard.primary, sizeof(shard.primary));
  ind += sizeof(shard.primary);
  memcpy(out.data() + ind, &n, sizeof(n));
  ind += sizeof(n);
  for (size_t i = 0; i < n; ++i) {
    memcpy(out.data() + ind, shard.replicas.data() + i,
           sizeof(shard.replicas[i]));
    ind += sizeof(shard.replicas[i]);
  }
  memcpy(out.data() + ind, &shard.weight, sizeof(shard.weight));
  ind += sizeof(shard.weight);
}
}  // namespace

void Topology::serialize(std::vector<std::byte>& out) const {
  assert(out.empty());
  size_t at = 0;
  memcpy(out.data() + at, &_version, sizeof(_version));
  at += sizeof(_version);
  size_t num_nodes = nodes.size();
  memcpy(out.data() + at, &num_nodes, sizeof(num_nodes));
  at += sizeof(num_nodes);
  for (size_t i = 0; i < num_nodes; ++i) {
    put_node(out, at, nodes[i]);
  }
  size_t num_shards = shards.size();
  memcpy(out.data() + at, &num_shards, sizeof(num_shards));
  at += sizeof(num_shards);
  for (size_t i = 0; i < num_shards; ++i) {
    put_shard(out, at, shards[i]);
  }
}

std::optional<Topology> Topology::deserialize(std::span<const std::byte>& in) {
  try {
    Reader r(in);
    uint64_t version = r.get<uint64_t>();

    Reader nr(r.bytes(r.get<uint64_t>()));
    std::vector<NodeInfo> nodes;
    while (!nr.done()) {
      NodeInfo n;
      n.id = nr.get<uint64_t>();
      n.host = nr.string();
      n.port = nr.get<uint16_t>();
      nodes.push_back(std::move(n));
    }

    Reader sr(r.bytes(r.get<uint64_t>()));
    std::vector<ShardInfo> shards;
    while (!sr.done()) {
      ShardInfo s;
      s.id = sr.get<uint32_t>();
      s.primary = sr.get<uint64_t>();
      size_t nrep = sr.get<size_t>();
      if (nrep > sr.remaining() / sizeof(uint64_t)) {
        throw DecodeError("bad count");
      }
      for (size_t i = 0; i < nrep; ++i) {
        s.replicas.push_back(sr.get<uint64_t>());
      }
      s.weight = std::bit_cast<double>(sr.get<uint64_t>());
      shards.push_back(std::move(s));
    }
    if (!r.done()) {
      throw DecodeError("trailing bytes");
    }
    return Topology::build(version, std::move(nodes), std::move(shards));
  } catch (const DecodeError&) {
    return std::nullopt;
  } catch (const std::invalid_argument&) {
    return std::nullopt;
  } catch (const std::bad_alloc&) {
    return std::nullopt;
  }
}
}  // namespace dist::impl