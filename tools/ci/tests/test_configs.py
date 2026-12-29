"""Files that no program checks when it reads them: the default key binds and the TrenchBroom compile profiles."""
import json
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]


class Binds(unittest.TestCase):
    def test_every_default_bind_names_a_command(self):
        code = "".join(f.read_text(encoding="utf-8") for d in ("engine", "game", "apps")
                       for f in (ROOT / d).rglob("*.cpp"))
        words = set(re.findall(r'"([a-z_]\w*)"', code))
        binds = re.findall(r'^bind\s+"[^"]+"\s+"\+?(\w+)', (ROOT / "content/cfg/default.cfg").read_text(), re.M)
        self.assertGreater(len(binds), 20)
        self.assertEqual([b for b in binds if b not in words], [])


class CompileProfiles(unittest.TestCase):
    def test_every_map_compile_knows_the_project_and_the_schema(self):
        profiles = json.loads((ROOT / "editor/trenchbroom/CompilationProfiles.cfg").read_text(encoding="utf-8"))
        compiles = [t["parameters"] for p in profiles["profiles"] for t in p["tasks"]
                    if t.get("parameters", "").startswith("bridge")]
        self.assertGreaterEqual(len(compiles), 2)
        for line in compiles:  # without the project no navmesh is made, without the schema no entity is checked
            self.assertIn("--project", line)
            self.assertIn("--schema", line)


if __name__ == "__main__":
    unittest.main()
