from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from check_project import forbidden_includes


class ModuleBoundaryTest(unittest.TestCase):
    def test_lower_modules_and_shared_constants_are_allowed(self):
        text = '#include "board/mesh.h"\n#include "play/simulation.h"\n#include "shared/shader_interface.h"\n'
        self.assertEqual(forbidden_includes("src/play/simulation.cpp", text), [])

    def test_upper_module_is_rejected(self):
        text = '#include <vector>\n#include "view/camera.h"\n'
        self.assertEqual(forbidden_includes("src/board/mesh.cpp", text), ["view/camera.h"])

    def test_relative_upper_module_is_rejected(self):
        text = '#include "../render/renderer.h"\n#include "../level/altar.h"\n'
        self.assertEqual(forbidden_includes("src/board/mesh.cpp", text), ["../render/renderer.h"])

    def test_the_game_trusts_a_finished_level(self):
        text = '#include "check/level_check.h"\n#include "generator/random_level.h"\n'
        self.assertEqual(forbidden_includes("src/play/simulation.cpp", text),
                         ["check/level_check.h", "generator/random_level.h"])
        self.assertEqual(forbidden_includes("src/app/board_loader.cpp", text), [])

    def test_shared_constants_know_no_module(self):
        text = '#include "altar_colors.h"\n#include "level/altar.h"\n'
        self.assertEqual(forbidden_includes("src/shared/shader_interface.h", text), ["level/altar.h"])

    def test_only_sources_have_boundaries(self):
        self.assertEqual(forbidden_includes("tests/board/mesh_checks.cpp", '#include "app/ball_haptics.h"\n'), [])


if __name__ == "__main__":
    unittest.main()
