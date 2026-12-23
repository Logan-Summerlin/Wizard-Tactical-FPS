"""Every architecture rule catches its violation and leaves the allowed forms alone."""
import unittest

from check_arch import check_file

VIOLATIONS = [
    ("engine/core/x.cpp", '#include "engine/render/render.h"\n'),
    ("engine/net/x.cpp", '#include "game/shared/entity.h"\n'),
    ("game/server/x.cpp", '#include "engine/audio/audio.h"\n'),
    ("tools/grimc/x.cpp", '#include "tools/texc/texc.h"\n'),
    ("engine/brand_new/x.cpp", "int x;\n"),
    ("game/client/x.cpp", "#include <SDL3/SDL.h>\n"),
    ("engine/core/x.cpp", "#include <windows.h>\n"),
    ("engine/core/x.cpp", "#include <sys/stat.h>\n"),
    ("engine/render/x.cpp", "#include <iostream>\n"),
    ("game/shared/x.cpp", "#include <chrono>\n"),
    ("game/server/x.cpp", "std::vector<int> v;\n"),
    ("game/server/x.cpp", "std::thread t(run);\n"),
    ("game/server/x.cpp", "auto* p = new Foo();\n"),
    ("game/server/x.cpp", "return malloc(4);\n"),
    ("engine/platform/x.cpp", 'set_title("SPELLSTRIKE");\n'),
    ("engine/core/x.h", "using namespace grim;\n"),
    ("game/shared/x.cpp", "const float s = std::sin(a);\n"),
    ("game/shared/x.cpp", "int n = rand();\n"),
    ("game/shared/x.cpp", "static int calls = 0;\n"),
    ("game/shared/x.cpp", "    static grim::Vec3 last;\n"),
    ("game/shared/x.cpp", "int n = g_count;\n"),
    ("game/shared/x.cpp", "const i64 now = time(nullptr);\n"),
]
ALLOWED = [
    ("engine/core/x_win32.cpp", "#include <windows.h>\n"),
    ("engine/platform/x.cpp", "#include <SDL3/SDL.h>\n"),
    ("engine/core/x.cpp", "// new std::vector for SPELLSTRIKE\n/* delete\n rand() */ const char* s = \"new\";\n"),
    ("engine/core/x.h", "#include <new>\nT* p = new (slot) T();\nX(const X&) = delete;\nbool free(Handle h);\n"),
    ("tools/grimc/x.cpp", "std::vector<int> v; std::string s;\n"),
    ("game/shared/x.cpp", "static constexpr int kMax = 3;\nstatic const char* name(int i);\nstatic int f(int a);\n"),
    ("game/shared/x.cpp", "f32 s = grim::det_sin(a); const f32 r = std::sqrt(x);\nconst u32 n = 1'000'000;\n"),
]


class CheckArch(unittest.TestCase):
    def test_violations(self):
        for path, text in VIOLATIONS:
            with self.subTest(path=path, text=text):
                self.assertEqual([line for line, _ in check_file(path, text)][:1], [1])

    def test_allowed(self):
        for path, text in ALLOWED:
            with self.subTest(path=path, text=text):
                self.assertEqual(check_file(path, text), [])

    def test_line_numbers_skip_comments(self):
        text = "/* a\n b */\n// c\nint n = rand();\n"
        self.assertEqual([line for line, _ in check_file("game/shared/x.cpp", text)], [4])
