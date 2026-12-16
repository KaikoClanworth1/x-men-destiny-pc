// Runs the report client (report.h) alone, without the setup's window. Needs XMD_REPORT_BASE (a server on this PC) and
// XMD_SETUP_SANDBOX (a folder for the receipts).
//   report_test redact                           checks what is taken out of the logs
//   report_test collect <install> <out.zip>      the files a report would hold
//   report_test send <install> <problem> <what> [picture...]
//   report_test suggest <title> <what>
//   report_test list
#include <cstdio>

#include <windows.h>

#include "report.h"

using namespace report;

namespace {

int g_failed = 0;
void Check(const std::string& in, const std::string& want) {
    const std::string got = Redact(in);
    const bool ok = got == want;
    g_failed += !ok;
    std::printf("%s  %s\n      -> %s\n", ok ? "PASS" : "FAIL", in.c_str(), got.c_str());
    if (!ok)
        std::printf("  want %s\n", want.c_str());
}

int Done(Client& c) {
    c.Wait();
    Client::Job job;
    std::string error;
    c.Finished(job, error);
    std::printf("%s\n", error.empty() ? "ok" : ("refused: " + error).c_str());
    return error.empty() ? 0 : 1;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    auto arg = [&](int i) { return i < argc ? util::Utf8(std::wstring(argv[i])) : std::string(); };
    const std::string verb = arg(1);
    if (util::Env(L"XMD_REPORT_BASE").empty() || !util::Sandbox())
        return std::puts("set XMD_REPORT_BASE and XMD_SETUP_SANDBOX"), 2;
    if (verb == "redact") {
        SetEnvironmentVariableW(L"USERNAME", L"J\u00f6rg");
        SetEnvironmentVariableW(L"USERPROFILE", L"C:\\Users\\joerg.smith");
        SetEnvironmentVariableW(L"COMPUTERNAME", L"DESK-77");
        Check("open C:\\Users\\joerg.smith\\AppData\\x.log", "open C:\\Users\\<user>\\AppData\\x.log");
        Check("path = \"C:\\\\Users\\\\Some One\\\\Games\"", "path = \"C:\\\\Users\\\\<user>\\\\Games\"");
        Check("D:/users/Ann/a and C:\\USERS\\Bob", "D:/users/<user>/a and C:\\USERS\\<user>");
        Check("C:\\Users\\Public\\Games", "C:\\Users\\Public\\Games");
        Check("by J\xC3\xB6rg on desk-77, not DESK-778", "by <user> on <pc>, not DESK-778");
        Check("mail a.b+c@mail.example.org now, vec@3", "mail <email> now, vec@3");
        Check("peer 192.168.1.20:1000 and 127.0.0.1", "peer <address>:1000 and 127.0.0.1");
        Check("driver 32.0.21045.16010, Windows 10.0.26200.1, v0.1.1", "driver 32.0.21045.16010, Windows 10.0.26200.1, v0.1.1");
        Check("sub_82513D58 lr 82513D88 at 00007FFC4251F260", "sub_82513D58 lr 82513D88 at 00007FFC4251F260");
        Check("", "");
        std::printf("%d failed\n", g_failed);
        return g_failed ? 1 : 0;
    }
    Context ctx;
    ctx.version = XMD_VERSION;
    if (verb == "collect") {
        ctx.install_dir = argv[2];
        const std::vector<File> files = Collect(ctx);
        for (const File& f : files)
            std::printf("%9zu  %s\n", f.data.size(), f.name.c_str());
        std::printf("crash line: %s\nlog line: %s\n", ErrorLine(ctx, true, false).c_str(), ErrorLine(ctx, false, false).c_str());
        return util::WriteText(argv[3], MakeZip(files)) ? 0 : 1;
    }
    Client c;
    Form f;
    if (verb == "send") {
        ctx.install_dir = argv[2];
        f.problem = arg(3), f.what = arg(4), f.happens = "Every time", f.before = "I loaded my save.", f.contact = "tester";
        for (int i = 5; i < argc; i++)
            f.pictures.emplace_back(argv[i]);
        c.Send(f, ctx);
        return Done(c);
    }
    if (verb == "suggest") {
        f.suggestion = true, f.problem = arg(2), f.what = arg(3);
        c.Send(f, ctx);
        return Done(c);
    }
    if (verb == "list") {
        c.Ask();
        const int code = Done(c);
        for (const Receipt& r : c.Receipts())
            std::printf("%s  %s  %s  | %s %s %s\n", r.id.c_str(), r.kind.c_str(), r.problem.c_str(), StateText(r).c_str(), r.question.c_str(), r.note.c_str());
        return code;
    }
    return std::puts("report_test redact | collect | send | suggest | list"), 2;
}
