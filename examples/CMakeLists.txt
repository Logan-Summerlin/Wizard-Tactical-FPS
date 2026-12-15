# Example projects on the Grimoire engine (ADR-0016). Each one is a separate
# game that uses only the engine: no target here links game/*, and
# tools/ci/check_arch.py rejects any include of game/ code from examples/.
#
#   examples/sandbox/code  -> sandbox_game (the rules; unit-tested in tests/unit/sandbox)
#   examples/sandbox/host  -> grim_sandbox (headless host)
grim_add_module(sandbox_game KIND RUNTIME DIR "${CMAKE_CURRENT_SOURCE_DIR}/sandbox/code"
                DEPS grim_collision grim_bsp grim_core)
grim_add_executable(grim_sandbox DIR "${CMAKE_CURRENT_SOURCE_DIR}/sandbox/host"
                    DEPS sandbox_game grim_fs grim_core)
