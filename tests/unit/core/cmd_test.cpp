// Tests for engine/core/cmd.h: tokenizer, command buffer, aliases, exec, wait, built-ins and completion.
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

std::string g_calls;  // the recorded calls: "rec a b; rec c; "

void record(const CmdArgs& args) {
    for (u32 i = 0; i < args.argc(); ++i) g_calls += (i ? " " : "") + std::string(args.argv(i));
    g_calls += "; ";
}

ConCommand rec_cmd("rec", record, "Records its arguments (test)");
ConCommand plus_jump_cmd("+testjump", record, "Button press (test)");
ConCommand minus_jump_cmd("-testjump", record, "Button release (test)");
ConCommand cheat_cmd("test_cheatcmd", record, "Cheat command (test)", CMD_CHEAT);
ConCommand server_cmd("test_servercmd", record, "Server-executable command (test)", CMD_SERVER_CAN_EXECUTE);

Cvar cmd_test_var("cmd_test_var", "1", CVAR_NONE, "Variable used by command tests");
Cvar cmd_test_mode("cmd_test_mode", "low", CVAR_ARCHIVE, "String variable used by toggle tests");

std::map<std::string, std::string> g_files;

bool fake_reader(const char* path, Array<char>& out, void*) {
    const auto it = g_files.find(path);
    if (it == g_files.end()) return false;
    out.copy_from(Span<const char>(it->second.data(), it->second.size()));
    return true;
}

void reset_commands() {
    g_calls.clear();
    g_files.clear();
    cbuf_clear();
    cmd_alias_clear_all();
    cvar_set_cheats_allowed(false);
    cmd_test_var.reset();
    cmd_test_mode.reset();
}

// Resets global command state around each test and captures the log.
struct CmdFixture {
    CmdFixture(const CmdFixture&) = delete;
    CmdFixture& operator=(const CmdFixture&) = delete;
    CmdFixture() {
        reset_commands();
        cmd_set_file_reader(fake_reader, nullptr);
    }
    ~CmdFixture() {
        reset_commands();
        cmd_set_file_reader(nullptr, nullptr);
    }

    // The calls recorded by one frame of the command buffer, after appending `text`.
    static std::string frame(std::string_view text = "") {
        g_calls.clear();
        cbuf_add_text(text);
        cbuf_execute();
        return g_calls;
    }
    // The calls recorded by immediate execution from `source`.
    static std::string run(const char* text, CmdSource source = CmdSource::Console) {
        g_calls.clear();
        cmd_execute_string(text, source);
        return g_calls;
    }

    grim_test::LogCapture log;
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
    CHECK(args.args_from(4).empty());
    CHECK(args.source() == CmdSource::Console);

    CHECK(args.tokenize("say \"\""));
    CHECK(args.argc() == 2);
    CHECK(args.tokenize("unterminated \"quote here"));
    CHECK(std::string(args.argv(1)) == "quote here");
    CHECK(args.tokenize(std::string_view()));  // regression: memcpy from a null view
    CHECK(args.argc() == 0);

    std::string many;
    for (int i = 0; i < 100; ++i) many += "a ";
    CHECK_FALSE(args.tokenize(many));  // too many arguments
    CHECK(args.argc() == kCmdMaxArgs);
}

TEST_CASE_FIXTURE(CmdFixture, "command buffer: separators, comments, insertion and immediate execution") {
    CHECK(frame("rec a; rec b\nrec \"c;d\" // rec ignored; rec ignored2\n  ;; rec e") ==
          "rec a; rec b; rec c;d; rec e; ");
    CHECK(cbuf_empty());
    cbuf_add_text("rec last");
    cbuf_insert_text("rec first");
    CHECK(frame() == "rec first; rec last; ");

    CHECK(frame("rec one; wait; rec two") == "rec one; ");
    CHECK(run("rec now") == "rec now; ");  // immediate even with a pending wait
    CHECK(frame() == "rec two; ");
}

TEST_CASE_FIXTURE(CmdFixture,
                  "command buffer: text appended behind a pending wait is kept, overflow is dropped whole") {
    const std::string line = "rec " + std::string(200, 'x') + "\n";
    cbuf_add_text("wait 2\n");
    u32 added = 0;
    for (; !log.contains("Command buffer overflow"); ++added) cbuf_add_text(line);
    std::string expected;
    for (u32 i = 1; i < added; ++i) expected += line.substr(0, line.size() - 1) + "; ";
    frame();
    frame();
    CHECK(frame() == expected);
    // Consumed text makes room again while later text is still pending.
    cbuf_add_text(line + "wait\nrec kept\n");
    frame();
    for (u32 i = 0; i < added / 2; ++i) cbuf_add_text(line);
    CHECK(frame().starts_with("rec kept; rec x"));
}

TEST_CASE_FIXTURE(CmdFixture, "lookup order: command, alias, cvar, unknown") {
    run("cmd_test_var");
    CHECK(log.contains("\"cmd_test_var\" is \"1\""));
    run("CMD_TEST_VAR 43");  // case-insensitive
    CHECK(cmd_test_var.i() == 43);
    run("definitely_not_a_command");
    CHECK(log.contains("Unknown command \"definitely_not_a_command\""));
    // Aliases cannot shadow commands or cvars.
    CHECK_FALSE(cmd_alias_set("rec", "echo no"));
    CHECK_FALSE(cmd_alias_set("cmd_test_var", "echo no"));
}

TEST_CASE_FIXTURE(CmdFixture, "aliases expand in place, nest and can be redefined") {
    run("alias inner \"rec i1; rec i2\"");
    run("alias outer \"rec o1; inner; rec o2\"");
    CHECK(run("outer; rec after") == "rec o1; rec i1; rec i2; rec o2; rec after; ");
    CHECK(std::string(cmd_alias_find("INNER")) == "rec i1; rec i2");
    run("alias inner rec redefined");  // raw remainder form
    CHECK(run("inner") == "rec redefined; ");
    run("alias");
    CHECK(log.contains("inner : rec redefined"));
    run("unalias inner");
    CHECK(cmd_alias_find("inner") == nullptr);
}

TEST_CASE_FIXTURE(CmdFixture, "alias recursion is detected and the buffer cleared") {
    run("alias loop_a loop_b");
    run("alias loop_b loop_a");
    CHECK(frame("loop_a\nrec never").empty());
    CHECK(log.contains("Alias recursion"));
    CHECK(cbuf_empty());
    CHECK(frame("rec ok") == "rec ok; ");  // the system recovers
}

TEST_CASE_FIXTURE(CmdFixture, "wait defers the rest of the buffer to later frames") {
    run("alias +jumpthrow \"+testjump; wait; -testjump\"");
    CHECK(frame("+jumpthrow; rec after") == "+testjump; ");
    CHECK_FALSE(cbuf_empty());
    CHECK(frame() == "-testjump; rec after; ");

    CHECK(frame("rec 1; wait 3; rec 2") == "rec 1; ");
    CHECK(frame().empty());
    CHECK(frame().empty());
    CHECK(frame() == "rec 2; ");

    run("alias tick \"rec t; wait; tick\"");  // a loop does not grow the stack
    CHECK(frame("tick") == "rec t; ");
    for (int i = 0; i < 300; ++i) REQUIRE(frame() == "rec t; ");
}

TEST_CASE_FIXTURE(CmdFixture, "exec reads files through the hook") {
    g_files["autoexec.cfg"] = "rec auto1\n// comment line\nexec sub/more\nrec auto2\n";
    g_files["sub/more.cfg"] = "rec more; cmd_test_var 7\n";
    CHECK(frame("exec autoexec; rec end") == "rec auto1; rec more; rec auto2; rec end; ");
    CHECK(cmd_test_var.i() == 7);
    run("exec missing.cfg");
    CHECK(log.contains("Couldn't exec missing.cfg"));

    g_files["empty.cfg"] = "";
    CHECK(frame("exec empty; rec next") == "rec next; ");

    g_files["cheat.cfg"] = "test_cheatcmd\n";  // config text has CmdSource::Config
    CHECK(run("exec cheat.cfg").empty());
    CHECK(log.contains("cheat protected"));

    g_files["self.cfg"] = "rec x\nexec self.cfg\n";
    std::string sixteen;
    for (int i = 0; i < 16; ++i) sixteen += "rec x; ";
    CHECK(frame("exec self.cfg") == sixteen);
    CHECK(log.contains("nesting deeper than 16"));
    CHECK(cbuf_empty());
    g_files["a.cfg"] = "exec b.cfg\nrec x\n";  // files that execute each other
    g_files["b.cfg"] = "exec a.cfg\nrec x\n";
    CHECK(run("exec a.cfg") == sixteen);
}

TEST_CASE_FIXTURE(CmdFixture, "set, seta, toggle, incrementvar, reset, vstr") {
    run("set test_cmd_new hello world");
    REQUIRE(cvar_find("test_cmd_new"));
    CHECK(std::string(cvar_find("test_cmd_new")->str()) == "hello world");
    CHECK_FALSE(cvar_find("test_cmd_new")->has_flag(CVAR_ARCHIVE));
    run("seta test_cmd_new2 5");
    REQUIRE(cvar_find("test_cmd_new2"));
    CHECK(cvar_find("test_cmd_new2")->has_flag(CVAR_ARCHIVE));
    run("seta cmd_test_var 3");
    CHECK(cmd_test_var.i() == 3);
    CHECK_FALSE(cmd_test_var.has_flag(CVAR_ARCHIVE));  // engine cvars keep their flags

    for (const int expected : {0, 1}) {
        run("toggle cmd_test_var");
        CHECK(cmd_test_var.i() == expected);
    }
    for (const char* expected : {"medium", "high", "low"}) {
        run("toggle cmd_test_mode low medium high");
        CHECK(std::string(cmd_test_mode.str()) == expected);
    }
    for (const int expected : {2, 3, 1}) {  // wraps to min
        run("incrementvar cmd_test_var 1 3 1");
        CHECK(cmd_test_var.i() == expected);
    }
    run("cmd_test_var 9; reset cmd_test_var");
    CHECK(cmd_test_var.i() == 1);
    run("set test_cmd_script \"rec v1; rec v2\"");
    CHECK(run("vstr test_cmd_script") == "rec v1; rec v2; ");
    cvar_destroy_user_cvars();
}

TEST_CASE_FIXTURE(CmdFixture, "server text and cheat commands are restricted by source") {
    run("alias srv_alias rec from_alias");
    CHECK(run("rec x; test_servercmd y; srv_alias; cmd_test_var 9", CmdSource::Server) == "test_servercmd y; ");
    CHECK(cmd_test_var.i() == 1);  // not REPLICATED: refused
    CHECK(log.contains("Server tried to execute 'rec'"));

    CHECK(run("test_cheatcmd 1").empty());
    CHECK(run("test_cheatcmd 2", CmdSource::Code) == "test_cheatcmd 2; ");
    cvar_set_cheats_allowed(true);
    CHECK(run("test_cheatcmd 3") == "test_cheatcmd 3; ");
}

TEST_CASE_FIXTURE(CmdFixture, "dynamic registration with a user pointer") {
    static int counter = 0;  // the command stays registered
    const auto count = [](const CmdArgs& args) { ++*static_cast<int*>(args.user()); };
    CHECK(cmd_register("test_dynamic", count, "Dynamic test command", 0, &counter));
    CHECK_FALSE(cmd_register("test_dynamic", record, "dup"));
    CHECK(cmd_exists("TEST_DYNAMIC"));
    run("test_dynamic; test_dynamic");
    CHECK(counter == 2);
}

TEST_CASE_FIXTURE(CmdFixture, "completion over commands, cvars and aliases") {
    run("alias cmd_test_alias rec");
    std::vector<std::string> matches;
    const auto collect = [](const char* m, void* u) { static_cast<std::vector<std::string>*>(u)->push_back(m); };
    CHECK(cmd_complete("CMD_TEST_", collect, &matches) == 3);
    std::sort(matches.begin(), matches.end());
    CHECK(matches == std::vector<std::string>{"cmd_test_alias", "cmd_test_mode", "cmd_test_var"});

    const struct {
        const char* text;
        usize count;
        const char* common;
    } cases[] = {{"cmd_test_v", 1, "cmd_test_var"},
                 {"cmd_t", 3, "cmd_test_"},
                 {"+testj", 1, "+testjump"},
                 {"zzzz_nothing", 0, "zzzz_nothing"}};
    for (const auto& c : cases) {
        char common[64];
        CHECK(cmd_complete_common_prefix(c.text, common, sizeof(common)) == c.count);
        CHECK(std::string(common) == c.common);
    }
}

TEST_CASE_FIXTURE(CmdFixture, "listing and help commands produce output") {
    const char* const cases[][2] = {{"cvarlist cmd_test_", "cmd_test_var"},
                                    {"cvarlist cmd_test_", "2 cvar(s)"},
                                    {"cmdlist testjump", "+testjump"},
                                    {"find \"records its\"", "rec"},
                                    {"help cmd_test_var", "Variable used by command tests"},
                                    {"help rec", "Records its arguments"},
                                    {"help nothing_like_it", "No command, cvar or alias named"},
                                    {"find \"by toggle\"", "cmd_test_mode"},
                                    {"echo hello   \"big world\"", "hello big world"}};
    for (const auto& [command, output] : cases) {
        log.clear();
        run(command);
        CHECK_MESSAGE(log.contains(output), command);
    }
}
