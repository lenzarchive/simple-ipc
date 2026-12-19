#include <simpleipc/server/service.h>
#include <simpleipc/client/service_client.h>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <chrono>

using namespace simpleipc;

static int fails = 0;
static void chk(bool ok, const char* n) {
    std::printf("%s %s\n", ok ? "TESTOK" : "TESTFAIL", n);
    std::fflush(stdout);
    if (!ok)
        fails++;
}

int main() {
    const char* tmp = std::getenv("TEMP");
    if (tmp == nullptr)
        tmp = std::getenv("TMPDIR");
    std::string dir = tmp ? tmp : ".";
    std::string path = dir + "/simpleipc-test.sock";
    try {
        std::printf("TESTSTEP server\n");
        std::fflush(stdout);
        server::service svc(path);
        std::printf("TESTSTEP bound\n");
        std::fflush(stdout);
        svc.add_handler("echo", [](connection&, std::string const&, nlohmann::json const& d) {
            return rpc_json_result::response(d);
        });
        svc.add_handler("fail", [](connection&, std::string const&, nlohmann::json const&) {
            return rpc_json_result::error(rpc_error_codes::internal_error, "boom");
        });
        client::service_client cl(path);
        std::printf("TESTSTEP client\n");
        std::fflush(stdout);
        chk(true, "connect and hello");
        auto r = cl.rpc("echo", nlohmann::json{{"x", 5}, {"s", "abc"}}).call();
        chk(r.success() && r.data()["x"] == 5 && r.data()["s"] == "abc", "echo roundtrip");
        auto big = std::string(100000, 'z');
        auto r2 = cl.rpc("echo", nlohmann::json{{"big", big}}).call();
        chk(r2.success() && r2.data()["big"] == big, "large message");
        auto r3 = cl.rpc("fail", nlohmann::json{}).call();
        chk(!r3.success() && r3.error_text() == "boom", "error result");
        auto r4 = cl.rpc("nosuchmethod", nlohmann::json{}).call();
        chk(!r4.success(), "unknown method");
        int count = 0;
        for (int i = 0; i < 50; i++) {
            auto q = cl.rpc("echo", nlohmann::json{{"i", i}}).call();
            if (q.success() && q.data()["i"] == i)
                count++;
        }
        chk(count == 50, "50 sequential calls");
    } catch (std::exception& e) {
        std::printf("TESTFAIL exception %s\n", e.what());
        fails++;
    }
    std::printf("%s fails=%d\n", fails ? "TESTFAIL" : "TESTOK", fails);
    std::fflush(stdout);
    std::_Exit(fails ? 1 : 0);
}
