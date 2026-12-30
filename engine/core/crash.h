// Evidence of a crash. After crash_handler_install(), a fatal signal or an unhandled exception writes the call stack to
// stderr and to the open log file (log.h) and then ends the process as it would have ended anyway, with its core dump and
// exit status. Windows writes a minidump beside the log as well ("<log file>.dmp"; "crash.dmp" in the working directory
// without a log). Frames are module offsets: the symbols are kept with the build, not shipped.
#pragma once

namespace grim {

// Call once from main, before other threads start. A sanitizer build does nothing and returns false: its own report says
// more.
bool crash_handler_install();

}  // namespace grim
