#pragma once

#include <bit>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <span>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace Hardware::BinarySerializer {

template <typename T>
inline void Serialize(std::ostream& out, const T& value) {
    static_assert(std::is_trivially_copyable_v<T>, "Only trivially copyable types can be serialized using this helper");
    out.write(std::bit_cast<const char*>(&value), sizeof(T));
}

template <typename T, std::size_t Extent>
inline void Serialize(std::ostream& out, std::span<T, Extent> data) {
    static_assert(std::is_trivially_copyable_v<std::remove_const_t<T>>,
                  "Only spans of trivially copyable types can be serialized using this helper");
    if (!data.empty()) {
        out.write(std::bit_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size_bytes()));
    }
}

template <typename T>
inline void Serialize(std::ostream& out, const std::vector<T>& vec) {
    static_assert(std::is_trivially_copyable_v<T>, "Only vectors of trivially copyable types can be serialized using this helper");
    out.write(std::bit_cast<const char*>(vec.data()), static_cast<std::streamsize>(vec.size() * sizeof(T)));
}

inline void Serialize(std::ostream& out, std::string_view str) {
    auto len = static_cast<uint32_t>(str.size());
    Serialize(out, len);
    if (len > 0) {
        out.write(str.data(), static_cast<std::streamsize>(len));
    }
}

inline void Serialize(std::ostream& out, const std::string& str) {
    Serialize(out, std::string_view(str));
}

template <typename T>
inline void Deserialize(std::istream& inputStream, T& value) {
    static_assert(std::is_trivially_copyable_v<T>, "Only trivially copyable types can be deserialized using this helper");
    inputStream.read(std::bit_cast<char*>(&value), sizeof(T));
}

template <typename T, std::size_t Extent>
inline void Deserialize(std::istream& inputStream, std::span<T, Extent> data) {
    static_assert(!std::is_const_v<T>, "Cannot deserialize into a const span");
    static_assert(std::is_trivially_copyable_v<T>,
                  "Only spans of trivially copyable types can be deserialized using this helper");
    if (!data.empty()) {
        inputStream.read(std::bit_cast<char*>(data.data()), static_cast<std::streamsize>(data.size_bytes()));
    }
}

template <typename T>
inline void Deserialize(std::istream& inputStream, std::vector<T>& vec) {
    static_assert(std::is_trivially_copyable_v<T>, "Only vectors of trivially copyable types can be deserialized using this helper");
    inputStream.read(std::bit_cast<char*>(vec.data()), static_cast<std::streamsize>(vec.size() * sizeof(T)));
}

inline void Deserialize(std::istream& inputStream, std::string& str) {
    uint32_t len = 0;
    Deserialize(inputStream, len);
    if (!inputStream.good() || len > 16U * 1024U * 1024U) {
        inputStream.setstate(std::ios::failbit);
        return;
    }
    str.assign(len, '\0');
    inputStream.read(str.data(), static_cast<std::streamsize>(len));
}

}  // namespace Hardware::BinarySerializer
