"""Unit tests for tools/ci/check_arch.py on synthetic source trees.

Every test builds a small repository in a temporary directory (CMake files,
engine/game modules, third-party headers) and runs the checker with the real
tools/ci/arch_rules.json, so the rules themselves are under test.

    python3 -m unittest discover -s tools/ci/tests
"""
from __future__ import annotations

import io
import json
import shutil
import sys
import tempfile
import unittest
from contextlib import redirect_stdout
from pathlib import Path

CI_DIR = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(CI_DIR))

import check_arch as ca  # noqa: E402

RULES = json.loads((CI_DIR / "arch_rules.json").read_text(encoding="utf-8"))

BASE_FILES = {
    "CMakeLists.txt": """
cmake_minimum_required(VERSION 3.24)
project(T LANGUAGES CXX)
set(GRIM_ROOT_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
add_subdirectory(third_party)
add_subdirectory(engine)
add_subdirectory(game)
add_subdirectory(apps)
add_subdirectory(tools)
""",
    # Third-party libraries come from vcpkg (ADR-0015): no headers in the tree,
    # owners from cmake.third_party_headers in arch_rules.json.
    "third_party/CMakeLists.txt": """
find_package(lz4 CONFIG REQUIRED)
add_library(tp_lz4 INTERFACE)
target_link_libraries(tp_lz4 INTERFACE lz4::lz4)
add_library(tp_sokol STATIC "${CMAKE_CURRENT_SOURCE_DIR}/sokol/grim_sokol_impl.c")
add_library(grim_sdl3 INTERFACE)
target_link_libraries(grim_sdl3 INTERFACE SDL3::SDL3-static)
add_library(tp_doctest INTERFACE)
add_library(tp_cgltf INTERFACE)
add_library(tp_detour INTERFACE)
add_library(tp_enet INTERFACE)
add_library(tp_gns INTERFACE)
add_library(tp_meshoptimizer INTERFACE)
add_library(tp_miniaudio INTERFACE)
add_library(tp_recast INTERFACE)
add_library(tp_rgbcx INTERFACE)
add_library(tp_stb INTERFACE)
add_library(tp_tracy INTERFACE)
add_library(tp_xxhash INTERFACE)
""",
    "third_party/sokol/grim_sokol_impl.c": "#define SOKOL_IMPL\n#include \"sokol_gfx.h\"\n",
    "engine/CMakeLists.txt": """
add_library(grim_formats INTERFACE)
grim_add_module(grim_core      DIR "${CMAKE_CURRENT_SOURCE_DIR}/core" DEPS grim_formats)
grim_add_module(grim_fs        DIR "${CMAKE_CURRENT_SOURCE_DIR}/fs" DEPS grim_core PRIVATE_DEPS tp_lz4)
grim_add_module(grim_bsp       DIR "${CMAKE_CURRENT_SOURCE_DIR}/bsp" DEPS grim_core)
grim_add_module(grim_net       DIR "${CMAKE_CURRENT_SOURCE_DIR}/net" DEPS grim_core)
grim_add_module(grim_platform  DIR "${CMAKE_CURRENT_SOURCE_DIR}/platform" DEPS grim_core grim_sdl3)
grim_add_module(grim_render    DIR "${CMAKE_CURRENT_SOURCE_DIR}/render" DEPS grim_core grim_bsp grim_platform tp_sokol)
""",
    "engine/formats/gbsp.h": "#pragma once\nstruct GbspHeader { int magic; };\n",
    "engine/core/log.h": "#pragma once\nvoid log_info(const char* s);\n",
    "engine/core/log.cpp": '#include "engine/core/log.h"\nvoid log_info(const char*) {}\n',
    "engine/core/memory.cpp": "#include <cstdlib>\nvoid* raw(unsigned long n) { return std::malloc(n); }\n",
    "engine/core/jobs.cpp": "#include <thread>\nstd::thread g_worker;\n",
    "engine/fs/fs.h": "#pragma once\nint fs_open(const char* p);\n",
    "engine/fs/fs.cpp": '#include "engine/fs/fs.h"\n#include <lz4.h>\nint fs_open(const char*) { return LZ4_x(); }\n',
    "engine/bsp/bsp.h": '#pragma once\n#include "engine/formats/gbsp.h"\n',
    "engine/bsp/bsp.cpp": '#include "engine/bsp/bsp.h"\n#include "engine/core/log.h"\n',
    "engine/net/net.cpp": '#include "engine/core/log.h"\n',
    "engine/platform/window.cpp": "#include <SDL3/SDL.h>\n",
    "engine/render/render.h": "#pragma once\n#include <sokol_gfx.h>\n",
    "engine/render/render.cpp": '#include "engine/render/render.h"\n#include "engine/bsp/bsp.h"\n',
    "game/CMakeLists.txt": """
grim_add_module(game_shared DIR "${CMAKE_CURRENT_SOURCE_DIR}/shared" DEPS grim_core grim_bsp)
grim_add_module(game_server DIR "${CMAKE_CURRENT_SOURCE_DIR}/server" DEPS game_shared grim_net)
""",
    "game/shared/pmove.h": "#pragma once\nstruct PmoveState { float x; };\n",
    "game/shared/pmove.cpp": '#include "game/shared/pmove.h"\n#include "engine/core/log.h"\n'
                             "namespace game {\nconstexpr int kMax = 4;\nstatic const int kTable[] = {1, 2};\n"
                             "int step(int a) { return a + kMax + kTable[0]; }\n}\n",
    "game/server/sv.cpp": '#include "game/shared/pmove.h"\n#include "engine/net/net.h"\n',
    "engine/net/net.h": "#pragma once\n",
    "apps/CMakeLists.txt": """
grim_add_executable(spellstrike_ds DIR "${CMAKE_CURRENT_SOURCE_DIR}/spellstrike_ds" DEPS game_server)
""",
    "apps/spellstrike_ds/main.cpp": '#include "game/shared/pmove.h"\nint main() { return 0; }\n',
    "tools/CMakeLists.txt": """
macro(grim_tool name)
    add_library(${name}_lib STATIC x.cpp)
endmacro()
grim_tool(pakc grim_core grim_fs)
""",
    "tools/pakc/main.cpp": '#include "tools/pakc/pak.h"\nint main() { return 0; }\n',
    "tools/pakc/pak.h": '#pragma once\n#include "engine/fs/fs.h"\n',
    "tools/pakc/pak.cpp": '#include "tools/pakc/pak.h"\n#include <vector>\nstd::vector<int> g_v;\n',
}


class Tree:
    """A synthetic repository in a temporary directory."""

    def __init__(self, extra: dict | None = None, drop: tuple = ()):
        self.dir = Path(tempfile.mkdtemp(prefix="check_arch_test_"))
        files = dict(BASE_FILES)
        for k in drop:
            files.pop(k, None)
        files.update(extra or {})
        for rel, text in files.items():
            p = self.dir / rel
            p.parent.mkdir(parents=True, exist_ok=True)
            p.write_text(text, encoding="utf-8")

    def run(self, *args: str, rules: dict | None = None) -> tuple[int, dict, str]:
        rules_path = self.dir / "rules.json"
        rules_path.write_text(json.dumps(rules if rules is not None else RULES), encoding="utf-8")
        out_json = self.dir / "out.json"
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = ca.main(["--root", str(self.dir), "--rules", str(rules_path), "--json", str(out_json), *args])
        doc = json.loads(out_json.read_text(encoding="utf-8")) if out_json.exists() else {}
        return rc, doc, buf.getvalue()

    def cleanup(self):
        shutil.rmtree(self.dir, ignore_errors=True)


def checks(doc: dict, file: str | None = None, severity: str = "error") -> list[str]:
    return sorted(f["check"] for f in doc.get("findings", [])
                  if (file is None or f["file"] == file) and f["severity"] == severity)


class ArchTestCase(unittest.TestCase):
    def tree(self, extra=None, drop=()):
        t = Tree(extra, drop)
        self.addCleanup(t.cleanup)
        return t


class BaselineTest(ArchTestCase):
    def test_clean_tree_passes(self):
        rc, doc, out = self.tree().run()
        self.assertEqual(checks(doc), [], out)
        self.assertEqual(rc, 0)
        self.assertTrue(doc["ok"])
        self.assertIn("check_arch: OK", out)

    def test_json_contract(self):
        rc, doc, _ = self.tree({"engine/core/bad.cpp": "#include <windows.h>\n"}).run()
        self.assertEqual(rc, 1)
        for key, typ in (("tool", str), ("ok", bool), ("summary", str), ("duration_s", float),
                         ("counts", dict), ("findings", list), ("skipped", list)):
            self.assertIsInstance(doc[key], typ, key)
        f = doc["findings"][0]
        self.assertEqual(set(f), {"severity", "subsystem", "file", "line", "check", "message", "expected",
                                  "actual", "repro"})
        self.assertEqual(f["file"], "engine/core/bad.cpp")
        self.assertEqual(f["line"], 1)
        self.assertEqual(f["subsystem"], "engine/core")
        self.assertIn("--only engine/core/bad.cpp", f["repro"])

    def test_human_output_format(self):
        _, _, out = self.tree({"engine/core/bad.cpp": "\n#include <unistd.h>\n"}).run()
        lines = out.strip().splitlines()
        self.assertTrue(lines[0].startswith("engine/core/bad.cpp:2: [platform-posix] "), lines[0])
        self.assertTrue(lines[-1].startswith("check_arch: FAIL ("), lines[-1])

    def test_rules_file_every_rule_has_why(self):
        for sec in ("layering", "header_rules", "token_rules", "statement_rules"):
            for r in RULES[sec]:
                self.assertGreater(len(r.get("why", "")), 20, r["id"])
        for r in RULES["cmake"]["link_bans"]:
            self.assertGreater(len(r.get("why", "")), 20, r["id"])
        for a in RULES["allowlist"]:
            self.assertGreater(len(a.get("why", "")), 20, a)

    def test_missing_why_is_config_error(self):
        rules = json.loads(json.dumps(RULES))
        rules["token_rules"][0]["why"] = ""
        rc, doc, _ = self.tree().run(rules=rules)
        self.assertEqual(rc, 2)
        self.assertIn("config", checks(doc))

    def test_unknown_check_id_is_usage_error(self):
        t = self.tree()
        import contextlib
        with contextlib.redirect_stderr(io.StringIO()):
            rc, _, _ = t.run("--check", "no-such-rule")
        self.assertEqual(rc, 2)


class LayeringTest(ArchTestCase):
    def test_core_must_not_include_render(self):
        rc, doc, _ = self.tree({"engine/core/x.cpp": '#include "engine/render/render.h"\n'}).run()
        self.assertIn("layering", checks(doc, "engine/core/x.cpp"))
        self.assertEqual(rc, 1)

    def test_engine_never_includes_game(self):
        _, doc, _ = self.tree({"engine/bsp/x.cpp": '#include "game/shared/pmove.h"\n'}).run()
        self.assertIn("layering", checks(doc, "engine/bsp/x.cpp"))

    def test_game_shared_never_includes_net_render_platform(self):
        for inc in ("engine/net/net.h", "engine/render/render.h", "engine/platform/platform.h"):
            _, doc, _ = self.tree({"game/shared/x.cpp": f'#include "{inc}"\n'}).run()
            self.assertIn("layering", checks(doc, "game/shared/x.cpp"), inc)

    def test_game_server_never_includes_render(self):
        _, doc, _ = self.tree({"game/server/x.cpp": '#include "engine/render/render.h"\n'}).run()
        self.assertIn("layering", checks(doc, "game/server/x.cpp"))

    def test_allowed_edges(self):
        rc, doc, _ = self.tree({
            "engine/render/x.cpp": '#include "engine/platform/platform.h"\n#include "engine/fs/fs.h"\n',
            "engine/platform/platform.h": "#pragma once\n",
            "game/server/y.cpp": '#include "engine/fs/fs.h"\n#include "engine/net/net.h"\n',
        }).run("--check", "layering")
        self.assertEqual(checks(doc), [])
        self.assertEqual(rc, 0)

    def test_tests_must_not_include_app_headers(self):
        _, doc, _ = self.tree({"tests/unit/game/x_test.cpp": '#include "apps/spellstrike_ds/ds.h"\n',
                               "apps/spellstrike_ds/ds.h": "#pragma once\n"}).run("--check", "layering")
        self.assertEqual(checks(doc, "tests/unit/game/x_test.cpp"), ["layering"])

    def test_include_cycle_between_components(self):
        _, doc, _ = self.tree({
            "engine/fs/a.cpp": '#include "engine/bsp/bsp.h"\n',
            "engine/bsp/b.cpp": '#include "engine/fs/fs.h"\n',
        }).run()
        self.assertIn("include-cycle", checks(doc))

    def test_formats_is_header_only(self):
        _, doc, _ = self.tree({"engine/formats/gbsp.cpp": "int x;\n"}).run()
        self.assertEqual(checks(doc, "engine/formats/gbsp.cpp"), ["header-only"])

    def test_unknown_component(self):
        _, doc, _ = self.tree({"engine/scripting/vm.cpp": '#include "engine/core/log.h"\n'}).run()
        self.assertIn("unknown-component", checks(doc, "engine/scripting/vm.cpp"))

    def test_wildcard_component_per_tool(self):
        checker = ca.ArchChecker(Path("."), RULES, ca.Report("t"))
        self.assertEqual(checker.component_of("tools/grimc/bridge.cpp"), "tools/grimc")
        self.assertEqual(checker.component_of("tools/movelab/main.cpp"), "tools/movelab")
        self.assertEqual(checker.component_of("tests/unit/core/x.cpp"), "tests/unit")
        self.assertEqual(checker.component_of("tests/test_support.h"), "tests")
        self.assertIsNone(checker.component_of("docs/x.cpp"))

    def test_tool_must_not_use_game_or_other_tools(self):
        _, doc, _ = self.tree({"tools/pakc/x.cpp": '#include "game/shared/pmove.h"\n#include "tools/grimc/a.h"\n',
                               "tools/grimc/a.h": "#pragma once\n"}).run("--check", "layering")
        self.assertEqual(checks(doc, "tools/pakc/x.cpp"), ["layering", "layering"])


class HeaderRuleTest(ArchTestCase):
    def test_sdl_only_in_platform(self):
        _, doc, _ = self.tree({"engine/render/x.cpp": "#include <SDL3/SDL.h>\n"}).run()
        self.assertIn("platform-sdl", checks(doc, "engine/render/x.cpp"))
        self.assertNotIn("platform-sdl", checks(doc, "engine/platform/window.cpp"))

    def test_windows_headers_need_suffix(self):
        _, doc, _ = self.tree({
            "engine/core/os.cpp": "#include <Windows.h>\n",
            "engine/core/os_win32.cpp": "#include <windows.h>\n#include <psapi.h>\n",
            "engine/render/backend_d3d11.cpp": "#include <d3d11.h>\n#include <dxgi1_2.h>\n",
        }).run()
        self.assertEqual(checks(doc, "engine/core/os.cpp"), ["platform-win32"])
        self.assertEqual(checks(doc, "engine/core/os_win32.cpp"), [])
        self.assertEqual(checks(doc, "engine/render/backend_d3d11.cpp"), [])

    def test_posix_headers_need_suffix_except_guarded_tests(self):
        _, doc, _ = self.tree({
            "engine/fs/os.cpp": "#include <sys/stat.h>\n",
            "engine/fs/os_posix.cpp": "#include <sys/stat.h>\n#include <unistd.h>\n",
            "tests/unit/core/a_test.cpp": "#if !defined(_WIN32)\n#include <unistd.h>\n#endif\n",
            "tests/unit/core/b_test.cpp": "#include <unistd.h>\n",
            "tools/pakc/c.cpp": "#ifdef __linux__\n#include <unistd.h>\n#endif\n",
        }).run()
        self.assertEqual(checks(doc, "engine/fs/os.cpp"), ["platform-posix"])
        self.assertEqual(checks(doc, "engine/fs/os_posix.cpp"), [])
        self.assertEqual(checks(doc, "tests/unit/core/a_test.cpp"), [])
        self.assertIn("platform-posix", checks(doc, "tests/unit/core/b_test.cpp"))
        self.assertIn("platform-posix", checks(doc, "tools/pakc/c.cpp"))   # guard exemption is tests only

    def test_gl_headers_only_in_gl_files(self):
        _, doc, _ = self.tree({"engine/render/a.cpp": "#include <GL/gl.h>\n",
                               "engine/render/b_gl.cpp": "#include <GL/gl.h>\n"}).run()
        self.assertEqual(checks(doc, "engine/render/a.cpp"), ["platform-gl"])
        self.assertEqual(checks(doc, "engine/render/b_gl.cpp"), [])

    def test_third_party_owners(self):
        _, doc, _ = self.tree({
            "engine/audio/a.cpp": "#include <sokol_gfx.h>\n",
            "engine/render/b.cpp": "#include <miniaudio.h>\n#include <enet/enet.h>\n#include <tracy/Tracy.hpp>\n",
        }).run()
        self.assertIn("thirdparty-sokol", checks(doc, "engine/audio/a.cpp"))
        got = checks(doc, "engine/render/b.cpp")
        for rule in ("thirdparty-miniaudio", "thirdparty-enet", "thirdparty-tracy"):
            self.assertIn(rule, got)

    def test_game_shared_determinism_headers(self):
        _, doc, _ = self.tree({"game/shared/x.cpp": '#include "engine/core/cvar.h"\n#include <chrono>\n'
                                                    '#include "engine/core/time.h"\n#include <random>\n'}).run()
        got = checks(doc, "game/shared/x.cpp")
        self.assertEqual(got.count("shared-no-clock-header"), 2)
        self.assertIn("shared-no-cvar-header", got)
        self.assertIn("shared-no-std-random", got)
        _, doc, _ = self.tree({"game/server/x.cpp": "#include <chrono>\n#include <random>\n"}).run()
        self.assertEqual(checks(doc, "game/server/x.cpp"), [])


class TokenRuleTest(ArchTestCase):
    def test_exceptions_and_rtti_in_runtime_code(self):
        code = ("void f() {\n  try { g(); } catch (...) {}\n}\n"
                "int h(B* b) { return dynamic_cast<D*>(b) != nullptr && typeid(*b) == typeid(D); }\n")
        _, doc, _ = self.tree({"engine/fs/x.cpp": code, "tools/pakc/y.cpp": code}).run()
        got = checks(doc, "engine/fs/x.cpp")
        self.assertEqual(got.count("runtime-no-exceptions"), 2)
        self.assertEqual(got.count("runtime-no-rtti"), 3)
        self.assertEqual([c for c in checks(doc, "tools/pakc/y.cpp") if c.startswith("runtime")], [])

    def test_comments_and_strings_do_not_trigger(self):
        code = ('// try again; throw it away; std::thread is fine here\n'
                'const char* k = "catch me if you can: malloc(1) new Foo";\n'
                '/* dynamic_cast typeid\n   std::vector<int> */\n'
                'const char* r = R"x(throw "x" catch)x";\n'
                "const unsigned big = 1'000'000; const char c = '\\'';\n")
        rc, doc, _ = self.tree({"engine/fs/x.cpp": code}).run()
        self.assertEqual(checks(doc, "engine/fs/x.cpp"), [])

    def test_threads_only_in_jobs_and_platform(self):
        _, doc, _ = self.tree({
            "engine/render/x.cpp": "#include <thread>\nstd::thread t;\nunsigned n = std::thread::hardware_concurrency();\n"
                                   "void s() { std::this_thread::yield(); }\n",
            "engine/platform/y.cpp": "#include <thread>\nstd::thread t2;\n",
            "game/server/z.cpp": "void f() { CreateThread(0, 0, 0, 0, 0, 0); pthread_create(0, 0, 0, 0); }\n",
        }).run()
        self.assertEqual(checks(doc, "engine/render/x.cpp"), ["runtime-threads"])
        self.assertEqual(checks(doc, "engine/platform/y.cpp"), [])
        self.assertEqual(checks(doc, "engine/core/jobs.cpp"), [])
        self.assertEqual(checks(doc, "game/server/z.cpp"), ["runtime-threads", "runtime-threads"])

    def test_raw_heap(self):
        code = ("#include <new>\n"
                "struct A { A(const A&) = delete; A& operator=(const A&) =  delete; virtual void free(void* p) = 0; };\n"
                "void* f(unsigned n) { return malloc(n); }\n"
                "void g(Pool* p, void* q) { p->free(q); pool.free(q); new (q) A(); }\n"
                "A* h() { return new A(); }\n"
                "void k(A* a) { delete a; delete[] arr; }\n"
                "void* m() { void* p = std::calloc(1, 2); std::free(p); return nullptr; }\n")
        _, doc, _ = self.tree({"engine/fs/x.cpp": code}).run("--check", "runtime-raw-heap")
        lines = sorted(f["line"] for f in doc["findings"] if f["file"] == "engine/fs/x.cpp")
        self.assertEqual(lines, [3, 5, 6, 6, 7, 7])
        self.assertEqual(checks(doc, "engine/core/memory.cpp"), [])   # the allocator itself

    def test_allocating_std_in_runtime_not_tools(self):
        _, doc, _ = self.tree({"engine/fs/x.cpp": "#include <string>\nstd::string s; std::string_view v;\n"}).run()
        self.assertEqual(checks(doc, "engine/fs/x.cpp"), ["runtime-allocating-std"])
        self.assertEqual(checks(doc, "tools/pakc/pak.cpp"), [])

    def test_headers_do_not_open_namespaces(self):
        header = ("#pragma once\nnamespace helper {\nusing namespace grim;\nusing grim::Vec3;\n"
                  "inline int f() {\n    using namespace detail;\n    return 1;\n}\n}\n")
        _, doc, _ = self.tree({"tests/unit/core/helper.h": header, "engine/fs/y.inl": "using namespace std;\n",
                               "tests/unit/core/helper_test.cpp": "using namespace grim;\n"}).run(
                                   "--check", "header-no-using-namespace")
        self.assertEqual([(f["file"], f["line"]) for f in doc["findings"]],
                         [("engine/fs/y.inl", 1), ("tests/unit/core/helper.h", 3)])

    def test_game_shared_tokens(self):
        code = ("float f(float a) { return std::sin(a) + cosf(a) + grim::det_sin(a) + v.pow(2) + std::sqrt(a); }\n"
                "int r() { return rand() + std::rand(); }\n"
                "double t() { return time_seconds() + std::chrono::steady_clock::now().time_since_epoch().count(); }\n"
                "int c() { return cvar_find(\"x\") != nullptr; }\n"
                "std::mt19937 gen;\n"
                "int w() { return world.time() + clock(); }\n")
        _, doc, _ = self.tree({"game/shared/x.cpp": code}).run()
        got = checks(doc, "game/shared/x.cpp")
        self.assertEqual(got.count("shared-no-libm-transcendental"), 2)
        self.assertEqual(got.count("shared-no-std-rng"), 3)
        self.assertEqual(got.count("shared-no-wall-clock"), 3)
        self.assertEqual(got.count("shared-no-cvars"), 1)
        _, doc2, _ = self.tree({"game/server/x.cpp": code}).run()
        self.assertFalse(any(c.startswith("shared-") for c in checks(doc2, "game/server/x.cpp")))


class StatementRuleTest(ArchTestCase):
    def run_shared(self, code: str) -> list[tuple[str, int]]:
        _, doc, _ = self.tree({"game/shared/x.cpp": code}).run("--only", "game/shared/x.cpp")
        return sorted((f["check"], f["line"]) for f in doc["findings"] if f["severity"] == "error")

    def test_mutable_statics_detected(self):
        code = ("namespace game {\n"                                  # 1
                "static int g_counter = 0;\n"                         # 2
                "int g_plain;\n"                                      # 3
                "const char* kName = \"x\";\n"                        # 4  mutable pointer
                "struct S {\n"                                        # 5
                "    static int s_count;\n"                           # 6
                "    int member = 0;\n"                               # 7
                "    static inline int s_inline{3};\n"                # 8
                "};\n"                                                # 9
                "int f() {\n"                                         # 10
                "    static int calls = 0;\n"                         # 11
                "    int local = 2;\n"                                # 12
                "    return ++calls + local;\n"                       # 13
                "}\n"                                                 # 14
                "thread_local int t_scratch;\n"                       # 15
                "bool operator==(const S& a, const S& b) {\n"        # 16
                "    static int compares = 0;\n"                      # 17
                "    return ++compares && a.member == b.member;\n"   # 18
                "}\n"                                                 # 19
                "}\n")
        got = self.run_shared(code)
        self.assertEqual(got, [("shared-mutable-static", n) for n in (2, 3, 4, 6, 8, 11, 15, 17)])

    def test_constants_and_functions_not_flagged(self):
        code = ("namespace game {\n"
                "constexpr int kA = 1;\n"
                "static constexpr int kB = 2;\n"
                "inline constexpr float kC = 3.0f;\n"
                "const int kD = 4;\n"
                "static const int kE[] = {1, 2, 3};\n"
                "const char* const kF = \"f\";\n"
                "constexpr const char* kG[] = {\"a\", \"b\"};\n"
                "int decl(int a);\n"
                "static int helper(int a) { static constexpr int kL = 2; return a + kL; }\n"
                "struct T { static constexpr unsigned kCap = 8; static T make(); int x = 0; };\n"
                "enum class E : unsigned char { A, B };\n"
                "using Alias = int;\n"
                "extern int g_elsewhere;\n"
                "const T kDefault{};\n"
                "int f() { for (int i = 0; i < 3; ++i) { int j = i; (void)j; } return [] { return 1; }(); }\n"
                "}\n")
        self.assertEqual(self.run_shared(code), [])

    def test_unseeded_rng(self):
        code = ("void f(unsigned long long seed) {\n"
                "    grim::Rng a;\n"                                   # 2
                "    grim::Rng b = grim::rng_stream(seed, 1);\n"
                "    grim::Rng c;\n"
                "    c.pcg.seed(seed, 7);\n"
                "    Rng d{};\n"                                       # 6
                "    grim::Rng e = grim::Rng();\n"                     # 7
                "    grim::Rng g(seed, 2);\n"
                "    use(a, b, c, d, e, g);\n"
                "}\n"
                "struct H { grim::Rng member; };\n")
        got = self.run_shared(code)
        self.assertEqual(got, [("shared-unseeded-rng", 2), ("shared-unseeded-rng", 6), ("shared-unseeded-rng", 7)])


class CMakeTest(ArchTestCase):
    def test_unknown_dependency(self):
        t = self.tree({"game/CMakeLists.txt": BASE_FILES["game/CMakeLists.txt"].replace(
            "DEPS game_shared grim_net", "DEPS game_shared grim_nett")})
        _, doc, _ = t.run()
        f = [x for x in doc["findings"] if x["check"] == "cmake-unknown-dep"]
        self.assertEqual(len(f), 1)
        self.assertEqual(f[0]["file"], "game/CMakeLists.txt")
        self.assertIn("grim_nett", f[0]["message"])

    def test_target_cycle(self):
        t = self.tree({"engine/CMakeLists.txt": BASE_FILES["engine/CMakeLists.txt"].replace(
            'core" DEPS grim_formats', 'core" DEPS grim_formats grim_bsp')})
        _, doc, _ = t.run()
        self.assertIn("cmake-cycle", checks(doc))
        self.assertIn("cmake-layering", checks(doc))   # core -> bsp is also a layering violation

    def test_server_links_no_client_modules(self):
        t = self.tree({"game/CMakeLists.txt": BASE_FILES["game/CMakeLists.txt"].replace(
            "DEPS game_shared grim_net", "DEPS game_shared grim_net grim_render")})
        _, doc, _ = t.run()
        got = checks(doc)
        self.assertIn("link-headless-no-client", got)
        self.assertIn("cmake-layering", got)
        msgs = [f["actual"] for f in doc["findings"] if f["check"] == "link-headless-no-client"]
        self.assertIn("spellstrike_ds -> game_server -> grim_render", msgs)

    def test_include_needs_link_dependency(self):
        # bsp may include fs (layering) but grim_bsp does not link grim_fs.
        _, doc, _ = self.tree({"engine/bsp/load.cpp": '#include "engine/fs/fs.h"\n'}).run()
        self.assertEqual(checks(doc, "engine/bsp/load.cpp"), ["cmake-include-unlinked"])

    def test_header_only_cross_target_include_is_checked_too(self):
        _, doc, _ = self.tree({"engine/net/x.cpp": '#include "engine/fs/fs.h"\n'}).run()
        self.assertIn("cmake-include-unlinked", checks(doc, "engine/net/x.cpp"))

    def test_third_party_include_needs_dependency(self):
        _, doc, _ = self.tree({"engine/bsp/z.cpp": "#include <lz4.h>\n"}).run()
        self.assertEqual(checks(doc, "engine/bsp/z.cpp"), ["cmake-include-unlinked"])

    def test_third_party_header_map_counts_and_patterns(self):
        # <SDL3/SDL.h> (glob) through grim_platform's DEPS; quoted "sokol_gfx.h" too.
        rc, doc, _ = self.tree({"engine/render/q.cpp": '#include "sokol_gfx.h"\n'}).run()
        self.assertEqual(checks(doc), [])
        self.assertEqual(rc, 0)
        self.assertEqual(doc["counts"]["third_party_includes_checked"], 4)
        _, doc, _ = self.tree({"engine/bsp/s.cpp": "#include <SDL3/SDL_events.h>\n"}).run()
        self.assertIn("cmake-include-unlinked", checks(doc, "engine/bsp/s.cpp"))

    def test_third_party_header_map_names_unknown_target(self):
        rules = json.loads(json.dumps(RULES))
        rules["cmake"]["third_party_headers"]["tp_renamed"] = ["renamed.h"]
        _, doc, _ = self.tree().run(rules=rules)
        self.assertEqual(checks(doc, "tools/ci/arch_rules.json"), ["cmake-unknown-dep"])

    def test_in_tree_third_party_headers_still_resolve(self):
        # A library vendored into third_party/ again: its owner comes from the
        # target's include directory, as before vcpkg.
        tp = BASE_FILES["third_party/CMakeLists.txt"] + """
add_library(tp_extra STATIC "${CMAKE_CURRENT_SOURCE_DIR}/extra/extra.c")
target_include_directories(tp_extra SYSTEM PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/extra")
"""
        _, doc, _ = self.tree({"third_party/CMakeLists.txt": tp,
                               "third_party/extra/extra.h": "int extra(void);\n",
                               "third_party/extra/extra.c": "int extra(void) { return 0; }\n",
                               "engine/bsp/e.cpp": "#include <extra.h>\n"}).run()
        self.assertEqual(checks(doc, "engine/bsp/e.cpp"), ["cmake-include-unlinked"])

    def test_private_dependency_leak_through_header(self):
        t = self.tree({
            "engine/fs/fs.h": "#pragma once\n#include <lz4.h>\n",
            "engine/CMakeLists.txt": BASE_FILES["engine/CMakeLists.txt"].replace(
                'bsp" DEPS grim_core', 'bsp" DEPS grim_core grim_fs'),
            "engine/bsp/load.cpp": '#include "engine/fs/fs.h"\n',
        })
        _, doc, _ = t.run()
        self.assertEqual(checks(doc, "engine/bsp/load.cpp"), ["cmake-private-leak"])

    def test_transitive_link_is_enough(self):
        # game_server -> game_shared -> grim_bsp: including a bsp header is backed.
        rc, doc, _ = self.tree({"game/server/b.cpp": '#include "engine/bsp/bsp.h"\n'}).run()
        self.assertEqual(checks(doc), [])
        self.assertEqual(rc, 0)

    def test_test_dir_conventions(self):
        files = {
            "tests/CMakeLists.txt": "set(GRIM_ALL_SERVER_LIBS game_server game_shared grim_net grim_bsp grim_fs grim_core)\n"
                                    "set(_links_core grim_core)\n",
            "tests/unit/core/a_test.cpp": '#include "engine/core/log.h"\n#include "engine/fs/fs.h"\n',
            "tests/unit/game/b_test.cpp": '#include "game/server/sv.h"\n#include "unit/core/util.h"\n',
            "tests/unit/core/util.h": '#pragma once\n#include "engine/core/log.h"\n',
            "tests/unit/pakc/c_test.cpp": '#include "tools/pakc/pak.h"\n',
            "game/server/sv.h": "#pragma once\n",
        }
        t = self.tree(files)
        (t.dir / "CMakeLists.txt").write_text(BASE_FILES["CMakeLists.txt"] + "add_subdirectory(tests)\n")
        _, doc, _ = t.run()
        self.assertEqual(checks(doc, "tests/unit/core/a_test.cpp"), ["cmake-include-unlinked"])  # fs not linked
        self.assertEqual(checks(doc, "tests/unit/game/b_test.cpp"), [])
        self.assertEqual(checks(doc, "tests/unit/pakc/c_test.cpp"), [])   # grim_tests_pakc links pakc_lib


class AllowlistAndFilterTest(ArchTestCase):
    def test_allowlist_suppresses_and_stale_entry_warns(self):
        rules = json.loads(json.dumps(RULES))
        rules["allowlist"] = [
            {"rule": "runtime-allocating-std", "file": "engine/fs/loader.*", "why": "load-time only, never per frame"},
            {"rule": "runtime-threads", "file": "engine/fs/none.cpp", "why": "stale entry for the test"},
        ]
        t = self.tree({"engine/fs/loader.cpp": "std::vector<int> v;\n"})
        rc, doc, _ = t.run(rules=rules)
        self.assertEqual(checks(doc), [])
        self.assertEqual(checks(doc, severity="warning"), ["allowlist-stale"])
        self.assertEqual(rc, 0)
        self.assertEqual(doc["counts"]["allowlisted"], 1)

    def test_allowlist_needs_reason(self):
        rules = json.loads(json.dumps(RULES))
        rules["allowlist"] = [{"rule": "runtime-threads", "file": "x.cpp", "why": ""}]
        rc, _, _ = self.tree().run(rules=rules)
        self.assertEqual(rc, 2)

    def test_only_and_check_filters(self):
        t = self.tree({"engine/core/a.cpp": "#include <windows.h>\nstd::vector<int> v;\n",
                       "engine/fs/b.cpp": "#include <windows.h>\n"})
        _, doc, _ = t.run("--only", "engine/fs")
        self.assertEqual({f["file"] for f in doc["findings"]}, {"engine/fs/b.cpp"})
        _, doc, _ = t.run("--check", "runtime-allocating-std")
        self.assertEqual(checks(doc), ["runtime-allocating-std"])


class LexerTest(unittest.TestCase):
    def test_lexer_blanks_and_keeps_lines(self):
        src = 'int a; // c1\n/* c2\n c3 */ const char* s = "x\\"y"; auto r = R"d(a\n"b)d";\nint b;\n'
        lx = ca.lex_cpp(src)
        self.assertEqual(lx.code.count("\n"), src.count("\n"))
        self.assertEqual(len(lx.blank), len(src))
        self.assertNotIn("c1", lx.code)
        self.assertIn('"x\\"y"', lx.code)
        self.assertNotIn("x\\", lx.blank)
        self.assertEqual(len(lx.comments), 2)
        self.assertEqual(lx.line_of(src.index("int b")), 5)

    def test_includes_and_guards(self):
        src = '#include "a.h"\n#ifdef _WIN32\n#  include <windows.h>\n#else\n#include <unistd.h>\n#endif\n#include <x>\n'
        incs = ca.parse_includes(ca.lex_cpp(src))
        self.assertEqual([(i.path, i.guarded) for i in incs],
                         [("a.h", False), ("windows.h", True), ("unistd.h", True), ("x", False)])

    def test_cmake_parser(self):
        cmds = ca.parse_cmake('set(A "x y" b) # c\nfoo(\n  ${A} "q(" )\n#[[ block ]]\nbar()\n')
        self.assertEqual([c.name for c in cmds], ["set", "foo", "bar"])
        self.assertEqual(cmds[1].line, 2)
        self.assertEqual(ca.expand_args(cmds[1].args, {"A": "x y;b"}), [("x y", 3), ("b", 3), ("q(", 3)])


class RealTreeTest(unittest.TestCase):
    def test_real_tree_runs_fast(self):
        import time
        root = CI_DIR.parents[1]
        if not (root / "engine").is_dir():
            self.skipTest("not inside the repository")
        t0 = time.monotonic()
        buf = io.StringIO()
        with redirect_stdout(buf):
            rc = ca.main(["--root", str(root), "-q"])
        self.assertIn(rc, (0, 1))
        self.assertLess(time.monotonic() - t0, 5.0)


if __name__ == "__main__":
    unittest.main()
