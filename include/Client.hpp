#include <cstddef>
#include <cstring>
#include <optional>
#include <span>
#include <string>
#include <type_traits>
#include <vector>

#include "Topology.hpp"

namespace dist {

template <class T>
struct MemcpyEncoder {
  static_assert(std::is_trivially_copyable<T>::value);
  static void encode(const T& v, std::span<std::byte> out) {
    std::memcpy(out.data(), &v, sizeof(T));
  }
};
template <class T>
struct MemcpyDecoder {
  static_assert(std::is_trivially_copyable<T>::value);
  static T decode(std::span<std::byte> in) {
    T v;
    std::memcpy(&v, in.data(), sizeof(T));
    return v;
  }
};
template <class Key, class Value, class encoder = MemcpyEncoder<Key>,
          class Decoder = MemcpyDecoder<Value>>
class HashMap {
 public:
  bool connect(std::string ip);
  bool initialize(std::vector<std::string> ips, size_t num_shards,
                  size_t num_replicants);

  bool insert(const Key& key, const Value& value);
  bool update(const Key& key, const Value& value);
  bool remove(const Key& key);
  std::optional<Value> get(const Key& key);

 private:
  dist::impl::Topology top;
};

}  // namespace dist