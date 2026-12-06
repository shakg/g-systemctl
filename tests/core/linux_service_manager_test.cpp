#include <gtest/gtest.h>
#include <g-systemctl/platform/linux_service_manager.hpp>
#include <g-systemctl/platform/macos_service_manager.hpp>
#include <algorithm>
#include <string>
#include <vector>

namespace gsystemctl {

namespace {

class FakeCommandExecutor : public CommandExecutor {
public:
    std::vector<std::string> commands;
    std::string list_units_output = "ssh.service loaded active running OpenBSD Secure Shell server\n";

    CommandResult execute(const std::string& command) override {
        commands.push_back(command);

        if (command.find("list-units") != std::string::npos) {
            return {0, list_units_output, ""};
        }

        if (command.find("list-unit-files") != std::string::npos) {
            return {0, "example.service linked enabled\nssh.service enabled enabled\n", ""};
        }

        if (command.find("systemctl show") != std::string::npos) {
            return {0, "123\n", ""};
        }

        if (command.find("ps -o") != std::string::npos) {
            return {0, "123 0.1 1024\n", ""};
        }

        return {1, "", "unexpected command"};
    }

    CommandResult execute_privileged(const std::string& command) override {
        return execute(command);
    }

    CommandResult execute_privileged(const std::string& command, const std::string& password) override {
        (void)password;
        return execute(command);
    }

    bool can_execute_privileged_without_password() override {
        return true;
    }

    int execute_interactive(const std::string& command, bool privileged) override {
        (void)privileged;
        commands.push_back(command);
        return 0;
    }
};

} // namespace

TEST(LinuxServiceManagerTest, IncludesRegisteredUnitFilesMissingFromLoadedUnits) {
    auto executor = std::make_shared<FakeCommandExecutor>();
    LinuxServiceManager manager(executor, true);

    auto services = manager.list_services();

    auto example = std::find_if(services.begin(), services.end(), [](const ServiceUnit& service) {
        return service.unit == "example.service";
    });

    ASSERT_NE(example, services.end());
    EXPECT_EQ(example->load, "loaded");
    EXPECT_EQ(example->active, "inactive");
    EXPECT_EQ(example->sub, "dead");
    EXPECT_EQ(example->description, "linked");
}

TEST(LinuxServiceManagerTest, QuotesEscapedUnitNamesInActions) {
    auto executor = std::make_shared<FakeCommandExecutor>();
    LinuxServiceManager manager(executor, true);
    const std::string unit = "home-user\\x2dname.mount";

    manager.start_service(unit, "");
    manager.stop_service(unit, "");
    manager.restart_service(unit, "");

    ASSERT_EQ(executor->commands.size(), 3u);
    EXPECT_EQ(executor->commands[0], "systemctl start 'home-user\\x2dname.mount'");
    EXPECT_EQ(executor->commands[1], "systemctl stop 'home-user\\x2dname.mount'");
    EXPECT_EQ(executor->commands[2], "systemctl restart 'home-user\\x2dname.mount'");
}

TEST(LinuxServiceManagerTest, QuotesEscapedUnitNamesInMainPidQuery) {
    auto executor = std::make_shared<FakeCommandExecutor>();
    executor->list_units_output =
        "home-user\\x2dname.mount loaded active running Home mount\n";
    LinuxServiceManager manager(executor, true);

    manager.list_services();

    EXPECT_NE(std::find(executor->commands.begin(), executor->commands.end(),
                        "systemctl show --property=MainPID --value 'home-user\\x2dname.mount'"),
              executor->commands.end());
}

TEST(MacOSServiceManagerTest, QuotesLabelsInLoadAndUnload) {
    auto executor = std::make_shared<FakeCommandExecutor>();
    MacOSServiceManager manager(executor);
    const std::string label = "com.example\\x2dagent.plist";

    manager.start_service(label, "");
    manager.stop_service(label, "");

    ASSERT_EQ(executor->commands.size(), 2u);
    EXPECT_EQ(executor->commands[0], "launchctl load 'com.example\\x2dagent.plist'");
    EXPECT_EQ(executor->commands[1], "launchctl unload 'com.example\\x2dagent.plist'");
}

} // namespace gsystemctl
