#include "bridge.h"
#include <algorithm>
#include <sstream>

static std::string toUtf8(const std::wstring& w) {
    int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), 0, 0, 0, 0);
    std::string s(n, 0);
    WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, 0, 0);
    return s;
}
static std::wstring toWide(const std::string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), 0, 0);
    std::wstring w(n, 0);
    MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
    return w;
}

bool bridgeSend(const std::wstring& command, std::vector<Task>& tasks) {
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(5050);
    addr.sin_addr.s_addr = inet_addr("127.0.0.1");
    DWORD timeout = 2000;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char*)&timeout, sizeof timeout);
    if (connect(s, (sockaddr*)&addr, sizeof addr) != 0) { closesocket(s); return false; }

    std::string out = toUtf8(command) + "\n", reply;
    send(s, out.data(), (int)out.size(), 0);
    char buf[2048];
    int n;
    while ((n = recv(s, buf, sizeof buf, 0)) > 0) reply.append(buf, n);
    closesocket(s);

    std::istringstream in(reply);
    std::string line;
    std::getline(in, line);
    if (line.rfind("OK", 0) != 0) return false;
    tasks.clear();
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line == "END") break;
        std::vector<std::string> f; // old replies have 3 fields, new ones 5
        std::istringstream row(line);
        std::string part;
        while (std::getline(row, part, '\t')) f.push_back(part);
        if (f.size() == 3) f = {f[0], f[1], "", "", f[2]};
        if (f.size() != 5) continue;
        tasks.push_back({std::stoi(f[0]), f[1] == "1", toWide(f[4]), toWide(f[2]), toWide(f[3])});
    }
    // Pending tasks first
    std::stable_partition(tasks.begin(), tasks.end(), [](const Task& t) { return !t.done; });
    return true;
}
