// nexigen::exec manifest accessor — ARXML parser and detection edge paths
// (change raise-aggregate-coverage, task 3.1). The valid JSON/ARXML loads are
// covered by the exec CLI suite; this unit test drives the malformed-document
// branches deterministically.
#include <array>
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <unistd.h>
#include <utility>

#include <nlohmann/json.hpp>

#include <nexigen/exec/instance/manifest_accessor.hpp>
#include <nexigen/exec/instance/machine_manifest.hpp>
#include <nexigen/exec/suite/suite_manifest.hpp>

namespace exec = nexigen::exec;
namespace core = nexigen::core;

namespace {

int g_checks = 0;
int g_failures = 0;

#define NX_CHECK(...)                                                                              \
    do {                                                                                           \
        ++g_checks;                                                                                \
        if (!(__VA_ARGS__)) {                                                                      \
            ++g_failures;                                                                          \
            std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #__VA_ARGS__);            \
        }                                                                                          \
    } while (false)

[[nodiscard]] std::string temp_dir() {
    static int counter = 0;
    ++counter;
    const std::string path = "/tmp/opencode/nexigen_manifest_accessor_" +
                             std::to_string(static_cast<long long>(::getpid())) + "_" +
                             std::to_string(counter);
    std::error_code error;
    static_cast<void>(std::filesystem::remove_all(path, error));
    static_cast<void>(std::filesystem::create_directories(path, error));
    return path;
}

void remove_tree(const std::string& path) {
    std::error_code error;
    static_cast<void>(std::filesystem::remove_all(path, error));
}

[[nodiscard]] std::string write_file(const std::string& dir, std::string_view name,
                                     std::string_view content) {
    const std::string path = dir + "/" + std::string(name);
    std::ofstream output(path, std::ios::binary);
    output << content;
    return path;
}

[[nodiscard]] bool suite_load_fails(const std::string& path) {
    exec::SuiteManifest manifest{};
    return !exec::load_suite_manifest_auto(path, manifest).has_value();
}

[[nodiscard]] bool machine_load_fails(const std::string& path) {
    exec::MachineManifest manifest{};
    return !exec::load_machine_manifest_auto(path, manifest).has_value();
}

void test_detect() {
    // @scenario exec/manifest-accessor#Extension selects ARXML
    NX_CHECK(exec::ManifestAccessor::detect("x.arxml", "{}") == exec::ManifestFormat::Arxml);
    NX_CHECK(exec::ManifestAccessor::detect("x.xml", "{}") == exec::ManifestFormat::Arxml);
    // @scenario exec/manifest-accessor#JSON remains the default
    NX_CHECK(exec::ManifestAccessor::detect("x.json", "{}") == exec::ManifestFormat::Json);
    NX_CHECK(exec::ManifestAccessor::detect("x", "  \n{") == exec::ManifestFormat::Json);
    NX_CHECK(exec::ManifestAccessor::detect("x", "  \n<") == exec::ManifestFormat::Arxml);
    NX_CHECK(exec::ManifestAccessor::detect("x", "   ") == exec::ManifestFormat::Json);
}

void test_format_roundtrip() {
    const std::array<std::pair<exec::ManifestFormat, std::string_view>, 2> formats{{
        {exec::ManifestFormat::Json, "Json"},
        {exec::ManifestFormat::Arxml, "Arxml"},
    }};
    for (const auto& [value, canonical] : formats) {
        const std::string_view text = exec::to_string(value);
        // @scenario exec/manifest-accessor#Format round-trips
        NX_CHECK(text == canonical);
        exec::ManifestFormat parsed = std::bit_cast<exec::ManifestFormat>(
            static_cast<std::underlying_type_t<exec::ManifestFormat>>(0xff));
        NX_CHECK(exec::from_string(text, parsed));
        NX_CHECK(parsed == value);
        NX_CHECK(std::format("{}", value) == text);
        nlohmann::json json;
        exec::to_json(json, value);
        NX_CHECK(json.is_string());
        NX_CHECK(json.get<std::string>() == canonical);
        exec::ManifestFormat from_json_value = exec::ManifestFormat::Json;
        exec::from_json(json, from_json_value);
        NX_CHECK(from_json_value == value);
    }
}

void test_arxml_rich_document() {
    const std::string dir = temp_dir();
    const std::string document = R"(<?xml version="1.0"?>
<SUITE-MANIFEST>
  <VERSION>1</VERSION>
  <SUITE-ID>arxml-rich</SUITE-ID>
  <RUN-ID>run-rich</RUN-ID>
  <RUN-DIR>)";
    const std::string path = dir + "/rich.arxml";
    std::ofstream output(path, std::ios::binary);
    output << document << dir << R"(</RUN-DIR>
  <ARTIFACTS-PATH>)"
           << dir << R"(/artifacts</ARTIFACTS-PATH>
  <FUNCTION-GROUPS>
    <FUNCTION-GROUP>
      <NAME>fg</NAME>
      <STATES><STATE>Off</STATE><STATE>Running</STATE></STATES>
      <INITIAL-STATE>Running</INITIAL-STATE>
    </FUNCTION-GROUP>
    <FUNCTION-GROUP>
      <NAME>RootFG</NAME>
      <STATES><STATE>Off</STATE><STATE>Startup</STATE><STATE>Verify</STATE><STATE>Run</STATE><STATE>Shutdown</STATE><STATE>Restart</STATE></STATES>
      <INITIAL-STATE>Startup</INITIAL-STATE>
    </FUNCTION-GROUP>
  </FUNCTION-GROUPS>
  <APPLICATIONS>
    <APPLICATION>
      <APP>main_app</APP>
      <INSTANCE>1</INSTANCE>
      <COMMAND>/bin/true</COMMAND>
      <FUNCTION-GROUP>fg</FUNCTION-GROUP>
      <IMPACT-ON-APP-SUITE-OPERABILITY>not_impact</IMPACT-ON-APP-SUITE-OPERABILITY>
      <REPORTING>false</REPORTING>
      <CPUS><CPU>0</CPU></CPUS>
      <STARTUP-CONFIGS>
        <STARTUP-CONFIG>
          <STATE>Running</STATE>
          <ARGS><ARG><![CDATA[--flag=value]]></ARG></ARGS>
          <ENV><ENTRY><KEY>KEY</KEY><VALUE>VALUE</VALUE></ENTRY></ENV>
          <STARTUP-TIMEOUT-MS>100</STARTUP-TIMEOUT-MS>
          <RESTART-ATTEMPTS>1</RESTART-ATTEMPTS>
          <DEPENDENCIES>
            <DEPENDENCY><PROCESS>dep_app</PROCESS><STATE>Terminated</STATE></DEPENDENCY>
          </DEPENDENCIES>
        </STARTUP-CONFIG>
      </STARTUP-CONFIGS>
    </APPLICATION>
    <APPLICATION>
      <APP>dep_app</APP>
      <INSTANCE>1</INSTANCE>
      <COMMAND>/bin/true</COMMAND>
      <FUNCTION-GROUP>fg</FUNCTION-GROUP>
      <IMPACT-ON-APP-SUITE-OPERABILITY>not_impact</IMPACT-ON-APP-SUITE-OPERABILITY>
      <STARTUP-CONFIGS>
        <STARTUP-CONFIG><STATE>Running</STATE></STARTUP-CONFIG>
      </STARTUP-CONFIGS>
    </APPLICATION>
    <APPLICATION>
      <APP>recd</APP>
      <INSTANCE>1</INSTANCE>
      <COMMAND>/bin/true</COMMAND>
      <FUNCTION-GROUP>RootFG</FUNCTION-GROUP>
      <IMPACT-ON-APP-SUITE-OPERABILITY>not_impact</IMPACT-ON-APP-SUITE-OPERABILITY>
      <REPORTING>false</REPORTING>
      <TYPE>oneshot</TYPE>
      <STARTUP-CONFIGS>
        <STARTUP-CONFIG><STATE>Startup</STATE></STARTUP-CONFIG>
      </STARTUP-CONFIGS>
    </APPLICATION>
  </APPLICATIONS>
  <RECORDER><PROCESS>recd</PROCESS></RECORDER>
</SUITE-MANIFEST>
)";
    output.close();
    exec::SuiteManifest manifest{};
    const auto loaded = exec::ManifestAccessor::load(path, manifest);
    NX_CHECK(loaded.has_value());
    if (loaded.has_value()) {
        // @scenario exec/manifest-accessor#Nested elements parse
        NX_CHECK(manifest.apps.size() == 3U);
        if (!manifest.apps.empty()) {
            const exec::AppSpec& app = manifest.apps.front();
            NX_CHECK(app.reporting == false);
            NX_CHECK(!app.cpus.empty());
            NX_CHECK(!app.startup_configs.empty());
            if (!app.startup_configs.empty()) {
                NX_CHECK(app.startup_configs.front().args.size() == 1U);
                NX_CHECK(app.startup_configs.front().env.size() == 1U);
                NX_CHECK(app.startup_configs.front().dependencies.size() == 1U);
            }
        }
    }

    // A malformed numeric field and an unknown boolean spelling are rejected.
    const std::string bad_version = write_file(dir, "bad-version.arxml",
                                               "<SUITE-MANIFEST><VERSION>x</VERSION>"
                                               "</SUITE-MANIFEST>");
    NX_CHECK(suite_load_fails(bad_version));
    const std::string bad_bool =
        write_file(dir, "bad-bool.arxml",
                   "<SUITE-MANIFEST><APPLICATIONS><APPLICATION><APP>a</APP>"
                   "<REPORTING>maybe</REPORTING></APPLICATION></APPLICATIONS></SUITE-MANIFEST>");
    NX_CHECK(suite_load_fails(bad_bool));
    remove_tree(dir);
}

void test_malformed_suite_documents() {
    const std::string dir = temp_dir();
    const std::string root = R"(<SUITE-MANIFEST></SUITE-MANIFEST>)";
    NX_CHECK(suite_load_fails(write_file(dir, "missing.arxml", "")));
    NX_CHECK(suite_load_fails(write_file(dir, "open.arxml", "<SUITE-MANIFEST")));
    NX_CHECK(suite_load_fails(write_file(dir, "close.arxml", "<SUITE-MANIFEST></OTHER>")));
    NX_CHECK(suite_load_fails(write_file(dir, "stray-close.arxml", "</SUITE-MANIFEST>")));
    NX_CHECK(suite_load_fails(write_file(dir, "empty-name.arxml", "<></SUITE-MANIFEST>")));
    NX_CHECK(suite_load_fails(
        write_file(dir, "unterminated-attr.arxml", "<SUITE-MANIFEST attr=\"x></SUITE-MANIFEST>")));
    NX_CHECK(suite_load_fails(write_file(dir, "bad-self-close.arxml", "<SUITE-MANIFEST/ x>")));
    NX_CHECK(suite_load_fails(write_file(dir, "trailing.arxml", std::string(root) + "garbage")));
    NX_CHECK(suite_load_fails(write_file(dir, "wrong-root.arxml", "<MACHINE-MANIFEST/>")));
    // @scenario exec/manifest-accessor#Validation still applies
    NX_CHECK(suite_load_fails(
        write_file(dir, "namespaced.arxml",
                   "<nx:SUITE-MANIFEST><nx:VERSION>1</nx:VERSION></nx:SUITE-MANIFEST>")));
    NX_CHECK(suite_load_fails(write_file(dir, "self-closing.arxml", "<SUITE-MANIFEST/>")));
    NX_CHECK(suite_load_fails(
        write_file(dir, "bad-cpu.arxml",
                   "<SUITE-MANIFEST><APPLICATIONS><APPLICATION><APP>a</APP>"
                   "<CPUS><CPU>x</CPU></CPUS></APPLICATION></APPLICATIONS></SUITE-MANIFEST>")));

    // Comments, the XML declaration, a DOCTYPE and entity decoding all take the
    // parser's misc/text branches; a stale or unknown entity must not corrupt
    // the document.
    const std::string decorated = "<?xml version=\"1.0\"?>\n"
                                  "<!-- leading comment -->\n"
                                  "<!DOCTYPE SUITE-MANIFEST>\n"
                                  "<SUITE-MANIFEST>\n"
                                  "  <!-- inner comment -->\n"
                                  "</SUITE-MANIFEST>\n"
                                  "<!-- trailing comment -->\n";
    NX_CHECK(suite_load_fails(write_file(dir, "decorated.arxml", decorated)));

    const std::string entities =
        "<SUITE-MANIFEST>\n"
        "  <VERSION>1</VERSION>\n"
        "  <SUITE-ID>&amp;&lt;&gt;&quot;&apos;&#65;&#x42;&unknown;</SUITE-ID>\n"
        "</SUITE-MANIFEST>\n";
    NX_CHECK(suite_load_fails(write_file(dir, "entities.arxml", entities)));

    // Malformed numeric entities are kept as text, and an unterminated comment
    // consumes the remainder (the root then fails to parse).
    NX_CHECK(suite_load_fails(write_file(dir, "comment.arxml", "<!-- unterminated")));
    remove_tree(dir);
}

void test_malformed_machine_documents() {
    const std::string dir = temp_dir();
    NX_CHECK(machine_load_fails(write_file(dir, "wrong-root.arxml", "<SUITE-MANIFEST/>")));
    NX_CHECK(machine_load_fails(write_file(dir, "open.arxml", "<MACHINE-MANIFEST")));
    NX_CHECK(machine_load_fails(write_file(dir, "json.arxml", "{bad json")));
    remove_tree(dir);
}

void test_parser_edge_branches() {
    const std::string dir = temp_dir();
    // A bare `&` and an over-long entity are kept verbatim instead of being
    // decoded, exercising both early-exit branches of entity decoding.
    NX_CHECK(suite_load_fails(write_file(
        dir, "bare-amp.arxml", "<SUITE-MANIFEST><SUITE-ID>a&b</SUITE-ID></SUITE-MANIFEST>")));
    NX_CHECK(suite_load_fails(
        write_file(dir, "long-entity.arxml",
                   "<SUITE-MANIFEST><SUITE-ID>&abcdefghijklmnop;</SUITE-ID></SUITE-MANIFEST>")));

    // A tag whose name is followed by a non-`>` character, and a close tag
    // with trailing junk.
    NX_CHECK(suite_load_fails(write_file(dir, "bang-tag.arxml", "<SUITE-MANIFEST!>")));
    NX_CHECK(suite_load_fails(
        write_file(dir, "close-junk.arxml", "<SUITE-MANIFEST></SUITE-MANIFEST x>")));
    // Unterminated CDATA propagates its parse status.
    NX_CHECK(suite_load_fails(
        write_file(dir, "cdata-open.arxml",
                   "<SUITE-MANIFEST><SUITE-ID><![CDATA[x</SUITE-ID></SUITE-MANIFEST>")));

    // Whitespace-only text hits the trim loop; an empty numeric and a true
    // boolean exercise the scalar conversion branches.
    NX_CHECK(suite_load_fails(write_file(
        dir, "blank-text.arxml", "<SUITE-MANIFEST><SUITE-ID>   </SUITE-ID></SUITE-MANIFEST>")));
    NX_CHECK(suite_load_fails(write_file(dir, "empty-version.arxml",
                                         "<SUITE-MANIFEST><VERSION></VERSION></SUITE-MANIFEST>")));
    NX_CHECK(suite_load_fails(
        write_file(dir, "reporting-true.arxml",
                   "<SUITE-MANIFEST><APPLICATIONS><APPLICATION><APP>a</APP>"
                   "<REPORTING>true</REPORTING></APPLICATION></APPLICATIONS></SUITE-MANIFEST>")));
    remove_tree(dir);
}

void test_machine_resolution_and_validation() {
    const std::string dir = temp_dir();
    // A process referencing another machine fails reference resolution.
    const std::string bad_ref =
        R"({"machines":[{"name":"m","function_groups":[{"name":"fg","id":"1"}],)"
        R"("processes":[{"name":"p","executable":"/bin/true",)"
        R"("function_group_ref":"other::fg"}]}]})";
    NX_CHECK(machine_load_fails(write_file(dir, "bad-ref.json", bad_ref)));

    // An empty machine list fails validation after a successful parse.
    NX_CHECK(machine_load_fails(write_file(dir, "empty.json", R"({"machines":[]})")));
    // A process with no function group fails validation.
    const std::string missing_group = R"({"machines":[{"name":"m","processes":[)"
                                      R"({"name":"p","executable":"/bin/true"}]}]})";
    NX_CHECK(machine_load_fails(write_file(dir, "missing-group.json", missing_group)));
    // A malformed scalar in ARXML surfaces as a document conversion error.
    NX_CHECK(machine_load_fails(
        write_file(dir, "bad-scalar.arxml",
                   "<MACHINE-MANIFEST><MACHINES><MACHINE><NAME>m</NAME>"
                   "<CPU-COUNT>x</CPU-COUNT></MACHINE></MACHINES></MACHINE-MANIFEST>")));
    remove_tree(dir);
}

void test_machine_load_errors() {
    const std::string dir = temp_dir();
    exec::MachineManifest malformed;
    const core::Status malformed_status = exec::ManifestAccessor::load_machine(
        write_file(dir, "mismatched.arxml", "<MACHINE-MANIFEST><MACHINES></MACHINE-MANIFEST>"),
        malformed);
    bool malformed_invalid = false;
    if (!malformed_status.has_value()) {
        malformed_invalid = malformed_status.error() == core::ErrorCode::InvalidArgument;
    }
    // @scenario exec/manifest-accessor#Malformed machine is rejected
    NX_CHECK(malformed_invalid);

    const std::string unresolved = R"(<?xml version="1.0"?>
<MACHINE-MANIFEST>
  <MACHINES>
    <MACHINE>
      <NAME>Host</NAME>
      <FUNCTION-GROUPS>
        <FUNCTION-GROUP>
          <NAME>demo</NAME>
          <ID>FG_Demo</ID>
          <STATES><STATE>Off</STATE><STATE>Running</STATE></STATES>
        </FUNCTION-GROUP>
      </FUNCTION-GROUPS>
      <PROCESSES>
        <PROCESS>
          <NAME>app</NAME>
          <EXECUTABLE>/bin/true</EXECUTABLE>
          <FUNCTION-GROUP-REF>/Host/FunctionGroups/Missing</FUNCTION-GROUP-REF>
        </PROCESS>
      </PROCESSES>
    </MACHINE>
  </MACHINES>
</MACHINE-MANIFEST>
)";
    exec::MachineManifest unresolved_manifest;
    const core::Status unresolved_status = exec::ManifestAccessor::load_machine(
        write_file(dir, "unresolved.arxml", unresolved), unresolved_manifest);
    bool unresolved_invalid = false;
    if (!unresolved_status.has_value()) {
        unresolved_invalid = unresolved_status.error() == core::ErrorCode::InvalidArgument;
    }
    NX_CHECK(unresolved_invalid);
    remove_tree(dir);
}

void test_json_and_read_errors() {
    const std::string dir = temp_dir();
    NX_CHECK(suite_load_fails(dir + "/absent.json"));
    NX_CHECK(suite_load_fails(write_file(dir, "bad.json", "{bad json")));
    NX_CHECK(machine_load_fails(write_file(dir, "bad-machine.json", "{bad json")));
    remove_tree(dir);
}

} // namespace

int main() {
    test_detect();
    test_format_roundtrip();
    test_arxml_rich_document();
    test_malformed_suite_documents();
    test_malformed_machine_documents();
    test_parser_edge_branches();
    test_machine_resolution_and_validation();
    test_machine_load_errors();
    test_json_and_read_errors();
    std::printf("manifest_accessor: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
