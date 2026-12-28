// Wire schema-layout vocabulary contract: descriptors, traits and JSON text.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>

// @scenario wire/schema-layout#Header compiles standalone
#include <nexigen/wire/schema/schema_layout.hpp>

namespace schema = nexigen::wire::schema;

namespace {

int checks = 0;
int failures = 0;

void check(bool condition, const char* text) {
    ++checks;
    if (!condition) {
        ++failures;
        std::fprintf(stderr, "FAIL %s\n", text);
    }
}

struct Sample {
    std::uint64_t seq;
    std::uint32_t count;
    std::uint8_t bytes[4];
    std::array<std::uint32_t, 3> words;
    char name[8];
    std::uint8_t blob[8];
};

static_assert(offsetof(Sample, seq) == 0U);
static_assert(offsetof(Sample, count) == 8U);
static_assert(offsetof(Sample, bytes) == 12U);
static_assert(offsetof(Sample, words) == 16U);
static_assert(offsetof(Sample, name) == 28U);
static_assert(offsetof(Sample, blob) == 36U);
static_assert(sizeof(Sample) == 48U);

static_assert(schema::layout_traits<std::uint64_t>::count == 1U);
static_assert(sizeof(typename schema::layout_traits<std::uint64_t>::element) == 8U);
static_assert(schema::layout_traits<std::uint8_t[4]>::count == 4U);
static_assert(schema::layout_traits<std::array<std::uint32_t, 3>>::count == 3U);
static_assert(schema::element_size<std::uint64_t>() == 8U);
static_assert(schema::element_count<std::uint8_t[4]>() == 4U);

} // namespace

void check_field(const schema::FieldDescriptor& field, std::uint32_t offset,
                 std::uint32_t element_size, std::uint32_t count, std::uint32_t stride,
                 const char* text) {
    check(field.offset == offset && field.element_size == element_size && field.count == count &&
              field.stride == stride,
          text);
}

int run_wire_schema_layout_test() {
    // @scenario wire/schema-layout#The header and namespace resolve at the new path
    const std::filesystem::path root =
        std::filesystem::path(__FILE__).parent_path().parent_path().parent_path().parent_path();
    check(!std::filesystem::exists(root / "include/nexigen/recorder/schema_layout.hpp"),
          "legacy recorder/schema_layout.hpp header is absent");

    constexpr std::array<schema::FieldDescriptor, 6> fields{{
        NEXIGEN_SCHEMA_FIELD(Sample, seq, "seq", "u64"),
        NEXIGEN_SCHEMA_FIELD(Sample, count, "count", "u32"),
        NEXIGEN_SCHEMA_FIELD(Sample, bytes, "bytes", "u8[4]"),
        NEXIGEN_SCHEMA_FIELD(Sample, words, "words", "u32[3]"),
        NEXIGEN_SCHEMA_FIELD(Sample, name, "name", "char[8]"),
        NEXIGEN_SCHEMA_BLOB(Sample, blob, "blob", "u8[8]"),
    }};

    // @scenario wire/schema-layout#Wire schema test pins the descriptor values
    check_field(fields[0], 0U, 8U, 1U, 8U, "scalar descriptor derives offset/size/count/stride");
    check_field(fields[1], 8U, 4U, 1U, 4U, "second scalar descriptor");
    check_field(fields[2], 12U, 1U, 4U, 1U, "built-in array descriptor");
    check_field(fields[3], 16U, 4U, 3U, 4U, "std::array descriptor");
    check_field(fields[4], 28U, 1U, 8U, 1U, "char array descriptor");
    check_field(fields[5], 36U, 1U, 8U, 1U, "blob descriptor flattens to bytes");

    const std::string expected =
        "[{\"name\":\"seq\",\"type\":\"u64\",\"offset\":0,\"element_size\":8,"
        "\"count\":1,\"stride\":8},"
        "{\"name\":\"count\",\"type\":\"u32\",\"offset\":8,\"element_size\":4,"
        "\"count\":1,\"stride\":4},"
        "{\"name\":\"bytes\",\"type\":\"u8[4]\",\"offset\":12,\"element_size\":1,"
        "\"count\":4,\"stride\":1},"
        "{\"name\":\"words\",\"type\":\"u32[3]\",\"offset\":16,\"element_size\":4,"
        "\"count\":3,\"stride\":4},"
        "{\"name\":\"name\",\"type\":\"char[8]\",\"offset\":28,\"element_size\":1,"
        "\"count\":8,\"stride\":1},"
        "{\"name\":\"blob\",\"type\":\"u8[8]\",\"offset\":36,\"element_size\":1,"
        "\"count\":8,\"stride\":1}]";
    check(schema::fields_to_json(fields) == expected, "fields_to_json exact text");
    check(schema::fields_to_json({}) == "[]", "empty field list is []");

    std::printf("wire schema layout: %d checks, %d failures\n", checks, failures);
    return failures;
}
