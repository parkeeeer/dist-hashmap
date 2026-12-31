#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace dist::impl {

struct NodeInfo {
  uint64_t id;
  std::string host;
  uint16_t port;
};

struct ShardInfo {
  uint32_t id;
  uint64_t primary;
  std::vector<uint64_t> replicas;
  double weight;
};

class Topology {
 public:
  static constexpr uint32_t NumSlots = 4096;

  static Topology build(uint64_t version, std::vector<NodeInfo> nodes,
                        std::vector<ShardInfo> shards);

  static uint32_t slot_of(std::span<std::byte> key);

  const ShardInfo& shard_for(std::span<std::byte> key) const;
  const NodeInfo& primary_of(const ShardInfo& s) const;
  const NodeInfo* find_node(uint64_t id) const;
  uint64_t version() const;

  Topology with_shard_added(ShardInfo shard,
                            std::vector<NodeInfo> new_nodes) const;

  size_t serialization_size() const;
  void serialize(std::vector<std::byte>& out) const;
  static std::optional<Topology> deserialize(std::span<const std::byte>& in);

 private:
  Topology(uint64_t version, std::vector<NodeInfo> nodes,
           std::vector<ShardInfo> shards, std::vector<uint32_t> slotToShard);
  uint64_t _version;
  std::vector<NodeInfo> nodes;
  std::vector<ShardInfo> shards;
  // below this line is not serialized
  std::vector<uint32_t> slotToShard;
  std::unordered_map<uint64_t, size_t> nodeIndex;
  std::unordered_map<uint64_t, size_t> shardIndex;
};
}  // namespace dist::impl