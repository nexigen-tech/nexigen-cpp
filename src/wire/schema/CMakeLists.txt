# POD schema-layout vocabulary: compile-time field descriptors shared by
# recorder built-in schemas and producer-announced wire schemas.
target_sources(nexigen_wire
    PUBLIC
    FILE_SET HEADERS
    FILES
        "../../../include/nexigen/wire/schema/schema_layout.hpp"
)
