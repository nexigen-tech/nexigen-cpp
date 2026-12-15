// nexigen::wire::schema — compile-time POD schema-layout vocabulary
// (moved from recorder by change wire-schema; ADR 0043).
//
// A producer describes its POD type's layout with one macro per field; the
// offset, element size, count, and stride are derived from the field's declared
// type via `offsetof`/`sizeof`/`std::extent`, so a reorder or resize updates the
// layout in lockstep with the struct. Only the field name and the semantic type
// spelling are supplied.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <type_traits>

namespace nexigen::wire::schema {

/// @brief One field of a POD type's wire layout.
struct FieldDescriptor {
    const char* name;           ///< Semantic field name in the descriptor JSON.
    const char* type;           ///< Semantic type spelling (e.g. "u64", "char[16]").
    std::uint32_t offset;       ///< Byte offset of the member.
    std::uint32_t element_size; ///< Size of one element in bytes.
    std::uint32_t count;        ///< Element count (1 for a scalar).
    std::uint32_t stride;       ///< Byte stride between elements (== element_size).
};

/// @brief Element type and count of a scalar, built-in array, or `std::array`.
template <class T> struct layout_traits {
    using element = T;
    static constexpr std::size_t count = 1;
};
template <class T, std::size_t N> struct layout_traits<T[N]> {
    using element = T;
    static constexpr std::size_t count = N;
};
template <class T, std::size_t N> struct layout_traits<std::array<T, N>> {
    using element = T;
    static constexpr std::size_t count = N;
};

/// @brief Size in bytes of the element type.
template <class T> constexpr std::uint32_t element_size() noexcept {
    using E = typename layout_traits<T>::element;
    return static_cast<std::uint32_t>(sizeof(E));
}

/// @brief Element count of the member (1 for a scalar, N for an array).
template <class T> constexpr std::uint32_t element_count() noexcept {
    return static_cast<std::uint32_t>(layout_traits<T>::count);
}

/// @brief Serialize a field list to the `[...]` descriptor JSON (cold path).
///
/// @param fields Field descriptors in order.
/// @return The JSON array text, e.g. `[{"name":"x","type":"u64",...},...]`.
[[nodiscard]] inline std::string fields_to_json(std::span<const FieldDescriptor> fields) {
    std::string out = "[";
    for (std::size_t i = 0; i < fields.size(); ++i) {
        if (i != 0U) {
            out += ',';
        }
        out += "{\"name\":\"";
        out += fields[i].name;
        out += "\",\"type\":\"";
        out += fields[i].type;
        out += "\",\"offset\":";
        out += std::to_string(fields[i].offset);
        out += ",\"element_size\":";
        out += std::to_string(fields[i].element_size);
        out += ",\"count\":";
        out += std::to_string(fields[i].count);
        out += ",\"stride\":";
        out += std::to_string(fields[i].stride);
        out += '}';
    }
    out += ']';
    return out;
}

} // namespace nexigen::wire::schema

/// @brief Build one field descriptor, deriving offset/size/count/stride.
///
/// @param Struct POD type containing the member.
/// @param Member The C++ member name (used by `offsetof`/`decltype`).
/// @param Name The semantic field name recorded in the descriptor (a string
///        literal; usually the same as `#Member`).
/// @param TypeSpelling The semantic type spelling (a string literal).
#define NEXIGEN_SCHEMA_FIELD(Struct, Member, Name, TypeSpelling)                                   \
    ::nexigen::wire::schema::FieldDescriptor {                                                     \
        Name, TypeSpelling, static_cast<std::uint32_t>(offsetof(Struct, Member)),                  \
            ::nexigen::wire::schema::element_size<decltype(Struct::Member)>(),                     \
            ::nexigen::wire::schema::element_count<decltype(Struct::Member)>(),                    \
            ::nexigen::wire::schema::element_size<decltype(Struct::Member)>()                      \
    }

/// @brief Build a byte-blob field descriptor (an array of non-byte elements
///        flattened to `u8[N]`): element size 1, count == sizeof(member).
///
/// Used for fields like `std::array<SnapshotDomainValue, 32>` that the
/// descriptor spells as `u8[768]`.
#define NEXIGEN_SCHEMA_BLOB(Struct, Member, Name, TypeSpelling)                                    \
    ::nexigen::wire::schema::FieldDescriptor{                                                      \
        Name,                                                                                      \
        TypeSpelling,                                                                              \
        static_cast<std::uint32_t>(offsetof(Struct, Member)),                                      \
        1U,                                                                                        \
        static_cast<std::uint32_t>(sizeof(decltype(Struct::Member))),                              \
        1U}
