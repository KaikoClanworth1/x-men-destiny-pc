// "Report a problem" and "Your reports": sends a player's report or suggestion to Kaiko's Ports (the owner's page) and
// asks for the answers. No window code here (wizard.cpp draws it; report_test.cpp runs it alone).
//
// Nothing is sent by itself: Send, Ask, Reply and Add are only called for a button the player pressed (Ask also when
// the player opens "Your reports"). What goes with a report is what Collect returns - logs, settings and facts about
// the PC, with the Windows account's and the PC's names, e-mail and network addresses taken out - and the pictures the
// player added (made into JPEGs again, so nothing hidden in the file goes along). Never saves, game files, crash dumps
// (they hold memory) or F4 captures.
//
// Tests: XMD_REPORT_BASE=http://127.0.0.1:<port>/svr names a private server; only 127.0.0.1 is taken. A test run of the
// setup (XMD_SETUP_SANDBOX, _HIDDEN, _SHOT, _REPORT, _PAGE or _AUTO set) never contacts the real one.
#pragma once
#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "util.h"

namespace report {

constexpr const char* kPort = "x-men-destiny"; // this port's id on the server (public; it can't change)
constexpr size_t kMaxText = 4000, kMaxReply = 2000, kMaxLine = 200;
constexpr int kMaxPictures = 5, kMaxReplyPictures = 3, kMaxReplies = 5;

struct File {
    std::string name, data;
};

// What the report is about, beside the player's words.
struct Context {
    fs::path install_dir;    // (may be empty: nothing installed yet)
    std::string version;     // the installed release, else the setup's
    std::string build_error; // the error the build stopped with, when it's that
};

struct Form {
    bool suggestion = false;
    bool about_setup = false; // installing / updating, not the game
    bool logs = true;
    std::string problem, happens, what, before, contact;
    std::vector<fs::path> pictures;
};

// A sent report: the receipt (id + secret) and the last answer the server gave about it.
struct Receipt {
    std::string id, secret, sent, kind, problem, version;
    std::string state, question, note, fixed_in;
    int replies = 0;
    bool editable = false;
};

// The names and addresses that identify the player, taken out of `text`.
std::string Redact(std::string text);
// The files that go with a problem report, ready to send. Reads only, a second at most.
std::vector<File> Collect(const Context& ctx);
// The line that says which problem this is (the newest crash, the build's error, or the log's last error).
std::string ErrorLine(const Context& ctx, bool crash, bool about_setup);
std::string MakeZip(const std::vector<File>& files);
// Writes the files into an empty folder for the player to look at; its path.
fs::path Preview(const Context& ctx);
// What to tell the player about a state ("We're looking at it.").
std::string StateText(const Receipt& r);

struct Client {
    enum class Job { None, Send, Ask, Reply, Add };
    std::atomic<bool> busy{false};
    std::atomic<float> progress{0};

    Client();  // reads the receipts
    ~Client(); // waits for what is being sent
    void Wait();

    // Each starts one job on its own thread; false when one is running.
    bool Send(const Form& form, const Context& ctx);
    bool Ask();
    bool Reply(const std::string& id, const std::string& text, const std::vector<fs::path>& pictures);
    bool Add(const std::string& id, const std::string& what, const std::vector<fs::path>& pictures);

    // The last finished job, once: true when there is one. `error` empty: it worked.
    bool Finished(Job& job, std::string& error);
    std::vector<Receipt> Receipts();

private:
    std::mutex mutex;
    std::vector<Receipt> receipts;
    Job done = Job::None;
    std::string done_error;
    std::thread thread;

    bool Start(Job job, std::function<std::string()> work);
    void Save(); // (mutex held)
};

} // namespace report
