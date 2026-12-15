// Tests for engine/core/cmd.h: tokenizer, command buffer, aliases, exec, wait,
// built-ins and completion.
#include <doctest.h>

#include <algorithm>
#include <map>
#include <string>
#include <vector>

#include "core_test_util.h"
#include "engine/core/cmd.h"
#include "engine/core/cvar.h"

using namespace grim;

namespace {

std::vector<std::string> g_calls;

void record(const CmdArgs& args) {
    std::string line = args.argv(0);
    for (u32 i = 1; i < args.argc(); ++i) line += std::string("|") + args.argv(i);
    g_calls.push_back(line);
}

ConCommand rec_cmd("rec", record, "Records its arguments (test)");
ConCommand plus_jump_cmd("+testjump", record, "Button press (test)");
ConCommand minus_jump_cmd("-testjump", record, "Button release (test)");
ConCommand cheat_cmd("test_cheatcmd", record, "Cheat command (test)", CMD_CHEAT);
ConCommand server_cmd("test_servercmd", record, "Server-executable command (test)", CMD_SERVER_CAN_EXECUTE);

Cvar cmd_test_var("cmd_test_var", "1", CVAR_NONE, "Variable used by command tests");
Cvar cmd_test_mode("cmd_test_mode", "low", CVAR_ARCHIVE, "String variable used by toggle tests");

std::map<std::string, std::string> g_files;

bool fake_reader(const char* path, Array<char>& out, void* user) {
    GRIM_UNUSED(user);
    auto it = g_files.find(path);
    if (it == g_files.end()) return false;
    out.clear();
    for (char c : it->second) out.push_back(c);
    return true;
}

// Resets global command state around each test.
struct CmdFixture {
    CmdFixture(const CmdFixture&) = delete;
    CmdFixture& operator=(const CmdFixture&) = delete;
    CmdFixture() {
        g_calls.clear();
        g_files.clear();
        cbuf_clear();
        cmd_alias_clear_all();
        cmd_set_file_reader(fake_reader, nullptr);
        cvar_set_cheats_allowed(false);
        cmd_test_var.reset();
        cmd_test_mode.reset();
    }
    ~CmdFixture() {
        cbuf_clear();
        cmd_alias_clear_all();
        cmd_set_file_reader(nullptr, nullptr);
        cvar_set_cheats_allowed(false);
    }
};

}  // namespace

TEST_CASE("CmdArgs tokenizes words and quoted strings") {
    CmdArgs args;
    CHECK(args.tokenize("  bind   \"MOUSE1\"  \"+attack; wait\"   x ", CmdSource::Console));
    REQUIRE(args.argc() == 4);
    CHECK(std::string(args.argv(0)) == "bind");
    CHECK(std::string(args.argv(1)) == "MOUSE1");
    CHECK(std::string(args.argv(2)) == "+attack; wait");
    CHECK(std::string(args.argv(3)) == "x");
    CHECK(std::string(args.argv(9)) == "");
    CHECK(args.args_from(1) == "\"MOUSE1\"  \"+attack; wait\"   x");
    CHECK(args.args_from(3) == "x");
    CHECK(args.args_from(4).empty());
    CHECK(args.source() == CmdSource::Console);

    CHECK(args.tokenize("say \"\""));
    REQUIRE(args.argc() == 2);
    CHECK(std::string(args.argv(1)).empty());
    CHECK(args.tokenize("unterminated \"quote here"));
    CHECK(std::string(args.argv(1)) == "quote here");
    CHECK(args.tokenize(""));
    CHECK(args.argc() == 0);

    std::string many;
    for (int i = 0; i < 100; ++i) many += "a ";
    CHECK_FALSE(args.tokenize(many));  // too many arguments
    CHECK(args.argc() == kCmdMaxArgs);
}

TEST_CASE_FIXTURE(CmdFixture, "command buffer splits on ; newlines and comments") {
    cbuf_add_text("rec a; rec b\nrec \"c;d\" // rec ignored; rec ignored2\n  ;; rec e");
    cbuf_execute();
    REQUIRE(g_calls.size() == 4);
    CHECK(g_calls[0] == "rec|a");
    CHECK(g_calls[1] == "rec|b");
    CHECK(g_calls[2] == "rec|c;d");
    CHECK(g_calls[3] == "rec|e");
    CHECK(cbuf_empty());
}

TEST_CASE_FIXTURE(CmdFixture, "insert_text runs before appended text") {
    cbuf_add_text("rec last");
    cbuf_insert_text("rec first");
    cbuf_execute();
    REQUIRE(g_calls.size() == 2);
    CHECK(g_calls[0] == "rec|first");
    CHECK(g_calls[1] == "rec|last");
}

TEST_CASE_FIXTURE(CmdFixture, "lookup order: command, alias, cvar, unknown") {
    grim_test::LogCapture log;
    cmd_execute_string("cmd_test_var");
    CHECK(log.contains("\"cmd_test_var\" is \"1\""));
    cmd_execute_string("cmd_test_var 42", CmdSource::Console);
    CHECK(cmd_test_var.i() == 42);
    cmd_execute_string("CMD_TEST_VAR 43", CmdSource::Console);  // case-insensitive
    CHECK(cmd_test_var.i() == 43);
    cmd_execute_string("definitely_not_a_command");
    CHECK(log.contains("Unknown command \"definitely_not_a_command\""));
    // Aliases cannot shadow commands or cvars.
    CHECK_FALSE(cmd_alias_set("rec", "echo no"));
    CHECK_FALSE(cmd_alias_set("cmd_test_var", "echo no"));
}

TEST_CASE_FIXTURE(CmdFixture, "aliases expand in place, nest and can be redefined") {
    cmd_execute_string("alias inner \"rec i1; rec i2\"");
    cmd_execute_string("alias outer \"rec o1; inner; rec o2\"");
    cmd_execute_string("outer; rec after", CmdSource::Console);
    REQUIRE(g_calls.size() == 5);
    CHECK(g_calls[0] == "rec|o1");
    CHECK(g_calls[1] == "rec|i1");
    CHECK(g_calls[2] == "rec|i2");
    CHECK(g_calls[3] == "rec|o2");
    CHECK(g_calls[4] == "rec|after");
    CHECK(std::string(cmd_alias_find("INNER")) == "rec i1; rec i2");

    g_calls.clear();
    cmd_execute_string("alias inner rec redefined");  // raw remainder form
    cmd_execute_string("inner");
    REQUIRE(g_calls.size() == 1);
    CHECK(g_calls[0] == "rec|redefined");

    cmd_execute_string("unalias inner");
    CHECK(cmd_alias_find("inner") == nullptr);
}

TEST_CASE_FIXTURE(CmdFixture, "alias recursion is detected and the buffer cleared") {
    grim_test::LogCapture log;
    cmd_execute_string("alias loop_a loop_b");
    cmd_execute_string("alias loop_b loop_a");
    cbuf_add_text("loop_a\nrec never");
    cbuf_execute();
    CHECK(log.contains("Alias recursion"));
    CHECK(g_calls.empty());
    CHECK(cbuf_empty());
    // The system recovers afterwards.
    cbuf_add_text("rec ok");
    cbuf_execute();
    REQUIRE(g_calls.size() == 1);
}

TEST_CASE_FIXTURE(CmdFixture, "wait defers the rest of the buffer to the next frame") {
    cmd_execute_string("alias +jumpthrow \"+testjump; wait; -testjump\"");
    cbuf_add_text("+jumpthrow; rec after");
    cbuf_execute();
    REQUIRE(g_calls.size() == 1);
    CHECK(g_calls[0] == "+testjump");
    CHECK_FALSE(cbuf_empty());
    cbuf_execute();
    REQUIRE(g_calls.size() == 3);
    CHECK(g_calls[1] == "-testjump");
    CHECK(g_calls[2] == "rec|after");

    g_calls.clear();
    cbuf_add_text("rec 1; wait 3; rec 2");
    cbuf_execute();
    CHECK(g_calls.size() == 1);
    cbuf_execute();
    cbuf_execute();
    CHECK(g_calls.size() == 1);
    cbuf_execute();
    CHECK(g_calls.size() == 2);
}

TEST_CASE_FIXTURE(CmdFixture, "wait loops in aliases do not grow the stack") {
    cmd_execute_string("alias tick \"rec t; wait; tick\"");
    cbuf_add_text("tick");
    for (int frame = 0; frame < 300; ++frame) cbuf_execute();
    CHECK(g_calls.size() == 300);
    cbuf_clear();
}

TEST_CASE_FIXTURE(CmdFixture, "exec reads files through the hook") {
    grim_test::LogCapture log;
    g_files["autoexec.cfg"] = "rec auto1\n// comment line\nexec sub/more\nrec auto2\n";
    g_files["sub/more.cfg"] = "rec more; cmd_test_var 7\n";
    cbuf_add_text("exec autoexec; rec end");
    cbuf_execute();
    REQUIRE(g_calls.size() == 4);
    CHECK(g_calls[0] == "rec|auto1");
    CHECK(g_calls[1] == "rec|more");
    CHECK(g_calls[2] == "rec|auto2");
    CHECK(g_calls[3] == "rec|end");
    CHECK(cmd_test_var.i() == 7);

    cmd_execute_string("exec missing.cfg");
    CHECK(log.contains("Couldn't exec missing.cfg"));

    // Config text has CmdSource::Config: cheat commands are refused.
    g_calls.clear();
    g_files["cheat.cfg"] = "test_cheatcmd\n";
    cmd_execute_string("exec cheat.cfg", CmdSource::Console);
    CHECK(g_calls.empty());
    CHECK(log.contains("cheat protected"));
}

TEST_CASE_FIXTURE(CmdFixture, "recursive exec stops at the nesting limit") {
    grim_test::LogCapture log;
    g_files["self.cfg"] = "rec self\nexec self.cfg\n";
    cbuf_add_text("exec self.cfg");
    cbuf_execute();
    CHECK(g_calls.size() == 16);
    CHECK(log.contains("nesting deeper than 16"));
    CHECK(cbuf_empty());

    g_calls.clear();
    g_files["a.cfg"] = "exec b.cfg\nrec a_done\n";
    g_files["b.cfg"] = "exec a.cfg\nrec b_done\n";
    cmd_execute_string("exec a.cfg");
    CHECK(g_calls.size() == 16);  // a_done/b_done unwind once the limit is hit
}

TEST_CASE_FIXTURE(CmdFixture, "set, seta, toggle, incrementvar, reset, vstr") {
    grim_test::LogCapture log;
    cmd_execute_string("set test_cmd_new hello world", CmdSource::Console);
    Cvar* created = cvar_find("test_cmd_new");
    REQUIRE(created);
    CHECK(std::string(created->str()) == "hello world");
    CHECK_FALSE(created->has_flag(CVAR_ARCHIVE));
    cmd_execute_string("seta test_cmd_new2 5", CmdSource::Console);
    REQUIRE(cvar_find("test_cmd_new2"));
    CHECK(cvar_find("test_cmd_new2")->has_flag(CVAR_ARCHIVE));
    cmd_execute_string("seta cmd_test_var 3", CmdSource::Console);
    CHECK(cmd_test_var.i() == 3);
    CHECK_FALSE(cmd_test_var.has_flag(CVAR_ARCHIVE));  // engine cvars keep their flags

    cmd_execute_string("toggle cmd_test_var", CmdSource::Console);
    CHECK(cmd_test_var.i() == 0);
    cmd_execute_string("toggle cmd_test_var", CmdSource::Console);
    CHECK(cmd_test_var.i() == 1);
    cmd_execute_string("toggle cmd_test_mode low medium high", CmdSource::Console);
    CHECK(std::string(cmd_test_mode.str()) == "medium");
    cmd_execute_string("toggle cmd_test_mode low medium high", CmdSource::Console);
    cmd_execute_string("toggle cmd_test_mode low medium high", CmdSource::Console);
    CHECK(std::string(cmd_test_mode.str()) == "low");  // wraps

    cmd_test_var.set("2");
    cmd_execute_string("incrementvar cmd_test_var 1 3 1", CmdSource::Console);
    CHECK(cmd_test_var.i() == 3);
    cmd_execute_string("incrementvar cmd_test_var 1 3 1", CmdSource::Console);
    CHECK(cmd_test_var.i() == 1);  // wrapped to min

    cmd_execute_string("reset cmd_test_var", CmdSource::Console);
    CHECK(cmd_test_var.i() == 1);

    cmd_execute_string("set test_cmd_script \"rec v1; rec v2\"", CmdSource::Console);
    cmd_execute_string("vstr test_cmd_script", CmdSource::Console);
    REQUIRE(g_calls.size() == 2);
    CHECK(g_calls[1] == "rec|v2");
}

TEST_CASE_FIXTURE(CmdFixture, "server-sourced text is restricted") {
    grim_test::LogCapture log;
    cmd_execute_string("alias srv_alias rec from_alias");
    cmd_execute_string("rec x; test_servercmd y; srv_alias; cmd_test_var 9", CmdSource::Server);
    REQUIRE(g_calls.size() == 1);
    CHECK(g_calls[0] == "test_servercmd|y");
    CHECK(cmd_test_var.i() == 1);  // not REPLICATED: refused
    CHECK(log.contains("Server tried to execute 'rec'"));
}

TEST_CASE_FIXTURE(CmdFixture, "cheat commands need sv_cheats unless run by code") {
    grim_test::LogCapture log;
    cmd_execute_string("test_cheatcmd 1", CmdSource::Console);
    CHECK(g_calls.empty());
    cmd_execute_string("test_cheatcmd 2", CmdSource::Code);
    cvar_set_cheats_allowed(true);
    cmd_execute_string("test_cheatcmd 3", CmdSource::Console);
    REQUIRE(g_calls.size() == 2);
    CHECK(g_calls[0] == "test_cheatcmd|2");
    CHECK(g_calls[1] == "test_cheatcmd|3");
}

TEST_CASE_FIXTURE(CmdFixture, "dynamic registration with a user pointer") {
    grim_test::LogCapture log;
    int counter = 0;
    CHECK(cmd_register(
        "test_dynamic",
        [](const CmdArgs& args) { ++*static_cast<int*>(args.user()); }, "Dynamic test command", 0, &counter));
    CHECK_FALSE(cmd_register("test_dynamic", record, "dup"));
    CHECK(cmd_exists("TEST_DYNAMIC"));
    CHECK(std::string(cmd_help("test_dynamic")) == "Dynamic test command");
    cmd_execute_string("test_dynamic; test_dynamic");
    CHECK(counter == 2);
    CHECK(cmd_unregister("test_dynamic"));
    CHECK_FALSE(cmd_exists("test_dynamic"));
    CHECK_FALSE(cmd_unregister("echo"));  // static commands stay
    CHECK(cmd_register("test_dynamic", record, "re-registered"));
    CHECK(cmd_unregister("test_dynamic"));
}

TEST_CASE_FIXTURE(CmdFixture, "completion over commands, cvars and aliases") {
    cmd_execute_string("alias cmd_test_alias rec");
    std::vector<std::string> matches;
    const usize n = cmd_complete(
        "CMD_TEST_", [](const char* m, void* u) { static_cast<std::vector<std::string>*>(u)->push_back(m); }, &matches);
    CHECK(n == 3);
    std::sort(matches.begin(), matches.end());
    CHECK(matches[0] == "cmd_test_alias");
    CHECK(matches[1] == "cmd_test_mode");
    CHECK(matches[2] == "cmd_test_var");

    char common[64];
    CHECK(cmd_complete_common_prefix("cmd_test_v", common, sizeof(common)) == 1);
    CHECK(std::string(common) == "cmd_test_var");
    CHECK(cmd_complete_common_prefix("cmd_t", common, sizeof(common)) == 3);
    CHECK(std::string(common) == "cmd_test_");
    CHECK(cmd_complete_common_prefix("zzzz_nothing", common, sizeof(common)) == 0);
    CHECK(std::string(common) == "zzzz_nothing");
    CHECK(cmd_complete("+testj", nullptr, nullptr) == 1);
}

TEST_CASE_FIXTURE(CmdFixture, "listing and help commands produce output") {
    grim_test::LogCapture log;
    cmd_execute_string("cvarlist cmd_test_");
    CHECK(log.contains("cmd_test_var"));
    CHECK(log.contains("2 cvar(s)"));
    log.clear();
    cmd_execute_string("cmdlist testjump");
    CHECK(log.contains("+testjump"));
    log.clear();
    cmd_execute_string("find \"records its\"");
    CHECK(log.contains("rec"));
    log.clear();
    cmd_execute_string("help cmd_test_var");
    CHECK(log.contains("Variable used by command tests"));
    log.clear();
    cmd_execute_string("echo hello   \"big world\"");
    CHECK(log.contains("hello big world"));
    log.clear();
    cmd_execute_string("alias a_listed rec; alias");
    CHECK(log.contains("a_listed : rec"));
}

TEST_CASE_FIXTURE(CmdFixture, "cmd_execute_string is immediate even with a pending wait") {
    cbuf_add_text("rec one; wait; rec two");
    cbuf_execute();
    REQUIRE(g_calls.size() == 1);
    cmd_execute_string("rec now");
    REQUIRE(g_calls.size() == 2);
    CHECK(g_calls[1] == "rec|now");
    cbuf_execute();
    REQUIRE(g_calls.size() == 3);
    CHECK(g_calls[2] == "rec|two");
}
