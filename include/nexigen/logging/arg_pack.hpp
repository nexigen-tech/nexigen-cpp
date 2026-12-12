// nexigen::logging — compile-time argument packing for deferred formatting
// (change add-serialization-and-wait-free-logging, design D5; spec
// logging/log-record "Deferred type-erased argument formatting"; change
// fix-logging-arg-pack-and-drop-accounting).
//
// The producer never renders: it serializes each call's arguments into the
// record's fixed inline blob at compile-time offsets and stores a template-
// instantiated render callback. The consumer rehydrates the values and runs
// std::vformat_to into caller-owned scratch — allocation-free in both passes.
//
// LAYOUT (MessageCapacity = M):
//   - string-like arguments (`std::string_view`, `const char*`, `char*`,
//     `char[N]`, `const char[N]`) are normalized to `std::string_view` and
//     occupy a fixed `{ uint16 length; inline bytes }` slot; the bytes are
//     copied, truncated to the slot payload, and bit0 is set when the source
//     was longer;
//   - every other argument occupies `align_up(max(8, sizeof(T)), 8)` bytes
//     (memcpy in/out: no alignment or lifetime UB, values are trivially
//     copyable by concept), so `long double` and other wide scalars fit;
//   - string-slot payload is the remaining capacity divided equally among the
//     string-like arguments after scalar slots are reserved, so two strings
//     fit a 128-byte blob (62 bytes each) instead of overflowing;
//   - slots are laid out in argument order; offsets are pure functions of
//     the pack, identical for packer and renderer.
//
// The layout means the total blob size is a compile-time constant:
// static_assert in the emit path rejects packs that would not fit BEFORE
// any runtime check, so the truncation flag only ever describes string
// content, never a corrupted layout.
//
// HOT PATH: pack is one memcpy per argument at constant offsets — no loop
// above the expansion, no allocation, no formatting.
//
// ENDIANNESS: blobs are produced and consumed in one process on one machine;
// raw memcpy round-trips are exact.
#pragma once

#include <array>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <format>
#include <iterator>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <utility>

#include <nexigen/chrono/timestamp.hpp>

namespace nexigen::logging::detail {

/// @brief Output-iterator adapter that saturates at the end of a caller buffer.
///
/// `std::vformat_to` writes through `operator*`/`operator++`; bytes while
/// `left > 0` land in the caller buffer, every later byte is discarded into a
/// one-byte `spill`, so the cursor saturates at the buffer end and the caller
/// can flag truncation from the returned length. Used on the consumer thread
/// only, with `p`/`left` bound to pre-allocated record scratch.
///
/// @note Spec `logging/log-record`, requirement "Deferred type-erased argument
///       formatting"; overflow is silent by design, and `render_into` flags it
///       when the written length reaches the scratch capacity.
struct BoundedSink {
    /// @brief Byte type written through the sink.
    using value_type = char;
    /// @brief Iterator difference type required by the output-iterator traits.
    using difference_type = std::ptrdiff_t;
    /// @brief Reference yielded by `operator*`: a writable byte slot.
    using reference = char&;
    /// @brief Tags the adapter as an output iterator for `std::vformat_to`.
    using iterator_category = std::output_iterator_tag;

    /// @brief Destination cursor; advanced only while `left` bytes remain.
    char* p{nullptr};
    /// @brief Writable bytes left at `p`.
    std::size_t left{0};
    /// @brief Discard slot that absorbs writes once the buffer is full.
    char spill{};

    /// @brief Return the next write slot.
    ///
    /// @return The buffer position while capacity remains, otherwise `spill`.
    [[nodiscard]] char& operator*() noexcept { return left > 0U ? *p : spill; }
    /// @brief Advance to the next slot, or stay on `spill` once full.
    ///
    /// @return This sink, for iterator chaining.
    BoundedSink& operator++() noexcept {
        if (left > 0U) {
            ++p;
            --left;
        }
        return *this;
    }
    /// @brief Post-increment; returns a copy of the pre-increment cursor.
    ///
    /// @return The sink state before the advance.
    BoundedSink operator++(int) noexcept {
        const BoundedSink copy = *this;
        ++*this;
        return copy;
    }
};

/// @brief Truncation flag for string arguments, kept where packer and sinks agree.
///
/// bit0 of `LogRecord::flags`, raised by `pack_one` on the producer thread when
/// an inline string copy did not fit its slot. It describes string content
/// only: the slot layout itself is a compile-time constant, so a flag can never
/// mean a corrupted pack.
///
/// @note Spec `logging/log-record`, requirement "Fixed-size trivially-copyable
///       record".
inline constexpr std::uint8_t flag_args_truncated = 1U; ///< bit0: producer
/// @brief Render-truncation flag for the rendered message, set by the consumer.
///
/// bit1 of `LogRecord::flags`, raised by `LogRecord::render_into` when the
/// rendered text consumed the whole output buffer.
///
/// @note Spec `logging/log-record`, requirement "Consumer-side rendering of
///       packed records".
inline constexpr std::uint8_t flag_render_truncated = 2U; ///< bit1: consumer

/// @brief Whether `T` is a character array (string literal storage).
///
/// @tparam T Candidate type, already cvref-stripped by the caller.
template <class T>
inline constexpr bool is_char_array_v =
    std::is_array_v<T> && std::is_same_v<std::remove_cv_t<std::remove_extent_t<T>>, char>;

/// @brief Whether `T` is packed as bounded string content.
///
/// `std::string_view`, `const char*`, `char*`, `char[N]` and `const char[N]`
/// all take the string slot and are copied at pack time.
///
/// @tparam T Candidate type, already cvref-stripped by the caller.
template <class T>
inline constexpr bool is_string_like_v =
    std::same_as<T, std::string_view> || std::same_as<T, const char*> || std::same_as<T, char*> ||
    is_char_array_v<T>;

/// @brief Normalized pack type for one argument.
///
/// String-like arguments become `std::string_view`; every other supported type
/// is stored unchanged.
///
/// @tparam T Candidate type, already cvref-stripped by the caller.
template <class T> using pack_type_t = std::conditional_t<is_string_like_v<T>, std::string_view, T>;

/// @brief Constraint on argument types that may be serialized into a record.
///
/// Accepts string-like arguments, trivially copyable arithmetic and enum
/// values, the monotonic `nexigen::chrono::Timestamp`, and the pointer types
/// `std::formatter` understands (`void*`, `const void*`). `std::string` and
/// `std::span` are intentionally not accepted; callers pass `std::string_view`
/// or a C string, which is copied.
///
/// @tparam T Candidate type, already cvref-stripped by the caller.
/// @note Spec `logging/log-record`, requirement "Deferred type-erased argument
///       formatting".
template <class T>
concept Packable =
    is_string_like_v<T> ||
    (std::is_trivially_copyable_v<T> &&
     (std::is_arithmetic_v<T> || std::is_enum_v<T> || std::same_as<T, nexigen::chrono::Timestamp> ||
      std::same_as<T, void*> || std::same_as<T, const void*>));

/// @brief Byte width of one scalar (non-string) argument slot.
///
/// Rounds up to 8 bytes and at least 8, so every scalar value can be copied
/// with `memcpy` at an 8-byte-aligned offset. Wide types such as `long double`
/// get a slot large enough for their full `sizeof`.
///
/// @tparam T Pack type; a string-like type yields `0` because it uses the
///         string slot instead.
/// @return Slot width in bytes.
template <class T> [[nodiscard]] constexpr std::size_t scalar_slot() noexcept {
    if constexpr (is_string_like_v<T>) {
        return 0U;
    } else {
        constexpr std::size_t width = sizeof(T) < 8U ? 8U : sizeof(T);
        return (width + 7U) & ~std::size_t{7U};
    }
}

/// @brief Compile-time layout for one normalized argument pack.
///
/// `string_count` string-like arguments share the capacity left after scalar
/// slots and the two-byte length prefixes. The division is integer, so a few
/// tail bytes may remain unused; `total` is still a compile-time constant and
/// is asserted to fit `MessageCapacity`.
///
/// @tparam MessageCapacity Record message capacity in bytes.
/// @tparam Pack Normalized pack types in argument order.
template <std::size_t MessageCapacity, class... Pack> struct ArgLayout {
    /// @brief Number of string-like arguments in the pack.
    static constexpr std::size_t string_count =
        (std::size_t{0} + ... + (is_string_like_v<Pack> ? 1U : 0U));
    /// @brief Bytes occupied by scalar (non-string) slots.
    static constexpr std::size_t scalar_bytes = (std::size_t{0} + ... + scalar_slot<Pack>());
    /// @brief Bytes reserved for the two-byte length prefix of every string.
    static constexpr std::size_t string_prefix_bytes = 2U * string_count;

    static_assert(scalar_bytes + string_prefix_bytes <= MessageCapacity,
                  "scalar slots and string prefixes do not fit MessageCapacity");

    /// @brief Payload bytes available to each string-like argument.
    static constexpr std::size_t string_payload =
        string_count == 0U ? 0U
                           : (MessageCapacity - scalar_bytes - string_prefix_bytes) / string_count;
    /// @brief Full width of one string slot (prefix plus payload).
    static constexpr std::size_t string_slot = 2U + string_payload;
    /// @brief Total bytes used by the pack.
    static constexpr std::size_t total = scalar_bytes + string_count * string_slot;

    static_assert(total <= MessageCapacity, "argument pack does not fit MessageCapacity");

    /// @brief Build the per-argument offsets in declaration order.
    ///
    /// @return Array index-aligned with `Pack`.
    [[nodiscard]] static constexpr std::array<std::size_t, sizeof...(Pack)>
    make_offsets() noexcept {
        std::array<std::size_t, sizeof...(Pack)> result{};
        [[maybe_unused]] std::size_t cursor = 0U;
        [[maybe_unused]] std::size_t index = 0U;
        ((result[index++] = cursor,
          cursor += is_string_like_v<Pack> ? string_slot : scalar_slot<Pack>()),
         ...);
        return result;
    }

    /// @brief Byte offset of every argument's slot.
    static constexpr std::array<std::size_t, sizeof...(Pack)> offsets = make_offsets();
};

/// @brief Payload bytes per string-like argument for one raw pack.
///
/// @tparam MessageCapacity Record message capacity in bytes.
/// @tparam Args Raw argument types, normalized internally.
/// @return `ArgLayout::string_payload`.
template <std::size_t MessageCapacity, class... Args>
[[nodiscard]] constexpr std::size_t arg_string_payload() noexcept {
    return ArgLayout<MessageCapacity, pack_type_t<std::remove_cvref_t<Args>>...>::string_payload;
}

/// @brief Compile-time offset table for one argument pack.
///
/// Raw types are normalized to pack types first, so callers can pass
/// `const char[N]` or `std::string_view` interchangeably.
///
/// @tparam MessageCapacity Record message capacity.
/// @tparam Args Argument types in call order.
/// @return Array of slot offsets, index-aligned with `Args`.
template <std::size_t MessageCapacity, class... Args>
[[nodiscard]] constexpr auto arg_offsets() noexcept {
    return ArgLayout<MessageCapacity, pack_type_t<std::remove_cvref_t<Args>>...>::offsets;
}

/// @brief Total inline blob bytes one argument pack needs.
///
/// @tparam MessageCapacity Record message capacity.
/// @tparam Args Argument types in call order.
/// @return `ArgLayout::total`.
template <std::size_t MessageCapacity, class... Args>
[[nodiscard]] constexpr std::size_t arg_total() noexcept {
    return ArgLayout<MessageCapacity, pack_type_t<std::remove_cvref_t<Args>>...>::total;
}

/// @brief Bounded string length without reading past `limit`.
///
/// @param text NUL-terminated text, or null.
/// @param limit Maximum number of bytes to inspect.
/// @return Bytes before the first NUL, at most `limit`; 0 for null.
[[nodiscard]] inline std::size_t bounded_strlen(const char* text, std::size_t limit) noexcept {
    if (text == nullptr) {
        return 0U;
    }
    std::size_t length = 0U;
    while (length < limit && text[length] != '\0') {
        ++length;
    }
    return length;
}

/// @brief View a raw string-like argument as bounded string content.
///
/// @tparam T Raw argument type.
/// @param value Argument value; may be a C string, array or string_view.
/// @param limit String payload capacity used to bound a C-string scan.
/// @return View into the caller's storage, valid only during `pack_one`.
template <class T>
[[nodiscard]] std::string_view as_string_view(const T& value, std::size_t limit) noexcept {
    using U = std::remove_cvref_t<T>;
    if constexpr (std::same_as<U, std::string_view>) {
        return value;
    } else if constexpr (is_char_array_v<U>) {
        constexpr std::size_t extent = std::extent_v<U>;
        return std::string_view(value, bounded_strlen(value, extent));
    } else {
        static_assert(std::same_as<U, const char*> || std::same_as<U, char*>,
                      "string-like argument must be a character pointer or array");
        const char* const text = value;
        if (text == nullptr) {
            return {};
        }
        // Scan one extra byte so a string exactly at the limit is not flagged
        // while a longer one is.
        return std::string_view(text, bounded_strlen(text, limit + 1U));
    }
}

/// @brief Serialize one argument into its pre-computed slot.
///
/// String-like values are copied behind a two-byte prefix and truncated to
/// `payload_capacity`; other values are `memcpy`-copied in full.
///
/// @tparam MessageCapacity Record message capacity.
/// @tparam T Raw argument type as passed by the caller (may carry references).
/// @param blob Record-owned inline argument blob.
/// @param offset Byte offset of this argument's slot.
/// @param value Argument value to serialize.
/// @param flags Record flags word; bit0 is raised on string truncation.
/// @param payload_capacity Payload bytes available to one string argument.
/// @note Spec `logging/log-record`, requirement "Fixed-size trivially-copyable
///       record"; wait-free and allocation-free.
template <std::size_t MessageCapacity, class T>
void pack_one(char* blob, std::size_t offset, T&& value, std::uint8_t& flags,
              std::size_t payload_capacity) noexcept {
    using U = std::remove_cvref_t<T>;
    if constexpr (is_string_like_v<U>) {
        const std::string_view text = as_string_view(value, payload_capacity);
        const std::size_t wanted = text.size();
        const std::size_t take = wanted < payload_capacity ? wanted : payload_capacity;
        const auto len = static_cast<std::uint16_t>(take);
        std::memcpy(blob + offset, &len, sizeof(len));
        if (take > 0U) {
            std::memcpy(blob + offset + 2U, text.data(), take);
        }
        if (wanted > payload_capacity) {
            flags |= flag_args_truncated;
        }
    } else {
        static_assert(std::is_trivially_copyable_v<U>, "packed scalar must be trivially copyable");
        std::memcpy(blob + offset, &value, sizeof(U));
    }
}

/// @brief Rehydrate one argument from its slot.
///
/// Called on the consumer thread only. A `std::string_view` result views the
/// record's own blob, so it remains valid as long as the record does, never as
/// long as the original caller's buffer.
///
/// @tparam MessageCapacity Record message capacity.
/// @tparam T Pack type stored in the slot.
/// @param blob Record-owned inline argument blob.
/// @param offset Byte offset of this argument's slot.
/// @return Value copied out of the slot, or a view into the record's blob.
template <std::size_t MessageCapacity, class T>
[[nodiscard]] T unpack_one(const char* blob, std::size_t offset) noexcept {
    static_assert(!is_string_like_v<T> || std::same_as<T, std::string_view>,
                  "string-like slots are always unpacked as string_view");
    if constexpr (std::same_as<T, std::string_view>) {
        std::uint16_t len = 0U;
        std::memcpy(&len, blob + offset, sizeof(len));
        return std::string_view(blob + offset + 2U, len);
    } else {
        T value{};
        std::memcpy(&value, blob + offset, sizeof(value));
        return value;
    }
}

/// @brief Render a packed tuple through the record's stored callback core.
///
/// Unpacks every argument, builds `std::format_args` over the live values, and
/// runs `std::vformat_to` into `out` through `BoundedSink`. The format string
/// was type-checked at the call site (`std::format_string`), so the runtime
/// parse here cannot fail; the bounded sink never writes past `cap`
/// (truncation is the caller's to flag). The GNU unchecked `string_view`
/// overload keeps the whole path allocation-free.
///
/// @tparam MessageCapacity Record message capacity.
/// @tparam Args Normalized pack value types.
/// @tparam I Index sequence covering `Args` (passed as the first argument).
/// @param fmt NUL-terminated format string in program-static storage.
/// @param blob Record-owned inline argument blob.
/// @param out Caller-owned render scratch.
/// @param cap Capacity of `out` in bytes.
/// @return Bytes actually written, at most `cap`.
/// @note Spec `logging/log-record`, requirement "Consumer-side rendering of
///       packed records".
template <std::size_t MessageCapacity, class... Args, std::size_t... I>
[[nodiscard]] std::size_t render_tuple(std::index_sequence<I...>, const char* fmt,
                                       [[maybe_unused]] const char* blob, char* out,
                                       std::size_t cap) {
    [[maybe_unused]] constexpr auto offsets = ArgLayout<MessageCapacity, Args...>::offsets;
    std::tuple<Args...> values{unpack_one<MessageCapacity, Args>(blob, offsets[I])...};
    return std::apply(
        [&](Args&... live) noexcept -> std::size_t {
            const auto fargs = std::make_format_args(live...);
            BoundedSink sink{.p = out, .left = cap};
            const BoundedSink end = std::vformat_to(sink, std::string_view(fmt), fargs);
            return static_cast<std::size_t>(end.p - out);
        },
        values);
}

/// @brief Type-erased render callback bound to one argument pack.
///
/// Matches `nexigen::logging::record_render_fn`, the address stored in
/// `LogRecord::render` by `Producer::emit`. Raw argument types are normalized
/// to pack types before rendering, so a `const char*` or `char[N]` argument is
/// rendered from its copied string bytes.
///
/// @tparam MessageCapacity Record message capacity.
/// @tparam Raw Raw argument types as recorded by `emit`.
/// @param fmt NUL-terminated format string in program-static storage.
/// @param blob Record-owned inline argument blob.
/// @param out Caller-owned render scratch.
/// @param cap Capacity of `out` in bytes.
/// @return Bytes written into `out`, at most `cap`.
/// @note Spec `logging/log-record`, requirement "Deferred type-erased argument
///       formatting" (producer never renders) and "Consumer-side rendering of
///       packed records" (this callback runs on the consumer only).
template <std::size_t MessageCapacity, class... Raw>
[[nodiscard]] std::size_t render_impl(const char* fmt, const char* blob, std::uint16_t, char* out,
                                      std::size_t cap) noexcept {
    return render_tuple<MessageCapacity, pack_type_t<std::remove_cvref_t<Raw>>...>(
        std::make_index_sequence<sizeof...(Raw)>{}, fmt, blob, out, cap);
}

/// @brief Render a synthesized no-argument record whose blob is the message.
///
/// Copies the record's stored text verbatim, capped at `cap`. Used by the
/// drop-summary path, whose text is built once on a window transition and must
/// survive in record-owned storage.
///
/// The unnamed first argument is an unused format pointer (synthesized records
/// store `""`).
///
/// @param blob Record-owned text bytes.
/// @param len Number of valid bytes in `blob`.
/// @param out Caller-owned render scratch.
/// @param cap Capacity of `out` in bytes.
/// @return Bytes copied, at most `cap`.
/// @note Spec `logging/multi-producer`, requirement "Drop summaries are
///       synthesized by the worker".
[[nodiscard]] inline std::size_t render_text(const char*, const char* blob, std::uint16_t len,
                                             char* out, std::size_t cap) noexcept {
    const std::size_t n = len < cap ? len : cap;
    if (n > 0U) {
        std::memcpy(out, blob, n);
    }
    return n;
}

} // namespace nexigen::logging::detail
