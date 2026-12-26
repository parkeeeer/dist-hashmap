#include <cstdint>
#include <string>
#include <vector>

namespace dist::impl {

struct NodeInfo {
  uint64_t id;
  std::string host;
  uint16_t port;
  double weight;
};

struct ShardInfo {
  uint32_t id;
  uint64_t primary;
  std::vector<uint64_t> replicas;
};

class Topology {
  std::vector<NodeInfo> nodes;
  std::vector<ShardInfo> shards;
  std::vector<uint32_t> slotToShared;
};
}  // namespace dist::impl