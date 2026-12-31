#include <cstddef>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>

namespace dist::impl {

struct DecodeError : std::runtime_error {
  using std::runtime_error::runtime_error;
};

class Reader {
 public:
  explicit Reader(std::span<const std::byte> data) : data(data) {}
  size_t remaining() const { return data.size() - pos; }
  bool done() const { return pos == data.size(); }

  template <class T>
  T get() {
    static_assert(std::is_unsigned<T>::value);
    if (remaining() < sizeof(T)) {
      throw DecodeError("truncated");
    }
    T v = 0;
    for (size_t i = 0; i < sizeof(T); ++i) {
      v |= T(std::to_integer<uint8_t>(data[pos + 1])) << (8 * i);
    }
    pos += sizeof(T);
    return v;
  }

  std::span<const std::byte> bytes(uint64_t n) {
    if (remaining() < n) throw DecodeError("truncated");
    auto s = data.subspan(pos, n);
    pos += n;
    return s;
  }

  std::string string() {
    auto b = bytes(get<uint32_t>());
    return std::string(reinterpret_cast<const char*>(b.data(), b.size()));
  }

 private:
  std::span<const std::byte> data;
  size_t pos = 0;
};
}  // namespace dist::impl