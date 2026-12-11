# ADR 0020 — The installed public surface is the package contract

- **Status:** Accepted
- **Date:** 2026-12-12
- **Scope:** `include/nexigen/`, `src/*/CMakeLists.txt`, `CMakeLists.txt`,
  `cmake/check_detail_privacy.py`, `cmake/detail-api-baseline.tsv`,
  `tests/packaging/`, `docs/agents/`
- **Change:** `openspec/changes/install-public-surface`

## Context

`module-surface` made header ownership a CMake fact and switched the install rule to
`install(TARGETS ... FILE_SET HEADERS)`, so only public file-set headers are placed under
`<prefix>/include/nexigen/`. The change also recorded an accepted regression: 54 public
headers still included their own module's `detail/` headers, so they could not compile from
the installed tree. The module-layering gate could not see this, because it only forbids a
*foreign* module's `detail/`; the rule "`detail/` is private" was true inside the repository
and false for the package.

The practical cost was that the installed header set was not the supported API: a consumer
could include internals, and any internal refactor was a breaking change in disguise.

## Decision

### The installed public set is the contract

`<prefix>/include/nexigen/` contains exactly the installed `FILE_SET HEADERS` of the exported
targets: the headers under `include/nexigen/<module>/` that are not under a `detail/`
directory. A `detail/` header is a private file set and is never installed. The one
deliberate exception is the custom-policy definitions unit, installed as
`nexigen/app/application_impl.cpp`: it is an implementation file, not a header, and a
consumer cannot instantiate `Application<CustomPolicy>` without it.

A COM-free package omits the COM-facing headers of `app`, `contracts` and `exec`; those
headers include `com` headers the package does not ship, so installing them would promise an
API that cannot compile.

### The gate

`cmake/check_detail_privacy.py` enforces the rule: a public header under
`include/nexigen/<module>/` may not include a header under a `detail/` directory of the same
module. "Public" is the ownership map produced by `cmake/check_link_graph.py` when the target
table and file sets are readable, with the path rule (not under `detail/`) as the fallback for
a tree without ownership. The gate reuses the include scanner and deadline rules of
`cmake/check_layering.py`, prints `header:line: header -> detail header` per pair, and has a
`--report` mode that lists the pairs without judging them.

Violations that predated the gate live in `cmake/detail-api-baseline.tsv`
(`public_header<TAB>detail_header<TAB>deadline<TAB>reason` plus a `# ceiling<TAB>N`
comment). A new pair fails, a row whose include is gone fails as stale, a row past its
deadline fails, and a row beyond the committed ceiling fails, so the list only shrinks and a
violation cannot be added back. The baseline was introduced with 118 rows (54 public headers)
and is now empty with a ceiling of zero. The gate runs in `scripts/run-quality-gates.sh`, in
CI, and as the `nexigen_detail_privacy_gate` CTest entry;
`nexigen_detail_privacy_gate_selftest` covers the failure modes.

### One rule per migration case

For a public header that includes `detail/x.hpp`, in this order:

1. **Signature** — the type appears in a public signature by value: promote the header and the
   type; it is already API.
2. **Inline body** — used only inside a non-template inline body: move the definition to a
   compiled unit and keep a declaration.
3. **Member by value** — a data member: make it opaque, or promote when it is conceptually
   public.
4. **Default argument or `constexpr`** — promote; both are part of the signature.
5. **Header-only template** — a base or member of a public template: promote. A template body
   cannot move to a compiled unit without fixing every instantiation, and an opaque member
   would allocate, so promotion is the only rule that keeps the wait-free recording path and
   arbitrary policy combinations.

Promotions kept the `detail` namespace and every type name, so the C++ API is unchanged; only
the header path moved. The old `detail/` file was deleted rather than shimmed, because a
`detail/` header was never part of the installed API; every in-repository includer names the
promoted path. 61 detail headers were promoted (`metrics` 11, `logging` 21, `tracing` 6,
`com` 4, `chrono` 5, `app` 7, `core` 3, `synchro` 2, `hw` 1, `exec` 1) and one
(`exec/process/detail/sys_helpers.hpp`) was merged into its public facade. The 36 detail
headers that no public header reaches stay private.

### Self-containment is tested, not assumed

`tests/packaging/public_headers` configures a project against the installed package, writes
one translation unit per installed header (`#include <header>` and nothing else), and compiles
all of them as an object library. `tests/packaging/smoke_test.sh` installs into a scratch
prefix and runs the check together with two more scenarios: no installed `detail/` path, and
the installed header count against the source public count. The scenarios run for a COM build
(all modules) and a non-COM build (subset).

### Deprecation is informational

A consumer that included a `detail/` header directly loses it when the package stops
installing it. Keeping a compatibility copy would keep the leak, so there is no shim: the
release note lists the removed `detail/` paths and the promoted headers, and this ADR records
why. Promoted types keep their names and namespaces, so the only breakage is code that
reached into internals on purpose.

### Build budget

Promoting 61 helper headers into the public set raises the header-to-`.cpp` ratio measured by
`cmake/check_build_budget.py` from 1.627 to 1.732. The recorded ceiling moves in this change;
the 1.4 target and its 2027-03-31 date stay unchanged. Growing the ratio further is still a
regression.

## Consequences

- The installed header tree is self-contained: every installed header compiles alone against
  the package prefix and its declared dependencies (verified for every header, not a sample).
- `detail/` is private both in the module and in the package; the architecture rule and the
  gate now agree.
- The public surface grows by the promoted helpers (the ratio above). That is the cost of the
  self-containment contract for header-only templates; the alternative was a redesigned
  non-template instrument API.
- A non-COM package omits the COM-facing `app`/`contracts`/`exec` headers instead of shipping
  headers that cannot compile.
- The custom-policy escape hatch needs no `detail/` path: the wrapper
  `nexigen/app/application_impl_definitions.hpp` is public and the definitions unit installs
  beside it as `nexigen/app/application_impl.cpp`.
- Follow-up: the promoted helper headers are candidates for a later consolidation; a moved
  header must now also satisfy the installed-surface test, so any consolidation is checked
  mechanically.
