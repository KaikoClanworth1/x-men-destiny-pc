// The client for Kaiko's Ports (see report.h).
#include "report.h"

#include <algorithm>
#include <cstring>
#include <utility>

#include <windows.h>
#include <dxgi.h>
#include <wincodec.h>
#include <winhttp.h>

#include "nlohmann/json.hpp"

// miniz (public domain), the copy SDL carries: only its compressor is used
#define SDL_malloc malloc
#define SDL_free free
#define SDL_realloc realloc
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "miniz.h"
#pragma clang diagnostic pop

namespace report {

using json = nlohmann::json;
using util::Format;
using util::Utf8;

namespace {

constexpr const char* kLiveBase = "https://sho-ti.me/svr";
constexpr const char* kTestBase = "http://127.0.0.1:";
constexpr size_t kMaxZip = 15u << 20, kMaxPicture = 5u << 20;

// The server's address; empty with `why` when this run may not use it.
std::string Base(std::string& why) {
    const std::string set = Utf8(util::Env(L"XMD_REPORT_BASE"));
    if (!set.empty()) {
        if (set.rfind(kTestBase, 0) == 0 && set.find('@') == std::string::npos)
            return set;
        why = "XMD_REPORT_BASE takes only a server on this PC.";
        return {};
    }
    for (const wchar_t* test : {L"XMD_SETUP_SANDBOX", L"XMD_SETUP_HIDDEN", L"XMD_SETUP_SHOT", L"XMD_SETUP_REPORT", L"XMD_SETUP_PAGE",
                                L"XMD_SETUP_AUTO"})
        if (!util::Env(test).empty()) {
            why = "A test run doesn't send reports.";
            return {};
        }
    return kLiveBase;
}

fs::path ReceiptsFile() { return util::LocalDataDir() / "reports.json"; }

// Any text as JSON (bytes that are no UTF-8 are replaced, never an exception).
std::string Dump(const json& j) { return j.dump(-1, ' ', false, json::error_handler_t::replace); }

std::string Str(const json& j, const char* key) {
    if (!j.is_object())
        return {};
    const auto it = j.find(key);
    return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
}

// At most `cap` characters (not bytes), cut between characters.
std::string Cut(const std::string& s, size_t cap) {
    size_t n = 0;
    for (size_t i = 0; i < s.size(); i++)
        if ((u8(s[i]) & 0xC0) != 0x80 && n++ == cap)
            return s.substr(0, i);
    return s;
}

// ------------------------------------------------------------------------------------------------- what is taken out
bool WordByte(char c) { return std::isalnum(u8(c)) || c == '_' || u8(c) >= 0x80; }

void ReplaceWord(std::string& text, const std::string& word, const char* with) {
    if (word.size() < 3)
        return; // (a name this short is in half the words of a log; paths are covered by RedactProfiles)
    const std::string low = util::Lower(text), w = util::Lower(word);
    std::string out;
    size_t at = 0;
    for (size_t hit; (hit = low.find(w, at)) != std::string::npos;) {
        const size_t end = hit + w.size();
        const bool whole = (hit == 0 || !WordByte(text[hit - 1])) && (end >= text.size() || !WordByte(text[end]));
        out.append(text, at, hit - at);
        if (whole)
            out += with;
        else
            out.append(text, hit, w.size());
        at = end;
    }
    if (at) {
        out.append(text, at);
        text = std::move(out);
    }
}

// C:\Users\<anyone>\..., with either slash, doubled or not.
void RedactProfiles(std::string& text) {
    const std::string low = util::Lower(text);
    auto slash = [](char c) { return c == '\\' || c == '/'; };
    std::string out;
    size_t at = 0;
    for (size_t hit, from = 0; (hit = low.find("users", from)) != std::string::npos;) {
        size_t p = hit + 5;
        from = p;
        if (hit == 0 || !slash(text[hit - 1]) || p >= text.size() || !slash(text[p]))
            continue;
        while (p < text.size() && slash(text[p]))
            p++;
        size_t end = p;
        while (end < text.size() && !slash(text[end]) && !std::strchr("\"'<>|\r\n\t:*?", text[end]))
            end++;
        if (end == p || low.substr(p, end - p) == "public")
            continue;
        out.append(text, at, p - at);
        out += "<user>";
        at = from = end;
    }
    if (at) {
        out.append(text, at);
        text = std::move(out);
    }
}

void RedactEmails(std::string& text) {
    auto part = [](char c) { return std::isalnum(u8(c)) || c == '.' || c == '-' || c == '_' || c == '+' || c == '%'; };
    for (size_t at = 0; (at = text.find('@', at)) != std::string::npos;) {
        size_t a = at, b = at + 1;
        while (a > 0 && part(text[a - 1]))
            a--;
        while (b < text.size() && (std::isalnum(u8(text[b])) || text[b] == '.' || text[b] == '-'))
            b++;
        if (a < at && text.substr(at + 1, b - at - 1).find('.') != std::string::npos) {
            text.replace(a, b - a, "<email>");
            at = a;
        } else {
            at++;
        }
    }
}

// Four numbers of 0-255 with dots between (not this PC's own 127.0.0.1).
void RedactAddresses(std::string& text) {
    std::string out;
    size_t at = 0, i = 0;
    while (i < text.size()) {
        if (!std::isdigit(u8(text[i])) || (i > 0 && (WordByte(text[i - 1]) || text[i - 1] == '.'))) {
            i++;
            continue;
        }
        size_t p = i;
        int groups = 0;
        bool ok = true;
        while (p < text.size() && std::isdigit(u8(text[p]))) {
            int v = 0, n = 0;
            while (p < text.size() && std::isdigit(u8(text[p]))) {
                if (n++ < 6)
                    v = v * 10 + (text[p] - '0');
                p++;
            }
            ok = ok && n <= 3 && v <= 255;
            groups++;
            if (p + 1 < text.size() && text[p] == '.' && std::isdigit(u8(text[p + 1])))
                p++;
            else
                break;
        }
        const std::string found = text.substr(i, p - i);
        if (ok && groups == 4 && (p >= text.size() || !WordByte(text[p])) && found != "127.0.0.1" && found != "0.0.0.0") {
            out.append(text, at, i - at);
            out += "<address>";
            at = p;
        }
        i = std::max(p, i + 1);
    }
    if (at) {
        out.append(text, at);
        text = std::move(out);
    }
}

// ------------------------------------------------------------------------------------------------------- the files
// A file's start and end when it is long: the start names the graphics card and the settings, the end the problem.
std::string ReadEnds(const fs::path& p, size_t head, size_t tail) {
    std::string s = util::ReadText(p);
    if (s.size() <= head + tail)
        return s;
    size_t a = s.find('\n', head), b = s.find('\n', s.size() - tail);
    a = a == std::string::npos ? head : a + 1;
    b = b == std::string::npos ? s.size() - tail : b + 1;
    if (b <= a)
        return s;
    return s.substr(0, a) + Format("[... %llu KB left out ...]\n", u64(b - a) >> 10) + s.substr(b);
}

// The folder's files with this start and ending (lower case), newest first.
std::vector<fs::path> Newest(const fs::path& dir, const std::string& start, const std::string& ending, size_t count) {
    std::vector<std::pair<u64, fs::path>> found;
    std::error_code ec;
    for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
        const std::string name = util::Lower(Utf8(it->path().filename()));
        std::error_code e2;
        if (it->is_regular_file(e2) && name.rfind(start, 0) == 0 && name.size() >= ending.size() &&
            name.compare(name.size() - ending.size(), ending.size(), ending) == 0)
            found.emplace_back(util::MTime(it->path()), it->path());
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::vector<fs::path> out;
    for (size_t i = 0; i < found.size() && i < count; i++)
        out.push_back(found[i].second);
    return out;
}

std::string RegText(const wchar_t* key, const wchar_t* name) {
    wchar_t buf[512];
    DWORD n = sizeof(buf);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, name, RRF_RT_REG_SZ, nullptr, buf, &n) != ERROR_SUCCESS)
        return {};
    return Utf8(std::wstring(buf));
}

std::string WindowsVersion() {
    const wchar_t* key = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
    DWORD ubr = 0, n = sizeof(ubr);
    RegGetValueW(HKEY_LOCAL_MACHINE, key, L"UBR", RRF_RT_REG_DWORD, nullptr, &ubr, &n);
    const std::string build = RegText(key, L"CurrentBuildNumber");
    return build.empty() ? "unknown" : "10.0." + build + "." + std::to_string(ubr);
}

// Facts about the PC and the install that answer the first questions about a report.
std::string PcFacts(const Context& ctx) {
    std::string s = "port version: " + ctx.version + "\nlauncher version: " XMD_VERSION "\nWindows: " + WindowsVersion() + "\n";
    s += "processor: " + RegText(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"ProcessorNameString") +
         Format(" (%u threads)\n", std::thread::hardware_concurrency());
    MEMORYSTATUSEX m{sizeof(m)};
    if (GlobalMemoryStatusEx(&m))
        s += "memory: " + util::Gb(m.ullTotalPhys) + "\n";
    IDXGIFactory1* factory = nullptr;
    if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        IDXGIAdapter1* ad = nullptr;
        for (UINT i = 0; factory->EnumAdapters1(i, &ad) == S_OK; i++) {
            DXGI_ADAPTER_DESC1 d{};
            LARGE_INTEGER v{};
            ad->GetDesc1(&d);
            s += "graphics: " + Utf8(std::wstring(d.Description)) +
                 Format(" (vendor %04X device %04X, %s", d.VendorId, d.DeviceId, util::Gb(d.DedicatedVideoMemory).c_str());
            if (SUCCEEDED(ad->CheckInterfaceSupport(__uuidof(IDXGIDevice), &v)))
                s += Format(", driver %u.%u.%u.%u", unsigned(HIWORD(v.HighPart)), unsigned(LOWORD(v.HighPart)),
                            unsigned(HIWORD(v.LowPart)), unsigned(LOWORD(v.LowPart)));
            s += ")\n";
            ad->Release();
        }
        factory->Release();
    }
    if (ctx.install_dir.empty())
        return s + "game: not installed\n";
    std::error_code ec;
    const fs::path exe = ctx.install_dir / "xmd.exe";
    s += fs::exists(exe, ec) ? Format("game: built, xmd.exe %llu bytes\n", u64(fs::file_size(exe, ec))) : std::string("game: not built\n");
    s += "free space: " + util::Gb(util::DriveSpace(ctx.install_dir).free) + "\n";
    bool any = false;
    for (const fs::path& p : Newest(ctx.install_dir / "native_shaders", "", ".pak", 16)) {
        s += "shader pack: " + Utf8(p.filename()) + Format(" %llu bytes\n", u64(fs::file_size(p, ec)));
        any = true;
    }
    if (!any)
        s += "shader pack: none\n";
    s += Format("shaders waiting to be converted: %zu\n",
                Newest(ctx.install_dir / "UserData" / "cache" / "shaders_new", "", ".xsc", 10000).size());
    return s;
}

// --------------------------------------------------------------------------------------------------------- pictures
// The picture as a new JPEG: at most 2560 pixels a side, without whatever else was in the file (place, names).
bool Jpeg(const fs::path& file, std::string& out, std::string& why) {
    bool ok = false;
    for (float quality : {0.9f, 0.7f}) {
        IWICImagingFactory* wic = nullptr;
        IWICBitmapDecoder* dec = nullptr;
        IWICBitmapFrameDecode* src = nullptr;
        IWICBitmapScaler* scaler = nullptr;
        IWICFormatConverter* conv = nullptr;
        IStream* mem = nullptr;
        IWICBitmapEncoder* enc = nullptr;
        IWICBitmapFrameEncode* frame = nullptr;
        IPropertyBag2* bag = nullptr;
        UINT w = 0, h = 0;
        ok = false;
        if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) &&
            SUCCEEDED(wic->CreateDecoderFromFilename(file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)) &&
            SUCCEEDED(dec->GetFrame(0, &src)) && SUCCEEDED(src->GetSize(&w, &h)) && w && h) {
            const double k = std::min(1.0, 2560.0 / std::max(w, h));
            w = std::max(1u, UINT(w * k + 0.5));
            h = std::max(1u, UINT(h * k + 0.5));
            WICPixelFormatGUID fmt = GUID_WICPixelFormat24bppBGR;
            if (SUCCEEDED(wic->CreateBitmapScaler(&scaler)) &&
                SUCCEEDED(scaler->Initialize(src, w, h, WICBitmapInterpolationModeFant)) &&
                SUCCEEDED(wic->CreateFormatConverter(&conv)) &&
                SUCCEEDED(conv->Initialize(scaler, fmt, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) &&
                SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &mem)) &&
                SUCCEEDED(wic->CreateEncoder(GUID_ContainerFormatJpeg, nullptr, &enc)) &&
                SUCCEEDED(enc->Initialize(mem, WICBitmapEncoderNoCache)) && SUCCEEDED(enc->CreateNewFrame(&frame, &bag))) {
                PROPBAG2 opt{};
                opt.pstrName = const_cast<LPOLESTR>(L"ImageQuality");
                VARIANT v{};
                v.vt = VT_R4;
                v.fltVal = quality;
                bag->Write(1, &opt, &v);
                HGLOBAL g = nullptr;
                STATSTG st{};
                if (SUCCEEDED(frame->Initialize(bag)) && SUCCEEDED(frame->SetSize(w, h)) && SUCCEEDED(frame->SetPixelFormat(&fmt)) &&
                    SUCCEEDED(frame->WriteSource(conv, nullptr)) && SUCCEEDED(frame->Commit()) && SUCCEEDED(enc->Commit()) &&
                    SUCCEEDED(mem->Stat(&st, STATFLAG_NONAME)) && SUCCEEDED(GetHGlobalFromStream(mem, &g))) {
                    out.assign(static_cast<const char*>(GlobalLock(g)), size_t(st.cbSize.QuadPart));
                    GlobalUnlock(g);
                    ok = true;
                }
            }
        }
        for (IUnknown* u : {(IUnknown*)bag, (IUnknown*)frame, (IUnknown*)enc, (IUnknown*)mem, (IUnknown*)conv, (IUnknown*)scaler,
                            (IUnknown*)src, (IUnknown*)dec, (IUnknown*)wic})
            if (u)
                u->Release();
        if (!ok || out.size() <= kMaxPicture)
            break;
    }
    if (!ok)
        why = Utf8(file.filename()) + " could not be read as a picture.";
    else if (out.size() > kMaxPicture)
        ok = false, why = Utf8(file.filename()) + " is too large.";
    return ok;
}

// ------------------------------------------------------------------------------------------------------ the sending
std::string Multipart(const std::vector<File>& parts, std::string& type) {
    GUID g{};
    CoCreateGuid(&g);
    std::string edge = Format("----xmd%08lx%04x%04x", g.Data1, unsigned(g.Data2), unsigned(g.Data3));
    for (unsigned char c : g.Data4)
        edge += Format("%02x", unsigned(c));
    std::string body;
    for (const File& p : parts)
        body += "--" + edge + "\r\nContent-Disposition: form-data; name=\"" + p.name + "\"; filename=\"" + p.name + "\"\r\n\r\n" + p.data + "\r\n";
    body += "--" + edge + "--\r\n";
    type = "multipart/form-data; boundary=" + edge;
    return body;
}

// A POST. The answer's JSON in `answer`; returns what to tell the player when it didn't work (empty: it did).
std::string Post(const std::string& path, const std::string& type, const std::string& body, json& answer, std::atomic<float>* progress) {
    std::string why;
    const std::string base = Base(why);
    if (base.empty())
        return why;
    const std::wstring url = util::Wide(base + path + "?port=" + kPort), header = L"Content-Type: " + util::Wide(type);
    wchar_t host[256], where[1024];
    URL_COMPONENTS u{sizeof(u)};
    u.lpszHostName = host, u.dwHostNameLength = 256, u.lpszUrlPath = where, u.dwUrlPathLength = 1024;
    if (!WinHttpCrackUrl(url.c_str(), 0, 0, &u))
        return "The report server's address is not usable.";
    const std::wstring agent = util::Wide("XMenDestinyPC-launcher/" XMD_VERSION);
    const HINTERNET s = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    const HINTERNET c = s ? WinHttpConnect(s, host, u.nPort, 0) : nullptr;
    const HINTERNET r = c ? WinHttpOpenRequest(c, L"POST", where, nullptr, nullptr, nullptr,
                                               u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0)
                          : nullptr;
    DWORD status = 0, n = sizeof(status), error = r ? 0 : GetLastError();
    std::string text;
    if (r) {
        WinHttpSetTimeouts(r, 10000, 15000, 60000, 120000);
        DWORD never = WINHTTP_OPTION_REDIRECT_POLICY_NEVER; // (a report goes to this server or nowhere)
        WinHttpSetOption(r, WINHTTP_OPTION_REDIRECT_POLICY, &never, sizeof(never));
        bool ok = WinHttpSendRequest(r, header.c_str(), DWORD(-1), nullptr, 0, DWORD(body.size()), 0);
        for (size_t at = 0; ok && at < body.size();) {
            DWORD wrote = 0;
            ok = WinHttpWriteData(r, body.data() + at, DWORD(std::min<size_t>(body.size() - at, 64 << 10)), &wrote) && wrote;
            at += wrote;
            if (progress)
                *progress = float(double(at) / double(body.size()));
        }
        if (!ok)
            error = GetLastError();
        // (a refusal can come before the whole upload was taken: its answer is read all the same)
        if (WinHttpReceiveResponse(r, nullptr)) {
            WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &n, nullptr);
            char buf[4096];
            while (text.size() < (4u << 20) && WinHttpReadData(r, buf, sizeof(buf), &n) && n)
                text.append(buf, n);
        } else if (!error) {
            error = GetLastError();
        }
    }
    for (HINTERNET h : {r, c, s})
        if (h)
            WinHttpCloseHandle(h);
    util::Log(Format("reports: %s: status %lu, error %lu", path.c_str(), status, error));
    if (!status)
        return Format("The report server didn't answer (%lu). Check the internet connection and try again.", error);
    answer = json::parse(text, nullptr, false);
    if (answer.is_object()) {
        const auto ok = answer.find("ok");
        if (status == 200 && ok != answer.end() && ok->is_boolean() && ok->get<bool>())
            return {};
        if (const std::string words = Str(answer, "error"); !words.empty())
            return words;
    }
    if (status == 413)
        return "The report is too large. Take a picture out and try again.";
    return Format("The report server can't take it at the moment (%lu). Try again in a few minutes.", status);
}

std::string AddPictures(std::vector<File>& parts, const std::vector<fs::path>& pictures, int cap) {
    for (size_t i = 0; i < pictures.size() && int(i) < cap; i++) {
        std::string data, why;
        if (!Jpeg(pictures[i], data, why))
            return why;
        parts.push_back({"image" + std::to_string(i), std::move(data)});
    }
    return {};
}

std::string Today() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    return Format("%04d-%02d-%02d", t.wYear, t.wMonth, t.wDay);
}

} // namespace

std::string Redact(std::string text) {
    RedactProfiles(text);
    ReplaceWord(text, Utf8(fs::path(util::Env(L"USERPROFILE")).filename()), "<user>");
    ReplaceWord(text, Utf8(util::Env(L"USERNAME")), "<user>");
    ReplaceWord(text, Utf8(util::Env(L"COMPUTERNAME")), "<pc>");
    RedactEmails(text);
    RedactAddresses(text);
    return text;
}

std::vector<File> Collect(const Context& ctx) {
    std::vector<File> out;
    out.push_back({"pc.txt", PcFacts(ctx)});
    auto add = [&](const std::string& name, std::string data) {
        if (!data.empty())
            out.push_back({name, Redact(std::move(data))});
    };
    if (!ctx.build_error.empty())
        add("build_error.txt", ctx.build_error + "\n");
    if (ctx.install_dir.empty()) {
        add("setup.log", ReadEnds(util::LocalDataDir() / "setup.log", 64 << 10, 512 << 10));
        return out;
    }
    const fs::path user = ctx.install_dir / "UserData";
    // the game's log is beside its exe, not in UserData (a long session has several, the newest last)
    for (const fs::path& p : Newest(ctx.install_dir / "logs", "xmd", ".log", 2))
        add(Utf8(p.filename()), ReadEnds(p, 256 << 10, 2 << 20));
    for (const fs::path& p : Newest(user / "crashes", "crash_", ".txt", 3))
        add(Utf8(p.filename()), ReadEnds(p, 128 << 10, 128 << 10));
    add("problems.log", ReadEnds(user / "logs" / "problems.log", 64 << 10, 512 << 10));
    add("setup.log", ReadEnds(user / "logs" / "setup.log", 64 << 10, 512 << 10));
    for (const char* name : {"xmd.toml", "controls.toml"})
        add(name, ReadEnds(ctx.install_dir / name, 64 << 10, 64 << 10));
    return out;
}

std::string ErrorLine(const Context& ctx, bool crash, bool about_setup) {
    if (!ctx.build_error.empty())
        return Cut(Redact(ctx.build_error.substr(0, ctx.build_error.find('\n'))), 300);
    if (about_setup || ctx.install_dir.empty())
        return {};
    auto line = [](const std::string& t, size_t at) { return t.substr(at, t.find_first_of("\r\n", at) - at); };
    if (crash)
        for (const fs::path& p : Newest(ctx.install_dir / "UserData" / "crashes", "crash_", ".txt", 1)) {
            // "exception 0x80000003" and the first function of the game's own exe in the stack
            const std::string t = util::ReadText(p);
            const size_t ex = t.find("exception 0x"), fn = t.find("xmd.exe!");
            std::string s = ex == std::string::npos ? line(t, 0) : line(t, ex).substr(0, 20);
            if (fn != std::string::npos)
                s += " in " + line(t, fn).substr(0, line(t, fn).find_first_of("+ "));
            return Cut(Redact(s), 300);
        }
    for (const fs::path& p : Newest(ctx.install_dir / "logs", "xmd", ".log", 1)) {
        const std::string t = util::ReadText(p);
        for (const char* level : {"[critical]", "[error]"})
            for (size_t at = t.rfind(level); at != std::string::npos; at = at ? t.rfind(level, at - 1) : std::string::npos) {
                const std::string l = line(t, at);
                // (these two are in every start's log and mean nothing)
                if (l.find("PRIMARY RINGBUFFER") == std::string::npos && l.find("ExecutePacketType0") == std::string::npos)
                    return Cut(Redact(l), 300);
            }
    }
    return "no error in the log"; // (said, or the server would pick one of those two itself)
}

std::string MakeZip(const std::vector<File>& files) {
    auto n = [](u32 v, int bytes) {
        std::string s;
        while (bytes--)
            s += char(v), v >>= 8;
        return s;
    };
    SYSTEMTIME t;
    GetLocalTime(&t);
    const u32 time = u32(t.wHour << 11 | t.wMinute << 5 | t.wSecond / 2), date = u32((t.wYear - 1980) << 9 | t.wMonth << 5 | t.wDay);
    std::string out, dir;
    for (const File& f : files) {
        u32 crc = ~0u;
        for (unsigned char c : f.data) {
            crc ^= c;
            for (int k = 0; k < 8; ++k)
                crc = crc >> 1 ^ (0xEDB88320u & (0u - (crc & 1)));
        }
        crc = ~crc;
        size_t packed_size = 0;
        void* packed = tdefl_compress_mem_to_heap(f.data.data(), f.data.size(), &packed_size, TDEFL_DEFAULT_MAX_PROBES);
        const bool deflate = packed && packed_size && packed_size < f.data.size();
        const std::string data = deflate ? std::string(static_cast<char*>(packed), packed_size) : f.data;
        free(packed);
        const std::string same = n(20, 2) + n(0x800, 2) + n(deflate ? 8 : 0, 2) + n(time, 2) + n(date, 2) + n(crc, 4) +
                                 n(u32(data.size()), 4) + n(u32(f.data.size()), 4) + n(u32(f.name.size()), 2) + n(0, 2);
        dir += "PK\x01\x02" + n(20, 2) + same + n(0, 2) + n(0, 2) + n(0, 2) + n(0, 4) + n(u32(out.size()), 4) + f.name;
        out += "PK\x03\x04" + same + f.name + data;
    }
    const u32 count = u32(files.size()), at = u32(out.size());
    return out + dir + "PK\x05\x06" + n(0, 4) + n(count, 2) + n(count, 2) + n(u32(dir.size()), 4) + n(at, 4) + n(0, 2);
}

fs::path Preview(const Context& ctx) {
    const fs::path dir = util::LocalDataDir() / "report_preview";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    for (const File& f : Collect(ctx))
        util::WriteText(dir / fs::path(util::Wide(f.name)), f.data);
    return dir;
}

std::string StateText(const Receipt& r) {
    const bool idea = r.kind == "suggestion";
    const std::string in = r.fixed_in.empty() ? "" : " in " + r.fixed_in;
    if (r.state == "looking")
        return "We're looking at it.";
    if (r.state == "needs_info")
        return "We need more information:";
    if (r.state == "replied")
        return "Your answer was sent.";
    if (r.state == "fixed")
        return (idea ? "Done" : "Fixed") + in + ".";
    if (r.state == "planned")
        return "Planned" + in + ".";
    if (r.state == "not_planned")
        return "Not planned.";
    if (r.state == "done" || r.state == "duplicate")
        return "Closed.";
    if (r.state == "unknown")
        return "Deleted.";
    return "We have it."; // (received, and any state this version doesn't know)
}

// ------------------------------------------------------------------------------------------------------- the client
Client::Client() {
    const json j = json::parse(util::ReadText(ReceiptsFile()), nullptr, false);
    if (!j.is_object() || !j.contains("reports") || !j["reports"].is_array())
        return;
    for (const json& e : j["reports"]) {
        Receipt r;
        r.id = Str(e, "id"), r.secret = Str(e, "secret"), r.sent = Str(e, "sent"), r.kind = Str(e, "kind");
        r.problem = Str(e, "problem"), r.version = Str(e, "version"), r.state = Str(e, "state");
        r.question = Str(e, "question"), r.note = Str(e, "note"), r.fixed_in = Str(e, "fixed_in");
        if (!r.id.empty() && !r.secret.empty())
            receipts.push_back(r);
    }
}

Client::~Client() { Wait(); }

void Client::Wait() {
    if (thread.joinable())
        thread.join();
}

void Client::Save() {
    json list = json::array();
    for (const Receipt& r : receipts)
        list.push_back({{"id", r.id}, {"secret", r.secret}, {"sent", r.sent}, {"kind", r.kind}, {"problem", r.problem},
                        {"version", r.version}, {"state", r.state}, {"question", r.question}, {"note", r.note}, {"fixed_in", r.fixed_in}});
    // (a new file put in place of the old one: the receipts can't be asked for again)
    const fs::path file = ReceiptsFile(), part = fs::path(file).concat(".part");
    std::error_code ec;
    json all;
    all["reports"] = list;
    if (util::WriteText(part, Dump(all)))
        fs::rename(part, file, ec);
    else
        ec = std::make_error_code(std::errc::io_error);
    if (ec)
        util::Log("reports: the receipts could not be saved: " + ec.message());
}

bool Client::Start(Job job, std::function<std::string()> work) {
    if (busy.exchange(true))
        return false;
    Wait();
    progress = 0;
    thread = std::thread([this, job, work = std::move(work)] {
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        std::string error;
        try {
            error = work();
        } catch (const std::exception& e) {
            error = std::string("The report could not be made: ") + e.what();
        }
        if (com)
            CoUninitialize();
        std::lock_guard lk(mutex);
        done = job;
        done_error = error;
        busy = false;
    });
    return true;
}

bool Client::Finished(Job& job, std::string& error) {
    std::lock_guard lk(mutex);
    if (done == Job::None)
        return false;
    job = std::exchange(done, Job::None);
    error = done_error;
    return true;
}

std::vector<Receipt> Client::Receipts() {
    std::lock_guard lk(mutex);
    return receipts;
}

bool Client::Send(const Form& form, const Context& ctx) {
    return Start(Job::Send, [this, form, ctx]() -> std::string {
        json j = {{"app", form.about_setup ? "setup" : "game"},
                  {"version", ctx.version},
                  {"platform", "windows"},
                  {"os", WindowsVersion()},
                  {"kind", form.suggestion ? "suggestion" : "report"},
                  {"problem", Cut(form.problem, kMaxLine)},
                  {"what", Cut(form.what, kMaxText)}};
        if (!form.contact.empty())
            j["contact"] = Cut(form.contact, kMaxLine);
        std::vector<File> parts(1, File{"report", {}});
        if (!form.suggestion) {
            j["happens"] = Cut(form.happens, kMaxLine);
            j["before"] = Cut(form.before, kMaxText);
            if (form.logs) {
                const bool crash = form.problem.find("crash") != std::string::npos;
                if (const std::string line = ErrorLine(ctx, crash, form.about_setup); !line.empty())
                    j["signature"] = line;
                std::string zip = MakeZip(Collect(ctx));
                if (zip.size() <= kMaxZip)
                    parts.push_back({"zip", std::move(zip)});
            }
        }
        parts[0].data = Dump(j);
        if (const std::string why = AddPictures(parts, form.pictures, kMaxPictures); !why.empty())
            return why;
        std::string type;
        const std::string body = Multipart(parts, type);
        json answer;
        if (const std::string why = Post("/api/reports", type, body, answer, &progress); !why.empty())
            return why;
        Receipt r;
        r.id = Str(answer, "id"), r.secret = Str(answer, "secret"), r.sent = Today();
        r.kind = form.suggestion ? "suggestion" : "report";
        r.problem = Cut(form.problem, kMaxLine), r.version = ctx.version, r.state = "received", r.editable = true;
        std::lock_guard lk(mutex);
        receipts.insert(receipts.begin(), r);
        Save();
        return {};
    });
}

bool Client::Ask() {
    return Start(Job::Ask, [this]() -> std::string {
        json ask = json::array();
        for (const Receipt& r : Receipts())
            if (ask.size() < 100) // (the newest: what one question may hold)
                ask.push_back({{"id", r.id}, {"secret", r.secret}});
        if (ask.empty())
            return {};
        json body, answer;
        body["reports"] = ask;
        if (const std::string why = Post("/api/reports/status", "application/json", Dump(body), answer, nullptr); !why.empty())
            return why;
        if (!answer.contains("reports") || !answer["reports"].is_array())
            return "The report server's answer can't be read. Try again later.";
        std::lock_guard lk(mutex);
        for (const json& e : answer["reports"])
            for (Receipt& r : receipts)
                if (r.id == Str(e, "id")) {
                    r.state = Str(e, "state"), r.question = Str(e, "question"), r.note = Str(e, "note"), r.fixed_in = Str(e, "version");
                    const auto replies = e.find("replies"), editable = e.find("editable");
                    r.replies = replies != e.end() && replies->is_number_integer() ? replies->get<int>() : 0;
                    r.editable = editable != e.end() && editable->is_boolean() && editable->get<bool>();
                }
        Save();
        return {};
    });
}

bool Client::Reply(const std::string& id, const std::string& text, const std::vector<fs::path>& pictures) {
    return Start(Job::Reply, [this, id, text, pictures]() -> std::string {
        json j = {{"id", id}, {"text", Cut(text, kMaxReply)}};
        for (const Receipt& r : Receipts())
            if (r.id == id)
                j["secret"] = r.secret;
        std::vector<File> parts(1, File{"report", Dump(j)});
        if (const std::string why = AddPictures(parts, pictures, kMaxReplyPictures); !why.empty())
            return why;
        std::string type;
        const std::string body = Multipart(parts, type);
        json answer;
        if (const std::string why = Post("/api/reports/reply", type, body, answer, &progress); !why.empty())
            return why;
        std::lock_guard lk(mutex);
        for (Receipt& r : receipts)
            if (r.id == id)
                r.state = "replied", r.replies++;
        Save();
        return {};
    });
}

bool Client::Add(const std::string& id, const std::string& what, const std::vector<fs::path>& pictures) {
    return Start(Job::Add, [this, id, what, pictures]() -> std::string {
        json j = {{"id", id}, {"what", Cut(what, kMaxText)}};
        for (const Receipt& r : Receipts())
            if (r.id == id)
                j["secret"] = r.secret;
        std::vector<File> parts(1, File{"report", Dump(j)});
        if (const std::string why = AddPictures(parts, pictures, kMaxPictures); !why.empty())
            return why;
        std::string type;
        const std::string body = Multipart(parts, type);
        json answer;
        return Post("/api/reports/edit", type, body, answer, &progress);
    });
}

} // namespace report
